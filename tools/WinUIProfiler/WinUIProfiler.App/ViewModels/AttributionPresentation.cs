// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using WinUIProfiler.Engine.Processing;

namespace WinUIProfiler.App.ViewModels;

// The Frames tab's lines for where a selected tick's or region's time went (IntervalAttribution): sampled CPU, the longest
// runtime phases, the time outside every phase, runtime-reported waits, the hottest functions, then the notes that say what
// the numbers can't establish. format reads one of the app's string formats by its resource key.
internal static class AttributionPresentation
{
    internal const int Phases = 6;
    internal const int Functions = 5;

    internal static IReadOnlyList<string> Lines(IntervalAttributionResult result, Func<string, object?[], string> format)
    {
        var elapsed = result.ElapsedMilliseconds;
        var cpu = result.Cpu;
        var lines = new List<string>
        {
            cpu.OnCpuMilliseconds is { } onCpu
                ? format("AttributionCpuFormat", [onCpu, elapsed, Percent(onCpu, elapsed), cpu.NotObservedRunningMilliseconds, cpu.Samples])
                : format("AttributionCpuUnavailableFormat", [cpu.Availability.ToString(), cpu.Note]),
        };
        foreach (var phase in result.Phases.Take(Phases))
        {
            var name = phase.Kind == RuntimePhaseKind.Wait ? format("AttributionWaitNameFormat", [phase.Name]) : phase.Name;
            var exclusive = phase.ExclusiveMilliseconds;
            lines.Add((phase.SampledCpuMilliseconds is { } sampled
                ? format("AttributionPhaseFormat", [name, exclusive, Percent(exclusive, elapsed), sampled, phase.InclusiveMilliseconds,
                    phase.Occurrences])
                : format("AttributionPhaseNoCpuFormat", [name, exclusive, Percent(exclusive, elapsed), phase.InclusiveMilliseconds,
                    phase.Occurrences])) +
                (phase.Unpaired > 0 ? format("AttributionUnpairedFormat", [phase.Unpaired]) : ""));
        }

        if (result.Phases.Count > Phases)
        {
            lines.Add(format("AttributionMorePhasesFormat",
                [result.Phases.Count - Phases, result.Phases.Skip(Phases).Sum(phase => phase.ExclusiveMilliseconds)]));
        }

        var outside = result.Unphased.Milliseconds;
        lines.Add(result.Unphased.SampledCpuMilliseconds is { } outsideCpu
            ? format("AttributionOutsideFormat", [outside, Percent(outside, elapsed), outsideCpu])
            : format("AttributionOutsideNoCpuFormat", [outside, Percent(outside, elapsed)]));
        if (result.RuntimeWaitMilliseconds > 0)
        {
            lines.Add(format("AttributionRuntimeWaitFormat", [result.RuntimeWaitMilliseconds]));
        }

        if (cpu.Exclusive.Count > 0)
        {
            lines.Add(format("AttributionFunctionsHeader", []));
            lines.AddRange(cpu.Exclusive.Take(Functions).Select(frame => format("AttributionFunctionFormat", [frame.Frame, frame.Samples])));
        }

        // An unavailable CPU line already has its note.
        if (cpu.OnCpuMilliseconds is not null && cpu.Note is { } note)
        {
            lines.Add(note);
        }

        lines.AddRange(result.Notes);
        lines.AddRange(result.CaptureWarnings);
        return lines;
    }

    // Whole percentages, rounded as the CLI rounds them.
    private static double Percent(double part, double whole) =>
        whole > 0 ? Math.Round(part / whole * 100, MidpointRounding.AwayFromZero) : 0;
}
