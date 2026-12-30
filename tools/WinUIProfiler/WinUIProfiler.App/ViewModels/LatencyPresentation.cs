// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Globalization;
using WinUIProfiler.Engine.Latency;

namespace WinUIProfiler.App.ViewModels;

internal static class LatencyPresentation
{
    internal static IReadOnlyList<LatencySegment> FilterSegments(IReadOnlyList<LatencySegment> segments,
        LatencyState? state, string query, bool longestFirst)
    {
        var filtered = segments.Where(segment => (state is null || segment.State == state) &&
            (query.Length == 0 || Contains(segment.WaitReason, query) || Contains(segment.ReadyingProcessName, query) ||
                (segment.ReadyingByInterrupt != true &&
                    (Contains(segment.ReadyingProcessId?.ToString(CultureInfo.InvariantCulture), query) ||
                        Contains(segment.ReadyingThreadId?.ToString(CultureInfo.InvariantCulture), query))) ||
                (segment.SwitchInStack?.Any(frame => Contains(frame, query)) ?? false) ||
                (segment.ReadyingStack?.Any(frame => Contains(frame, query)) ?? false)));
        return (longestFirst ? filtered.OrderByDescending(segment => segment.DurationMilliseconds)
            .ThenBy(segment => segment.StartMilliseconds) : filtered.OrderBy(segment => segment.StartMilliseconds)).ToArray();
    }

    internal static IReadOnlySet<CriticalPathNode>? FindDependencies(IReadOnlyList<CriticalPathNode> roots, string query)
    {
        if (query.Length == 0) return null;
        var included = new HashSet<CriticalPathNode>(ReferenceEqualityComparer.Instance);
        foreach (var root in roots) Visit(root);
        return included;

        bool Visit(CriticalPathNode node)
        {
            var keep = Contains(node.Kind, query) || Contains(node.Description, query) ||
                Contains(node.ProcessId?.ToString(CultureInfo.InvariantCulture), query) ||
                Contains(node.ThreadId?.ToString(CultureInfo.InvariantCulture), query) ||
                node.Stack.Any(frame => Contains(frame, query));
            foreach (var child in node.Children) keep |= Visit(child);
            if (keep) included.Add(node);
            return keep;
        }
    }

    internal static double Percentage(double milliseconds, double duration) =>
        duration > 0 ? milliseconds / duration * 100 : 0;

    internal static double ClampInspectorExtent(double total, double requested, double minimumData, double minimumInspector)
    {
        if (!double.IsFinite(total) || !double.IsFinite(requested) ||
            !double.IsFinite(minimumData) || !double.IsFinite(minimumInspector) ||
            minimumData < 0 || minimumInspector < 0 || total < minimumData + minimumInspector)
            throw new ArgumentOutOfRangeException(nameof(total), "The available pane space must accommodate both minimum sizes.");
        return Math.Clamp(requested, minimumInspector, total - minimumData);
    }

    private static bool Contains(string? value, string query) =>
        value?.Contains(query, StringComparison.OrdinalIgnoreCase) == true;
}
