// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Diagnostics;
using System.Globalization;
using System.IO.Pipes;
using System.Reflection.PortableExecutable;
using System.Runtime.InteropServices;
using System.Runtime.Versioning;
using System.Security.Cryptography;
using System.Text;
using System.Text.Json;
using System.Text.Json.Serialization;
using WinUIProfiler.Contracts;
using WinUIProfiler.Engine.Launch;
using WinUIProfiler.Engine.Target;

namespace WinUIProfiler.Cli;

internal static class ScenarioCommands
{
    private static readonly JsonSerializerOptions JsonOptions = new()
    {
        PropertyNamingPolicy = JsonNamingPolicy.CamelCase,
        UnmappedMemberHandling = JsonUnmappedMemberHandling.Disallow
    };

    internal sealed record Step(string Name, string? Argument = null);
    internal sealed record Plan(int SchemaVersion, string Name, string StartingState, string InputMethod,
        int Repetitions, int Iterations, Step[] Steps, int[] SnapshotPositions, int TimeoutMilliseconds = 5000,
        int StartupTimeoutMilliseconds = 15000);
    private sealed record Options(string Executable, string Arguments, string? WorkingDirectory, string Output,
        bool Baseline, Plan Plan, string? PayloadDirectory, int Endpoint, MarkerConfig? Markers);
    private sealed record Reply(int Version, Guid RunId, long Id, string Kind, string Status, int ProcessId,
        long CreationTimeFileTime, string? Nonce = null, string? StartingState = null, string? Error = null,
        long? WorkStartQpc = null, long? WorkEndQpc = null, long? QpcFrequency = null);

    internal static async Task<int> RunAsync(string[] args, TextWriter output, TextWriter error, CancellationToken token,
        Func<TargetConnectionOptions, CancellationToken, Task<LiveCommands.ILiveConnection>>? connect = null)
    {
        try
        {
            if (args is ["scenario", "--help"])
            {
                await output.WriteLineAsync("""
                    scenario run --exe FULLPATH --plan PLAN.json --out NEW.ndjson (--baseline | --profiled)
                      [--arguments TEXT] [--working-directory PATH]
                      Profiled: --trust-local-binaries [--payload-directory PATH] [--endpoint NUMBER] [--markers JSON]
                    Launches only a cooperative EXE implementing the version-1 named-pipe protocol.
                    The plan specifies starting state, cooperative input, repetitions, iterations, ordered steps,
                    snapshot positions and a per-operation timeout. Baseline never connects TAP or ETW.
                    Results are NDJSON: attempts, explicit outcomes, checkpoints and a final summary.
                    Exit codes: 0 completed, 2 usage, 3 failed/incomplete/timed out, 4 canceled.
                    Only the newly launched process is closed. See the README for the protocol and runnable probe.
                    """).ConfigureAwait(false);
                return 0;
            }
            var options = Parse(args, error);
            if (!OperatingSystem.IsWindows()) throw new PlatformNotSupportedException("Scenario execution requires Windows.");
            return await ExecuteAsync(options, output, token, connect).ConfigureAwait(false);
        }
        catch (ArgumentException ex)
        {
            await error.WriteLineAsync(ex.Message).ConfigureAwait(false);
            return 2;
        }
        catch (OperationCanceledException) when (token.IsCancellationRequested)
        {
            await error.WriteLineAsync("Scenario canceled.").ConfigureAwait(false);
            return 4;
        }
        catch (Exception ex) when (ex is not OutOfMemoryException)
        {
            await error.WriteLineAsync(ex.Message).ConfigureAwait(false);
            return 3;
        }
    }

    private static Options Parse(string[] args, TextWriter error)
    {
        if (args.Length < 2 || args[1] != "run") throw new ArgumentException("Use scenario run or scenario --help.");
        // As in live, an application's command line can itself start with '--'.
        var tokens = new List<string>();
        string? arguments = null;
        for (var i = 2; i < args.Length; i++)
        {
            if (args[i] == "--arguments")
            {
                if (arguments is not null || ++i == args.Length) throw new ArgumentException("--arguments needs one value.");
                arguments = args[i];
            }
            else tokens.Add(args[i]);
        }
        var values = CommandArguments.Parse(tokens,
            ["--exe", "--plan", "--out", "--working-directory", "--payload-directory", "--endpoint", "--markers"],
            ["--baseline", "--profiled", "--trust-local-binaries"]);
        values.RequirePositionals(0);
        var baseline = values.Has("--baseline");
        if (baseline == values.Has("--profiled")) throw new ArgumentException("Select exactly one of --baseline or --profiled.");
        if (!baseline && !values.Has("--trust-local-binaries"))
            throw new ArgumentException("Profiled mode requires explicit --trust-local-binaries consent.");
        if (baseline && (values.Has("--trust-local-binaries") || values.Has("--payload-directory") || values.Has("--endpoint") ||
            values.Has("--markers")))
            throw new ArgumentException("Baseline does not accept profiling options.");
        var executable = values.Required("--exe");
        if (!Path.IsPathFullyQualified(executable) || !File.Exists(executable) ||
            !executable.EndsWith(".exe", StringComparison.OrdinalIgnoreCase))
            throw new ArgumentException("--exe must name an existing, fully qualified cooperative EXE.");
        var path = Path.GetFullPath(values.Required("--out"));
        if (File.Exists(path) || Directory.Exists(path)) throw new ArgumentException("--out must name a new results file.");
        var directory = values.Get("--working-directory");
        if (directory is not null && (!Path.IsPathFullyQualified(directory) || !Directory.Exists(directory)))
            throw new ArgumentException("--working-directory must name an existing full directory path.");
        Plan plan;
        try
        {
            plan = JsonSerializer.Deserialize<Plan>(File.ReadAllText(values.Required("--plan")), JsonOptions)
                ?? throw new JsonException("The plan is null.");
        }
        catch (JsonException ex) { throw new ArgumentException("Invalid scenario plan: " + ex.Message, ex); }
        Validate(plan);
        return new(Path.GetFullPath(executable), arguments ?? "", directory, path, baseline, plan,
            baseline ? null : Path.GetFullPath(values.Get("--payload-directory") ??
                Path.Combine(AppContext.BaseDirectory, "ConnectionPayloads")),
            values.Integer("--endpoint", 1, 1, ushort.MaxValue),
            baseline ? null : CliApplication.LoadMarkers(values.Get("--markers"), error));
    }

    private static void Validate(Plan plan)
    {
        if (plan.SchemaVersion != 1 || string.IsNullOrWhiteSpace(plan.Name) || string.IsNullOrWhiteSpace(plan.StartingState) ||
            plan.InputMethod != "cooperative" || plan.Repetitions < 1 || plan.Iterations < 1 ||
            plan.Steps is not { Length: > 0 } || plan.Steps.Any(step => step is null || string.IsNullOrWhiteSpace(step.Name)) ||
            plan.SnapshotPositions is null || plan.TimeoutMilliseconds is < 1 or > 600000 ||
            plan.StartupTimeoutMilliseconds is < 1 or > 600000)
            throw new ArgumentException("Plan requires schemaVersion 1, name, startingState, inputMethod 'cooperative', positive " +
                "repetitions/iterations, named steps, snapshotPositions and timeoutMilliseconds between 1 and 600000.");
        var perRepetition = (long)plan.Iterations * plan.Steps.Length;
        if (perRepetition > 1_000_000 || perRepetition * plan.Repetitions > 1_000_000 ||
            plan.SnapshotPositions.Any(position => position < 0 || position > perRepetition) ||
            !plan.SnapshotPositions.SequenceEqual(plan.SnapshotPositions.Distinct().Order()))
            throw new ArgumentException("Plan exceeds 1000000 actions or snapshot positions are not unique, ordered positions within a repetition.");
    }

    [SupportedOSPlatform("windows")]
    private static async Task<int> ExecuteAsync(Options options, TextWriter output, CancellationToken token,
        Func<TargetConnectionOptions, CancellationToken, Task<LiveCommands.ILiveConnection>>? connect)
    {
        Directory.CreateDirectory(Path.GetDirectoryName(options.Output)!);
        await using var file = new FileStream(options.Output, FileMode.CreateNew, FileAccess.Write, FileShare.Read,
            4096, FileOptions.Asynchronous);
        await using var results = new StreamWriter(file, new UTF8Encoding(false)) { AutoFlush = true };
        var runId = Guid.NewGuid();
        var nonce = Guid.NewGuid().ToString("N");
        var pipeName = "WinUIProfiler-Scenario-" + runId.ToString("N");
        using var pipe = new NamedPipeServerStream(pipeName, PipeDirection.InOut, 1, PipeTransmissionMode.Byte,
            PipeOptions.Asynchronous | PipeOptions.CurrentUserOnly);
        Process? child = null;
        ProcessInstanceKey? identity = null;
        LiveCommands.ILiveConnection? connection = null;
        var plan = options.Plan;
        var snapshotPositions = plan.SnapshotPositions.ToHashSet();
        long requestId = 0;
        var attempted = 0;
        var completed = 0;
        var failed = 0;
        var timedOut = 0;
        var canceled = 0;
        var checkpoints = 0;
        var targetTerminated = false;
        string? runtimeIdentity = null;
        Exception? failure = null;
        string? failureOutcome = null;
        var cleanupErrors = new List<string>();
        Task? disconnect = null;
        var disconnectGate = new object();
        var finished = false;
        using var reader = new StreamReader(pipe, new UTF8Encoding(false, true), false, 4096, leaveOpen: true);
        try
        {
            await Emit("start", new { schemaVersion = 1, runId, mode = options.Baseline ? "baseline" : "profiled",
                executable = options.Executable, workingDirectory = options.WorkingDirectory,
                plan, qpcFrequency = Stopwatch.Frequency, provenance = new
                {
                    machine = Environment.MachineName, os = RuntimeInformation.OSDescription,
                    architecture = RuntimeInformation.OSArchitecture.ToString(),
                    executableSha256 = HashFile(options.Executable),
                    argumentsSha256 = Convert.ToHexString(SHA256.HashData(Encoding.UTF8.GetBytes(options.Arguments))),
                    entryAssemblySha256 = EntryAssemblyHash(options.Executable),
                    providerConfigSha256 = ProviderConfigHash(options),
                    runtimeIdentity = (string?)null, markersPath = options.Markers?.FilePath
                } }).ConfigureAwait(false);
            token.ThrowIfCancellationRequested();
            child = TargetLauncher.LaunchUnpackaged(options.Executable,
                options.Arguments + $" --winui-profiler-scenario {pipeName} {nonce}", options.WorkingDirectory,
                isolateStandardHandles: true);
            _ = child.SafeHandle;
            identity = TargetConnection.Identify(child);
            await Emit("process", identity.Value).ConfigureAwait(false);
            using (var deadline = Deadline(plan.StartupTimeoutMilliseconds))
            {
                var hello = ReceiveHelloAsync();
                var exited = child.WaitForExitAsync();
                if (await Task.WhenAny(hello, exited).ConfigureAwait(false) == exited)
                {
                    await deadline.CancelAsync().ConfigureAwait(false);
                    try { await hello.ConfigureAwait(false); }
                    catch (Exception ex) when (ex is not OutOfMemoryException) { }
                    throw new IOException($"Cooperative target exited with code {child.ExitCode} before its protocol hello.");
                }
                try { await hello.ConfigureAwait(false); }
                catch (OperationCanceledException) when (!token.IsCancellationRequested && deadline.IsCancellationRequested)
                {
                    throw new TimeoutException("The cooperative target did not send its hello before the startup deadline.");
                }

                async Task ReceiveHelloAsync()
                {
                    await pipe.WaitForConnectionAsync(deadline.Token).ConfigureAwait(false);
                    if (!GetNamedPipeClientProcessId(pipe.SafePipeHandle, out var clientPid) || clientPid != identity.Value.ProcessId)
                        throw new InvalidDataException("The scenario pipe client is not the launched process.");
                    var reply = await ReadReply(deadline.Token).ConfigureAwait(false);
                    CheckIdentity(reply);
                    if (reply.Kind != "hello" || reply.Status != "ready" || reply.Id != 0 ||
                        reply.Nonce != nonce || reply.RunId != runId)
                        throw new InvalidDataException("Invalid scenario hello.");
                }
            }
            if (!options.Baseline)
            {
                connect ??= async (settings, cancellation) => new LiveCommands.LiveConnection(
                    await TargetConnection.ConnectAsync(settings, null, cancellation).ConfigureAwait(false));
                connection = await connect(new(TargetLaunchKind.Attach,
                    child.Id.ToString(CultureInfo.InvariantCulture), "", null, options.PayloadDirectory!, true,
                    checked((ushort)options.Endpoint), identity.Value.CreationTimeFileTime,
                    options.Output + ".artifacts", options.Markers!.Providers), token).ConfigureAwait(false);
                if (!string.IsNullOrEmpty(connection.RuntimePath))
                {
                    try { runtimeIdentity = "WinUI-SHA256:" + HashFile(connection.RuntimePath); }
                    catch (Exception ex) when (ex is IOException or UnauthorizedAccessException) { }
                }
            }
            for (var repetition = 1; repetition <= plan.Repetitions; repetition++)
            {
                await Command("setup", repetition, 0, 0, null).ConfigureAwait(false);
                if (snapshotPositions.Contains(0)) await Checkpoint(repetition, 0).ConfigureAwait(false);
                var position = 0;
                for (var iteration = 1; iteration <= plan.Iterations; iteration++)
                for (var stepIndex = 0; stepIndex < plan.Steps.Length; stepIndex++)
                {
                    await Command("step", repetition, iteration, stepIndex + 1, plan.Steps[stepIndex]).ConfigureAwait(false);
                    position++;
                    if (snapshotPositions.Contains(position)) await Checkpoint(repetition, position).ConfigureAwait(false);
                }
            }
            // Disconnect TAP while the cooperative target still services commands.
            if (connection is not null)
            {
                await DisconnectAsync().ConfigureAwait(false);
                CheckRecording();
            }
            await Command("finish", 0, 0, 0, null).ConfigureAwait(false);
            using (var deadline = Deadline())
            {
                try { await child.WaitForExitAsync(deadline.Token).ConfigureAwait(false); }
                catch (OperationCanceledException) when (!token.IsCancellationRequested && deadline.IsCancellationRequested)
                {
                    throw new TimeoutException("The cooperative target did not exit before the finish deadline.");
                }
            }
            if (child.ExitCode != 0) throw new IOException($"Cooperative target exited with code {child.ExitCode}.");
            token.ThrowIfCancellationRequested();
            finished = true;
        }
        catch (Exception ex) when (ex is not OutOfMemoryException)
        {
            failure = ex;
            failureOutcome ??= Outcome(ex);
        }
        finally
        {
            // No later reply can change an already failed/timed-out/canceled action into success.
            if (connection is not null)
            {
                try
                {
                    await DisconnectAsync().ConfigureAwait(false);
                    if (failure is null) CheckRecording();
                }
                catch (Exception ex) when (ex is not OutOfMemoryException)
                {
                    RecordCleanupError(ex);
                }
            }
            if (child is not null)
            {
                try
                {
                    if (!child.HasExited)
                    {
                        // This is the original launched Process with its retained handle, not a PID lookup.
                        // Image-path text can differ for junctions and extended paths; creation identity cannot.
                        if (identity is null || child.StartTime.ToFileTimeUtc() != identity.Value.CreationTimeFileTime)
                            throw new IOException("Refusing to terminate an unverified process instance.");
                        child.Kill();
                        targetTerminated = true;
                        await child.WaitForExitAsync().WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
                    }
                }
                catch (Exception ex) when (ex is not OutOfMemoryException)
                {
                    RecordCleanupError(ex);
                }
                child.Dispose();
            }
        }
        failureOutcome ??= token.IsCancellationRequested ? "canceled" : null;
        var exitCode = failureOutcome == "canceled" ? 4 : !finished || failure is not null ? 3 : 0;
        var summary = new
        {
            runId, state = exitCode == 4 ? "canceled" : exitCode == 0 ? "completed" : "incomplete", exitCode,
            process = identity, planned = (long)plan.Repetitions * plan.Iterations * plan.Steps.Length,
            attempted, completed, failed, timedOut, canceled, checkpoints,
            unattempted = (long)plan.Repetitions * plan.Iterations * plan.Steps.Length - attempted,
            baseline = options.Baseline, recording = connection?.Recording, etw = connection?.Etw,
            runtimeIdentity,
            runtime = string.IsNullOrEmpty(connection?.RuntimePath) ? null : new
            {
                path = connection.RuntimePath, fileVersion = RuntimeVersion(connection.RuntimePath)
            },
            error = failure?.Message, failureOutcome, cleanupErrors, targetTerminated
        };
        await Emit("summary", summary).ConfigureAwait(false);
        // stdout is presentation only; the durable results have already been flushed and the child cleaned up.
        await output.WriteLineAsync(JsonSerializer.Serialize(new { type = "summary", data = summary, resultsPath = options.Output },
            JsonOptions)).ConfigureAwait(false);
        return exitCode;

        static string HashFile(string path)
        {
            using var input = File.OpenRead(path);
            return Convert.ToHexString(SHA256.HashData(input));
        }

        static string ProviderConfigHash(Options settings)
        {
            // Version the policy tag if TargetConnection's fixed attach provider policy changes.
            var configuration = new
            {
                policy = settings.Baseline ? "no-etw-v1" : "target-connection-attach-defaults-v1",
                providers = settings.Markers?.Providers.OrderBy(provider => provider.Provider.Id).Select(provider => new
                {
                    id = provider.Provider.Id.ToString("D"), level = provider.Level,
                    keywords = provider.Keywords.ToString("X16", CultureInfo.InvariantCulture), launcher = provider.Launcher
                }).ToArray() ?? []
            };
            return Convert.ToHexString(SHA256.HashData(JsonSerializer.SerializeToUtf8Bytes(configuration, JsonOptions)));
        }

        static string? EntryAssemblyHash(string executable)
        {
            var path = Path.ChangeExtension(executable, ".dll");
            if (!File.Exists(path)) return null;
            using var input = File.OpenRead(path);
            try
            {
                using var pe = new PEReader(input, PEStreamOptions.LeaveOpen);
                if (!pe.HasMetadata) return null;
            }
            catch (BadImageFormatException) { return null; }
            input.Position = 0;
            return Convert.ToHexString(SHA256.HashData(input));
        }

        static string? RuntimeVersion(string path)
        {
            try { return FileVersionInfo.GetVersionInfo(path).FileVersion; }
            catch (Exception ex) when (ex is IOException or UnauthorizedAccessException or ArgumentException or
                System.ComponentModel.Win32Exception) { return null; }
        }

        string Outcome(Exception exception, bool deadlineExpired = false)
        {
            // ConnectAsync can aggregate its primary failure with an additional cleanup failure.
            while (exception is AggregateException aggregate && aggregate.InnerExceptions.Count > 0)
                exception = aggregate.InnerExceptions[0];
            return token.IsCancellationRequested ? "canceled" : deadlineExpired || exception is TimeoutException ? "timedOut" : "failed";
        }

        void RecordCleanupError(Exception exception)
        {
            if (ReferenceEquals(exception, failure)) return;
            cleanupErrors.Add(exception.Message);
            if (failure is null)
            {
                failure = exception;
                failureOutcome = Outcome(exception);
            }
        }

        Task DisconnectAsync()
        {
            lock (disconnectGate) return disconnect ??= connection!.DisposeAsync().AsTask();
        }

        CancellationTokenSource Deadline(int? milliseconds = null)
        {
            var deadline = CancellationTokenSource.CreateLinkedTokenSource(token);
            deadline.CancelAfter(milliseconds ?? plan.TimeoutMilliseconds);
            return deadline;
        }

        async Task Emit(string type, object data) =>
            await results.WriteLineAsync(JsonSerializer.Serialize(new { type, data }, JsonOptions)).ConfigureAwait(false);

        void CheckIdentity(Reply reply)
        {
            if (reply.Version != 1 || reply.ProcessId != child!.Id ||
                reply.CreationTimeFileTime != identity!.Value.CreationTimeFileTime)
                throw new InvalidDataException("Scenario reply process identity/version does not match the launched child.");
        }

        async Task<Reply> ReadReply(CancellationToken cancellation)
        {
            var line = await reader.ReadLineAsync(cancellation).ConfigureAwait(false)
                ?? throw new EndOfStreamException("The cooperative target closed its protocol pipe.");
            return JsonSerializer.Deserialize<Reply>(line, JsonOptions)
                ?? throw new InvalidDataException("Null scenario reply.");
        }

        async Task Command(string kind, int repetition, int iteration, int stepIndex, Step? step)
        {
            token.ThrowIfCancellationRequested();
            if (child!.HasExited) throw new IOException("The cooperative target exited before completing the scenario.");
            if (kind != "finish" && connection is not null)
            {
                if (connection.Completion.IsCompleted)
                    throw new IOException("The profiler connection ended before scenario completion.");
                CheckRecording();
            }
            var id = ++requestId;
            var sentQpc = Stopwatch.GetTimestamp();
            if (kind == "step") attempted++;
            await Emit("attempt", new { id, kind, repetition, iteration, stepIndex, step, sentQpc }).ConfigureAwait(false);
            Reply? reply = null;
            string outcome;
            Exception? commandError = null;
            using var deadline = Deadline();
            try
            {
                await pipe.WriteAsync(Encoding.UTF8.GetBytes(JsonSerializer.Serialize(new
                {
                    version = 1, runId, id, kind, repetition, iteration, stepIndex,
                    startingState = plan.StartingState, inputMethod = plan.InputMethod, name = step?.Name, argument = step?.Argument
                }, JsonOptions) + "\n"), deadline.Token).ConfigureAwait(false);
                while (true)
                {
                    reply = await ReadReply(deadline.Token).ConfigureAwait(false);
                    CheckIdentity(reply);
                    if (reply.RunId != runId || reply.Id != id || reply.Kind != kind)
                        throw new InvalidDataException("Uncorrelated scenario reply.");
                    if (reply.Status != "progress") break;
                    // Progress is not completion and never resets the deadline.
                    await Emit("progress", reply).ConfigureAwait(false);
                }
                deadline.Token.ThrowIfCancellationRequested();
                if (reply.Status == "failed") throw new IOException(reply.Error ?? "The cooperative target explicitly failed.");
                if (reply.Status != "completed") throw new InvalidDataException("Expected explicit completed/failed status.");
                if (kind == "setup" && reply.StartingState != plan.StartingState)
                    throw new InvalidDataException("The target did not confirm the requested starting state.");
                if (kind == "step" && (reply.QpcFrequency != Stopwatch.Frequency || reply.WorkStartQpc is not { } workStart ||
                    reply.WorkEndQpc is not { } workEnd || workStart < sentQpc || workEnd < workStart ||
                    workEnd > Stopwatch.GetTimestamp()))
                    throw new InvalidDataException("Completed steps require a valid target-reported work QPC interval.");
                outcome = "completed";
                if (kind == "step") completed++;
            }
            catch (Exception ex) when (ex is not OutOfMemoryException)
            {
                commandError = ex;
                outcome = Outcome(ex, deadline.IsCancellationRequested);
                failureOutcome ??= outcome;
                if (kind == "step")
                {
                    if (outcome == "canceled") canceled++;
                    else if (outcome == "timedOut") timedOut++;
                    else failed++;
                }
            }
            var receivedQpc = Stopwatch.GetTimestamp();
            await Emit(kind == "step" ? "action" : kind, new
            {
                id, repetition, iteration, stepIndex, step, outcome, process = identity,
                sentQpc, receivedQpc, roundTripQpc = receivedQpc - sentQpc, qpcFrequency = Stopwatch.Frequency,
                reply, error = commandError?.Message
            }).ConfigureAwait(false);
            if (commandError is not null) throw commandError;
        }

        async Task Checkpoint(int repetition, int afterStep)
        {
            token.ThrowIfCancellationRequested();
            var startQpc = Stopwatch.GetTimestamp();
            string outcome = "completed";
            Exception? checkpointError = null;
            SavedTreeSnapshot? snapshot = null;
            object? metrics = null;
            using var deadline = Deadline();
            CancellationTokenRegistration registration = default;
            try
            {
                child!.Refresh();
                if (child.HasExited || child.StartTime.ToFileTimeUtc() != identity!.Value.CreationTimeFileTime)
                    throw new IOException("Cannot sample an exited or different process instance.");
                metrics = new { cpuTimeTicks = child.TotalProcessorTime.Ticks, cpuTimeTicksPerSecond = TimeSpan.TicksPerSecond,
                    privateBytes = child.PrivateMemorySize64, workingSetBytes = child.WorkingSet64, handles = child.HandleCount };
                if (connection is not null)
                {
                    deadline.Token.ThrowIfCancellationRequested();
                    // Enter capture before a cancellation callback can disconnect its TAP.
                    var capture = connection.TakeSnapshotAsync(options.Output + ".artifacts", CancellationToken.None);
                    // Stop the whole connection on cancellation before releasing a queued TAP heartbeat.
                    registration = deadline.Token.Register(() => { _ = DisconnectAsync(); });
                    snapshot = await capture.ConfigureAwait(false);
                    await registration.DisposeAsync().ConfigureAwait(false);
                    CheckRecording();
                    if (connection.Completion.IsCompleted) throw new IOException("The profiler connection ended during the checkpoint.");
                }
                deadline.CancelAfter(Timeout.InfiniteTimeSpan);
                deadline.Token.ThrowIfCancellationRequested();
                token.ThrowIfCancellationRequested();
                checkpoints++;
            }
            catch (Exception ex) when (ex is not OutOfMemoryException)
            {
                checkpointError = ex;
                outcome = Outcome(ex, deadline.IsCancellationRequested);
                failureOutcome ??= outcome;
            }
            finally { await registration.DisposeAsync().ConfigureAwait(false); }
            await Emit("checkpoint", new
            {
                repetition, afterStep, outcome, process = identity, startQpc, endQpc = Stopwatch.GetTimestamp(),
                metrics, snapshot, snapshotState = options.Baseline ? "notRequestedBaseline" : snapshot is null ? "unavailable" : "captured",
                error = checkpointError?.Message
            }).ConfigureAwait(false);
            if (checkpointError is not null) throw checkpointError;
        }

        void CheckRecording()
        {
            if (connection!.State == "Failed" || connection.EtwError is not null || connection.RecordingError is not null ||
                connection.Recording is null || connection.Recording.CompleteFromSeconds is not null ||
                connection.Etw is null or { LostEvents: > 0 } or { DroppedEvents: > 0 })
                throw new IOException("Profiled scenario recording is incomplete: " +
                    (connection.EtwError ?? connection.RecordingError ?? "missing, trimmed or lost events."));
        }
    }

    [DllImport("kernel32.dll", SetLastError = true, ExactSpelling = true)]
    [DefaultDllImportSearchPaths(DllImportSearchPath.System32)]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool GetNamedPipeClientProcessId(Microsoft.Win32.SafeHandles.SafePipeHandle pipe, out uint clientProcessId);
}
