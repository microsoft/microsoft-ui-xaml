// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.Globalization;
using System.Linq;
using Microsoft.UI.Dispatching;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Data;
using TableViewSampleApp.Data;
using TableViewSampleApp.Models;

namespace TableViewSampleApp.Pages;

/// <summary>
/// A Task Manager style process tree. The CollectionViewSource follows each process's observable Children
/// collection (CollectionViewSource.HierarchyDescription); TableView presents the view's nodes.
/// </summary>
public sealed partial class HierarchyPage : SamplePageBase
{
    private readonly Random _rng = new(12654);
    private readonly DispatcherTimer _timer = new() { Interval = TimeSpan.FromSeconds(1) };
    private int _nextPid = 30_000;

    // <snippet>
    // A Refresh recomputes the whole tree, so the filter waits until typing pauses instead of running per keystroke.
    private readonly DispatcherQueueTimer _filterTimer = DispatcherQueue.GetForCurrentThread().CreateTimer();
    // </snippet>

    public HierarchyPage()
    {
        Reload();

        // <snippet>
        // The CollectionViewSource and its HierarchyDescription and SortDescriptions are declared in the page's markup.
        InitializeComponent();
        Processes.Source = ProcessRoots;
        ProcessTable.ItemsSource = Processes.View;
        // A ListView over the same view shows the tree's nodes depth first.
        ViewList.ItemsSource = Processes.View;
        // </snippet>
        ProcessTable.SelectionChanged += (_, _) => RefreshReadouts();
        _timer.Tick += (_, _) => Tick();
        TrackTimer(_timer, () => LiveToggle.IsOn);
        // <snippet>
        _filterTimer.Interval = TimeSpan.FromMilliseconds(250);
        _filterTimer.IsRepeating = false;
        _filterTimer.Tick += (_, _) => ApplyFilter();
        // </snippet>
        TrackTimer(_filterTimer);
        InitializeSample(Status);
    }

    // <snippet>
    // Source contains only roots; Children holds each process's observable child collection.
    public ObservableCollection<ProcessItem> ProcessRoots { get; } = new();

    private static IEnumerable<ProcessItem> EnumerateProcesses(IEnumerable<ProcessItem> processes)
    {
        foreach (var process in processes)
        {
            yield return process;
            foreach (var descendant in EnumerateProcesses(process.Children))
            {
                yield return descendant;
            }
        }
    }
    // </snippet>

    private ProcessItem? Selected => ProcessTable?.SelectedItem as ProcessItem;

    private string Query => FilterBox?.Text?.Trim() ?? string.Empty;

    private void Reload()
    {
        ProcessRoots.Clear();
        foreach (var process in ProcessData.All())
        {
            ProcessRoots.Add(process);
        }

        foreach (var process in EnumerateProcesses(ProcessRoots))
        {
            UpdateValues(process);
        }
    }

    // <snippet>
    // A match keeps its ancestors in the view as context, so a matching child process shows under its app.
    private void OnProcessFilter(object sender, FilterEventArgs e) =>
        e.Accepted = Query.Length == 0 || ((ProcessItem)e.Item).Name.Contains(Query, StringComparison.CurrentCultureIgnoreCase);

    private void OnFilterChanged(object sender, TextChangedEventArgs e)
    {
        if (!IsLoaded) // snippet:skip
        { // snippet:skip
            return; // snippet:skip
        } // snippet:skip

        // Restarted on each keystroke.
        _filterTimer.Stop();
        _filterTimer.Start();
    }

    private void ApplyFilter()
    {
        Processes.Refresh();
        SetLastAction(Query.Length == 0 ? "Filter cleared" : "Filter: " + Query); // snippet:skip
    }
    // </snippet>

    // <snippet>
    // The SortDescriptions order every sibling list, the roots included.
    private void OnSortChanged(object sender, SelectionChangedEventArgs e)
    {
        if (!IsLoaded) // snippet:skip
        { // snippet:skip
            return; // snippet:skip
        } // snippet:skip

        using (Processes.DeferRefresh())
        {
            Processes.SortDescriptions.Clear();
            switch (SortCombo.SelectedIndex)
            {
                case 0: Processes.SortDescriptions.Add(new SortDescription(nameof(ProcessItem.CpuPercent), CollectionViewSortDirection.Descending)); break;
                case 1: Processes.SortDescriptions.Add(new SortDescription(nameof(ProcessItem.MemoryMB), CollectionViewSortDirection.Descending)); break;
                case 2: Processes.SortDescriptions.Add(new SortDescription(nameof(ProcessItem.Name), CollectionViewSortDirection.Ascending)); break;
            }
        }
        SetLastAction("Sort: " + ((ComboBoxItem)SortCombo.SelectedItem).Content);
    }
    // </snippet>

    private void OnLiveToggled(object sender, RoutedEventArgs e)
    {
        if (LiveToggle.IsOn)
        {
            _timer.Start();
        }
        else
        {
            _timer.Stop();
        }
        SetLastAction(LiveToggle.IsOn ? "Live updates on" : "Live updates off");
    }

    // <snippet>
    // IsLiveSortingRequested: a CPU change moves the process among its siblings at the next dispatcher turn.
    private void Tick()
    {
        foreach (var process in EnumerateProcesses(ProcessRoots).Where(_ => _rng.Next(3) == 0).ToList())
        {
            UpdateValues(process);
        }
    }
    // </snippet>

    private void UpdateValues(ProcessItem process)
    {
        process.CpuPercent = Math.Round(_rng.NextDouble() * (process.ParentPid is null ? 12 : 6), 1);
        process.MemoryMB = Math.Round(process.MemoryBaseline * (0.9 + _rng.NextDouble() * 0.2), 1);
    }

    // <snippet>
    private void OnExpandAllClick(object sender, RoutedEventArgs e) => ProcessTable.ExpandAllRows();

    private void OnCollapseAllClick(object sender, RoutedEventArgs e) => ProcessTable.CollapseAllRows();

    // ExpandRow also expands the row's ancestors, so the row is shown.
    private void OnRevealClick(object sender, RoutedEventArgs e)
    {
        var busiest = ProcessRoots.SelectMany(root => EnumerateProcesses(root.Children))
            .OrderByDescending(p => p.CpuPercent).FirstOrDefault();
        if (busiest is null)
        {
            return;
        }

        ProcessTable.ExpandRow(busiest);
        var index = ProcessTable.IndexOf(busiest);
        if (index >= 0)
        {
            ProcessTable.Select(index);
            ProcessTable.StartBringItemIntoView(index, new BringIntoViewOptions());
            SetLastAction("Revealed " + busiest.Name);
        }
    }
    // </snippet>

    // <snippet>
    // Mutate the actual child collection; the view discovers the new process and sorts it among its siblings.
    private void OnStartChildClick(object sender, RoutedEventArgs e)
    {
        var parent = Selected;
        var process = new ProcessItem
        {
            Name = parent is null ? "New app" : parent.Name + " helper",
            Category = parent?.Category ?? ProcessData.Categories[0],
            Pid = _nextPid += 4,
            ParentPid = parent?.Pid,
        };
        UpdateValues(process);
        (parent?.Children ?? ProcessRoots).Add(process);
        if (parent is not null)
        {
            ProcessTable.ExpandRow(parent);
        }
        SetLastAction(string.Format(CultureInfo.CurrentCulture, "Started {0} (PID {1})", process.Name, process.Pid));
    }

    // Removing a process from its owning collection also removes its subtree from the view.
    private void OnEndClick(object sender, RoutedEventArgs e)
    {
        if (Selected is { } process)
        {
            var siblings = EnumerateProcesses(ProcessRoots).Select(parent => parent.Children)
                .Prepend(ProcessRoots).FirstOrDefault(items => items.Contains(process));
            if (siblings?.Remove(process) == true)
            {
                SetLastAction("Ended " + process.Name + " and its child processes");
            }
        }
    }
    // </snippet>

    private void OnResetClick(object sender, RoutedEventArgs e)
    {
        Reload();
        SetLastAction("Processes reset");
    }

    protected override void RefreshReadouts()
    {
        if (Status is null || Processes?.View is null)
        {
            return;
        }

        var hierarchy = (ICollectionViewHierarchy)Processes.View;
        Status.Rows = string.Format(CultureInfo.CurrentCulture, "the view holds {0:N0} of {1:N0} processes",
            Processes.View.Count, EnumerateProcesses(ProcessRoots).Count());
        Status.ShapingText = "Tree by Children";
        RootsText.Text = (hierarchy.CollectionNodes?.Count ?? 0).ToString(CultureInfo.CurrentCulture);
        if (Selected is { } selected)
        {
            var node = hierarchy.NodeFromItem(selected);
            SelectedText.Text = string.Format(CultureInfo.CurrentCulture, "{0} (PID {1}, {2} child processes{3})",
                selected.Name, selected.Pid, node?.Children.Count ?? 0, node?.IsFilterContext == true ? ", context" : "");
        }
        else
        {
            SelectedText.Text = "(none)";
        }
    }
}
