// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Diagnostics;
using System.Runtime.Versioning;
using System.Text.Json;
using WinUIProfiler.Contracts;
using WinUIProfiler.Engine.Ingestion;
using WinUIProfiler.Engine.Target;

// Measures a running process without connecting to it, so that processes without XAML can be checked too.
[SupportedOSPlatform("windows")]
internal static class MemoryLedgerIntegration
{
    internal static async Task RunAsync(uint processId, string outputPath)
    {
        var library = FindLibrary("Release") ?? throw new FileNotFoundException("Build WinUIProfiler.Native (Release) first.");
        var symbols = await MemoryLedgerCollector.FindSymbolsAsync(CancellationToken.None).WaitAsync(TimeSpan.FromMinutes(2));
        var measurement = MemoryLedgerCollector.Measure(library, Identify(processId), symbols, MemoryLedger.BeforeInjection, CancellationToken.None);
        var ledger = MemoryLedgerCollector.Build(measurement, [], CancellationToken.None).Ledger;
        var categories = measurement.Native?.Regions.GroupBy(region => region.Category)
            .ToDictionary(group => group.Key.ToString(), group => group.Sum(region => (long)region.PrivateResidentBytes));
        await File.WriteAllTextAsync(outputPath, JsonSerializer.Serialize(new { ledger, categories },
            new JsonSerializerOptions(JsonSerializerDefaults.Web) { WriteIndented = true }));
        if (ledger.Status == MemoryLedger.Failed) throw new InvalidOperationException(ledger.Reason);
        Console.WriteLine(FormattableString.Invariant(
            $"Measured {processId}: {ledger.Status}, counter {ledger.CounterBefore}, visible {ledger.VisibleBytes} ({ledger.VisibleDifferencePercent:F3}%), paused {ledger.SuspendedMs:F0} ms, symbols {symbols.Path ?? symbols.Problem}"));
    }

    internal static ProcessInstanceKey Identify(uint processId)
    {
        using var process = Process.GetProcessById(checked((int)processId));
        return new(processId, process.StartTime.ToUniversalTime().ToFileTimeUtc(), Guid.NewGuid());
    }

    // configuration is Release, or LedgerTests for the build whose Windows calls can be replaced.
    internal static string? FindLibrary(string configuration)
    {
        for (var directory = new DirectoryInfo(AppContext.BaseDirectory); directory is not null; directory = directory.Parent)
        {
            var path = Path.Combine(directory.FullName, "WinUIProfiler.Native", "bin", "x64", configuration, "WinUIProfiler.Native.dll");
            if (File.Exists(path)) return path;
        }
        return null;
    }
}
