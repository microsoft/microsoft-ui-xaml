// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Diagnostics;
using System.IO.Pipes;
using System.Text;
using System.Text.Json;
using System.Text.Json.Nodes;
using System.Security.Cryptography;
using WinUIProfiler.Cli;
using WinUIProfiler.Contracts;
using WinUIProfiler.Engine.Metrics;
using WinUIProfiler.Engine.Launch;
using WinUIProfiler.Engine.Storage;
using WinUIProfiler.Engine.Target;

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
                [new("out", "detail"), new("back", "home")], [0, 100], 5000, 60000);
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
                var start = rows.OfType("start").Single();
                var provenance = start.GetProperty("provenance");
                using (var image = File.OpenRead(executable))
                    Require(provenance.GetProperty("executableSha256").GetString() == Convert.ToHexString(SHA256.HashData(image)) &&
                        provenance.GetProperty("machine").GetString() == Environment.MachineName &&
                        provenance.GetProperty("argumentsSha256").GetString() ==
                            Convert.ToHexString(SHA256.HashData(Encoding.UTF8.GetBytes("--scenario-probe success"))) &&
                        !provenance.TryGetProperty("arguments", out _) && !start.TryGetProperty("arguments", out _) &&
                        provenance.GetProperty("runtimeIdentity").ValueKind == JsonValueKind.Null &&
                        provenance.GetProperty("architecture").GetString() is { Length: > 0 } &&
                        provenance.GetProperty("os").GetString() is { Length: > 0 },
                        "A durable ledger must identify the actual executable and capture conditions without inventing target runtime.");
                using (var assembly = File.OpenRead(Path.ChangeExtension(executable, ".dll")))
                    Require(provenance.GetProperty("entryAssemblySha256").GetString() == Convert.ToHexString(SHA256.HashData(assembly)),
                        "A managed apphost's provenance must also hash its entry assembly, not pretend the host EXE identifies the app code.");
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
                using var deadline = new CancellationTokenSource(TimeSpan.FromSeconds(70));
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
            await RunProviderProvenanceAsync();
            await RunReviewAsync();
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

    internal static async Task RunSampleAsync(string executable)
    {
        var directory = Path.Combine(Environment.CurrentDirectory, ".scenario-sample-tests-" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(directory);
        try
        {
            var plan = new ScenarioCommands.Plan(1, "sample argument regression", "home", "cooperative", 1, 1,
                [new("out", "detail"), new("back", "home")], [], 30000, 60000);
            var planPath = Path.Combine(directory, "plan.json");
            await File.WriteAllTextAsync(planPath, JsonSerializer.Serialize(plan, JsonOptions));
            foreach (var (name, arguments, valid) in new[]
            {
                ("missing-value", "--items", false), ("nonnumeric", "--items nope", false),
                ("below-range", "--items 0", false), ("above-range", "--items 10001", false),
                ("valid", "--items 1", true)
            })
            {
                var path = Path.Combine(directory, name + ".ndjson");
                using var output = new StringWriter();
                using var error = new StringWriter();
                var code = await ScenarioCommands.RunAsync(["scenario", "run", "--exe", executable, "--arguments", arguments,
                    "--plan", planPath, "--out", path, "--baseline"], output, error, default);
                using var rows = ReadResults(path);
                var summary = rows.Summary;
                Require(code == (valid ? 0 : 3) && summary.GetProperty("completed").GetInt32() == (valid ? 2 : 0),
                    $"The real sample must {(valid ? "accept" : "reject")} {name} with the runner's appended protocol arguments: {summary}");
                if (!valid)
                    Require(summary.GetProperty("error").GetString()!.Contains("exited with code 2 before", StringComparison.Ordinal),
                        "Invalid sample options must exit 2 before handshake, not silently use the default item count.");
                AssertChildExited(summary.GetProperty("process"));
                Console.WriteLine("Passed scenario sample process: " + name + ".");
            }
        }
        finally { Directory.Delete(directory, recursive: true); }
    }

    private static async Task RunProviderProvenanceAsync()
    {
        var directory = Path.Combine(Environment.CurrentDirectory, ".scenario-provider-tests-" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(directory);
        try
        {
            var planPath = Path.Combine(directory, "plan.json");
            await File.WriteAllTextAsync(planPath, JsonSerializer.Serialize(new ScenarioCommands.Plan(1, "provider provenance",
                "home", "cooperative", 1, 1, [new("out", "detail")], []), JsonOptions));
            var configPath = Path.Combine(directory, "markers.json");
            await File.WriteAllTextAsync(configPath, MarkerConfig.DefaultText);
            var first = await Fingerprint("default", configPath);
            var effectiveDefault = CliApplication.LoadMarkers(null, TextWriter.Null);
            Require(await Fingerprint("implicit", null) ==
                await Fingerprint("effective-explicit", effectiveDefault.FilePath ?? configPath),
                "Implicit user/default markers and the same effective explicit configuration must have equal fingerprints.");
            var config = JsonNode.Parse(MarkerConfig.DefaultText, documentOptions:
                new JsonDocumentOptions { CommentHandling = JsonCommentHandling.Skip, AllowTrailingCommas = true })!;
            var providers = config["providers"]!.AsArray();
            var reversed = providers.Select(provider => provider!.DeepClone()).Reverse().ToArray();
            providers.Clear();
            foreach (var provider in reversed)
            {
                provider["level"] ??= 5;
                provider["keywords"] ??= "0xFFFFFFFFFFFFFFFF";
                providers.Add(provider);
            }
            await File.WriteAllTextAsync(configPath, config.ToJsonString());
            Require(await Fingerprint("reordered", configPath) == first,
                "Provider ordering, JSON formatting and explicit defaults must not change an effective-config fingerprint.");
            var original = config.ToJsonString();
            foreach (var field in new[] { "guid", "level", "keywords" })
            {
                var changed = JsonNode.Parse(original)!;
                changed["providers"]![0]![field] = field switch
                {
                    "guid" => JsonValue.Create("2c7156ab-f447-5ea7-9560-52beca9a7165"),
                    "level" => JsonValue.Create(3),
                    _ => JsonValue.Create("0x1")
                };
                await File.WriteAllTextAsync(configPath, changed.ToJsonString());
                Require(await Fingerprint(field, configPath) != first, $"A changed provider {field} must change provenance.");
            }
            var baseline = await Fingerprint("baseline", null, baseline: true);
            Require(baseline == await Fingerprint("baseline-again", null, baseline: true) && baseline != first,
                "Baseline must identify the known no-ETW configuration with a stable, non-null fingerprint.");
            Console.WriteLine("Passed scenario: effective provider configuration fingerprints, default equivalence, changed GUID/level/keywords and no-ETW baseline.");

            async Task<string> Fingerprint(string name, string? markers, bool baseline = false)
            {
                var path = Path.Combine(directory, name + ".ndjson");
                using var canceled = new CancellationTokenSource();
                canceled.Cancel();
                using var output = new StringWriter();
                using var error = new StringWriter();
                var code = await ScenarioCommands.RunAsync(["scenario", "run", "--exe",
                    Path.Combine(AppContext.BaseDirectory, "WinUIProfiler.Tests.exe"), "--plan", planPath, "--out", path,
                    baseline ? "--baseline" : "--profiled", .. baseline ? Array.Empty<string>() :
                        new[] { "--trust-local-binaries" }, .. markers is null ? Array.Empty<string>() : new[] { "--markers", markers }],
                    output, error, canceled.Token);
                Require(code == 4, "Provenance must be written before canceled startup without launching a target: " + error);
                using var rows = ReadResults(path);
                var value = rows.OfType("start").Single().GetProperty("provenance").GetProperty("providerConfigSha256").GetString()!;
                Require(value.Length == 64, "Every mode must record a provider configuration SHA256.");
                return value;
            }
        }
        finally { Directory.Delete(directory, recursive: true); }
    }

    internal static async Task RunReviewAsync()
    {
        if (!OperatingSystem.IsWindows()) throw new PlatformNotSupportedException("Scenario review tests require Windows.");
        var directory = Path.Combine(Environment.CurrentDirectory, ".scenario-review-tests-" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(directory);
        var failures = new List<Exception>();
        var executable = Path.Combine(AppContext.BaseDirectory, "WinUIProfiler.Tests.exe");
        var planPath = Path.Combine(directory, "plan.json");
        var markersPath = Path.Combine(directory, "markers.json");
        await File.WriteAllTextAsync(markersPath, """
            {"version":1,"providers":[{"name":"WinUIProfiler-CooperativeSample","guid":"2c7156ab-f447-5ea7-9560-52beca9a7165"}],"milestones":[]}
            """);
        var plan = new ScenarioCommands.Plan(1, "profiled roundtrip", "home", "cooperative", 1, 1,
            [new("out", "detail"), new("back", "home")], [0, 2], 500, 60000);
        string[] Arguments(string name, string target, string mode, bool baseline = false) =>
            ["scenario", "run", "--exe", target, "--arguments", "--scenario-probe " + mode,
                "--plan", planPath, "--out", Path.Combine(directory, name + ".ndjson"), baseline ? "--baseline" : "--profiled",
                .. baseline ? Array.Empty<string>() : new[] { "--trust-local-binaries", "--markers", markersPath }];
        try
        {
            foreach (var mode in new[] { "success", "connect-timeout", "connect-aggregate-timeout", "capture-timeout",
                "capture-deadline", "capture-cancel", "timeout-cleanup", "timeout-late-cancel", "bad-etw", "bad-recording",
                "etw-after-setup", "capture-failure", "capture-internal-cancel", "capture-entry-cancel",
                "capture-health-deadline", "dispose-failure" })
            {
                await Check(mode, async () =>
                {
                    var path = Path.Combine(directory, mode + ".ndjson");
                    await File.WriteAllTextAsync(planPath, JsonSerializer.Serialize(plan with
                    {
                        SnapshotPositions = mode is "bad-etw" or "bad-recording" or "etw-after-setup" ? [] : plan.SnapshotPositions
                    }, JsonOptions));
                    using var stop = new CancellationTokenSource();
                    using var connection = new ProfileConnection(mode);
                    if (mode == "timeout-late-cancel") connection.OnDispose = stop.Cancel;
                    if (mode == "capture-entry-cancel") connection.OnCapture = stop.Cancel;
                    using var output = new StringWriter();
                    using var error = new StringWriter();
                    var run = ScenarioCommands.RunAsync(Arguments(mode, executable, "success"), output, error, stop.Token,
                        (settings, _) =>
                        {
                            if (!OperatingSystem.IsWindows()) throw new PlatformNotSupportedException();
                            using var child = Process.GetProcessById(int.Parse(settings.Target, System.Globalization.CultureInfo.InvariantCulture));
                            Require(settings.Kind == TargetLaunchKind.Attach && settings.TrustLocalBinaries &&
                                settings.ExpectedCreationTimeFileTime == child.StartTime.ToFileTimeUtc() &&
                                settings.SessionDirectory == path + ".artifacts" &&
                                settings.MarkerProviders is { Count: 1 } &&
                                settings.MarkerProviders[0].Provider.Id == Guid.Parse("2c7156ab-f447-5ea7-9560-52beca9a7165"),
                                "The profiled path must attach to the real owned child with exact creation identity and consent.");
                            if (mode == "connect-timeout") throw new TimeoutException("Actual connect deadline.");
                            if (mode == "connect-aggregate-timeout")
                                throw new AggregateException(new TimeoutException("Actual connect deadline."), new IOException("Connect cleanup failed."));
                            connection.Scope = new(Guid.NewGuid(), TargetConnection.Identify(child));
                            return Task.FromResult<LiveCommands.ILiveConnection>(connection);
                        });
                    try
                    {
                        if (mode == "capture-cancel")
                        {
                            await connection.Capturing.Task.WaitAsync(TimeSpan.FromSeconds(70));
                            stop.Cancel();
                        }
                        var code = await run.WaitAsync(TimeSpan.FromSeconds(70));
                        Require(code == (mode == "success" ? 0 : mode is "capture-cancel" or "capture-entry-cancel" ? 4 : 3),
                            "Profiled exit must preserve its real outcome: " + output + error);
                        using var rows = ReadResults(path);
                        var summary = rows.Summary;
                        Require(!summary.GetProperty("baseline").GetBoolean(), "This must exercise the profiled runner, not baseline.");
                        if (mode == "success")
                        {
                            Require(summary.GetProperty("completed").GetInt32() == 2 &&
                                rows.OfType("checkpoint").All(row => row.GetProperty("snapshotState").GetString() == "captured") &&
                                connection.Captures == 2 && connection.DisposeCalls == 1,
                                "Profiled success must attach, capture, disconnect and finish its real child protocol.");
                        }
                        else if (mode == "dispose-failure")
                        {
                            Require(summary.GetProperty("error").GetString() == "Cleanup failed." &&
                                summary.GetProperty("cleanupErrors").GetArrayLength() == 0 &&
                                summary.GetProperty("completed").GetInt32() == 2 && connection.DisposeCalls == 1,
                                "An already-observed disconnect failure must not be repeated as an additional cleanup error.");
                        }
                        else
                        {
                            var outcome = mode is "capture-cancel" or "capture-entry-cancel" ? "canceled" :
                                mode.Contains("timeout", StringComparison.Ordinal) || mode.Contains("deadline", StringComparison.Ordinal) ? "timedOut" : "failed";
                            Require(summary.GetProperty("failureOutcome").GetString() == outcome &&
                                summary.GetProperty("attempted").GetInt32() == 0 &&
                                summary.GetProperty("targetTerminated").GetBoolean(),
                                "Primary outcome and owned cleanup must survive profiled failure: " + summary);
                            if (mode is "bad-etw" or "bad-recording")
                                Require(rows.OfType("attempt").Length == 0,
                                    "Known recording failure must stop even setup, without requiring any checkpoints.");
                            if (mode == "etw-after-setup")
                                Require(rows.OfType("setup").Length == 1 && rows.OfType("action").Length == 0,
                                    "Recording health must be checked again before each action, not only once after attach.");
                            if (mode.StartsWith("capture", StringComparison.Ordinal) || mode == "timeout-cleanup")
                                Require(rows.OfType("checkpoint").Single().GetProperty("outcome").GetString() == outcome,
                                    "The durable checkpoint must classify the actual capture exception, not merely task cancellation.");
                            if (mode == "timeout-cleanup")
                                Require(summary.GetProperty("cleanupErrors").GetArrayLength() > 0 &&
                                    summary.GetProperty("error").GetString() == "Actual snapshot deadline.",
                                    "Cleanup errors must be reported separately without replacing the primary timeout.");
                            if (mode == "capture-health-deadline")
                                Require(summary.GetProperty("checkpoints").GetInt32() == 0,
                                    "A deadline expiring during recording health checks must not complete the checkpoint or run later actions.");
                        }
                        AssertChildExited(summary.GetProperty("process"));
                    }
                    finally
                    {
                        stop.Cancel();
                        await run.WaitAsync(TimeSpan.FromSeconds(70));
                        CloseOwnedResult(path);
                    }
                });
            }

            await Check("exit-before-hello", async () =>
            {
                var path = Path.Combine(directory, "early-exit.ndjson");
                await File.WriteAllTextAsync(planPath, JsonSerializer.Serialize(plan, JsonOptions));
                using var output = new StringWriter();
                using var error = new StringWriter();
                Require(await ScenarioCommands.RunAsync(Arguments("early-exit", executable, "exit-before-hello", baseline: true),
                    output, error, default) == 3, "A child exiting before hello must fail.");
                using var rows = ReadResults(path);
                Require(rows.Summary.GetProperty("failureOutcome").GetString() == "failed" &&
                    rows.Summary.GetProperty("error").GetString()!.Contains("exited with code 17 before", StringComparison.Ordinal),
                    "Report the owned child's real exit code, not an expired startup deadline.");
            });
            await Check("invalid-explicit-markers", async () =>
            {
                var path = Path.Combine(directory, "bad-markers.ndjson");
                await File.WriteAllTextAsync(markersPath, "{invalid");
                using var output = new StringWriter();
                using var error = new StringWriter();
                Require(await ScenarioCommands.RunAsync(Arguments("bad-markers", executable, "success"), output, error, default) == 3 &&
                    !File.Exists(path), "An invalid explicit marker configuration must fail before launch or results creation.");
            });

            var alias = Path.Combine(directory, "alias");
            var start = new ProcessStartInfo(Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.System), "cmd.exe"))
            {
                UseShellExecute = false, CreateNoWindow = true, RedirectStandardOutput = true, RedirectStandardError = true,
                Arguments = $"/d /c mklink /J \"{alias}\" \"{AppContext.BaseDirectory.TrimEnd('\\')}\""
            };
            using (var helper = Process.Start(start) ?? throw new IOException("Junction helper did not start."))
            {
                await helper.WaitForExitAsync();
                Require(helper.ExitCode == 0, "Creating the actual junction failed: " + await helper.StandardError.ReadToEndAsync());
            }
            try
            {
                foreach (var canceled in new[] { false, true })
                    await Check(canceled ? "alias-cancel" : "alias-timeout", async () =>
                    {
                        var name = canceled ? "alias-cancel" : "alias-timeout";
                        var path = Path.Combine(directory, name + ".ndjson");
                        // Windows strips the extended-path prefix from the queried image name.
                        var target = @"\\?\" + Path.Combine(alias, "WinUIProfiler.Tests.exe");
                        await File.WriteAllTextAsync(planPath, JsonSerializer.Serialize(plan with
                        {
                            SnapshotPositions = [], TimeoutMilliseconds = canceled ? 10000 : 500
                        }, JsonOptions));
                        using var stop = new CancellationTokenSource();
                        using var output = new StringWriter();
                        using var error = new StringWriter();
                        var run = Task.Run(() => CliApplication.Run(Arguments(name, target, "timeout", baseline: true),
                            output, error, stop.Token));
                        try
                        {
                            if (canceled)
                            {
                                using var deadline = new CancellationTokenSource(TimeSpan.FromSeconds(70));
                                while (!File.Exists(path) || !(await ReadActiveResultsAsync(path, deadline.Token))
                                    .Contains("\"type\":\"progress\"", StringComparison.Ordinal))
                                    await Task.Delay(10, deadline.Token);
                                stop.Cancel();
                            }
                            Require(await run.WaitAsync(TimeSpan.FromSeconds(70)) == (canceled ? 4 : 3), "Alias run must stop.");
                            using var rows = ReadResults(path);
                            Require(rows.Summary.GetProperty("targetTerminated").GetBoolean() &&
                                rows.Summary.GetProperty("failureOutcome").GetString() == (canceled ? "canceled" : "timedOut"),
                                "A valid aliased launch must close its owned child and preserve the primary stop outcome.");
                            AssertChildExited(rows.Summary.GetProperty("process"));
                        }
                        finally
                        {
                            stop.Cancel();
                            await run.WaitAsync(TimeSpan.FromSeconds(70));
                            CloseOwnedResult(path);
                        }
                    });
            }
            finally { Directory.Delete(alias); }
            if (failures.Count > 0) throw new AggregateException("Scenario review regressions failed.", failures);
        }
        finally { Directory.Delete(directory, recursive: true); }

        async Task Check(string name, Func<Task> test)
        {
            try { await test(); Console.WriteLine("Passed scenario review: " + name + "."); }
            catch (Exception failure)
            {
                failures.Add(new InvalidOperationException(name + ": " + failure.Message, failure));
                Console.WriteLine("Failed scenario review: " + name + ": " + failure.Message);
            }
        }
    }

    private static void CloseOwnedResult(string path)
    {
        if (!File.Exists(path)) return;
        using var rows = ReadResults(path);
        var identity = rows.Summary.GetProperty("process");
        try
        {
            using var child = Process.GetProcessById(identity.GetProperty("processId").GetInt32());
            if (!child.HasExited && child.StartTime.ToFileTimeUtc() == identity.GetProperty("creationTimeFileTime").GetInt64())
            {
                child.Kill();
                child.WaitForExit(5000);
            }
        }
        catch (ArgumentException) { }
    }

    private sealed class ProfileConnection(string mode) : LiveCommands.ILiveConnection, IDisposable
    {
        public string State => "Connected";
        public string Detail => "";
        public SessionScope? Scope { get; set; }
        public string RuntimePath => "test connection";
        public DateTime? LastHelloUtc => null;
        public Task Completion => Ended.Task;
        public MetricHistory? History => null;
        public EtwStatus? Etw => new(false, 1, 1, 0, 0, 0);
        private int healthReads;
        public string? EtwError
        {
            get
            {
                healthReads++;
                if (mode == "capture-health-deadline" && healthReads == 2) Thread.Sleep(650);
                return mode == "bad-etw" || mode == "etw-after-setup" && healthReads > 1 ? "ETW unavailable" : null;
            }
        }
        public RecordingStatus? Recording => mode == "bad-recording" ? null : new("test.sqlite", 1, 1, 1, null);
        public string? RecordingError => null;
        private TaskCompletionSource Ended { get; } = new(TaskCreationOptions.RunContinuationsAsynchronously);
        private CancellationTokenSource Stopped { get; } = new();
        internal TaskCompletionSource Capturing { get; } = new(TaskCreationOptions.RunContinuationsAsynchronously);
        internal int Captures { get; private set; }
        internal int DisposeCalls { get; private set; }
        public async Task<SavedTreeSnapshot> TakeSnapshotAsync(string directory, CancellationToken token)
        {
            Captures++;
            Capturing.TrySetResult();
            OnCapture?.Invoke();
            if (mode == "capture-entry-cancel") throw new InvalidOperationException("Disconnected before capture entry.");
            if (mode == "capture-internal-cancel")
            {
                Ended.TrySetResult();
                throw new OperationCanceledException("Sampler or target stopped before the checkpoint deadline.");
            }
            if (mode is "capture-timeout" or "timeout-cleanup" or "timeout-late-cancel")
                throw new TimeoutException("Actual snapshot deadline.");
            if (mode == "capture-failure") throw new IOException("Capture failed.");
            if (mode is "capture-cancel" or "capture-deadline") await Task.Delay(Timeout.Infinite, Stopped.Token);
            Directory.CreateDirectory(directory);
            var path = Path.Combine(directory, $"test-snapshot-{Captures}.json");
            await File.WriteAllTextAsync(path, "{\"source\":\"connection test stub\"}", token);
            return new(path, Guid.NewGuid(), 0, 0, 0, 0, null);
        }
        public Task<SavedTreeSnapshot> TakeSnapshotToFileAsync(string path, CancellationToken token) =>
            throw new NotSupportedException();
        public ValueTask DisposeAsync()
        {
            DisposeCalls++;
            OnDispose?.Invoke();
            Stopped.Cancel();
            Ended.TrySetResult();
            return mode is "timeout-cleanup" or "dispose-failure"
                ? ValueTask.FromException(disposeError) : ValueTask.CompletedTask;
        }
        public void Dispose() => Stopped.Dispose();
        internal Action? OnDispose { get; set; }
        internal Action? OnCapture { get; set; }
        private readonly IOException disposeError = new("Cleanup failed.");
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
            await process.WaitForExitAsync().WaitAsync(TimeSpan.FromSeconds(90));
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
        if (mode == "exit-before-hello") return 17;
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
