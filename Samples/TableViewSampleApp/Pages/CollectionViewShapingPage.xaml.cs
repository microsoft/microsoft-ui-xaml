// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.Globalization;
using System.Linq;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Tabular;
using Microsoft.UI.Xaml.Data;
using Microsoft.UI.Xaml.Media;
using TableViewSampleApp.Data;
using TableViewSampleApp.Helpers;
using TableViewSampleApp.Models;
using Windows.Foundation.Collections;

namespace TableViewSampleApp.Pages;

/// <summary>
/// CollectionViewSource shaping: the framework's CollectionViewSource sorts, filters and groups a
/// flat process list, and TableView renders its View.
/// </summary>
public sealed partial class CollectionViewShapingPage : SamplePageBase
{
    private readonly Random _rng = new(7);
    private readonly List<string> _groupEvents = new();
    private TableViewGroupInfo? _pickedGroup;
    private ICollectionViewShaping? _sortedView;

    public CollectionViewShapingPage()
    {
        foreach (var process in Processes)
        {
            UpdateValues(process);
        }

        // <snippet>
        // The CollectionViewSource, its GroupDescriptions and its Filter handler are declared in the page's markup.
        InitializeComponent();
        Shaped.Source = Processes;
        // A view the CollectionViewSource shapes implements ICollectionViewShaping, so a header
        // click writes the view's SortDescriptions.
        ProcessTable.ItemsSource = Shaped.View;
        // </snippet>
        ProcessTable.Sorted += (_, _) => RefreshReadouts();
        ProcessTable.GotFocus += OnTableGotFocus;
        ProcessTable.GroupExpanding += (_, e) => LogGroupEvent("Expanding", e.GroupKey, e.Group);
        ProcessTable.GroupCollapsed += (_, e) => LogGroupEvent("Collapsed", e.GroupKey, e.Group);
        InitializeSample(Status);
    }

    // <snippet>
    public ObservableCollection<ProcessItem> Processes { get; } = ProcessData.All();
    // </snippet>

    // <snippet>
    private string Query => FilterBox?.Text?.Trim() ?? string.Empty;
    // </snippet>

    // <snippet>
    // WPF's CollectionViewSource.Filter event: the handler decides, item by item, what the view shows.
    private void OnShapedFilter(object sender, FilterEventArgs e) =>
        e.Accepted = Query.Length == 0 || ((ProcessItem)e.Item).Name.Contains(Query, StringComparison.CurrentCultureIgnoreCase);

    private void OnFilterChanged(object sender, TextChangedEventArgs e)
    {
        if (!IsLoaded) // snippet:skip
        { // snippet:skip
            return; // snippet:skip
        } // snippet:skip

        // The handler reads the query again on Refresh.
        Shaped.Refresh();
        SetLastAction(Query.Length == 0 ? "Filter cleared: " + ShownSummary() : "Filter set: " + ShownSummary());
    }
    // </snippet>

    // <snippet>
    private void OnGroupToggled(object sender, RoutedEventArgs e)
    {
        if (!IsLoaded) // snippet:skip
        { // snippet:skip
            return; // snippet:skip
        } // snippet:skip

        // Grouping keeps the CollectionViewSource's View. Like any rule change, it copies all the CollectionViewSource's
        // rules into the view, so it replaces a header sort and the arrow goes off, as in WPF.
        if (GroupToggle.IsOn)
        {
            Shaped.GroupDescriptions.Add(new PropertyGroupDescription(nameof(ProcessItem.Category)));
        }
        else
        {
            Shaped.GroupDescriptions.Clear();
            NestedToggle.IsOn = false; // snippet:skip
        }

        ForgetPickedGroup(); // snippet:skip
        SetLastAction(GroupToggle.IsOn ? "Grouped by Category" : "Grouping cleared");
    }
    // </snippet>

    // <snippet>
    private void OnSortByMemoryClick(object sender, RoutedEventArgs e)
    {
        Shaped.SortDescriptions.Clear();
        Shaped.SortDescriptions.Add(new SortDescription(nameof(ProcessItem.MemoryMB), CollectionViewSortDirection.Descending));
        SetLastAction("SortDescriptions: MemoryMB descending");
    }
    // </snippet>

    // <snippet>
    private void OnRefreshClick(object sender, RoutedEventArgs e)
    {
        foreach (var process in Processes)
        {
            UpdateValues(process);
        }

        // A property edit is not a collection change: Refresh() sorts, filters and groups again.
        ((ICollectionViewShaping)Shaped.View).Refresh();
        ForgetPickedGroup(); // snippet:skip
        SetLastAction("Updated CPU and called Refresh()");
    }
    // </snippet>

    // <snippet>
    private void OnNestedToggled(object sender, RoutedEventArgs e)
    {
        if (!IsLoaded) // snippet:skip
        { // snippet:skip
            return; // snippet:skip
        } // snippet:skip

        var status = Shaped.GroupDescriptions.OfType<PropertyGroupDescription>().FirstOrDefault(d => d.PropertyName == nameof(ProcessItem.StatusText));
        if (NestedToggle.IsOn && status is null)
        {
            if (Shaped.GroupDescriptions.Count == 0) // snippet:skip
            { // snippet:skip
                GroupToggle.IsOn = true; // snippet:skip
            } // snippet:skip
            Shaped.GroupDescriptions.Add(new PropertyGroupDescription(nameof(ProcessItem.StatusText)));
        }
        else if (!NestedToggle.IsOn && status is not null)
        {
            Shaped.GroupDescriptions.Remove(status);
        }

        ForgetPickedGroup(); // snippet:skip
        SetLastAction(NestedToggle.IsOn ? "Grouped by Category, then by status" : "Grouped by Category");
    }
    // </snippet>

    // A regroup or refresh replaces the view's group objects, so a header picked before it names no group.
    private void ForgetPickedGroup()
    {
        _pickedGroup = null;
        PickedGroupText.Text = "Picked header: none. Click or Tab to a group header to pick it.";
    }

    private void OnTableGotFocus(object sender, RoutedEventArgs e)
    {
        for (var element = e.OriginalSource as DependencyObject; element is not null && element != ProcessTable; element = VisualTreeHelper.GetParent(element))
        {
            if (element is TableViewGroupHeader { Content: TableViewGroupInfo info })
            {
                _pickedGroup = info;
                PickedGroupText.Text = "Picked header: " + DescribeGroup(info.Key, info.Group);
                Announce(PickedGroupText);
                return;
            }
        }
    }

    // <snippet>
    // TableViewGroupInfo.Group is the view's group object: it names this group even when another subgroup has its key.
    private void OnExpandPickedClick(object sender, RoutedEventArgs e) => SetPickedGroupExpanded(true);

    private void OnCollapsePickedClick(object sender, RoutedEventArgs e) => SetPickedGroupExpanded(false);

    private void SetPickedGroupExpanded(bool expand)
    {
        if (_pickedGroup?.Group is not { } group)
        {
            SetLastAction("Pick a group header first"); // snippet:skip
            return;
        }

        if (expand)
        {
            ProcessTable.ExpandGroup(group);
        }
        else
        {
            ProcessTable.CollapseGroup(group);
        }
        SetLastAction((expand ? "ExpandGroup(" : "CollapseGroup(") + DescribeGroup(_pickedGroup.Key, group) + ")");
    }
    // </snippet>

    // <snippet>
    private void OnBringHiddenClick(object sender, RoutedEventArgs e)
    {
        // A process the view shows (it passes the filter) but the table does not: it is under a collapsed group.
        var hidden = Shaped.View.FirstOrDefault(process => ProcessTable.IndexOf(process) < 0);
        if (hidden is null)
        {
            SetLastAction("Every process is shown; collapse a group first");
            return;
        }

        // Expands the item's collapsed groups (raising GroupExpanding for each), then scrolls to its row.
        ProcessTable.StartBringItemIntoView(hidden, new BringIntoViewOptions { VerticalAlignmentRatio = 0.5 });
        ProcessTable.Select(ProcessTable.IndexOf(hidden));
        SetLastAction("StartBringItemIntoView(" + ((ProcessItem)hidden).Name + ")");
    }
    // </snippet>

    private void LogGroupEvent(string kind, object? key, object? group)
    {
        _groupEvents.Insert(0, kind + ": " + DescribeGroup(key, group));
        if (_groupEvents.Count > 6)
        {
            _groupEvents.RemoveAt(_groupEvents.Count - 1);
        }
        GroupEventLogText.Text = "Group events (newest first):\n" + string.Join("\n", _groupEvents);
        Announce(GroupEventLogText);
    }

    // LiveSetting alone is silent: a TextBlock does not raise LiveRegionChanged by itself.
    private static void Announce(TextBlock text)
    {
        FrameworkElementAutomationPeer.FromElement(text)?.RaiseAutomationEvent(AutomationEvents.LiveRegionChanged);
    }

    // Key, level and parent of a group object, found by walking the view's CollectionGroups (two levels at most here).
    private string DescribeGroup(object? key, object? group)
    {
        var groups = Shaped.View.CollectionGroups;
        if (group is null || groups is null)
        {
            return $"'{key}' (no group object)";
        }

        foreach (var top in groups.OfType<ICollectionViewGroup>())
        {
            if (ReferenceEquals(top, group) || ReferenceEquals(top.Group, group))
            {
                return $"'{key}', level 0";
            }
            if (top.Group is ICollectionViewGroup inner && inner.GroupItems.Any(child => ReferenceEquals(child, group)))
            {
                return $"'{key}', level 1, under '{KeyOf(top)}'";
            }
        }
        return $"'{key}' (no longer in the view)";
    }

    private static object? KeyOf(ICollectionViewGroup group) =>
        group.Group is ICustomPropertyProvider provider && provider.GetCustomProperty("Key") is { CanRead: true } property
            ? property.GetValue(group.Group)
            : group.Group;

    private void UpdateValues(ProcessItem process)
    {
        process.CpuPercent = Math.Round(_rng.NextDouble() * (process.Children.Count > 0 ? 12 : 4), 1);
        process.MemoryMB = Math.Round(process.MemoryBaseline * (0.9 + _rng.NextDouble() * 0.2), 1);
    }

    protected override void RefreshReadouts()
    {
        if (Status is null || Shaped is null)
        {
            return;
        }

        Status.Rows = ShownSummary();
        Status.ShapingText = Shaped.GroupDescriptions.Count > 0 ? "Grouped by Category" : "Flat";
        // The header sort is the view's: the CollectionViewSource copies its own rules into the view.
        TrackViewSort();
        var sorts = _sortedView?.SortDescriptions;
        SortStateText.Text = sorts is null || sorts.Count == 0
            ? "(none)"
            : string.Join(", ", sorts.Select(d => string.Format(CultureInfo.CurrentCulture, "{0} {1}", d.PropertyName, d.Direction)));
    }

    // Follows the SortDescriptions of whichever View the CollectionViewSource has now.
    private void TrackViewSort()
    {
        var view = Shaped.View as ICollectionViewShaping;
        if (ReferenceEquals(view, _sortedView))
        {
            return;
        }

        if (_sortedView is not null)
        {
            _sortedView.SortDescriptions.VectorChanged -= OnViewSortChanged;
        }

        _sortedView = view;
        if (view is not null)
        {
            view.SortDescriptions.VectorChanged += OnViewSortChanged;
        }
    }

    private void OnViewSortChanged(IObservableVector<SortDescription> sender, IVectorChangedEventArgs e) => RefreshReadouts();

    private string ShownSummary() =>
        string.Format(CultureInfo.CurrentCulture, "showing {0:N0} of {1:N0} processes", Shaped.View.Count, Processes.Count);
}
