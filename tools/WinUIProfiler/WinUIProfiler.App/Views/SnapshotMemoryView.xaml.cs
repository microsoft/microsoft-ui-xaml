// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Globalization;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Controls;
using WinUIProfiler.Contracts;
using WinUIProfiler.Engine.Snapshots;

namespace WinUIProfiler.App.Views;

// A row of the Memory tab, held as its TreeViewNode's content.
public sealed class SnapshotMemoryLabel(SnapshotMemoryItem item, long total)
{
    internal SnapshotMemoryItem Item { get; } = item;
    public string Name => Item.Name;
    public string Size => SnapshotMemoryView.Kilobytes(Item.Bytes);
    public string Percent { get; } = total > 0 ? (100.0 * item.Bytes / total).ToString("N1", CultureInfo.CurrentCulture) : "";
    public string Count => Item.Count?.ToString("N0", CultureInfo.CurrentCulture) ?? "";
    // Read by a screen reader as the name of the row.
    public override string ToString() => $"{Name}, {Size}, {Percent}%{(Count.Length > 0 ? $", {Count}" : "")}";
}

public sealed class SnapshotMemoryDetailLine(SnapshotMemoryLine line)
{
    public string Text => line.Text;
    public string Detail => line.Detail ?? "";
    public Visibility DetailVisibility => line.Detail is null ? Visibility.Collapsed : Visibility.Visible;
    public string Size => line.Bytes is { } bytes ? SnapshotMemoryView.Kilobytes(bytes) : "";
}

public sealed class SnapshotMemoryDetailSection(SnapshotMemorySection section)
{
    public string Title => section.Title;
    public IReadOnlyList<SnapshotMemoryDetailLine> Lines { get; } = [.. section.Lines.Select(line => new SnapshotMemoryDetailLine(line))];
}

// Where the private working set and the GPU memory of a snapshot went. All figures come from SnapshotMemoryData, as on the command line.
public sealed partial class SnapshotMemoryView : UserControl
{
    private const int Segments = 8;
    private readonly Microsoft.Windows.ApplicationModel.Resources.ResourceLoader strings = new();
    private readonly CancellationTokenSource lifetime = new();
    private readonly Dictionary<SnapshotMemoryItem, TreeViewNode> nodes = [];
    private SnapshotMemoryData? data; // the one that is shown
    private SnapshotMemoryData? cpu, gpu;
    private SnapshotMemoryGrouping? grouping;

    // Asks for an element of the XAML tree, by its ID in the snapshot.
    public event EventHandler<ulong>? ShowInTreesRequested;

    public SnapshotMemoryView() => InitializeComponent();

    internal static string Kilobytes(long bytes) => (bytes / 1024.0).ToString("N1", CultureInfo.CurrentCulture) + " KB";
    internal static string SignedKilobytes(long bytes) => (bytes / 1024.0).ToString("+#,0.0;-#,0.0;0.0", CultureInfo.CurrentCulture) + " KB";
    internal static ComboBoxItem GroupingItem(string id, string name) => new() { Content = name, Tag = id };

    private string Text(string key) => strings.GetString(key);
    private string Format(string key, params object?[] values) => string.Format(CultureInfo.CurrentCulture, Text(key), values);

    public void Show(SnapshotMemoryData memory)
    {
        cpu = memory;
        ShowDomain();
    }

    // The session is read in the background, so this comes later.
    public void ShowGpu(SnapshotMemoryData memory)
    {
        gpu = memory;
        ShowDomain();
    }

    private void Domain_SelectionChanged(SelectorBar sender, SelectorBarSelectionChangedEventArgs args)
    {
        // It is also raised while the view is created.
        if (cpu is not null) ShowDomain();
    }

    private void ShowDomain()
    {
        var isGpu = Domain.SelectedItem == GpuDomain;
        var selected = isGpu ? gpu : cpu;
        if (selected is not null && selected == data) return;
        Clear();
        if (selected is null)
        {
            if (isGpu) ShowMissing(Text("SnapshotMemoryGpuLoading"));
            return;
        }

        data = selected;
        AutomationProperties.SetItemStatus(Domain, $"domain={(isGpu ? "gpu" : "cpu")};missing={selected.Missing is not null}");
        if (selected.Missing is { } missing)
        {
            ShowMissing(missing);
            return;
        }

        if (isGpu) ShowGpuTotals(selected);
        else ShowCpuTotals(selected);
        ShowBar(selected);
        Notes.Header = Format("SnapshotMemoryNotesFormat", selected.Notes.Count);
        Notes.Visibility = selected.Notes.Count > 0 ? Visibility.Visible : Visibility.Collapsed;
        Notes.IsExpanded = selected.Ledger?.Status == MemoryLedger.Partial;
        NotesText.Text = string.Join(Environment.NewLine, selected.Notes);
        foreach (var item in selected.Groupings) GroupBy.Items.Add(GroupingItem(item.Id, Text($"SnapshotMemoryGroup_{item.Id}")));
        Body.Visibility = Visibility.Visible;
        GroupBy.SelectedIndex = 0;
    }

    private void ShowMissing(string text)
    {
        MissingText.Text = text;
        MissingText.Visibility = Visibility.Visible;
    }

    private void Clear()
    {
        data = null;
        grouping = null;
        MissingText.Visibility = Body.Visibility = Visibility.Collapsed;
        GroupBy.Items.Clear();
        nodes.Clear();
        Rows.RootNodes.Clear();
        ShowDetails(null);
        FindStatus.Text = "";
        Bar.Children.Clear();
        Bar.ColumnDefinitions.Clear();
        Legend.Children.Clear();
        Legend.ColumnDefinitions.Clear();
        Legend.RowDefinitions.Clear();
    }

    private void ShowGpuTotals(SnapshotMemoryData memory)
    {
        Totals.Text = Format("SnapshotMemoryGpuTotalsFormat", Kilobytes(memory.GpuUsageBytes), Kilobytes(memory.TotalBytes),
            SignedKilobytes(memory.TotalBytes - memory.GpuUsageBytes));
        AutomationProperties.SetItemStatus(Totals, $"usage={memory.GpuUsageBytes};total={memory.TotalBytes};unknown={memory.GpuUnknownBytes}");
        string Part(long bytes) => Format("SnapshotMemoryGpuPartFormat", Kilobytes(bytes),
            (100.0 * bytes / Math.Max(1, memory.TotalBytes)).ToString("N1", CultureInfo.CurrentCulture));
        CoverageText.Text = $"{Format("SnapshotMemoryGpuSharesFormat", Part(memory.GpuResourceBytes), Part(memory.GpuDriverBytes), Part(memory.GpuUnknownBytes))} " +
            string.Join(" ", memory.Gpu!.Usage.Select(usage => Format(usage.SegmentGroup == 0 ? "SnapshotMemoryGpuLocalFormat" : "SnapshotMemoryGpuNonLocalFormat",
                usage.Adapter, Kilobytes(usage.Bytes))));
        EarlyText.Visibility = StacksText.Visibility = Visibility.Collapsed;
    }

    private void ShowCpuTotals(SnapshotMemoryData memory)
    {
        var ledger = memory.Ledger!;
        Totals.Text = ledger.CounterBefore is { } counter
            ? Format("SnapshotMemoryTotalsFormat", Kilobytes(counter), Kilobytes(ledger.TotalBytes), SignedKilobytes(ledger.TotalBytes - counter))
            : Format("SnapshotMemoryTotalsNoCounterFormat", Kilobytes(ledger.TotalBytes));
        AutomationProperties.SetItemStatus(Totals, $"counter={ledger.CounterBefore};total={ledger.TotalBytes};phase={ledger.Phase};status={ledger.Status}");
        ShowCoverage(memory);
        EarlyText.Visibility = memory.EarlyWarning is null ? Visibility.Collapsed : Visibility.Visible;
        EarlyText.Text = memory.EarlyWarning ?? "";
        StacksText.Visibility = memory.NoStacksReason is null ? Visibility.Collapsed : Visibility.Visible;
        StacksText.Text = memory.NoStacksReason is { } reason ? Format("SnapshotMemoryNoStacksFormat", reason) : "";
        if (memory.StacksWereOff) StacksText.Text += " " + Text("SnapshotMemoryStacksHowTo");
    }

    // Opens the row of an element of the XAML tree.
    public bool ShowElement(ulong treeNode)
    {
        if (cpu?.FindElement(treeNode) is not { } found) return false;
        Domain.SelectedItem = Domain.Items[0];
        ShowDomain();
        Select(found.Grouping, found.Item);
        return true;
    }

    public void Close()
    {
        lifetime.Cancel();
        lifetime.Dispose();
    }

    private void ShowCoverage(SnapshotMemoryData memory)
    {
        if (memory.Coverage is not { } coverage)
        {
            CoverageText.Text = $"{Text("SnapshotMemoryNoCoverage")} {Text("SnapshotMemoryNoGpu")}";
            return;
        }
        static string Percent(double value) => value.ToString("N1", CultureInfo.CurrentCulture);
        CoverageText.Text = Format("SnapshotMemoryCoverageFormat", Percent(coverage.LayerOrSharedPercent), Percent(coverage.LayerPercent),
            Percent(100.0 * (memory.UnknownBytes ?? 0) / Math.Max(1, memory.TotalBytes)));
        if (coverage.InferredBytes > 0)
            CoverageText.Text += " " + Format("SnapshotMemoryInferredFormat", Percent(coverage.LayerOrSharedPercentWithInferred), Kilobytes(coverage.InferredBytes));
        CoverageText.Text += " " + Text("SnapshotMemoryNoGpu");
    }

    // The largest layers in the order of the rows below. The names are written out, so nothing depends on telling the colors apart.
    private void ShowBar(SnapshotMemoryData memory)
    {
        static bool IsUnknown(SnapshotMemoryItem item) => item.Kind == MemoryBreakdownRow.LayerKind && item.Name == "Unknown";
        var roots = memory.Groupings[0].Roots.Where(item => item.Bytes > 0).ToArray();
        var named = roots.Where(item => !IsUnknown(item)).ToArray();
        var separate = named.Length > Segments ? Segments - 1 : named.Length;
        var parts = named.Take(separate).Select((item, index) => (item.Name, item.Bytes, Style: $"MemorySegment{index}")).ToList();
        if (named.Length > separate)
            parts.Add((Text("SnapshotMemoryOtherLayers"), named.Skip(separate).Sum(item => item.Bytes), $"MemorySegment{separate}"));
        if (roots.FirstOrDefault(IsUnknown) is { } unknown) parts.Add((unknown.Name, unknown.Bytes, "MemorySegmentUnknown"));

        const int Columns = 4;
        for (var column = 0; column < Columns; column++) Legend.ColumnDefinitions.Add(new());
        for (var row = 0; row * Columns < parts.Count; row++) Legend.RowDefinitions.Add(new() { Height = GridLength.Auto });
        for (var index = 0; index < parts.Count; index++)
        {
            var (name, bytes, style) = parts[index];
            var text = Format("SnapshotMemoryPartFormat", name, Kilobytes(bytes), (100.0 * bytes / Math.Max(1, memory.TotalBytes)).ToString("N1", CultureInfo.CurrentCulture));
            Bar.ColumnDefinitions.Add(new() { Width = new(bytes, GridUnitType.Star) });
            var segment = new Border { Style = (Style)Resources[style] };
            ToolTipService.SetToolTip(segment, text);
            Grid.SetColumn(segment, index);
            Bar.Children.Add(segment);

            var entry = new Grid { ColumnSpacing = 8 };
            entry.ColumnDefinitions.Add(new() { Width = GridLength.Auto });
            entry.ColumnDefinitions.Add(new());
            entry.Children.Add(new Border { Style = (Style)Resources[style], Width = 12, Height = 12, VerticalAlignment = VerticalAlignment.Center });
            var label = new TextBlock { Text = text, TextTrimming = TextTrimming.CharacterEllipsis };
            ToolTipService.SetToolTip(label, text);
            Grid.SetColumn(label, 1);
            entry.Children.Add(label);
            Grid.SetColumn(entry, index % Columns);
            Grid.SetRow(entry, index / Columns);
            Legend.Children.Add(entry);
        }
    }

    private void GroupBy_SelectionChanged(object sender, SelectionChangedEventArgs args)
    {
        if ((GroupBy.SelectedItem as ComboBoxItem)?.Tag is not string id || data?.Grouping(id) is not { } selected || selected == grouping) return;
        grouping = selected;
        nodes.Clear();
        Rows.RootNodes.Clear();
        ShowDetails(null);
        foreach (var root in selected.Roots) Rows.RootNodes.Add(CreateNode(root));
        AutomationProperties.SetItemStatus(Rows, $"grouping={id};rows={selected.Rows().Count()};total={selected.Roots.Sum(root => root.Bytes)}");
    }

    private TreeViewNode CreateNode(SnapshotMemoryItem item)
    {
        var node = new TreeViewNode { Content = new SnapshotMemoryLabel(item, data!.TotalBytes), HasUnrealizedChildren = item.Children.Count > 0 };
        nodes.Add(item, node);
        return node;
    }

    private void Rows_Expanding(TreeView sender, TreeViewExpandingEventArgs args) => Populate(args.Node);

    private void Populate(TreeViewNode node)
    {
        if (!node.HasUnrealizedChildren || node.Content is not SnapshotMemoryLabel label) return;
        foreach (var child in label.Item.Children) node.Children.Add(CreateNode(child));
        node.HasUnrealizedChildren = false;
    }

    private void Rows_SelectionChanged(TreeView sender, TreeViewSelectionChangedEventArgs args) =>
        ShowDetails((sender.SelectedNode?.Content as SnapshotMemoryLabel)?.Item);

    private void ShowDetails(SnapshotMemoryItem? item)
    {
        SelectRow.Visibility = item is null ? Visibility.Visible : Visibility.Collapsed;
        Details.ItemsSource = item is null ? null : data!.Describe(item).Select(section => new SnapshotMemoryDetailSection(section)).ToArray();
        ShowInTrees.IsEnabled = item is not null && data!.FindTreeNode(item) is not null;
        AutomationProperties.SetItemStatus(Rows, item is null ? "" : $"row={item.Id};object={item.ObjectId};bytes={item.Bytes}");
    }

    private void Select(SnapshotMemoryGrouping target, SnapshotMemoryItem item)
    {
        GroupBy.SelectedIndex = data!.Groupings.ToList().IndexOf(target);
        var path = new Stack<SnapshotMemoryItem>();
        for (var parent = item.Parent; parent is not null; parent = parent.Parent) path.Push(parent);
        while (path.TryPop(out var parent))
        {
            Populate(nodes[parent]);
            nodes[parent].IsExpanded = true;
        }
        Rows.SelectedNode = nodes[item];
        SnapshotTreeExpansion.ScrollIntoView(Rows, nodes[item], lifetime.Token);
    }

    // Goes to the next row, after the selected one, that matches the text.
    private void Find_QuerySubmitted(AutoSuggestBox sender, AutoSuggestBoxQuerySubmittedEventArgs args)
    {
        var text = args.QueryText.Trim();
        if (text.Length == 0 || grouping is null) return;
        var rows = grouping.Rows().ToArray();
        var start = Array.IndexOf(rows, (Rows.SelectedNode?.Content as SnapshotMemoryLabel)?.Item) + 1;
        var found = rows.Skip(start).Concat(rows.Take(start)).FirstOrDefault(row =>
            row.Name.Contains(text, StringComparison.CurrentCultureIgnoreCase) ||
            string.Equals(row.ObjectId, text, StringComparison.OrdinalIgnoreCase));
        FindStatus.Text = found is null ? Text("SnapshotMemoryNotFound") : "";
        if (found is not null) Select(grouping, found);
    }

    private void ShowInTrees_Click(object sender, RoutedEventArgs args)
    {
        if ((Rows.SelectedNode?.Content as SnapshotMemoryLabel)?.Item is { } item && data!.FindTreeNode(item) is { } node)
            ShowInTreesRequested?.Invoke(this, node);
    }
}
