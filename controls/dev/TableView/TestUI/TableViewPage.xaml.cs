// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.ComponentModel;
using System.Linq;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Controls.Tabular;
using Microsoft.UI.Xaml.Data;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Media;
using Facts = Microsoft.UI.Xaml.Tests.MUXControls.TableViewShared.TableViewTestPageFacts;

namespace MUXControlsTestApp
{
    // Data item for the TableView interaction test page. Raises INotifyPropertyChanged so committed
    // edits and source mutations are observable through the control, and exposes a nested value so
    // dotted bindings can be authored in compiled markup.
#if CSWINRT3_0
    [global::WindowsRuntime.Xaml.GeneratedCustomPropertyProvider]
#endif
    public sealed partial class TableViewTestPerson : INotifyPropertyChanged
    {
        private string _name;
        private int _age;
        private string _city;

        public TableViewTestPerson(int id, string name, int age, string city)
        {
            Id = id;
            _name = name;
            _age = age;
            _city = city;
        }

        public int Id { get; }

        // Deliberately NON-MONOTONIC in source order: ((id * 7) % 12) + 1 puts the maximum at source index 5,
        // neither first nor last. A column whose source order already equals its ascending order cannot
        // distinguish the trailing "None" step of a sort cycle from "Ascending", which is what
        // HeaderClicksFollowTheColumnSortCycle has to observe.
        public int Score => Facts.ScoreOf(Id);

        public string Name
        {
            get => _name;
            set
            {
                if (_name != value)
                {
                    _name = value;
                    Raise(nameof(Name));
                }
            }
        }

        public int Age
        {
            get => _age;
            set
            {
                if (_age != value)
                {
                    _age = value;
                    Raise(nameof(Age));
                }
            }
        }

        public string City
        {
            get => _city;
            set
            {
                if (_city != value)
                {
                    _city = value;
                    Raise(nameof(City));
                }
            }
        }

        public event PropertyChangedEventHandler PropertyChanged;

        private void Raise(string propertyName) =>
            PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(propertyName));
    }

    // Data item for the Hierarchy pivot. Flat: the tree comes from ParentBy(Id, ManagerId).
#if CSWINRT3_0
    [global::WindowsRuntime.Xaml.GeneratedCustomPropertyProvider]
#endif
    public sealed partial class HierarchyTestEmployee
    {
        public HierarchyTestEmployee(int id, int? managerId, string name, string dept, int score)
        {
            Id = id;
            ManagerId = managerId;
            Name = name;
            Dept = dept;
            Score = score;
        }

        public int Id { get; }

        public int? ManagerId { get; }

        public string Name { get; set; }

        public string Dept { get; set; }

        public int Score { get; }
    }

    [TopLevelTestPage(Name = "TableView")]
    [AxeScanTestPage(Name = "TableView-Axe")]
    public sealed partial class TableViewPage : TestPage
    {
        private readonly ObservableCollection<TableViewTestPerson> _basicItems = new ObservableCollection<TableViewTestPerson>();
        private readonly ObservableCollection<TableViewTestPerson> _scrollingItems = new ObservableCollection<TableViewTestPerson>();
        private readonly ObservableCollection<TableViewTestPerson> _cellControlsItems = new ObservableCollection<TableViewTestPerson>();
        private readonly ObservableCollection<TableViewTestPerson> _groupedItems = new ObservableCollection<TableViewTestPerson>();
        private TableViewSource _groupedSource;
        private int _addedColumnCount;
        private TableViewRow _disabledRow;
        private object _disabledRowItem;

        public TableViewPage()
        {
            // TableView's default styles live in a separate resource dictionary that the tabular
            // DLL requires to be merged into Application.Resources before any tabular type loads.
            if (!Application.Current.Resources.MergedDictionaries.OfType<TabularControlsResources>().Any())
            {
                Application.Current.Resources.MergedDictionaries.Add(new TabularControlsResources());
            }

            InitializeComponent();

            navigateToTouch.Click += delegate { Frame.NavigateWithoutAnimation(typeof(TableViewTouchPage), 0); };
            navigateToVirtualization.Click += delegate { Frame.NavigateWithoutAnimation(typeof(TableViewVirtualizationPage), 0); };

            for (int i = 0; i < Facts.BasicItemCount; i++)
            {
                _basicItems.Add(new TableViewTestPerson(i, Facts.BasicName(i), Facts.BasicAge(i), Facts.CityOf(i)));
            }

            for (int i = 0; i < Facts.ScrollingItemCount; i++)
            {
                _scrollingItems.Add(new TableViewTestPerson(i, Facts.ScrollingName(i), Facts.ScrollingAge(i), Facts.CityOf(i)));
            }

            for (int i = 0; i < Facts.CellControlsItemCount; i++)
            {
                _cellControlsItems.Add(new TableViewTestPerson(i, Facts.ScrollingName(i), Facts.ScrollingAge(i), Facts.CityOf(i)));
            }

            for (int i = 0; i < Facts.GroupedItemCount; i++)
            {
                _groupedItems.Add(new TableViewTestPerson(i, Facts.GroupedName(i), Facts.GroupedAge(i), Facts.CityOf(i)));
            }

            _groupedSource = TableViewSource.From(_groupedItems)
                .GroupBy(item => ((TableViewTestPerson)item).City);

            var groupedPagingItems = new ObservableCollection<TableViewTestPerson>();
            for (int i = 0; i < Facts.GroupedPagingItemCount; i++)
            {
                groupedPagingItems.Add(new TableViewTestPerson(i, Facts.GroupedPagingName(i), Facts.GroupedAge(i), Facts.GroupedPagingSection(i)));
            }
            GroupedPagingTableView.ItemsSource = TableViewSource.From(groupedPagingItems)
                .GroupBy(item => ((TableViewTestPerson)item).City);

            BasicTableView.ItemsSource = _basicItems;
            ScrollingTableView.ItemsSource = _scrollingItems;
            RtlTableView.ItemsSource = _scrollingItems;
            CellControlsTableView.ItemsSource = _cellControlsItems;
            GroupedTableView.ItemsSource = _groupedSource;

            // Reports the column each edit opens on. Appends rather than overwrites so a test can tell a
            // second F2 that did nothing from one that re-reported the same column.
            BasicTableView.BeginningEdit += OnBasicTableViewBeginningEdit;
            BasicTableView.CellEditEnding += OnBasicTableViewCellEditEnding;
            BasicTableView.GettingFocus += OnBasicTableViewGettingFocus;

            _basicItems[0].PropertyChanged += OnFirstItemPropertyChanged;
            FirstItemNameTextBlock.Text = _basicItems[0].Name;

            ScrollingTableView.LayoutUpdated += OnScrollingTableViewLayoutUpdated;

            HookHierarchyTables();
            HookContextMenuTable();
        }

        private ScrollViewer _scrollingBodyScroller;

        // Resolves PART_BodyScroller lazily. The Scrolling host starts Collapsed, so the TableView's Loaded
        // fires before it is ever measured and therefore before OnApplyTemplate has created the template parts:
        // hooking Loaded reported "<no PART_BodyScroller>" forever. LayoutUpdated fires again once the host is
        // shown and the template is live, and unsubscribes itself the moment the part is found.
        private void OnScrollingTableViewLayoutUpdated(object sender, object e)
        {
            if (_scrollingBodyScroller != null)
            {
                return;
            }

            var scroller = FindDescendantByName<ScrollViewer>(ScrollingTableView, "PART_BodyScroller");
            if (scroller == null)
            {
                return;
            }

            _scrollingBodyScroller = scroller;
            ScrollingTableView.LayoutUpdated -= OnScrollingTableViewLayoutUpdated;

            _scrollingHeaderScroller = FindDescendantByName<ScrollViewer>(ScrollingTableView, "PART_HeaderScroller");
            _scrollingHeaderHost = FindDescendantByName<Panel>(ScrollingTableView, "PART_HeaderHost");

            scroller.ViewChanged += (s, args) => ReportScrollOffsets(scroller);

            // The header band and counter-translation settle only after ViewChanged returns, so refresh on
            // LayoutUpdated too.
            ScrollingTableView.LayoutUpdated += (s, args) => ReportScrollOffsets(_scrollingBodyScroller);

            ReportScrollOffsets(scroller);
        }

        private ScrollViewer _scrollingHeaderScroller;
        private Panel _scrollingHeaderHost;

        // Publishes scroll offsets plus frozen-band geometry that UIA cannot see (the pin is a composition-only
        // Translation). Format:
        //   "H=<h>;V=<v>;HeaderH=<h>;FrozenX=<x>;FrozenT=<tx>;ScrollX=<x>;BodyFrozenX=<x>;BodyFrozenT=<tx>;BodyScrollX=<x>;VH=<vh>;RowH=<rh>"
        // *X is TransformToVisual(ScrollingTableView).X, which already includes Translation; *T is diagnostic only.
        // Frozen*/Scroll* sample the header band, Body* the first row's PART_CellsHost. VH and RowH are in DIPs.
        private void ReportScrollOffsets(ScrollViewer scroller)
        {
            if (scroller == null)
            {
                return;
            }

            Panel bodyCellsHost = FindDescendantByName<Panel>(ScrollingTableView, "PART_CellsHost");
            TableViewRow firstRow = FindDescendant<TableViewRow>(ScrollingTableView);

            string text = string.Format(
                System.Globalization.CultureInfo.InvariantCulture,
                "H={0:F0};V={1:F0};HeaderH={2};FrozenX={3};FrozenT={4};ScrollX={5};BodyFrozenX={6};BodyFrozenT={7};BodyScrollX={8};VH={9:F2};RowH={10}",
                scroller.HorizontalOffset,
                scroller.VerticalOffset,
                _scrollingHeaderScroller == null
                    ? "<none>"
                    : _scrollingHeaderScroller.HorizontalOffset.ToString("F0"),
                FormatCellRenderedLeft(_scrollingHeaderHost, frozen: true),
                FormatCellTranslationX(_scrollingHeaderHost, frozen: true),
                FormatCellRenderedLeft(_scrollingHeaderHost, frozen: false),
                FormatCellRenderedLeft(bodyCellsHost, frozen: true),
                FormatCellTranslationX(bodyCellsHost, frozen: true),
                FormatCellRenderedLeft(bodyCellsHost, frozen: false),
                scroller.ViewportHeight,
                firstRow == null || firstRow.ActualHeight <= 0
                    ? "<none>"
                    : firstRow.ActualHeight.ToString("F2", System.Globalization.CultureInfo.InvariantCulture));

            // Write only on change: LayoutUpdated also drives this, so an unconditional write would loop layout.
            if (ScrollOffsetTextBlock.Text != text)
            {
                ScrollOffsetTextBlock.Text = text;
            }
        }

        // Cells carry their TableViewColumn in Tag, the same key the product's frozen layout uses.
        private static FrameworkElement FindCell(Panel cellsHost, bool frozen)
        {
            if (cellsHost == null)
            {
                return null;
            }

            foreach (UIElement child in cellsHost.Children)
            {
                if (child is FrameworkElement element &&
                    element.Tag is TableViewColumn column &&
                    (column.FrozenEdge == TableViewFrozenEdge.Leading) == frozen)
                {
                    return element;
                }
            }

            return null;
        }

        // Already includes the scroller offset and the cell's Translation; add nothing to it.
        private string FormatCellRenderedLeft(Panel cellsHost, bool frozen)
        {
            var cell = FindCell(cellsHost, frozen);
            if (cell == null)
            {
                return "<none>";
            }

            return cell.TransformToVisual(ScrollingTableView)
                       .TransformPoint(new Windows.Foundation.Point(0, 0))
                       .X
                       .ToString("F2", System.Globalization.CultureInfo.InvariantCulture);
        }

        // Diagnostic only: the counter-translation the product wrote. Never summed into the rendered x.
        private static string FormatCellTranslationX(Panel cellsHost, bool frozen)
        {
            var cell = FindCell(cellsHost, frozen);
            return cell == null ? "<none>" : cell.Translation.X.ToString("F0");
        }

        private static T FindDescendantByName<T>(DependencyObject root, string name) where T : FrameworkElement
        {
            int count = VisualTreeHelper.GetChildrenCount(root);
            for (int i = 0; i < count; i++)
            {
                var child = VisualTreeHelper.GetChild(root, i);
                if (child is T typed && typed.Name == name)
                {
                    return typed;
                }

                var found = FindDescendantByName<T>(child, name);
                if (found != null)
                {
                    return found;
                }
            }

            return null;
        }

        private void OnFirstItemPropertyChanged(object sender, PropertyChangedEventArgs e)
        {
            FirstItemNameTextBlock.Text = _basicItems[0].Name;
        }

        private void OnBasicTableViewCellEditEnding(TableView sender, TableViewCellEditEndingEventArgs args)
        {
            EditEndReportTextBlock.Text += args.EditAction + ";";
            if (VetoCommitCheckBox.IsChecked == true && args.EditAction == TableViewEditAction.Commit)
            {
                args.Cancel = true;
            }

            if (SortOnCommitCheckBox.IsChecked == true && args.EditAction == TableViewEditAction.Commit)
            {
                // Raised while the edit is closing, so the control replays the sort once the commit completes.
                TableViewColumn age = BasicTableView.Columns.FirstOrDefault(column => (column.Header as string) == "Age");
                if (age != null)
                {
                    BasicTableView.SortByColumn(age, SortDirection.Descending);
                }
            }

            if (FocusHeaderInCommitCheckBox.IsChecked == true && args.EditAction == TableViewEditAction.Commit)
            {
                FindDescendant<TableViewColumnHeader>(BasicTableView)?.Focus(FocusState.Programmatic);
            }

            if (HideAgeInCommitCheckBox.IsChecked == true && args.EditAction == TableViewEditAction.Commit)
            {
                AgeColumn.Visibility = Visibility.Collapsed;
            }

            if (DisableSecondRowInCommitCheckBox.IsChecked == true && args.EditAction == TableViewEditAction.Commit)
            {
                TableViewRow row = FindRowForItem(BasicTableView, _basicItems[1]);
                if (row != null)
                {
                    ReenableDisabledRow();
                    _disabledRow = row;
                    _disabledRowItem = row.DataContext;
                    row.DataContextChanged += OnDisabledRowDataContextChanged;
                    row.IsEnabled = false;
                }
            }
        }

        private void OnBasicTableViewGettingFocus(UIElement sender, GettingFocusEventArgs args)
        {
            if (RedirectSecondRowFocusCheckBox.IsChecked != true)
            {
                return;
            }

            for (DependencyObject node = args.NewFocusedElement; node != null; node = VisualTreeHelper.GetParent(node))
            {
                if (node is TableViewRow row)
                {
                    if (object.Equals(row.DataContext, _basicItems[1]) &&
                        FindDescendant<TableViewColumnHeader>(BasicTableView) is TableViewColumnHeader header)
                    {
                        args.TrySetNewFocusedElement(header);
                    }
                    return;
                }
            }
        }

        private void OnHideAgeInCommitUnchecked(object sender, RoutedEventArgs e)
        {
            AgeColumn.Visibility = Visibility.Visible;
        }

        private void OnDisableSecondRowInCommitUnchecked(object sender, RoutedEventArgs e)
        {
            ReenableDisabledRow();
        }

        private static TableViewRow FindRowForItem(DependencyObject root, object item)
        {
            if (root is TableViewRow row && object.Equals(row.DataContext, item))
            {
                return row;
            }

            int count = VisualTreeHelper.GetChildrenCount(root);
            for (int i = 0; i < count; i++)
            {
                TableViewRow found = FindRowForItem(VisualTreeHelper.GetChild(root, i), item);
                if (found != null)
                {
                    return found;
                }
            }

            return null;
        }

        // Reports the editor an edit opened, by an in-process visual-tree walk. Posted at Low priority: the
        // editor does not exist yet while BeginningEdit runs, and focus moves into it after layout.
        // A cell's display visual is a TextBlock, so the only TextBox under the table is the open editor.
        private void ProbeEditor()
        {
            var editor = FindDescendant<TextBox>(BasicTableView);
            if (editor == null)
            {
                EditorProbeTextBlock.Text += "no-editor;";
                return;
            }

            string automationName = AutomationProperties.GetName(editor);
            EditorProbeTextBlock.Text +=
                editor.GetType().Name + "|" +
                (string.IsNullOrEmpty(automationName) ? "-" : automationName) + "|" +
                editor.Text + "|focus=" +
                IsSelfOrDescendant(editor, FocusManager.GetFocusedElement(XamlRoot) as DependencyObject) + "|" +
                ProbeEditorAlignment(editor) + ";";
        }

        // Text line bounds of the edited column's display cell, captured before the editor replaces it.
        private Windows.Foundation.Rect? _displayLine;

        private void CaptureDisplayLine(object item, TableViewColumn column)
        {
            _displayLine = null;
            var header = FindBasicHeaderCell(column);
            if (header == null)
            {
                return;
            }

            var columnBounds = BoundsInTable(header);
            var display = FindDescendants<TextBlock>(BasicTableView).FirstOrDefault(t =>
            {
                var bounds = BoundsInTable(t);
                double centre = bounds.Left + (bounds.Width / 2);
                return ReferenceEquals(t.DataContext, item) && centre >= columnBounds.Left && centre <= columnBounds.Right;
            });
            if (display != null)
            {
                var line = display.ContentStart.GetCharacterRect(Microsoft.UI.Xaml.Documents.LogicalDirection.Forward);
                line.Union(display.ContentEnd.GetCharacterRect(Microsoft.UI.Xaml.Documents.LogicalDirection.Backward));
                _displayLine = display.TransformToVisual(BasicTableView).TransformBounds(line);
            }
        }

        private Windows.Foundation.Rect BoundsInTable(FrameworkElement element) =>
            element.TransformToVisual(BasicTableView).TransformBounds(new Windows.Foundation.Rect(0, 0, (float)element.ActualWidth, (float)element.ActualHeight));

        // "align=dx:<start-edge delta>,dy:<top delta, or line-bottom delta when the line heights differ>,lines:<display>/<editor>".
        private string ProbeEditorAlignment(TextBox editor)
        {
            if (_displayLine == null)
            {
                return "align=no-display-text";
            }
            // GetRectFromCharacterIndex throws for empty text.
            if (string.IsNullOrEmpty(editor.Text))
            {
                return "align=empty-editor";
            }

            // Flush the SizeChanged padding pass.
            editor.UpdateLayout();
            var d = _displayLine.Value;
            var contentElement = FindDescendants<ScrollViewer>(editor).FirstOrDefault(s => s.Name == "ContentElement");
            if (!(contentElement?.Content is FrameworkElement textView))
            {
                return "align=no-text-view";
            }
            var e = textView.TransformToVisual(BasicTableView).TransformBounds(EditorLineRect(editor, textView));
            // Both rects are in the table's own coordinates, which are mirrored under RTL, so Left is the line's start edge.
            double dx = e.Left - d.Left;
            double dy = Math.Abs(e.Height - d.Height) <= 0.5 ? e.Top - d.Top : e.Bottom - d.Bottom;
            return string.Format(System.Globalization.CultureInfo.InvariantCulture,
                "align=dx:{0:0.##},dy:{1:0.##},lines:{2:0.##}/{3:0.##}", dx, dy, d.Height, e.Height);
        }

        // The editor's text line in its text view's coordinates. GetRectFromCharacterIndex is relative to the text
        // view and leaves out an RTL line's right alignment, so under RTL the line is placed against the text view's
        // start (right) edge: the RTL check compares the text view's start edge, not the glyphs.
        internal static Windows.Foundation.Rect EditorLineRect(TextBox editor, FrameworkElement textView)
        {
            var first = editor.GetRectFromCharacterIndex(0, false);
            var last = editor.GetRectFromCharacterIndex(Math.Max(0, editor.Text.Length - 1), true);
            double width = Math.Max(0, last.Right - first.Left);
            double left = editor.FlowDirection == FlowDirection.RightToLeft ? textView.ActualWidth - width : first.Left;
            return new Windows.Foundation.Rect((float)left, first.Top, (float)width, first.Height);
        }

        private void OnToggleBasicFlowDirectionClick(object sender, RoutedEventArgs e)
        {
            BasicTableView.FlowDirection = BasicTableView.FlowDirection == FlowDirection.RightToLeft
                ? FlowDirection.LeftToRight : FlowDirection.RightToLeft;
        }

        private void OnToggleScrollingFlowDirectionClick(object sender, RoutedEventArgs e)
        {
            ScrollingTableView.FlowDirection = ScrollingTableView.FlowDirection == FlowDirection.RightToLeft
                ? FlowDirection.LeftToRight : FlowDirection.RightToLeft;
        }

        private static bool IsSelfOrDescendant(DependencyObject root, DependencyObject candidate)
        {
            while (candidate != null)
            {
                if (ReferenceEquals(candidate, root))
                {
                    return true;
                }

                candidate = VisualTreeHelper.GetParent(candidate);
            }

            return false;
        }

        private void OnBasicTableViewBeginningEdit(TableView sender, TableViewBeginningEditEventArgs args)
        {
            EditColumnReportTextBlock.Text += (args.Column?.Header?.ToString() ?? "null") + ";";
            CaptureDisplayLine(args.Item, args.Column);
            DispatcherQueue.TryEnqueue(Microsoft.UI.Dispatching.DispatcherQueuePriority.Low, ProbeEditor);
        }

        // Hooks the first realized row's CommonStates group and logs every transition. Walking the visual
        // tree in-process is safe; it creates no automation peers and so does not trip finding #13.
        private void OnHookRowStatesClick(object sender, RoutedEventArgs e)
        {
            RowStateLogTextBlock.Text = string.Empty;

            var row = FindDescendant<TableViewRow>(BasicTableView);
            if (row == null)
            {
                RowStateLogTextBlock.Text = "no-row";
                return;
            }

            // CommonStates lives on the row template's root element, not on the row itself.
            var templateRoot = VisualTreeHelper.GetChildrenCount(row) > 0
                ? VisualTreeHelper.GetChild(row, 0) as FrameworkElement
                : null;
            if (templateRoot == null)
            {
                RowStateLogTextBlock.Text = "no-template-root";
                return;
            }

            foreach (var group in VisualStateManager.GetVisualStateGroups(templateRoot))
            {
                if (group.Name != "CommonStates")
                {
                    continue;
                }

                group.CurrentStateChanged -= OnRowVisualStateChanged;
                group.CurrentStateChanged += OnRowVisualStateChanged;
                RowStateLogTextBlock.Text = "hooked;";
                return;
            }

            RowStateLogTextBlock.Text = "no-common-states";
        }

        private void OnRowVisualStateChanged(object sender, VisualStateChangedEventArgs e)
        {
            RowStateLogTextBlock.Text += (e.NewState?.Name ?? "null") + ";";
        }

        // Hooks every realized group header's ToggleRequested, and the FIRST header's CommonStates group.
        // Same in-process visual-tree walk as OnHookRowStatesClick: it creates no automation peers, so it does
        // not trip finding #13.
        private void OnHookGroupHeadersClick(object sender, RoutedEventArgs e)
        {
            GroupHeaderStateLogTextBlock.Text = string.Empty;
            GroupToggleReportTextBlock.Text = string.Empty;

            var headers = new List<TableViewGroupHeader>();
            CollectDescendants(GroupedTableView, headers);
            if (headers.Count == 0)
            {
                GroupHeaderStateLogTextBlock.Text = "no-header";
                GroupToggleReportTextBlock.Text = "no-header";
                return;
            }

            foreach (var header in headers)
            {
                header.ToggleRequested -= OnGroupHeaderToggleRequested;
                header.ToggleRequested += OnGroupHeaderToggleRequested;
            }
            GroupToggleReportTextBlock.Text = "hooked;";

            var first = headers[0];
            var templateRoot = VisualTreeHelper.GetChildrenCount(first) > 0
                ? VisualTreeHelper.GetChild(first, 0) as FrameworkElement
                : null;
            if (templateRoot == null)
            {
                GroupHeaderStateLogTextBlock.Text = "no-template-root";
                return;
            }

            foreach (var group in VisualStateManager.GetVisualStateGroups(templateRoot))
            {
                if (group.Name != "CommonStates")
                {
                    continue;
                }

                group.CurrentStateChanged -= OnGroupHeaderVisualStateChanged;
                group.CurrentStateChanged += OnGroupHeaderVisualStateChanged;
                GroupHeaderStateLogTextBlock.Text = "hooked;";
                return;
            }

            GroupHeaderStateLogTextBlock.Text = "no-common-states";
        }

        private void OnGroupHeaderVisualStateChanged(object sender, VisualStateChangedEventArgs e)
        {
            GroupHeaderStateLogTextBlock.Text += (e.NewState?.Name ?? "null") + ";";
        }

        // One entry per raise, "<key>|<key>;". The key is read on entry, then the handler MUTATES the header
        // and reads the key again: TableView.idl:350-355 says the key rides on the args precisely so a
        // re-entrant handler still sees the key that was actually activated, and that is only observable if
        // the handler does re-enter.
        private void OnGroupHeaderToggleRequested(TableViewGroupHeader sender, TableViewGroupHeaderToggleRequestedEventArgs args)
        {
            GroupToggleReportTextBlock.Text += (args.GroupKey?.ToString() ?? "null") + "|";
            sender.IsExpanded = !sender.IsExpanded;
            GroupToggleReportTextBlock.Text += (args.GroupKey?.ToString() ?? "null") + ";";
        }

        private static void CollectDescendants<T>(DependencyObject root, List<T> results) where T : class
        {
            int count = VisualTreeHelper.GetChildrenCount(root);
            for (int i = 0; i < count; i++)
            {
                var child = VisualTreeHelper.GetChild(root, i);
                if (child is T match)
                {
                    results.Add(match);
                }

                CollectDescendants(child, results);
            }
        }

        private static T FindDescendant<T>(DependencyObject root) where T : class
        {
            int count = VisualTreeHelper.GetChildrenCount(root);
            for (int i = 0; i < count; i++)
            {
                var child = VisualTreeHelper.GetChild(root, i);
                if (child is T match)
                {
                    return match;
                }

                var nested = FindDescendant<T>(child);
                if (nested != null)
                {
                    return nested;
                }
            }

            return null;
        }

        // ---------- Hierarchy pivot ----------

        private TableViewSource _hierarchySource;
        private TableViewSource _hierarchyRtlSource;
        private int _hierarchyBeginningEditCount;
        private bool _hierarchyRefreshQueued;

        private static TableViewSource CreateHierarchySource()
        {
            var items = new ObservableCollection<HierarchyTestEmployee>();
            for (int i = 0; i < Facts.HierarchyIds.Length; i++)
            {
                items.Add(new HierarchyTestEmployee(
                    Facts.HierarchyIds[i],
                    Facts.HierarchyManagerIds[i],
                    Facts.HierarchyNames[i],
                    Facts.HierarchyDepts[i],
                    Facts.HierarchyScores[i]));
            }

            return TableViewSource.From(items).ParentBy(
                new TableViewKeySelector(item => ((HierarchyTestEmployee)item).Id),
                new TableViewKeySelector(item => ((HierarchyTestEmployee)item).ManagerId));
        }

        private void HookHierarchyTables()
        {
            HierarchyTable.BeginningEdit += (s, args) =>
            {
                _hierarchyBeginningEditCount++;
                QueueHierarchyReadoutRefresh();
            };
            HierarchyTable.CellEditEnding += (s, args) => QueueHierarchyReadoutRefresh();
            HierarchyTable.SelectionChanged += (s, args) => QueueHierarchyReadoutRefresh();

            // Expansion changes re-project rows, which always re-lays out the table.
            HierarchyTable.LayoutUpdated += (s, args) => RefreshHierarchyReadout();
            HierarchyRtlTable.LayoutUpdated += (s, args) => RefreshHierarchyReadout();

            ResetHierarchy();
        }

        // A fresh source per table: every test starts from the same all-collapsed, unshaped, unselected state.
        private void ResetHierarchy()
        {
            if (HierarchyTable.IsEditing)
            {
                HierarchyTable.CancelEdit();
            }

            _hierarchySource = CreateHierarchySource();
            _hierarchyRtlSource = CreateHierarchySource();
            HierarchyTable.ItemsSource = _hierarchySource;
            HierarchyRtlTable.ItemsSource = _hierarchyRtlSource;
            if (HierarchyTable.IsLoaded)
            {
                HierarchyTable.DeselectAll();
                HierarchyRtlTable.DeselectAll();
            }

            _hierarchyBeginningEditCount = 0;
            QueueHierarchyReadoutRefresh();
        }

        private void OnResetHierarchyClick(object sender, RoutedEventArgs e) => ResetHierarchy();

        // Low priority so the readout describes the settled state, after focus and layout have moved.
        private void QueueHierarchyReadoutRefresh()
        {
            if (_hierarchyRefreshQueued)
            {
                return;
            }

            _hierarchyRefreshQueued = true;
            DispatcherQueue.TryEnqueue(Microsoft.UI.Dispatching.DispatcherQueuePriority.Low, () =>
            {
                _hierarchyRefreshQueued = false;
                RefreshHierarchyReadout();
            });
        }

        // Assigns only on change: the assignment re-lays out the TextBox, which raises LayoutUpdated again.
        private void RefreshHierarchyReadout()
        {
            if (HierarchyReadout == null || HierarchyTable == null || HierarchyRtlTable == null)
            {
                return;
            }

            var selected = HierarchyTable.SelectedItem as HierarchyTestEmployee;
            string text =
                Facts.TreeField + "=" + ProjectionLabel(HierarchyTable) + ";" +
                Facts.RtlTreeField + "=" + ProjectionLabel(HierarchyRtlTable) + ";" +
                Facts.SelectedField + "=" + (selected == null ? Facts.NoneValue : selected.Name) + ";" +
                Facts.BeginningEditField + "=" + _hierarchyBeginningEditCount + ";" +
                Facts.EditingField + "=" + HierarchyTable.IsEditing;

            if (HierarchyReadout.Text != text)
            {
                HierarchyReadout.Text = text;
            }
        }

        // Realized elements in projection order. The fixture is small enough that every row is realized.
        private static string ProjectionLabel(TableView table)
        {
            var repeater = FindDescendantByName<ItemsRepeater>(table, "PART_RowsRepeater");
            if (repeater == null)
            {
                return string.Empty;
            }

            var entries = new SortedDictionary<int, string>();
            int count = VisualTreeHelper.GetChildrenCount(repeater);
            for (int i = 0; i < count; i++)
            {
                var element = VisualTreeHelper.GetChild(repeater, i) as UIElement;
                if (element == null)
                {
                    continue;
                }

                int index = repeater.GetElementIndex(element);
                if (index < 0)
                {
                    continue;
                }

                entries[index] = DescribeProjectedElement(element);
            }

            return string.Join(" ", entries.Values);
        }

        private static string DescribeProjectedElement(UIElement element)
        {
            var row = element as TableViewRow;
            if (row != null)
            {
                var employee = row.DataContext as HierarchyTestEmployee;
                string mark = row.IsExpandable ? (row.IsExpanded ? "-" : "+") : string.Empty;
                return (employee == null ? "?" : employee.Name) + row.Level + mark;
            }

            var header = element as TableViewGroupHeader ?? FindDescendant<TableViewGroupHeader>(element);
            var info = header == null ? null : header.Content as TableViewGroupInfo;
            return "[" + (info == null || info.Key == null ? "?" : info.Key.ToString()) + "]";
        }

        // ---- Context menus ----

        private readonly ObservableCollection<TableViewTestPerson> _contextMenuItems = new ObservableCollection<TableViewTestPerson>();
        private string _contextMenuLast = Facts.NoneValue;
        private bool _contextMenuOpen;
        private int _contextMenuOpens;
        private string _contextMenuItem = Facts.NoneValue;
        private string _contextMenuTarget = Facts.NoneValue;
        private string _contextMenuFocus = Facts.NoneValue;
        private bool _cancelEditorMenuCloseOnce;
        private bool _editorMenuOpen;
        private int _editorMenuClosings;

        private void HookContextMenuTable()
        {
            for (int i = 0; i < Facts.ContextMenuItemCount; i++)
            {
                _contextMenuItems.Add(new TableViewTestPerson(i, Facts.ContextMenuName(i), Facts.BasicAge(i), Facts.CityOf(i)));
            }

            ContextMenuTable.ItemsSource = _contextMenuItems;
            ContextMenuTable.SelectionChanged += (s, args) => RefreshContextMenuReadout();

            // IsEditing flips after these events return, so refresh once they have.
            ContextMenuTable.BeginningEdit += (s, args) => DispatcherQueue.TryEnqueue(() =>
            {
                if (_cancelEditorMenuCloseOnce)
                {
                    ConfigureEditorMenuWithCancelledClose();
                    _cancelEditorMenuCloseOnce = false;
                }
                RefreshContextMenuReadout();
            });
            ContextMenuTable.CellEditEnding += (s, args) => DispatcherQueue.TryEnqueue(RefreshContextMenuReadout);

            foreach (string key in new[] { Facts.CellMenu, Facts.HeaderMenu, Facts.TemplateMenu, Facts.RowMenu, Facts.RowTemplateMenu, Facts.TableMenu })
            {
                var menu = (FlyoutBase)ContextMenuTableHost.Resources[key];
                menu.Opening += (s, args) => OnContextMenuOpening(key, (FlyoutBase)s);
                menu.Closed += (s, args) =>
                {
                    _contextMenuOpen = false;
                    RefreshContextMenuReadout();
                };
            }

            RefreshContextMenuReadout();
        }

        private void OnContextMenuTemplateLoaded(object sender, RoutedEventArgs e)
        {
            // Application content must not masquerade as a cell wrapper by tagging another column.
            ((FrameworkElement)sender).Tag = ContextMenuTable.Columns[Facts.ContextMenuNameColumn];
        }

        // TableView moves focus before Opening; the menu takes focus right after.
        private void OnContextMenuOpening(string key, FlyoutBase menu)
        {
            _contextMenuLast = key;
            _contextMenuOpen = true;
            _contextMenuOpens++;

            FrameworkElement target = menu.Target;
            var person = target?.DataContext as TableViewTestPerson;
            _contextMenuItem = person == null ? Facts.NoneValue : person.Name;
            _contextMenuTarget = target == null ? Facts.NoneValue : target.GetType().Name;
            _contextMenuFocus = DescribeContextMenuFocus();

            RefreshContextMenuReadout();
        }

        private void OnResetContextMenuClick(object sender, RoutedEventArgs e)
        {
            if (ContextMenuTable.IsEditing)
            {
                ContextMenuTable.CancelEdit();
            }

            if (ContextMenuTable.IsLoaded)
            {
                ContextMenuTable.DeselectAll();
            }

            // An edit test may have committed a new name; later tests expect the seeded ones.
            for (int i = 0; i < _contextMenuItems.Count; i++)
            {
                _contextMenuItems[i].Name = Facts.ContextMenuName(i);
            }

            if (!ReferenceEquals(ContextMenuTable.ItemsSource, _contextMenuItems))
            {
                ContextMenuTable.ItemsSource = _contextMenuItems;
            }
            ContextMenuTable.FlowDirection = FlowDirection.LeftToRight;
            SetRowTemplateMenu(null);

            _contextMenuLast = Facts.NoneValue;
            _contextMenuOpen = false;
            _contextMenuOpens = 0;
            _contextMenuItem = Facts.NoneValue;
            _contextMenuTarget = Facts.NoneValue;
            _contextMenuFocus = Facts.NoneValue;
            _cancelEditorMenuCloseOnce = false;
            _editorMenuOpen = false;
            _editorMenuClosings = 0;
            RefreshContextMenuReadout();
        }

        private void OnCancelEditorMenuCloseClick(object sender, RoutedEventArgs e) => _cancelEditorMenuCloseOnce = true;

        private void ConfigureEditorMenuWithCancelledClose()
        {
            var editor = FindDescendant<TextBox>(ContextMenuTable);
            if (editor == null)
            {
                throw new InvalidOperationException("The context-menu test requires an active text editor.");
            }

            var flyout = new CommandBarFlyout { AlwaysExpanded = true, AreOpenCloseAnimationsEnabled = false };
            flyout.SecondaryCommands.Add(new AppBarButton { Label = "Keep editing" });
            flyout.Opened += (s, args) =>
            {
                _editorMenuOpen = true;
                RefreshContextMenuReadout();
            };
            flyout.Closing += (s, args) =>
            {
                _editorMenuClosings++;
                if (_editorMenuClosings == 1)
                {
                    args.Cancel = true;
                }
                RefreshContextMenuReadout();
            };
            flyout.Closed += (s, args) =>
            {
                _editorMenuOpen = false;
                RefreshContextMenuReadout();
            };
            editor.ContextFlyout = flyout;
        }

        // Groups ContextMenuTable by City; Reset ungroups it.
        private void OnGroupContextMenuTableClick(object sender, RoutedEventArgs e)
        {
            ContextMenuTable.ItemsSource = TableViewSource.From(_contextMenuItems)
                .GroupBy(item => ((TableViewTestPerson)item).City);
        }

        // Mirrors ContextMenuTable; Reset restores left to right.
        private void OnMirrorContextMenuTableClick(object sender, RoutedEventArgs e)
        {
            ContextMenuTable.FlowDirection = FlowDirection.RightToLeft;
        }

        // Puts RowTemplateMenu on the template root of every realized row; Reset removes it.
        private void OnAttachRowTemplateMenuClick(object sender, RoutedEventArgs e)
        {
            SetRowTemplateMenu((FlyoutBase)ContextMenuTableHost.Resources[Facts.RowTemplateMenu]);
        }

        private void SetRowTemplateMenu(FlyoutBase menu)
        {
            foreach (var row in FindDescendants<TableViewRow>(ContextMenuTable))
            {
                if (VisualTreeHelper.GetChildrenCount(row) > 0 && VisualTreeHelper.GetChild(row, 0) is UIElement templateRoot)
                {
                    templateRoot.ContextFlyout = menu;
                }
            }
        }

        private void RefreshContextMenuReadout()
        {
            if (ContextMenuReadout == null || ContextMenuTable == null)
            {
                return;
            }

            var selected = ContextMenuTable.SelectedItem as TableViewTestPerson;
            string text =
                Facts.MenuField + "=" + _contextMenuLast + ";" +
                Facts.OpenField + "=" + _contextMenuOpen + ";" +
                Facts.OpensField + "=" + _contextMenuOpens + ";" +
                Facts.ItemField + "=" + _contextMenuItem + ";" +
                Facts.TargetField + "=" + _contextMenuTarget + ";" +
                Facts.FocusField + "=" + _contextMenuFocus + ";" +
                Facts.EditorMenuOpenField + "=" + _editorMenuOpen + ";" +
                Facts.EditorMenuClosingsField + "=" + _editorMenuClosings + ";" +
                Facts.EditingField + "=" + ContextMenuTable.IsEditing + ";" +
                Facts.SelectedField + "=" + (selected == null ? Facts.NoneValue : selected.Name);

            if (ContextMenuReadout.Text != text)
            {
                ContextMenuReadout.Text = text;
            }
        }

        // cell:<item>/<visible column index>, row:<item>, group:<key>, header:<text>, or the focused element's type name.
        private string DescribeContextMenuFocus()
        {
            var focused = XamlRoot == null ? null : FocusManager.GetFocusedElement(XamlRoot) as DependencyObject;
            if (focused == null)
            {
                return Facts.NoneValue;
            }

            for (DependencyObject node = focused; node != null; node = VisualTreeHelper.GetParent(node))
            {
                if (node is TableViewRow row)
                {
                    var person = row.DataContext as TableViewTestPerson;
                    string name = person == null ? "?" : person.Name;
                    if (focused == row)
                    {
                        return "row:" + name;
                    }

                    var cellsHost = FindDescendant<TableViewCellsPanel>(row);
                    int index = cellsHost == null ? -1 : IndexOfChildContaining(cellsHost, focused);
                    return "cell:" + name + "/" + index;
                }

                if (node is TableViewGroupHeader groupHeader)
                {
                    var info = groupHeader.Content as TableViewGroupInfo;
                    return "group:" + (info == null || info.Key == null ? "?" : info.Key.ToString());
                }

                if (node is FrameworkElement element && element.Name == "PART_HeaderHost")
                {
                    var peer = focused is UIElement focusedElement
                        ? FrameworkElementAutomationPeer.FromElement(focusedElement)
                        : null;
                    return "header:" + (peer == null ? "?" : peer.GetName());
                }

                if (node == ContextMenuTable)
                {
                    break;
                }
            }

            return focused.GetType().Name;
        }

        // Index of the panel child that is, or contains, element; -1 if none.
        private static int IndexOfChildContaining(Panel panel, DependencyObject element)
        {
            for (int i = 0; i < panel.Children.Count; i++)
            {
                for (DependencyObject node = element; node != null; node = VisualTreeHelper.GetParent(node))
                {
                    if (node == panel.Children[i])
                    {
                        return i;
                    }
                    if (node == panel)
                    {
                        break;
                    }
                }
            }
            return -1;
        }

        // Unloads the Basic table from the tree shortly after the click, then restores it. The delay
        // exists so a test can start a pointer drag and have the unload land mid-gesture, which a
        // direct click cannot do while the control holds pointer capture.
        private void OnDelayedUnloadClick(object sender, RoutedEventArgs e)
        {
            RunAfterDelay(() =>
            {
                BasicTableHost.Children.Remove(BasicTableView);
                StatusTextBlock.Text = "Unloaded";
                RunAfterDelay(() =>
                {
                    BasicTableHost.Children.Add(BasicTableView);
                    StatusTextBlock.Text = "Reloaded";
                });
            });
        }

        private static void RunAfterDelay(Action action)
        {
            var timer = new DispatcherTimer { Interval = TimeSpan.FromSeconds(1.5) };
            timer.Tick += (s, args) =>
            {
                timer.Stop();
                action();
            };
            timer.Start();
        }

        private void OnDelayedGripperCaptureLossClick(object sender, RoutedEventArgs e)
        {
            RunAfterDelay(() =>
            {
                foreach (var gripper in FindDescendants<Microsoft.UI.Private.Controls.ResizeGripper>(BasicTableView))
                {
                    gripper.ReleasePointerCaptures();
                }
                StatusTextBlock.Text = "Gripper capture released";
            });
        }

        private void OnDelayedDisableClick(object sender, RoutedEventArgs e)
        {
            RunAfterDelay(() =>
            {
                BasicTableView.IsEnabled = false;
                StatusTextBlock.Text = "Disabled";
                RunAfterDelay(() =>
                {
                    BasicTableView.IsEnabled = true;
                    StatusTextBlock.Text = "Enabled";
                });
            });
        }

        private TableViewColumnHeader FindBasicHeaderCell(TableViewColumn column)
        {
            return FindDescendants<TableViewColumnHeader>(BasicTableView).FirstOrDefault(header => header.Tag == column);
        }

        private static void PinColumn(TableViewColumn column)
        {
            column.MinWidth = column.ActualWidth;
            column.MaxWidth = column.ActualWidth;
        }

        // The ToolTip's DataContext is cleared while ToolTipService unregisters it.
        private void OnPinNameOnHeaderToolTipDetachClick(object sender, RoutedEventArgs e)
        {
            var nameColumn = BasicTableView.Columns[0];
            var headerCell = FindBasicHeaderCell(nameColumn);
            var toolTip = headerCell == null ? null : ToolTipService.GetToolTip(headerCell) as ToolTip;
            if (toolTip == null)
            {
                StatusTextBlock.Text = "No Name header tooltip";
                return;
            }

            toolTip.DataContext = "HeaderToolTipProbe";
            void OnDataContextChanged(FrameworkElement s, DataContextChangedEventArgs args)
            {
                if (args.NewValue == null)
                {
                    toolTip.DataContextChanged -= OnDataContextChanged;
                    try
                    {
                        PinColumn(nameColumn);
                        StatusTextBlock.Text = "Pinned while detaching";
                    }
                    catch (global::System.Exception ex)
                    {
                        StatusTextBlock.Text = "Pin failed while detaching: " + ex.Message;
                    }
                }
            }
            toolTip.DataContextChanged += OnDataContextChanged;
            StatusTextBlock.Text = "Detach pin armed";
        }

        private ToolTip _rebuildProbeToolTip;

        // First invoke caches the Name header's ToolTip (before the gripper detaches it); the second pins the
        // column, and the ToolTip takes its header's DataContext when TableView attaches it again.
        private void OnPinNameRebuildOnHeaderToolTipAttachClick(object sender, RoutedEventArgs e)
        {
            var nameColumn = BasicTableView.Columns[0];
            var headerCell = FindBasicHeaderCell(nameColumn);
            if (headerCell == null)
            {
                StatusTextBlock.Text = "No Name header";
                return;
            }

            if (_rebuildProbeToolTip == null)
            {
                _rebuildProbeToolTip = ToolTipService.GetToolTip(headerCell) as ToolTip;
                headerCell.DataContext = "HeaderToolTipProbe";
                StatusTextBlock.Text = _rebuildProbeToolTip == null ? "No Name header tooltip" : "Rebuild probe ready";
                return;
            }

            if (ToolTipService.GetToolTip(headerCell) != null)
            {
                StatusTextBlock.Text = "Name header tooltip not suppressed";
                return;
            }

            var toolTip = _rebuildProbeToolTip;
            void OnDataContextChanged(FrameworkElement s, DataContextChangedEventArgs args)
            {
                if (args.NewValue != null)
                {
                    toolTip.DataContextChanged -= OnDataContextChanged;
                    BasicTableView.Columns.Clear();
                    BasicTableView.Density = BasicTableView.Density == TableViewDensity.Compact
                        ? TableViewDensity.Standard : TableViewDensity.Compact;
                }
            }
            toolTip.DataContextChanged += OnDataContextChanged;
            try
            {
                PinColumn(nameColumn);
                StatusTextBlock.Text = "Pinned; columns=" + BasicTableView.Columns.Count;
            }
            catch (global::System.Exception ex)
            {
                StatusTextBlock.Text = "Pin failed: " + ex.Message;
            }
        }

        private static IEnumerable<T> FindDescendants<T>(DependencyObject root) where T : DependencyObject
        {
            int count = VisualTreeHelper.GetChildrenCount(root);
            for (int i = 0; i < count; i++)
            {
                var child = VisualTreeHelper.GetChild(root, i);
                if (child is T typed)
                {
                    yield return typed;
                }

                foreach (var nested in FindDescendants<T>(child))
                {
                    yield return nested;
                }
            }
        }

        private void OnIsReadOnlyToggled(object sender, RoutedEventArgs e)
        {
            BasicTableView.IsReadOnly = ((CheckBox)sender).IsChecked == true;
            RtlTableView.IsReadOnly = BasicTableView.IsReadOnly;
            ContextMenuTable.IsReadOnly = BasicTableView.IsReadOnly;
            ScrollingTableView.IsReadOnly = BasicTableView.IsReadOnly;
        }

        private void OnAllowGroupedEditingToggled(object sender, RoutedEventArgs e)
        {
            GroupedTableView.IsReadOnly = ((CheckBox)sender).IsChecked != true;
        }

        private void OnHideScoreColumnToggled(object sender, RoutedEventArgs e)
        {
            ScoreColumn.Visibility = ((CheckBox)sender).IsChecked == true ? Visibility.Collapsed : Visibility.Visible;
        }

        private void OnShowExtraEditColumnsToggled(object sender, RoutedEventArgs e)
        {
            var visibility = ((CheckBox)sender).IsChecked == true ? Visibility.Visible : Visibility.Collapsed;
            PairColumn.Visibility = visibility;
        }

        // Guarded because IsChecked="True" in markup raises Checked during InitializeComponent, before the
        // BasicTableView field is assigned - an unguarded dereference there throws inside the parse and the
        // whole page fails to load with E_XAMLPARSEFAILED (0x802B000A).
        private void OnCanUserSortColumnsToggled(object sender, RoutedEventArgs e)
        {
            if (BasicTableView == null)
            {
                return;
            }

            BasicTableView.CanUserSortColumns = ((CheckBox)sender).IsChecked == true;
        }

        private void OnCanUserResizeColumnsToggled(object sender, RoutedEventArgs e)
        {
            if (BasicTableView != null)
            {
                BasicTableView.CanUserResizeColumns = ((CheckBox)sender).IsChecked == true;
                RtlTableView.CanUserResizeColumns = BasicTableView.CanUserResizeColumns;
            }
        }

        private void OnCanUserReorderColumnsToggled(object sender, RoutedEventArgs e)
        {
            if (BasicTableView != null)
            {
                BasicTableView.CanUserReorderColumns = ((CheckBox)sender).IsChecked == true;
                RtlTableView.CanUserReorderColumns = BasicTableView.CanUserReorderColumns;
            }
        }

        private void OnHideColumnHeadersToggled(object sender, RoutedEventArgs e)
        {
            var visibility = ((CheckBox)sender).IsChecked == true ? TableViewHeadersVisibility.None : TableViewHeadersVisibility.Column;
            BasicTableView.HeadersVisibility = visibility;
            ScrollingTableView.HeadersVisibility = visibility;
            RtlTableView.HeadersVisibility = visibility;
        }

        private void OnEmptyBasicToggled(object sender, RoutedEventArgs e)
        {
            BasicTableView.ItemsSource = ((CheckBox)sender).IsChecked == true ? new ObservableCollection<TableViewTestPerson>() : _basicItems;
        }

        // A menu makes RtlAge, beyond the viewport, the only actionable column of the read-only RTL
        // table, and the hierarchy table becomes a wide read-only tree.
        private void OnScrollFixturesToggled(object sender, RoutedEventArgs e)
        {
            bool on = ((CheckBox)sender).IsChecked == true;
            var menu = new MenuFlyout();
            menu.Items.Add(new MenuFlyoutItem { Text = "Age" });
            RtlTableView.Columns[1].Width = new GridLength(on ? 400 : 220);
            RtlTableView.Columns[2].CellContextFlyout = on ? menu : null;
            HierarchyTable.Columns[2].Width = new GridLength(on ? 500 : 100);
            HierarchyTable.IsReadOnly = on;
            if (on && ScrollingTableView.Columns.Count == 4)
            {
                ScrollingTableView.Columns.Add(new TableViewTemplateColumn
                {
                    Header = "Link",
                    Width = new GridLength(160),
                    CellTemplate = (DataTemplate)Microsoft.UI.Xaml.Markup.XamlReader.Load(
                        "<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>" +
                        "<TextBlock VerticalAlignment='Center'><Hyperlink AutomationProperties.Name='" + Facts.CellHyperlink + "'>Open</Hyperlink></TextBlock>" +
                        "</DataTemplate>"),
                });
            }
            else if (!on && ScrollingTableView.Columns.Count > 4)
            {
                ScrollingTableView.Columns.RemoveAt(4);
            }
        }

        // Read-only, ScrollCity is then the last actionable column, right after the frozen one, with
        // wide trailing content.
        private void OnScrollCityMenuToggled(object sender, RoutedEventArgs e)
        {
            var menu = new MenuFlyout();
            menu.Items.Add(new MenuFlyoutItem { Text = "City" });
            ScrollingTableView.Columns[1].CellContextFlyout = ((CheckBox)sender).IsChecked == true ? menu : null;
        }

        // App code scrolling the body: no pointer or wheel input reaches the table.
        private void OnScrollScrollingBodyClick(object sender, RoutedEventArgs e)
        {
            _scrollingBodyScroller?.ChangeView(_scrollingBodyScroller.HorizontalOffset + 120, null, null, true);
        }

        // Page switching without a Pivot: hosting the TableViews in a Pivot asserts in
        // Microsoft.UI.Xaml.Phone.dll (0xC0000420) on the second navigation to this page. These
        // buttons are reachable by AutomationId, which also keeps switching off the name-based UIA
        // search that trips product finding #13.
        private void OnGoToBasicClick(object sender, RoutedEventArgs e) => ShowTableHost(BasicTableHost);

        private void OnGoToRtlClick(object sender, RoutedEventArgs e) => ShowTableHost(RtlTableHost);

        private void OnGoToGroupedClick(object sender, RoutedEventArgs e) => ShowTableHost(GroupedTableHost);

        private void OnGoToScrollingClick(object sender, RoutedEventArgs e) => ShowTableHost(ScrollingTableHost);

        private void OnGoToHierarchyClick(object sender, RoutedEventArgs e) => ShowTableHost(HierarchyTableHost);

        private void OnGoToGroupedPagingClick(object sender, RoutedEventArgs e) => ShowTableHost(GroupedPagingTableHost);
        private void OnGoToContextMenuClick(object sender, RoutedEventArgs e) => ShowTableHost(ContextMenuTableHost);

        private void OnGoToCellControlsClick(object sender, RoutedEventArgs e) => ShowTableHost(CellControlsTableHost);

        private void OnToggleCellControlsHeadersClick(object sender, RoutedEventArgs e)
        {
            CellControlsTableView.HeadersVisibility = CellControlsTableView.HeadersVisibility == TableViewHeadersVisibility.None
                ? TableViewHeadersVisibility.Column
                : TableViewHeadersVisibility.None;
        }

        private void ShowTableHost(FrameworkElement host)
        {
            BasicTableHost.Visibility = Visibility.Collapsed;
            RtlTableHost.Visibility = Visibility.Collapsed;
            GroupedTableHost.Visibility = Visibility.Collapsed;
            GroupedPagingTableHost.Visibility = Visibility.Collapsed;
            ScrollingTableHost.Visibility = Visibility.Collapsed;
            HierarchyTableHost.Visibility = Visibility.Collapsed;
            ContextMenuTableHost.Visibility = Visibility.Collapsed;
            CellControlsTableHost.Visibility = Visibility.Collapsed;
            host.Visibility = Visibility.Visible;
        }

        private void OnSelectionModeChanged(object sender, SelectionChangedEventArgs e)
        {
            if (BasicTableView == null)
            {
                return;
            }

            BasicTableView.SelectionMode = ((ComboBox)sender).SelectedIndex == 0
                ? TableViewSelectionMode.None
                : TableViewSelectionMode.Single;
        }

        // Drives the per-column sort cycle for HeaderClicksFollowTheColumnSortCycle. SortCycle is read at click
        // time, so flipping it between clicks needs no rebuild. Null-guarded because SelectedIndex is authored in
        // markup: the resulting SelectionChanged is raised during InitializeComponent, before ScoreColumn is set,
        // and an unguarded throw there surfaces as E_XAMLPARSEFAILED for the whole page.
        private void OnSortCycleChanged(object sender, SelectionChangedEventArgs e)
        {
            if (ScoreColumn == null)
            {
                return;
            }

            ScoreColumn.SortCycle = ((ComboBox)sender).SelectedIndex switch
            {
                1 => TableViewSortCycle.AscendingDescendingNone,
                2 => TableViewSortCycle.DescendingAscending,
                3 => TableViewSortCycle.DescendingAscendingNone,
                _ => TableViewSortCycle.AscendingDescending,
            };
        }

        private void OnAddColumnClick(object sender, RoutedEventArgs e)
        {
            _addedColumnCount++;

            BasicTableView.Columns.Add(new TableViewTextColumn
            {
                Header = "Added " + _addedColumnCount,
                Width = new GridLength(120),
                Binding = new Binding { Path = new PropertyPath("City") },
            });
        }

        private void OnRemoveColumnClick(object sender, RoutedEventArgs e)
        {
            if (BasicTableView.Columns.Count > 0)
            {
                BasicTableView.Columns.RemoveAt(BasicTableView.Columns.Count - 1);
            }
        }

        // MinWidth == MaxWidth pins the column, which withdraws its resize gripper.
        private void OnToggleNameCanResizeClick(object sender, RoutedEventArgs e)
        {
            NameColumn.CanUserResize = !NameColumn.CanUserResize;
        }

        // Template is Star too, so Score keeps a later Star column to trade with and stays resizable.
        private void OnSetAgeAutoScoreStarClick(object sender, RoutedEventArgs e)
        {
            AgeColumn.Width = GridLength.Auto;
            ScoreColumn.Width = new GridLength(1, GridUnitType.Star);
            TemplateColumn.Width = new GridLength(1, GridUnitType.Star);
            StatusTextBlock.Text = "Auto and Star set";
        }

        // "<Header>=<GridUnitType>:<Width.Value>:<ActualWidth>" per column, joined by ';'.
        private void OnReportBasicColumnWidthsClick(object sender, RoutedEventArgs e)
        {
            StatusTextBlock.Text = string.Join(";", BasicTableView.Columns.Select(column =>
                string.Format(global::System.Globalization.CultureInfo.InvariantCulture, "{0}={1}:{2:0.##}:{3:0.##}",
                    column.Header, column.Width.GridUnitType, column.Width.Value, column.ActualWidth)));
        }

        private void OnScaleBasicTableVerticallyClick(object sender, RoutedEventArgs e)
        {
            BasicTableHost.RenderTransform = new ScaleTransform { ScaleY = 0.25 };
            StatusTextBlock.Text = "Scaled vertically";
        }

        private void OnToggleScorePinClick(object sender, RoutedEventArgs e)
        {
            if (double.IsPositiveInfinity(ScoreColumn.MaxWidth))
            {
                ScoreColumn.MinWidth = ScoreColumn.ActualWidth;
                ScoreColumn.MaxWidth = ScoreColumn.ActualWidth;
            }
            else
            {
                ScoreColumn.ClearValue(TableViewColumn.MaxWidthProperty);
                ScoreColumn.ClearValue(TableViewColumn.MinWidthProperty);
            }
        }

        private void OnExpandAllGroupsClick(object sender, RoutedEventArgs e)
        {
            GroupedTableView.ExpandAllGroups();
        }

        private void OnCollapseAllGroupsClick(object sender, RoutedEventArgs e)
        {
            GroupedTableView.CollapseAllGroups();
        }

        private void OnFilterSourceClick(object sender, RoutedEventArgs e)
        {
            _groupedSource.Filter(item => ((TableViewTestPerson)item).City != "Seattle");
        }

        private void OnClearFilterClick(object sender, RoutedEventArgs e)
        {
            _groupedSource.ClearFilter();
        }

        private void OnSingleGroupedRowFilterClick(object sender, RoutedEventArgs e)
        {
            _groupedSource.Filter(item => ((TableViewTestPerson)item).Id == 0);
        }

        private void OnSelectScrollingRow3Click(object sender, RoutedEventArgs e)
        {
            ScrollingTableView.Select(3);
        }

        private void OnFocusNeutralSortBasicByAgeClick(object sender, RoutedEventArgs e)
        {
            TableViewColumn age = BasicTableView.Columns.FirstOrDefault(column => (column.Header as string) == "Age");
            if (age != null)
            {
                BasicTableView.SortByColumn(age, SortDirection.Descending);
            }
        }

        // Moves focus out first so disabling the row cannot shift focus to another row of the table.
        private void OnDisableFocusedRowClick(object sender, RoutedEventArgs e)
        {
            for (var node = FocusManager.GetFocusedElement(XamlRoot) as DependencyObject; node != null; node = VisualTreeHelper.GetParent(node))
            {
                if (node is TableViewRow row)
                {
                    AfterTableButton.Focus(FocusState.Programmatic);
                    ReenableDisabledRow();
                    _disabledRow = row;
                    _disabledRowItem = row.DataContext;
                    row.DataContextChanged += OnDisabledRowDataContextChanged;
                    row.IsEnabled = false;
                    return;
                }
            }
        }

        // The row is a recycled container, so it is re-enabled once it is reused for another item.
        private void OnDisabledRowDataContextChanged(FrameworkElement sender, DataContextChangedEventArgs args)
        {
            if (!object.Equals(args.NewValue, _disabledRowItem))
            {
                ReenableDisabledRow();
            }
        }

        private void ReenableDisabledRow()
        {
            if (_disabledRow != null)
            {
                _disabledRow.DataContextChanged -= OnDisabledRowDataContextChanged;
                _disabledRow.IsEnabled = true;
                _disabledRow = null;
                _disabledRowItem = null;
            }
        }
    }
}
