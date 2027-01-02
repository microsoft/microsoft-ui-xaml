// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Globalization;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Controls;
using WinUIProfiler.Engine.Snapshots;

namespace WinUIProfiler.App.Views;

// A row of the memory comparison, held as its TreeViewNode's content. An empty cell is a side that doesn't list the row.
public sealed class SnapshotMemoryChangeLabel(SnapshotMemoryChange item, string toolTip)
{
    internal SnapshotMemoryChange Item { get; } = item;
    public string Name => Item.Name;
    public string Before { get; } = item.Before is null && item.BeforeBytes == 0 ? "" : SnapshotMemoryView.Kilobytes(item.BeforeBytes);
    public string After { get; } = item.After is null && item.AfterBytes == 0 ? "" : SnapshotMemoryView.Kilobytes(item.AfterBytes);
    public string Change => SnapshotMemoryView.SignedKilobytes(Item.ChangeBytes);
    public string Count => Item.ChangeCount?.ToString("+#,0;-#,0;0", CultureInfo.CurrentCulture) ?? "";
    public string ToolTip { get; } = toolTip;
    // Read by a screen reader as the name of the row.
    public override string ToString() => $"{Name}, {Before}, {After}, {Change}{(Count.Length > 0 ? $", {Count}" : "")}";
}

// What changed in the private working set and the GPU memory between two snapshots of one run of the process.
public sealed partial class SnapshotMemoryDiffView : UserControl
{
    private readonly Microsoft.Windows.ApplicationModel.Resources.ResourceLoader strings = new();
    private SnapshotMemoryComparison? data; // the one that is shown
    private SnapshotMemoryComparison? cpu, gpu;

    public SnapshotMemoryDiffView() => InitializeComponent();

    private string Text(string key) => strings.GetString(key);
    private string Format(string key, params object?[] values) => string.Format(CultureInfo.CurrentCulture, Text(key), values);

    public void Show(SnapshotMemoryComparison comparison)
    {
        cpu = comparison;
        ShowDomain();
    }

    public void ShowGpu(SnapshotMemoryComparison comparison)
    {
        gpu = comparison;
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
        var comparison = isGpu ? gpu : cpu;
        if (comparison is not null && comparison == data) return;
        data = null;
        MissingText.Visibility = Body.Visibility = Visibility.Collapsed;
        GroupBy.Items.Clear();
        Rows.RootNodes.Clear();
        if (comparison is null)
        {
            if (!isGpu) return;
            MissingText.Text = Text("SnapshotMemoryGpuLoading");
            MissingText.Visibility = Visibility.Visible;
            return;
        }

        data = comparison;
        AutomationProperties.SetItemStatus(Domain, $"domain={(isGpu ? "gpu" : "cpu")};missing={comparison.Missing is not null}");
        if (comparison.Missing is { } missing)
        {
            MissingText.Text = missing;
            MissingText.Visibility = Visibility.Visible;
            return;
        }

        Totals.Text = Format("SnapshotMemoryDiffTotalsFormat", SnapshotMemoryView.Kilobytes(comparison.Before.TotalBytes),
            SnapshotMemoryView.Kilobytes(comparison.After.TotalBytes), SnapshotMemoryView.SignedKilobytes(comparison.ChangeBytes));
        AutomationProperties.SetItemStatus(Totals, $"before={comparison.Before.TotalBytes};after={comparison.After.TotalBytes}");
        string[] early = [.. new[] { (Side: "Before", comparison.Before.EarlyWarning), (Side: "After", comparison.After.EarlyWarning) }
            .Where(side => side.EarlyWarning is not null).Select(side => Format($"SnapshotMemory{side.Side}NoteFormat", side.EarlyWarning))];
        EarlyText.Visibility = early.Length > 0 ? Visibility.Visible : Visibility.Collapsed;
        EarlyText.Text = string.Join(Environment.NewLine, early);
        string[] notes = [.. comparison.Before.Notes.Select(note => Format("SnapshotMemoryBeforeNoteFormat", note)),
            .. comparison.After.Notes.Select(note => Format("SnapshotMemoryAfterNoteFormat", note))];
        Notes.Header = Format("SnapshotMemoryNotesFormat", notes.Length);
        Notes.Visibility = notes.Length > 0 ? Visibility.Visible : Visibility.Collapsed;
        NotesText.Text = string.Join(Environment.NewLine, notes);
        foreach (var id in comparison.Groupings) GroupBy.Items.Add(SnapshotMemoryView.GroupingItem(id, Text($"SnapshotMemoryGroup_{id}")));
        Body.Visibility = Visibility.Visible;
        GroupBy.SelectedIndex = 0;
    }

    private void GroupBy_SelectionChanged(object sender, SelectionChangedEventArgs args)
    {
        if ((GroupBy.SelectedItem as ComboBoxItem)?.Tag is not string id || data is null) return;
        var rows = data.Compare(id);
        Rows.RootNodes.Clear();
        foreach (var row in rows) Rows.RootNodes.Add(CreateNode(row));
        AutomationProperties.SetItemStatus(Rows, $"grouping={id};change={rows.Sum(row => row.ChangeBytes)}");
    }

    private TreeViewNode CreateNode(SnapshotMemoryChange change) => new()
    {
        Content = new SnapshotMemoryChangeLabel(change, change.UnlistedBytes > 0
            ? Format("SnapshotMemoryUnlistedFormat", change.Name, SnapshotMemoryView.Kilobytes(change.UnlistedBytes)) : change.Name),
        HasUnrealizedChildren = change.HasChildren
    };

    private void Rows_Expanding(TreeView sender, TreeViewExpandingEventArgs args)
    {
        if (!args.Node.HasUnrealizedChildren || args.Node.Content is not SnapshotMemoryChangeLabel label) return;
        foreach (var child in label.Item.Children) args.Node.Children.Add(CreateNode(child));
        args.Node.HasUnrealizedChildren = false;
    }
}
