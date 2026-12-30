// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Diagnostics;
using System.Globalization;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Input;
using Windows.ApplicationModel.DataTransfer;
using Windows.System;
using WinUIProfiler.App.ViewModels;
using WinUIProfiler.Engine.Latency;
using WinUIProfiler.Engine.Storage;
using WinUIProfiler.Engine.Symbols;

namespace WinUIProfiler.App.Views;

public sealed record LatencyIntervalItem(LatencyInterval Interval, string Detail)
{
    public string Name => Interval.Name;
    public string Note => Interval.UnavailableReason ?? "";
    public override string ToString() => Name + " " + Detail;
}

public sealed record LatencySegmentItem(LatencySegment Segment, string Timing, string Duration, string State, string Detail)
{
    public override string ToString() => $"{Timing} | {Duration} | {State} | {Detail}";
}

public sealed record LatencyTreeItem(CriticalPathNode Node, string Label, string Description,
    string Duration, string Share, string Owner)
{
    public override string ToString() => Label;
}

public sealed partial class LatencyView : UserControl
{
    private readonly Microsoft.Windows.ApplicationModel.Resources.ResourceLoader strings = new();
    private SessionSource? source;
    private LatencyCatalog? catalog;
    private CancellationTokenSource? cancellation;
    private Task? pending;
    private Task? pendingSearch;
    private LatencyResult? result;
    private IReadOnlySet<CriticalPathNode>? dependencyFilter;
    private int searchVersion;
    private int version;
    private bool stopped;
    private bool populating;

    public LatencyView()
    {
        InitializeComponent();
        ClearResult();
        Loaded += (_, _) =>
        {
            if (catalog is null) _ = RefreshAsync();
        };
    }

    public string? SymbolPath { get; set; }

    public SessionSource? Source
    {
        get => source;
        set
        {
            if (source is not null) source.Changed -= Source_Changed;
            source = value;
            if (source is not null) source.Changed += Source_Changed;
            Source_Changed(this, EventArgs.Empty);
        }
    }

    public Task StopAsync()
    {
        stopped = true;
        UpdateAnalyzeButton();
        if (source is not null) source.Changed -= Source_Changed;
        cancellation?.Cancel();
        version++;
        return Task.WhenAll(pending ?? Task.CompletedTask, pendingSearch ?? Task.CompletedTask);
    }

    private string Text(string key) => strings.GetString(key);
    private string Format(string key, params object?[] values) => string.Format(CultureInfo.CurrentCulture, Text(key), values);

    private void Source_Changed(object? sender, EventArgs args)
    {
        version++;
        cancellation?.Cancel();
        catalog = null;
        Intervals.ItemsSource = null;
        ClearResult();
        if (IsLoaded) _ = RefreshAsync();
    }

    private async Task RefreshAsync()
    {
        if (stopped) return;
        var current = ++version;
        cancellation?.Cancel();
        ReadError.IsOpen = false;
        if (source?.Path is not { } path || source.Live)
        {
            Notice.IsOpen = true;
            Notice.Message = Text(source?.Live == true ? "LatencyImporting" : "LatencyNoTrace");
            UpdateAnalyzeButton();
            return;
        }
        try
        {
            var loaded = await Task.Run(() => SessionFile.ReadLatencyIntervals(path));
            if (current != version) return;
            catalog = loaded;
            Notice.IsOpen = loaded.UnavailableReason is not null || loaded.Intervals.Count == 0;
            Notice.Message = loaded.UnavailableReason ?? (loaded.Intervals.Count == 0 ? Text("LatencyNoIntervals")
                : Format("LatencyTraceFormat", loaded.ProcessName ?? "", loaded.ProcessId, Path.GetFileName(loaded.EtlPath)));
            ShowIntervals();
        }
        catch (Exception error) when (error is not OutOfMemoryException)
        {
            if (current == version) ShowError(error);
            else Trace.TraceError(error.ToString());
        }
    }

    private void ShowIntervals()
    {
        if (Intervals is null) return;
        var selected = (Intervals.SelectedItem as LatencyIntervalItem)?.Interval.Id;
        var query = IntervalSearch?.Text.Trim() ?? "";
        var rows = catalog?.Intervals.Where(item => KindFilter.SelectedIndex switch
        {
            1 => item.Kind == LatencyIntervalKind.Frame,
            2 => item.Kind == LatencyIntervalKind.Scenario,
            _ => true
        }).Where(item => query.Length == 0 || item.Name.Contains(query, StringComparison.OrdinalIgnoreCase) ||
            item.Id.Contains(query, StringComparison.OrdinalIgnoreCase) ||
            item.ThreadId.ToString(CultureInfo.InvariantCulture).Contains(query, StringComparison.OrdinalIgnoreCase))
            .Select(item => new LatencyIntervalItem(item,
            Format("LatencyIntervalFormat", item.Id, item.ThreadId, item.DurationMilliseconds))).ToList() ?? [];
        populating = true;
        try
        {
            Intervals.ItemsSource = rows;
            Intervals.SelectedItem = rows.Find(item => item.Interval.Id == selected);
        }
        finally { populating = false; }
        if ((Intervals.SelectedItem as LatencyIntervalItem)?.Interval.Id != selected)
        {
            version++;
            cancellation?.Cancel();
            ClearResult();
        }
        IntervalCount.Text = Format("LatencyIntervalCountFormat", rows.Count, catalog?.Intervals.Count ?? 0);
        ShowSelectedInterval();
        UpdateAnalyzeButton();
    }

    private void ClearResult()
    {
        SetEvidenceText(CpuSummary, null);
        SetEvidenceText(CpuNote, null);
        SetEvidenceText(CpaNote, null);
        Segments.ItemsSource = null;
        DependencyTree.RootNodes.Clear();
        StackDetails.Text = "";
        ReadyingStackDetails.Text = "";
        result = null;
        dependencyFilter = null;
        CpaSearch.Text = "";
        searchVersion++;
        DependencySummary.Text = Text("LatencyCpaEmpty");
        QualityNotice.IsOpen = false;
        foreach (var (value, share, bar) in Metrics())
        {
            value.Text = Text("LatencyMissingValue");
            share.Text = Text("LatencyMetricPrompt");
            bar.Value = 0;
        }
        ClearSelection();
        UpdateAnalyzeButton();
    }

    private static void SetEvidenceText(TextBlock block, string? text)
    {
        block.Text = text ?? "";
        block.Visibility = string.IsNullOrWhiteSpace(text) ? Visibility.Collapsed : Visibility.Visible;
    }

    private void UpdateAnalyzeButton()
    {
        if (AnalyzeButton is null) return;
        AnalyzeButton.IsEnabled = !stopped && !Progress.IsActive && catalog?.UnavailableReason is null &&
            catalog is not null && Intervals.SelectedItem is LatencyIntervalItem { Interval.CanAnalyze: true };
    }

    private async void Analyze_Click(object sender, RoutedEventArgs args) => await (pending = AnalyzeAsync());

    private async Task AnalyzeAsync()
    {
        if (stopped || catalog is not { } selectedCatalog || Intervals.SelectedItem is not LatencyIntervalItem selected) return;
        var current = ++version;
        using var owned = new CancellationTokenSource();
        cancellation = owned;
        ClearResult();
        ReadError.IsOpen = false;
        Progress.IsActive = true;
        CancelButton.IsEnabled = true;
        UpdateAnalyzeButton();
        try
        {
            var symbols = SymbolPath;
            if (symbols is not null) _ = SymbolPaths.Normalize(symbols);
            var analyzed = await Task.Run(() => LatencyAnalysis.Analyze(selectedCatalog, selected.Interval.Id, symbols, owned.Token), owned.Token);
            if (current != version || owned.IsCancellationRequested) return;
            result = analyzed;
            var cpu = analyzed.CpuPrecise;
            SetEvidenceText(CpuSummary, Format("LatencyCpuFormat", Text("LatencyAvailability" + cpu.Availability), cpu.RunningMilliseconds,
                cpu.ReadyMilliseconds, cpu.WaitingMilliseconds, cpu.UnknownMilliseconds));
            SetEvidenceText(CpuNote, cpu.Note);
            var times = new[] { cpu.RunningMilliseconds, cpu.ReadyMilliseconds, cpu.WaitingMilliseconds, cpu.UnknownMilliseconds };
            var index = 0;
            foreach (var (value, share, bar) in Metrics())
            {
                var percent = LatencyPresentation.Percentage(times[index], selected.Interval.DurationMilliseconds!.Value);
                value.Text = Format("LatencyMillisecondsFormat", times[index++]);
                share.Text = Format("LatencyPercentFormat", percent);
                bar.Value = percent;
            }
            ShowSegments();
            SetEvidenceText(CpaNote, Format("LatencyCpaFormat", Text("LatencyAvailability" + analyzed.CriticalPath.Availability)) +
                (analyzed.CriticalPath.Note is { } note ? " | " + note : ""));
            QualityNotice.IsOpen = cpu.Availability != LatencyAvailability.Available ||
                analyzed.CriticalPath.Availability != LatencyAvailability.Available;
            ShowDependencies();
            var peer = FrameworkElementAutomationPeer.FromElement(SelectedIntervalTitle) ??
                FrameworkElementAutomationPeer.CreatePeerForElement(SelectedIntervalTitle);
            peer?.RaiseNotificationEvent(AutomationNotificationKind.ActionCompleted,
                AutomationNotificationProcessing.ImportantMostRecent, CpuSummary.Text, "LatencyAnalysis");
        }
        catch (OperationCanceledException) when (owned.IsCancellationRequested)
        {
            if (current == version) SetEvidenceText(CpuNote, Text("LatencyCancelled"));
        }
        catch (Exception error) when (error is not OutOfMemoryException)
        {
            if (current == version) ShowError(error);
            else Trace.TraceError(error.ToString());
        }
        finally
        {
            if (ReferenceEquals(cancellation, owned))
            {
                cancellation = null;
                Progress.IsActive = false;
                CancelButton.IsEnabled = false;
                UpdateAnalyzeButton();
            }
        }
    }

    private TreeViewNode TreeNode(CriticalPathNode node)
    {
        var kind = node.Kind switch
        {
            "CpuActivity" => Text("LatencyStateRunning"),
            "CpuStarvationInterval" => Text("LatencyStateReady"),
            "Wait" => Text("LatencyStateWaiting"),
            _ => node.Kind
        };
        return new TreeViewNode
        {
            Content = new LatencyTreeItem(node, node.Description == node.Kind ? kind : $"{kind}: {node.Description}",
                node.Description, Format("LatencyMillisecondsFormat", node.EndMilliseconds - node.StartMilliseconds),
                Format("LatencyTreePercentFormat", LatencyPresentation.Percentage(node.EndMilliseconds - node.StartMilliseconds,
                    result!.Interval.DurationMilliseconds!.Value)), Format("LatencyOwnerFormat",
                        node.ProcessId?.ToString(CultureInfo.CurrentCulture) ?? Text("LatencyMissingValue"),
                        node.ThreadId?.ToString(CultureInfo.CurrentCulture) ?? Text("LatencyMissingValue"))),
            HasUnrealizedChildren = node.Children.Any(child => dependencyFilter is null || dependencyFilter.Contains(child))
        };
    }

    private void DependencyTree_Expanding(TreeView sender, TreeViewExpandingEventArgs args)
    {
        RealizeChildren(args.Node);
    }

    private void RealizeChildren(TreeViewNode tree)
    {
        if (!tree.HasUnrealizedChildren || tree.Content is not LatencyTreeItem item) return;
        foreach (var child in item.Node.Children)
            if (dependencyFilter is null || dependencyFilter.Contains(child)) tree.Children.Add(TreeNode(child));
        tree.HasUnrealizedChildren = false;
    }

    private void ShowDependencies()
    {
        DependencyTree.RootNodes.Clear();
        if (result is null) return;
        foreach (var node in result.CriticalPath.Nodes)
            if (dependencyFilter is null || dependencyFilter.Contains(node))
            {
                var tree = TreeNode(node);
                DependencyTree.RootNodes.Add(tree);
                if (dependencyFilter is not null)
                {
                    while (tree.HasUnrealizedChildren)
                    {
                        RealizeChildren(tree);
                        if (tree.Children.Count != 1) break;
                        tree.IsExpanded = true;
                        tree = tree.Children[0];
                    }
                }
            }
        DependencySummary.Text = dependencyFilter is null
            ? Format("LatencyTreeSummaryFormat", Text("LatencyAvailability" + result.CriticalPath.Availability))
            : Format("LatencyTreeSearchFormat", dependencyFilter.Count);
    }

    private IEnumerable<(TextBlock Value, TextBlock Share, ProgressBar Bar)> Metrics()
    {
        yield return (RunningValue, RunningShare, RunningBar);
        yield return (ReadyValue, ReadyShare, ReadyBar);
        yield return (WaitingValue, WaitingShare, WaitingBar);
        yield return (UnknownValue, UnknownShare, UnknownBar);
    }

    private void ShowSelectedInterval()
    {
        if (Intervals.SelectedItem is LatencyIntervalItem selected)
        {
            SelectedIntervalTitle.Text = selected.Name;
            ToolTipService.SetToolTip(SelectedIntervalTitle, selected.Name);
            SelectedIntervalDetail.Text = Format("LatencySelectedFormat", selected.Interval.DurationMilliseconds,
                selected.Interval.ThreadId, catalog?.ProcessName ?? "", catalog?.ProcessId);
        }
        else
        {
            SelectedIntervalTitle.Text = Text("LatencySelectInterval/Text");
            SelectedIntervalDetail.Text = "";
        }
    }

    private void ShowSegments()
    {
        if (Segments is null || StateFilter is null || SegmentOrder is null || SegmentSearch is null) return;
        var selected = (Segments.SelectedItem as LatencySegmentItem)?.Segment;
        LatencyState? state = StateFilter.SelectedIndex > 0 ? (LatencyState)(StateFilter.SelectedIndex - 1) : null;
        var rows = LatencyPresentation.FilterSegments(result?.CpuPrecise.Segments ?? [], state, SegmentSearch.Text.Trim(),
            SegmentOrder.SelectedIndex == 1).Select(item => new LatencySegmentItem(item,
                Format("LatencyTimingFormat", item.StartMilliseconds, item.EndMilliseconds),
                Format("LatencyMillisecondsFormat", item.DurationMilliseconds), Text("LatencyState" + item.State),
                SegmentContext(item))).ToList();
        Segments.ItemsSource = rows;
        Segments.SelectedItem = rows.Find(row => ReferenceEquals(row.Segment, selected));
        if (selected is not null && Segments.SelectedItem is null) ClearSelection();
    }

    private string SegmentContext(LatencySegment segment)
    {
        var details = new List<string>();
        if (!string.IsNullOrEmpty(segment.WaitReason)) details.Add(segment.WaitReason);
        if (segment.ReadyingByInterrupt == true) details.Add(Text("LatencyReadyingInterrupt"));
        else if (segment.ReadyingThreadId is { } thread)
            details.Add(segment.ReadyingProcessId is not { } process ? Format("LatencyReadyingThreadFormat", thread)
                : segment.ReadyingProcessName is { } name ? Format("LatencyReadyingProcessFormat", name, process, thread)
                : Format("LatencyReadyingOwnerFormat", process, thread));
        return string.Join(" | ", details);
    }

    private void ClearSelection()
    {
        SelectionTitle.Text = Text("LatencySelectRow/Text");
        SelectionDetail.Text = "";
        StackDetails.Text = Text("LatencyNoStack");
        ReadyingStackDetails.Text = Text("LatencyNoStack");
        PrimaryStackTab.Header = Text("LatencySwitchInStack");
        ReadyingStackTab.Visibility = Visibility.Visible;
        CopyDetailsButton.IsEnabled = false;
    }

    private void ShowSelection(string title, string detail, IReadOnlyList<string>? primary, IReadOnlyList<string>? readying, bool dependency)
    {
        SelectionTitle.Text = title;
        SelectionDetail.Text = detail;
        PrimaryStackTab.Header = Text(dependency ? "LatencyDependencyStack" : "LatencySwitchInStack");
        StackDetails.Text = primary is { Count: > 0 } ? string.Join("\n", primary) : Text("LatencyNoStack");
        ReadyingStackDetails.Text = readying is { Count: > 0 } ? string.Join("\n", readying) : Text("LatencyNoStack");
        ReadyingStackTab.Visibility = dependency ? Visibility.Collapsed : Visibility.Visible;
        StackTabs.SelectedItem = PrimaryStackTab;
        CopyDetailsButton.IsEnabled = true;
    }

    private void ShowError(Exception error)
    {
        Trace.TraceError(error.ToString());
        ReadError.Message = error.Message;
        ReadError.IsOpen = true;
    }

    private void KindFilter_SelectionChanged(object sender, SelectionChangedEventArgs args) => ShowIntervals();
    private void IntervalSearch_TextChanged(object sender, TextChangedEventArgs args) => ShowIntervals();
    private void SchedulingFilter_Changed(object sender, SelectionChangedEventArgs args) => ShowSegments();
    private void SegmentSearch_TextChanged(object sender, TextChangedEventArgs args) => ShowSegments();
    private async void Refresh_Click(object sender, RoutedEventArgs args) => await RefreshAsync();
    private void Cancel_Click(object sender, RoutedEventArgs args) => cancellation?.Cancel();
    private void Intervals_SelectionChanged(object sender, SelectionChangedEventArgs args)
    {
        if (populating) return;
        version++;
        cancellation?.Cancel();
        ClearResult();
        ShowSelectedInterval();
    }

    private void Segments_SelectionChanged(object sender, SelectionChangedEventArgs args)
    {
        if (Segments.SelectedItem is not LatencySegmentItem item) return;
        DependencyTree.SelectedNodes.Clear();
        var context = SegmentContext(item.Segment);
        ShowSelection(item.State, Format("LatencySegmentSelectionFormat", item.Timing, item.Duration) +
            (context.Length == 0 ? "" : "\n" + context),
            item.Segment.SwitchInStack, item.Segment.ReadyingStack, false);
    }

    private void DependencyTree_SelectionChanged(TreeView sender, TreeViewSelectionChangedEventArgs args)
    {
        if (args.AddedItems.FirstOrDefault() is TreeViewNode { Content: LatencyTreeItem item })
        {
            Segments.SelectedItem = null;
            ShowSelection(item.Label, Format("LatencyDependencySelectionFormat",
                Format("LatencyTimingFormat", item.Node.StartMilliseconds, item.Node.EndMilliseconds), item.Duration, item.Share, item.Owner),
                item.Node.Stack, null, true);
        }
    }

    private void Metric_Click(object sender, RoutedEventArgs args)
    {
        if (result is null || sender is not Button { Tag: string state }) return;
        StateFilter.SelectedIndex = (int)Enum.Parse<LatencyState>(state) + 1;
        AnalysisTabs.SelectedItem = SchedulingTab;
    }

    private async void FindCpa_Click(object sender, RoutedEventArgs args) => await (pendingSearch = FindCpaAsync());
    private async void CpaSearch_KeyDown(object sender, KeyRoutedEventArgs args)
    {
        if (args.Key != VirtualKey.Enter) return;
        args.Handled = true;
        await (pendingSearch = FindCpaAsync());
    }

    private async Task FindCpaAsync()
    {
        if (stopped || result is not { } analyzed) return;
        var current = ++searchVersion;
        var query = CpaSearch.Text.Trim();
        try
        {
            var found = await Task.Run(() => LatencyPresentation.FindDependencies(analyzed.CriticalPath.Nodes, query));
            if (current != searchVersion || !ReferenceEquals(result, analyzed) || stopped) return;
            dependencyFilter = found;
            ShowDependencies();
            ClearSelection();
        }
        catch (Exception error) when (error is not OutOfMemoryException)
        {
            if (current == searchVersion) ShowError(error);
            else Trace.TraceError(error.ToString());
        }
    }

    private void ResetCpa_Click(object sender, RoutedEventArgs args)
    {
        searchVersion++;
        CpaSearch.Text = "";
        dependencyFilter = null;
        ShowDependencies();
        ClearSelection();
    }

    private void CollapseTree_Click(object sender, RoutedEventArgs args)
    {
        foreach (var root in DependencyTree.RootNodes) Collapse(root);
        static void Collapse(TreeViewNode node)
        {
            node.IsExpanded = false;
            foreach (var child in node.Children) Collapse(child);
        }
    }

    private void CopyDetails_Click(object sender, RoutedEventArgs args)
    {
        try
        {
            var data = new DataPackage();
            data.SetText($"{SelectionTitle.Text}\n{SelectionDetail.Text}\n\n{PrimaryStackTab.Header}\n{StackDetails.Text}" +
                (ReadyingStackTab.Visibility == Visibility.Visible ? $"\n\n{ReadyingStackTab.Header}\n{ReadyingStackDetails.Text}" : ""));
            Clipboard.SetContent(data);
        }
        catch (Exception error) when (error is not OutOfMemoryException) { ShowError(error); }
    }

    private void Splitter_DragDelta(object sender, DragDeltaEventArgs args) =>
        ResizePane((FrameworkElement)sender, args.HorizontalChange, args.VerticalChange);

    private TextWrapping StackWrapping(bool? wrap) => wrap == true ? TextWrapping.Wrap : TextWrapping.NoWrap;

    private void PaneSize_Click(object sender, RoutedEventArgs args)
    {
        if (sender is not MenuFlyoutItem { Tag: string preset }) return;
        var ratio = preset == "Wider" ? 0.6 : 0.4;
        if (preset == "Reset")
        {
            IntervalColumn.Width = new GridLength(280);
            AnalysisColumn.Width = new GridLength(3, GridUnitType.Star);
            DetailsColumn.Width = new GridLength(2, GridUnitType.Star);
            DataRow.Height = new GridLength(3, GridUnitType.Star);
            InspectorRow.Height = new GridLength(2, GridUnitType.Star);
            return;
        }
        if (DetailsSplitter.Tag is "Rows")
            SetRowSplit((DataRow.ActualHeight + InspectorRow.ActualHeight) * ratio);
        else
            SetColumnSplit((AnalysisColumn.ActualWidth + DetailsColumn.ActualWidth) * ratio);
    }

    private void Splitter_KeyDown(object sender, KeyRoutedEventArgs args)
    {
        var horizontal = args.Key == VirtualKey.Left ? -16 : args.Key == VirtualKey.Right ? 16 : 0;
        var vertical = args.Key == VirtualKey.Up ? -16 : args.Key == VirtualKey.Down ? 16 : 0;
        if (horizontal == 0 && vertical == 0) return;
        ResizePane((FrameworkElement)sender, horizontal, vertical);
        args.Handled = true;
    }

    private void ResizePane(FrameworkElement splitter, double horizontal, double vertical)
    {
        if (splitter.Tag is "Intervals")
            IntervalColumn.Width = new GridLength(Math.Clamp(IntervalColumn.ActualWidth + horizontal, 220, 440));
        else if (splitter.Tag is "Rows")
            SetRowSplit(InspectorRow.ActualHeight - vertical);
        else
            SetColumnSplit(DetailsColumn.ActualWidth - horizontal);
    }

    private void SetColumnSplit(double requestedInspectorWidth)
    {
        var width = AnalysisColumn.ActualWidth + DetailsColumn.ActualWidth;
        if (width < 560) return;
        var inspector = LatencyPresentation.ClampInspectorExtent(width, requestedInspectorWidth, 280, 280);
        AnalysisColumn.Width = new GridLength(width - inspector, GridUnitType.Star);
        DetailsColumn.Width = new GridLength(inspector, GridUnitType.Star);
    }

    private void SetRowSplit(double requestedInspectorHeight)
    {
        var height = DataRow.ActualHeight + InspectorRow.ActualHeight;
        var minimumInspector = Math.Max(220, InspectorRow.MinHeight);
        if (height < 120 + minimumInspector) return;
        var inspector = LatencyPresentation.ClampInspectorExtent(height, requestedInspectorHeight, 120, minimumInspector);
        DataRow.Height = new GridLength(height - inspector, GridUnitType.Star);
        InspectorRow.Height = new GridLength(inspector, GridUnitType.Star);
    }
}
