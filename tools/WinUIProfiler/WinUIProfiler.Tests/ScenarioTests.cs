// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Diagnostics;
using System.IO.Pipes;
using System.Text;
using System.Text.Json;
using WinUIProfiler.Cli;

internal static class ScenarioTests
{
    private static readonly JsonSerializerOptions JsonOptions = new() { PropertyNamingPolicy = JsonNamingPolicy.CamelCase };

    internal static async Task RunAsync()
    {
        if (!OperatingSystem.IsWindows()) throw new PlatformNotSupportedException("Scenario tests require Windows.");
        var directory = Path.Combine(Environment.CurrentDirectory, ".scenario-tests-" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(directory);
        try
        {
            var planPath = Path.Combine(directory, "plan.json");
            var plan = new ScenarioCommands.Plan(1, "roundtrips", "home", "cooperative", 5, 50,
                [new("out", "detail"), new("back", "home")], [0, 100], 5000);
            await File.WriteAllTextAsync(planPath, JsonSerializer.Serialize(plan, JsonOptions));
            var executable = Path.Combine(AppContext.BaseDirectory, "WinUIProfiler.Tests.exe");
            Require(File.Exists(executable), "The tests apphost is the runnable cooperative EXE.");
            string[] Arguments(string mode, string name, bool baseline = true) =>
                ["scenario", "run", "--exe", executable, "--arguments", "--scenario-probe " + mode,
                    "--plan", planPath, "--out", Path.Combine(directory, name + ".ndjson"), baseline ? "--baseline" : "--profiled"];

            // This goes through the real CLI executable, not a helper-only test, and launches the real probe EXE.
            var success = await RunCliAsync(Arguments("success", "success"));
            Require(success.Code == 0, "CLI success: " + success.Error + success.Output);
            using (var rows = ReadResults(Path.Combine(directory, "success.ndjson")))
            {
                var summary = rows.Summary;
                Require(summary.GetProperty("attempted").GetInt32() == 500 && summary.GetProperty("completed").GetInt32() == 500 &&
                    summary.GetProperty("planned").GetInt32() == 500 && summary.GetProperty("failed").GetInt32() == 0 &&
                    summary.GetProperty("unattempted").GetInt32() == 0 && summary.GetProperty("checkpoints").GetInt32() == 10,
                    "5 repetitions of 50 out/back roundtrips are 250 roundtrips and 500 explicit completed actions.");
                var actions = rows.OfType("action");
                Require(actions.Length == 500 && rows.OfType("setup").Length == 5 &&
                    rows.OfType("finish").Single().GetProperty("outcome").GetString() == "completed",
                    "Setup and finish must not be counted as work actions.");
                Require(rows.OfType("checkpoint").All(item => item.GetProperty("snapshot").ValueKind == JsonValueKind.Null &&
                    item.GetProperty("snapshotState").GetString() == "notRequestedBaseline" &&
                    item.GetProperty("metrics").GetProperty("privateBytes").GetInt64() > 0),
                    "Baseline captures real process metrics at the same positions, without TAP snapshots.");
                Require(rows.OfType("checkpoint").GroupBy(item => item.GetProperty("repetition").GetInt32())
                    .All(group => group.Select(item => item.GetProperty("afterStep").GetInt32()).SequenceEqual(new[] { 0, 100 })),
                    "Checkpoint positions are completed-action offsets within each repetition, not iterations or snapshot counts.");
                Require(summary.GetProperty("baseline").GetBoolean() && summary.GetProperty("recording").ValueKind == JsonValueKind.Null &&
                    summary.GetProperty("etw").ValueKind == JsonValueKind.Null && !summary.GetProperty("targetTerminated").GetBoolean(),
                    "The normal baseline child exits cooperatively without TAP/ETW or forced termination.");
                var process = summary.GetProperty("process");
                Require(process.GetProperty("processId").GetInt32() != Environment.ProcessId &&
                    process.GetProperty("creationTimeFileTime").GetInt64() > 0,
                    "The output identifies the actual child process instance.");
                foreach (var action in actions)
                {
                    var reply = action.GetProperty("reply");
                    Require(reply.GetProperty("status").GetString() == "completed" &&
                        reply.GetProperty("workStartQpc").GetInt64() >= action.GetProperty("sentQpc").GetInt64() &&
                        reply.GetProperty("workEndQpc").GetInt64() <= action.GetProperty("receivedQpc").GetInt64() &&
                        reply.GetProperty("processId").GetInt32() == process.GetProperty("processId").GetInt32(),
                        "Each completed action contains explicit correlated identity and work timing, not just a wake-up signal.");
                }
                AssertChildExited(process);
                using var stdout = JsonDocument.Parse(success.Output);
                Require(stdout.RootElement.GetProperty("type").GetString() == "summary" &&
                    stdout.RootElement.GetProperty("data").GetProperty("completed").GetInt32() == 500,
                    "The actual CLI prints a machine-readable summary of its persisted action outcomes.");
            }
            Console.WriteLine("Passed scenario: actual CLI and child, 5x50 roundtrips, reset per repetition, baseline metrics and raw work intervals.");

            plan = plan with { Repetitions = 1, Iterations = 2, SnapshotPositions = [0, 4], TimeoutMilliseconds = 500 };
            await File.WriteAllTextAsync(planPath, JsonSerializer.Serialize(plan, JsonOptions));
            foreach (var mode in new[] { "fail", "timeout", "late", "retry", "wrong-id", "missing-work", "setup-fail", "wrong-state",
                "wrong-pid", "wrong-creation", "exit-fail" })
            {
                var run = await RunCliAsync(Arguments(mode, mode));
                Require(run.Code == 3, $"{mode} must produce a non-success CLI exit, not a completed scenario: {run.Error}{run.Output}");
                using var rows = ReadResults(Path.Combine(directory, mode + ".ndjson"));
                Require(rows.Summary.GetProperty("exitCode").GetInt32() == 3 &&
                    rows.Summary.GetProperty("state").GetString() == "incomplete", $"{mode} must preserve an incomplete durable result.");
                if (mode is "timeout" or "late")
                    Require(rows.Summary.GetProperty("timedOut").GetInt32() == 1 &&
                        rows.Summary.GetProperty("completed").GetInt32() == 0 &&
                        rows.OfType("action").Single().GetProperty("outcome").GetString() == "timedOut",
                        "Progress and a completion arriving after the deadline must not turn a timed-out step into success.");
                else if (mode is "fail" or "retry" or "wrong-id" or "missing-work")
                    Require(rows.Summary.GetProperty("failed").GetInt32() == 1 &&
                        rows.Summary.GetProperty("attempted").GetInt32() == 1 && rows.OfType("action").Length == 1,
                        "Explicit/protocol failures stop further steps; retries are not counted as completions: " + mode + " " + rows.Summary);
                else if (mode is "setup-fail" or "wrong-state" or "wrong-pid" or "wrong-creation")
                    Require(rows.Summary.GetProperty("attempted").GetInt32() == 0,
                        "Failed setup/identity must not be attributed to work.");
                AssertChildExited(rows.Summary.GetProperty("process"));
                Console.WriteLine("Passed scenario: actual subprocess " + mode + " is incomplete and owned child cleanup is verified.");
            }

            using (var unrelated = Process.Start(new ProcessStartInfo(executable, "--scenario-idle")
            {
                UseShellExecute = false, CreateNoWindow = true
            }) ?? throw new IOException("Unrelated test fixture did not start."))
            {
                try
                {
                    var run = await RunCliAsync(Arguments("success", "preexisting"));
                    Require(run.Code == 0 && !unrelated.HasExited, "The runner must preserve a pre-existing process with the same EXE name.");
                }
                finally
                {
                    if (!unrelated.HasExited) unrelated.Kill();
                    await unrelated.WaitForExitAsync();
                }
            }
            Console.WriteLine("Passed scenario: pre-existing same-EXE process is not terminated.");

            // External cancellation uses the same CLI entry point, during a real child's in-flight step.
            plan = plan with { TimeoutMilliseconds = 5000 };
            await File.WriteAllTextAsync(planPath, JsonSerializer.Serialize(plan, JsonOptions));
            using (var stop = new CancellationTokenSource())
            using (var stdout = new StringWriter())
            using (var stderr = new StringWriter())
            {
                var cancelArgs = Arguments("timeout", "cancel");
                var run = Task.Run(() => CliApplication.Run(cancelArgs, stdout, stderr, stop.Token));
                var entered = Path.Combine(directory, "cancel.ndjson");
                using var deadline = new CancellationTokenSource(TimeSpan.FromSeconds(10));
                try
                {
                    while (!File.Exists(entered) || !(await ReadActiveResultsAsync(entered, deadline.Token))
                        .Contains("\"type\":\"progress\"", StringComparison.Ordinal))
                        await Task.Delay(10, deadline.Token);
                    stop.Cancel();
                    Require(await run.WaitAsync(TimeSpan.FromSeconds(10)) == 4, "Canceled CLI must exit with code 4.");
                }
                finally
                {
                    stop.Cancel();
                    await run.WaitAsync(TimeSpan.FromSeconds(10));
                }
                using var rows = ReadResults(entered);
                Require(rows.Summary.GetProperty("canceled").GetInt32() == 1 &&
                    rows.Summary.GetProperty("completed").GetInt32() == 0 &&
                    rows.OfType("action").Single().GetProperty("outcome").GetString() == "canceled",
                    "Cancellation of an in-flight step is durable and never successful.");
                AssertChildExited(rows.Summary.GetProperty("process"));
            }
            Console.WriteLine("Passed scenario: external cancellation of actual child work preserves canceled outcome and closes only owned PID.");

            using (var output = new StringWriter())
            using (var error = new StringWriter())
            {
                Require(CliApplication.Run(Arguments("success", "no-consent", baseline: false), output, error, default) == 2 &&
                    !File.Exists(Path.Combine(directory, "no-consent.ndjson")),
                    "Profiled mode requires consent before launching or writing results.");
                await File.WriteAllTextAsync(planPath, JsonSerializer.Serialize(plan with { InputMethod = "keyboard" }, JsonOptions));
                Require(CliApplication.Run(Arguments("success", "bad-input"), output, error, default) == 2 &&
                    !File.Exists(Path.Combine(directory, "bad-input.ndjson")), "Unsupported input injection must be rejected.");
                await File.WriteAllTextAsync(planPath, JsonSerializer.Serialize(plan with
                {
                    Repetitions = int.MaxValue, Iterations = int.MaxValue
                }, JsonOptions));
                Require(CliApplication.Run(Arguments("success", "overflow"), output, error, default) == 2,
                    "Unrepresentable action totals must not overflow into a valid plan.");
            }
            Console.WriteLine("Passed scenario: profiling consent, unsupported input and action count validation.");
        }
        finally
        {
            for (var attempt = 0; ; attempt++)
            {
                try { Directory.Delete(directory, recursive: true); break; }
                catch (IOException) when (attempt < 20) { await Task.Delay(100); }
            }
        }
    }

    private static async Task<(int Code, string Output, string Error)> RunCliAsync(string[] args)
    {
        var dotnet = Environment.GetEnvironmentVariable("DOTNET_HOST_PATH") ??
            Path.Combine(Environment.GetEnvironmentVariable("DOTNET_ROOT") ?? "", "dotnet.exe");
        var start = new ProcessStartInfo(dotnet)
        {
            UseShellExecute = false, CreateNoWindow = true, RedirectStandardOutput = true, RedirectStandardError = true,
            WorkingDirectory = Environment.CurrentDirectory
        };
        start.Environment["WINUI_TOOLS_TELEMETRY_OPTOUT"] = "1";
        start.ArgumentList.Add(typeof(CliApplication).Assembly.Location);
        foreach (var argument in args) start.ArgumentList.Add(argument);
        using var process = Process.Start(start) ?? throw new IOException("CLI subprocess did not start.");
        var stdout = process.StandardOutput.ReadToEndAsync();
        var stderr = process.StandardError.ReadToEndAsync();
        try
        {
            await process.WaitForExitAsync().WaitAsync(TimeSpan.FromSeconds(60));
            return (process.ExitCode, await stdout, await stderr);
        }
        finally
        {
            if (!process.HasExited)
            {
                process.Kill();
                await process.WaitForExitAsync();
            }
        }
    }

    // A real, deterministic cooperative console app. Its out/back actions mutate a checked navigation state.
    // A WinUI app implements the same protocol and replies only after its own UI-thread work has completed.
    internal static async Task<int> RunProbeAsync(string mode, string pipeName, string nonce)
    {
        var runId = Guid.ParseExact(pipeName["WinUIProfiler-Scenario-".Length..], "N");
        using var process = Process.GetCurrentProcess();
        var created = process.StartTime.ToFileTimeUtc();
        using var pipe = new NamedPipeClientStream(".", pipeName, PipeDirection.InOut, PipeOptions.Asynchronous);
        await pipe.ConnectAsync(10000);
        using var reader = new StreamReader(pipe, Encoding.UTF8, false, 4096, leaveOpen: true);
        await using var writer = new StreamWriter(pipe, new UTF8Encoding(false), 4096, leaveOpen: true) { AutoFlush = true };
        var state = "";
        var workNumber = 0;
        await Reply(0, "hello", "ready");
        while (await reader.ReadLineAsync() is { } line)
        {
            using var request = JsonDocument.Parse(line);
            var root = request.RootElement;
            var id = root.GetProperty("id").GetInt64();
            var kind = root.GetProperty("kind").GetString()!;
            if (root.GetProperty("version").GetInt32() != 1 || root.GetProperty("runId").GetGuid() != runId ||
                root.GetProperty("inputMethod").GetString() != "cooperative")
            {
                await Reply(id, kind, "failed", error: "Unsupported request.");
                continue;
            }
            if (kind == "setup")
            {
                state = root.GetProperty("startingState").GetString()!;
                await Reply(id, kind, mode == "setup-fail" ? "failed" : "completed",
                    startingState: mode == "wrong-state" ? "wrong" : state);
            }
            else if (kind == "finish")
            {
                await Reply(id, kind, "completed");
                return mode == "exit-fail" ? 1 : 0;
            }
            else if (kind == "step")
            {
                workNumber++;
                var started = Stopwatch.GetTimestamp();
                if (workNumber == 1 && mode is "timeout" or "late")
                {
                    await Reply(id, kind, "progress");
                    await Task.Delay(mode == "late" ? 750 : 30000);
                }
                var name = root.GetProperty("name").GetString();
                var argument = root.GetProperty("argument").GetString();
                var valid = name == "out" && state == "home" && argument == "detail" ||
                    name == "back" && state == "detail" && argument == "home";
                if (!valid)
                {
                    await Reply(id, kind, "failed", error: "Unexpected navigation state/action.");
                    continue;
                }
                state = argument!;
                if (mode == "fail") await Reply(id, kind, "failed", error: "Probe explicit failure.");
                else await Reply(mode == "wrong-id" ? id + 1 : id, kind, mode == "retry" ? "retry" : "completed",
                    start: mode == "missing-work" ? null : started, end: mode == "missing-work" ? null : Stopwatch.GetTimestamp());
            }
            else await Reply(id, kind, "failed", error: "Unknown operation.");
        }
        return 1;

        async Task Reply(long id, string kind, string status, string? startingState = null, string? error = null,
            long? start = null, long? end = null) =>
            await writer.WriteLineAsync(JsonSerializer.Serialize(new
            {
                version = 1, runId, id, kind, status, processId = mode == "wrong-pid" ? process.Id + 1 : process.Id,
                creationTimeFileTime = mode == "wrong-creation" ? created + 1 : created,
                nonce = kind == "hello" ? nonce : null, startingState, error,
                workStartQpc = start, workEndQpc = end, qpcFrequency = start.HasValue ? Stopwatch.Frequency : (long?)null
            }, JsonOptions));
    }

    private static void AssertChildExited(JsonElement identity)
    {
        try
        {
            using var process = Process.GetProcessById(identity.GetProperty("processId").GetInt32());
            Require(process.HasExited || process.StartTime.ToFileTimeUtc() != identity.GetProperty("creationTimeFileTime").GetInt64(),
                "The exact owned child instance must have exited.");
        }
        catch (ArgumentException) { }
    }

    private static Results ReadResults(string path) => new(File.ReadAllLines(path).Select(line => JsonDocument.Parse(line)).ToArray());

    private static async Task<string> ReadActiveResultsAsync(string path, CancellationToken token)
    {
        await using var stream = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite);
        using var reader = new StreamReader(stream);
        return await reader.ReadToEndAsync(token);
    }

    private sealed class Results(JsonDocument[] documents) : IDisposable
    {
        internal JsonElement[] OfType(string type) => documents.Where(document =>
            document.RootElement.GetProperty("type").GetString() == type)
            .Select(document => document.RootElement.GetProperty("data")).ToArray();
        internal JsonElement Summary => OfType("summary").Single();
        public void Dispose() { foreach (var document in documents) document.Dispose(); }
    }

    private static void Require(bool condition, string message)
    {
        if (!condition) throw new InvalidOperationException(message);
    }
}
