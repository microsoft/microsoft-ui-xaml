// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Diagnostics;
using System.Runtime.Versioning;
using System.Text.Json;
using WinUIProfiler.Contracts;
using WinUIProfiler.Engine.Snapshots;
using WinUIProfiler.Engine.Target;
using static MemoryLedgerTests;

// Explicit, interactive-desktop check: launches one real WinUI app and takes the snapshots that the app's button takes.
[SupportedOSPlatform("windows")]
internal static class MemorySnapshotIntegration
{
    private sealed class Watcher(Action<ConnectionProgress> report) : IProgress<ConnectionProgress>
    {
        public void Report(ConnectionProgress value) => report(value);
    }

    internal static async Task RunAsync(string executable, string payloadDirectory, string artifactDirectory, string arguments, bool stacks)
    {
        Directory.CreateDirectory(artifactDirectory);
        using var timeout = new CancellationTokenSource(TimeSpan.FromMinutes(10));
        TargetConnection? connection = null;
        Process? target = null;
        var states = new List<string>();
        try
        {
            string[]? beforeInjection = null;
            var name = Path.GetFileNameWithoutExtension(executable);
            var running = Process.GetProcessesByName(name).Select(process => process.Id).ToHashSet();
            // Runs before the next step, so the DLLs are read right between the walk and the injection.
            var watcher = new Watcher(progress =>
            {
                states.Add(progress.State);
                if (progress.State != "Injecting TAP") return;
                using var process = Process.GetProcessesByName(name).Single(process => !running.Contains(process.Id));
                beforeInjection = ProfilerModules(process);
            });
            connection = await TargetConnection.ConnectAsync(new(TargetLaunchKind.Unpackaged, executable, arguments,
                Path.GetDirectoryName(executable), payloadDirectory, true, SessionDirectory: artifactDirectory, HeapStacks: stacks), watcher, timeout.Token);
            target = Process.GetProcessById(checked((int)connection.Scope!.Process.ProcessId));
            Require(states.IndexOf("Measuring memory") is >= 0 and var walk && walk < states.IndexOf("Injecting TAP"), $"The walk must come before the injection: {string.Join(", ", states)}");
            Require(beforeInjection is { Length: 0 } && ProfilerModules(target).Length > 0, "The profiler's DLL must be loaded only after the first walk.");

            var results = new List<object>();
            async Task<SnapshotViewerData> Take(string step)
            {
                var saved = await connection.TakeSnapshotAsync(artifactDirectory, timeout.Token);
                var data = await SnapshotViewerData.LoadAsync(saved.Path);
                Require(data.Document.XamlNodes.Count > 0, $"The {step} snapshot must have its tree.");
                var (memory, ledger) = (data.Memory, data.Document.MemoryLedger!);
                results.Add(new
                {
                    step, file = saved.Path, ledger.Phase, ledger.ProcessAgeMs, xamlNodes = data.Document.XamlNodes.Count, memory.Missing, counterBefore = ledger.CounterBefore, counterAfter = ledger.CounterAfter,
                    ledger.TotalBytes, ledger.DifferenceBytes, memory.UnknownBytes, memory.Coverage, ledger.Breakdown?.TreeElements, ledger.Breakdown?.LinkedElements,
                    groupings = memory.Groupings.Select(grouping => new { grouping.Id, rows = grouping.Rows().Count() }), memory.Notes
                });
                if (memory.Missing is not null) return data;
                foreach (var grouping in memory.Groupings)
                    Require(grouping.Roots.Sum(row => row.Bytes) == ledger.TotalBytes &&
                        grouping.Rows().All(row => row.Children.Count == 0 || row.Children.Sum(child => child.Bytes) == row.Bytes), $"The {grouping.Id} rows of the {step} snapshot must add up.");
                Require(ledger.Breakdown!.Objects.All(item => item.OmittedParts > 0 || item.Parts.Sum(part => part.ResidentBytes) == item.ResidentBytes), "The parts of each object must add up.");
                return data;
            }

            var first = await Take("first");
            Require(first.Document.MemoryLedger!.Phase == MemoryLedger.BeforeInjection, "The first snapshot must use the walk from before the injection.");
            await Task.Delay(TimeSpan.FromSeconds(8), timeout.Token);
            var second = await Take("second");
            connection.MemoryFault = () => throw new InvalidOperationException("Injected failure.");
            var failed = await Take("failed");
            Require(failed.Memory.Missing?.Contains("Injected failure.", StringComparison.Ordinal) == true && failed.Document.XamlNodes.Count == second.Document.XamlNodes.Count,
                $"A failed measurement must leave the tree and say why: {failed.Memory.Missing}");
            connection.MemoryFault = null;
            var last = await Take("last");
            Require(last.Memory.Missing is null, "A failed measurement must not prevent the next one.");
            var comparison = new SnapshotDiffData(second, last).Memory;
            foreach (var id in comparison.Groupings)
                Require(comparison.Compare(id).Sum(row => row.ChangeBytes) == comparison.ChangeBytes, $"The changes by {id} must add up.");

            var evidence = JsonSerializer.Serialize(new { target = executable, arguments, stacks, states, results }, new JsonSerializerOptions { WriteIndented = true });
            await File.WriteAllTextAsync(Path.Combine(artifactDirectory, "memory-snapshot-evidence.json"), evidence, timeout.Token);
            Console.WriteLine($"Passed: real WinUI memory snapshots, failure and comparison. Evidence: {artifactDirectory}");
        }
        finally
        {
            if (connection is not null) await connection.DisposeAsync();
            using (target)
            {
                // Only the process this check started.
                if (target is { HasExited: false } && target.StartTime.ToUniversalTime().ToFileTimeUtc() == connection!.Scope!.Process.CreationTimeFileTime)
                {
                    target.CloseMainWindow();
                    if (!target.WaitForExit(10_000)) target.Kill();
                }
            }
        }
    }

    private static string[] ProfilerModules(Process process) => [.. process.Modules.Cast<ProcessModule>().Select(module => module.ModuleName)
        .Where(module => module.StartsWith("WinUIProfiler", StringComparison.OrdinalIgnoreCase))];
}
