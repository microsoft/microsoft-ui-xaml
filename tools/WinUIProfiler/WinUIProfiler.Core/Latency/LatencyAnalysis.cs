// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Reflection;

namespace WinUIProfiler.Engine.Latency;

public static class LatencyAnalysis
{
    public static LatencyResult Analyze(LatencyCatalog catalog, string intervalId, string? symbolPath = null,
        CancellationToken cancellationToken = default)
    {
        ArgumentNullException.ThrowIfNull(catalog);
        var interval = catalog.Intervals.SingleOrDefault(item => item.Id == intervalId)
            ?? throw new ArgumentException($"Interval '{intervalId}' was not found. List the trace's intervals first.", nameof(intervalId));
        if (catalog.UnavailableReason is not null || !interval.CanAnalyze)
            throw new InvalidOperationException(catalog.UnavailableReason ?? interval.UnavailableReason ??
                "The interval has no valid boundaries or UI-thread identity.");
        if (catalog.EtlPath is not { } etlPath || !File.Exists(etlPath))
            throw new FileNotFoundException("The original ETL is required for scheduling and cross-process dependency analysis.", catalog.EtlPath);
        cancellationToken.ThrowIfCancellationRequested();
        var cpu = CpuPreciseAnalysis.Analyze(etlPath, catalog.ProcessId, interval, symbolPath, cancellationToken);
        cancellationToken.ThrowIfCancellationRequested();
        var cpa = AnalyzeCriticalPath(etlPath, catalog.ProcessId, interval, symbolPath, cancellationToken);
        return new(interval, catalog.ProcessId, etlPath, cpu, cpa);
    }

    private static CriticalPathResult AnalyzeCriticalPath(string etlPath, int processId, LatencyInterval interval,
        string? symbolPath, CancellationToken token)
    {
#if PROFILER_INTERNAL_CPA
        // The private project implements this public contract; no internal package is restored by community builds.
        var assembly = Assembly.Load("WinUIProfiler.CriticalPath");
        var type = assembly.GetType("WinUIProfiler.CriticalPath.Backend", throwOnError: true)!;
        if (Activator.CreateInstance(type) is not ICriticalPathBackend backend)
            throw new InvalidOperationException("The internal CPA module does not implement ICriticalPathBackend.");
        return backend.Analyze(etlPath, processId, interval, symbolPath, token);
#else
        return new(LatencyAvailability.Unavailable, "Critical Path Analysis requires the internal CPA module. CPU Precise is available in public builds.", []);
#endif
    }
}
