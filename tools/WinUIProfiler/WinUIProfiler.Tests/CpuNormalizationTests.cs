// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Diagnostics;
using System.Runtime.InteropServices;
using WinUIProfiler.Contracts;
using WinUIProfiler.Engine.Ingestion;
using static WinUIProfiler.Engine.Ingestion.NativeMetricAbi;

internal static class CpuNormalizationTests
{
    internal static async Task RunAsync(string library)
    {
        using var module = new NativeMetricLibrary(library);
        var normalize = module.Export<Normalize>("WupNormalizeCpu");
        var previous = Snapshot(100);
        var current = Snapshot(200);
        var priorGroup = Group(1000, 100, 800, 10, 10);
        var currentGroup = Group(1100, 120, 850, 15, 15);
        Check(normalize(in previous, in priorGroup, in current, in currentGroup,
            out var output, SizeOf<CpuResult>()) == 0 && output.Status == MetricStatus.Ok,
            "Consistent counters remain measured.");

        currentGroup = Group(1100, 120, 901, 15, 15);
        Partial("Idle delta exceeds kernel delta");
        currentGroup = Group(1100, 120, 899, 15, 15);
        Partial("Interrupt delta exceeds non-idle kernel delta");

        currentGroup = Group(1100, 120, 900, 10, 10);
        Check(normalize(in previous, in priorGroup, in current, in currentGroup,
            out output, SizeOf<CpuResult>()) == 0 && output.Status == MetricStatus.Ok &&
            output.SystemUtilization.Percent > 0 && output.InterruptUtilization.Percent == 0,
            "Boundary equality preserves genuine zero interrupt usage.");
        currentGroup.Size = 0;
        Check(normalize(in previous, in priorGroup, in current, in currentGroup,
            out output, SizeOf<CpuResult>()) == 0x80070057,
            "Malformed ABI groups are still rejected.");
        currentGroup = Group(ulong.MaxValue, ulong.MaxValue, 850, 15, 15);
        Check(normalize(in previous, in priorGroup, in current, in currentGroup,
            out output, SizeOf<CpuResult>()) == 0x80070057,
            "Overflowing counter sums are still rejected.");

        using var process = Process.GetCurrentProcess();
        var target = new ProcessInstanceKey((uint)process.Id,
            process.StartTime.ToUniversalTime().ToFileTimeUtc(), Guid.NewGuid());
        using var sampler = new NativeCpuSampler(library);
        for (var index = 0; index < 160; index++)
        {
            var acquisition = sampler.Capture(process.SafeHandle, target);
            Check(acquisition.Sample.Status is 0 or 1 or 2 or 3 or 4,
                "A real live process remains sampleable.");
            await Task.Delay(250);
        }
        Console.WriteLine("Passed: CPU interval inconsistencies, valid boundaries, ABI rejection and 160 real managed/native acquisitions.");
        void Partial(string name)
        {
            Check(normalize(in previous, in priorGroup, in current, in currentGroup,
                out var result, SizeOf<CpuResult>()) == 0 && result.Status == MetricStatus.Partial,
                name + " is an explicit partial sample, not a connection failure.");
            var sample = CpuMetricCodec.Decode(in result, new(42, 100, Guid.NewGuid()));
            Check(sample.SystemUtilization.Kind == ValueKind.Missing &&
                sample.ProcessUtilization.Kind == ValueKind.Missing &&
                sample.InterruptUtilization.Kind == ValueKind.Missing &&
                sample.OtherOrUnattributedUtilization.Kind == ValueKind.Missing,
                name + " does not invent measured percentages.");
        }
    }

    private static CpuSnapshot Snapshot(ulong time) => new()
    {
        Size = SizeOf<CpuSnapshot>(), Version = CpuVersion,
        Source = MetricSource.NtProcessSnapshotCpu, Status = MetricStatus.Ok,
        ClockId = Clock.Boot100ns, Timestamp100ns = time,
        Process = new() { ProcessId = 42, CreationTime100ns = 100 },
        GroupCount = 1, ExpectedGroupCount = 1, TargetPresent = 1
    };

    private static CpuGroup Group(ulong kernel, ulong user, ulong idle, ulong dpc, ulong isr) => new()
    {
        Size = SizeOf<CpuGroup>(), Version = CpuVersion, LogicalProcessorCount = 4,
        Kernel = kernel, User = user, Idle = idle, Dpc = dpc, Isr = isr
    };

    private static void Check(bool condition, string message)
    {
        if (!condition) throw new InvalidOperationException(message);
    }

    [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
    private delegate uint Normalize(in CpuSnapshot previous, in CpuGroup previousGroup,
        in CpuSnapshot current, in CpuGroup currentGroup, out CpuResult result, uint capacity);
}
