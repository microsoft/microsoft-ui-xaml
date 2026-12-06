// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Tabular;
using Microsoft.UI.Xaml.Data;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using MUXControlsTestApp.Utilities;
using System;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.Linq;
using Windows.Foundation;
using Windows.UI;

using WEX.Logging.Interop;
using WEX.TestExecution;
using WEX.TestExecution.Markup;

using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.TableViewTestHelpers;
using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.TableViewRowTestHelpers;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    // Category 5.1 of the TableView test plan: row structure.
    //
    // TableView.idl:399-417 carries the row template contract in full - the four required parts, what
    // each is for, and the CommonStates list - because "MIDL3 does not surface [TemplatePart], so this
    // block is it". These tests cite it rather than reasoning from the template.
    [TestClass]
    public class TableViewRowStructureTests : TableViewApiTestBase
    {
        [TestMethod]
        [TestProperty("Description", "Verifies the default row template exposes all four required named parts with their contract types.")]
        public void VerifyRowTemplatePartsExist()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableViewWithColumns();
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var row = RequireFirstRow(tableView);

                // Every one of these is a Storyboard target for the Selected* states, so a missing part
                // does not fail at parse - it fails the first time a user selects a row.
                Verify.IsNotNull(row.FindVisualChildByName("PART_RootBorder") as Border,
                    "PART_RootBorder must exist and be a Border; the CommonStates animate its Background.");
                Verify.IsNotNull(row.FindVisualChildByName("PART_CellsHost") as Panel,
                    "PART_CellsHost must exist and be a Panel; it holds one cell wrapper per column.");
                Verify.IsNotNull(row.FindVisualChildByName("PART_CellForegroundPresenter") as ContentPresenter,
                    "PART_CellForegroundPresenter must exist and be a ContentPresenter; the Selected* states animate its Foreground.");
                Verify.IsNotNull(row.FindVisualChildByName("PART_SelectionIndicator") as UIElement,
                    "PART_SelectionIndicator must exist; the Selected* states animate its Opacity from 0 to 1.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies nothing on the cell path takes a local DataContext, so cells inherit the row's across recycle.")]
        public void VerifyCellPathInheritsRowDataContext()
        {
            TableView tableView = null;
            List<Person> items = null;

            RunOnUIThread.Execute(() =>
            {
                items = MakeItems();
                tableView = CreateTableViewWithColumns(items);
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var row = RequireFirstRow(tableView);
                Verify.AreEqual(items[0], row.DataContext,
                    "A realized row must carry its backing source item as DataContext.");

                var host = GetCellsHost(row);
                var wrapper = GetRowCell(row, 0);
                var cellElement = GetCellContent(wrapper) as FrameworkElement;
                Verify.IsNotNull(cellElement, "The cell wrapper should host a generated cell element.");

                // The product states this as a load-bearing invariant: a local DataContext anywhere on
                // this path shadows inheritance, and the cell would then show the *previous* item's
                // data after recycle with nothing in the recycling path to correct it.
                //
                // This asserts the mechanism, not the symptom. 5.3 covers the symptom. Both are kept
                // because a change that re-pushed data per recycle would satisfy 5.3 and still be the
                // regression this guards - pushing layout-affecting data onto live in-tree cells during
                // the repeater's measure pass is what previously tripped a re-entrancy assert on scroll.
                VerifyNoLocalDataContext(host, "PART_CellsHost");
                VerifyNoLocalDataContext(wrapper, "the cell wrapper Border");
                VerifyNoLocalDataContext(cellElement, "the generated cell element");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a cell responds to hit testing across its whole area, not only where its text is.")]
        public void VerifyCellWrapperIsHitTestableAcrossItsPadding()
        {
            // Pins a fixed bug. A Border with a null Background does not hit-test, so before the fix a
            // click anywhere in a cell outside the text itself resolved no column at all: no current
            // cell, and double-click-to-edit silently did nothing across most of a wide cell.
            //
            // Asserted through a real hit test rather than by reading Background: the transparent brush
            // is the current mechanism, and a test that asserted the mechanism would have to be
            // rewritten if the fix ever moved to IsHitTestVisible or to a different element.
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                // A column far wider than its short text leaves a large slice of the wrapper with no
                // TextBlock over it, which is exactly the area that used to be dead.
                tableView = CreateTableViewWithColumns(columns: new[] { ("Name", new GridLength(320.0, GridUnitType.Pixel)) });
                // Left-aligned so the TextBlock is only as wide as its text, as the former text column's was.
                ((TableViewTemplateColumn)tableView.Columns[0]).CellTemplate = (DataTemplate)XamlReader.Load(
                    "<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>" +
                    "<TextBlock Text='{Binding Name}' HorizontalAlignment='Left' VerticalAlignment='Center' Padding='8,4,8,4'/>" +
                    "</DataTemplate>");
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var row = RequireFirstRow(tableView);
                var wrapper = GetRowCell(row, 0);
                var text = FindVisualChildrenByType<TextBlock>(wrapper).FirstOrDefault();
                Verify.IsNotNull(text, "The cell wrapper should host the template's TextBlock.");

                Verify.IsGreaterThan(wrapper.ActualWidth, text.ActualWidth + 40.0,
                    "Precondition: the cell must be meaningfully wider than its text, or there is no dead area to probe.");

                // Near the trailing edge of the cell, vertically centred - inside the wrapper, well clear
                // of the text.
                var probe = wrapper.TransformToVisual(null).TransformPoint(
                    new Point(wrapper.ActualWidth - 8.0, wrapper.ActualHeight / 2.0));

                var textBounds = text.TransformToVisual(null).TransformPoint(new Point(0.0, 0.0));
                Verify.IsGreaterThan(probe.X, textBounds.X + text.ActualWidth,
                    "Precondition: the probe point must lie outside the text element, or the test would pass without proving anything.");

                var hits = VisualTreeHelper.FindElementsInHostCoordinates(probe, tableView).ToList();
                Log.Comment($"Hit test at ({probe.X}, {probe.Y}) returned {hits.Count} elements.");

                Verify.IsTrue(hits.Contains(wrapper),
                    "A press in a cell's empty area must reach that cell, or row selection and double-click-to-edit are dead across most of the cell.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies forward Tab entry into a scrolled body lands on a row inside the viewport without scrolling.")]
        public void VerifyForwardTabEntryLandsOnFirstViewportRow()
        {
            TableView tableView = null;
            Button before = null;
            double offset = 0.0;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableViewWithColumns(MakeManyItems(200), height: 200);
                // No header band, so Tab from Before enters the body directly.
                tableView.HeadersVisibility = TableViewHeadersVisibility.None;
                before = new Button { Content = "Before" };
                var panel = new StackPanel();
                panel.Children.Add(before);
                panel.Children.Add(tableView);
                panel.Children.Add(new Button { Content = "After" });
                LoadContent(panel);
            });

            SettleLayout(tableView);
            ScrollBodyTo(tableView, ScrollAxis.Vertical, 2000.0);

            RunOnUIThread.Execute(() =>
            {
                offset = GetBodyScroller(tableView).VerticalOffset;
                Verify.IsTrue(before.Focus(FocusState.Keyboard), "Precondition: Before takes focus.");
                Verify.IsTrue(FocusManager.TryMoveFocus(FocusNavigationDirection.Next,
                    new FindNextElementOptions { SearchRoot = tableView.XamlRoot.Content }), "Tab from Before must move focus.");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var scroller = GetBodyScroller(tableView);
                var row = FocusManager.GetFocusedElement(tableView.XamlRoot) as TableViewRow;
                Verify.IsNotNull(row, "Tab entry must land on a row.");
                // Keyboard focus brings the row into view with XAML's 20 DIP padding; only that nudge is allowed.
                Verify.IsLessThanOrEqual(global::System.Math.Abs(scroller.VerticalOffset - offset), 20.5,
                    "Tab entry must not scroll the body beyond the focus bring-into-view padding.");

                var top = row.TransformToVisual(scroller).TransformPoint(new Point(0.0, 0.0)).Y;
                Log.Comment($"Focused row top {top}, height {row.ActualHeight}, viewport {scroller.ViewportHeight}.");
                Verify.IsTrue(top >= -0.5 && top + row.ActualHeight <= scroller.ViewportHeight + 0.5,
                    "Tab entry must land on a row inside the viewport, not on a cache row.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies body Tab entry into a scrolled body lands on a row inside the viewport without scrolling.")]
        public void VerifyBodyTabEntryLandsOnFirstViewportRow()
        {
            TableView tableView = null;
            Button before = null;
            double offset = 0.0;
            int expectedIndex = -1;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableViewWithColumns(MakeManyItems(200), height: 200);
                // Headers hidden: the body is the table's tab stop.
                tableView.HeadersVisibility = TableViewHeadersVisibility.None;
                MakeCellsActionable(tableView);
                before = new Button { Content = "Before" };
                var panel = new StackPanel();
                panel.Children.Add(before);
                panel.Children.Add(tableView);
                panel.Children.Add(new Button { Content = "After" });
                LoadContent(panel);
            });

            SettleLayout(tableView);
            ScrollBodyTo(tableView, ScrollAxis.Vertical, 2000.0);

            RunOnUIThread.Execute(() =>
            {
                offset = GetBodyScroller(tableView).VerticalOffset;
                Verify.IsTrue(before.Focus(FocusState.Keyboard), "Precondition: Before takes focus.");
                // Measured before the move: the focus bring-into-view padding can shift the viewport.
                expectedIndex = GetFirstFullyVisibleIndex(tableView);
                Verify.IsGreaterThanOrEqual(expectedIndex, 0, "Precondition: an element is fully visible.");
                Verify.IsTrue(FocusManager.TryMoveFocus(FocusNavigationDirection.Next,
                    new FindNextElementOptions { SearchRoot = tableView.XamlRoot.Content }), "Body Tab entry must move focus.");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var scroller = GetBodyScroller(tableView);
                var row = FocusManager.GetFocusedElement(tableView.XamlRoot) as TableViewRow;
                Verify.IsNotNull(row, "Body Tab entry must land on a row.");
                Verify.IsLessThanOrEqual(Math.Abs(scroller.VerticalOffset - offset), 20.5, "Body Tab entry must not scroll the body.");

                var top = row.TransformToVisual(scroller).TransformPoint(new Point(0.0, 0.0)).Y;
                Log.Comment($"Focused row top {top}, height {row.ActualHeight}, viewport {scroller.ViewportHeight}.");
                Verify.IsTrue(top >= -0.5 && top + row.ActualHeight <= scroller.ViewportHeight + 0.5,
                    "Body Tab entry must land on a row inside the viewport, not on a cache row.");
                Verify.AreEqual(expectedIndex, GetRowsRepeater(tableView).GetElementIndex(row),
                    "Body Tab entry must land on the first fully visible row.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a sort made while focus is outside a headers-hidden table does not make the unchanged selection look newer: body Tab entry still lands on the remembered record.")]
        public void VerifyBodyTabEntryKeepsRememberedRowAcrossSort()
        {
            TableView tableView = null;
            Button before = null;
            object remembered = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableViewWithColumns(MakeManyItems(6), height: 400);
                tableView.HeadersVisibility = TableViewHeadersVisibility.None;
                MakeCellsActionable(tableView);
                before = new Button { Content = "Before" };
                var panel = new StackPanel();
                panel.Children.Add(before);
                panel.Children.Add(tableView);
                panel.Children.Add(new Button { Content = "After" });
                LoadContent(panel);
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var provider = GetRowPeer((TableViewRow)GetRowsRepeater(tableView).TryGetElement(0))
                    .GetPattern(Microsoft.UI.Xaml.Automation.Peers.PatternInterface.SelectionItem) as Microsoft.UI.Xaml.Automation.Provider.ISelectionItemProvider;
                provider.Select();
                var row = (TableViewRow)GetRowsRepeater(tableView).TryGetElement(2);
                remembered = row.DataContext;
                Verify.IsTrue(row.Focus(FocusState.Keyboard), "Precondition: row 2 takes focus without changing the selection.");
            });
            SettleLayout(tableView);

            // Settle before sorting: ItemsRepeater learns focus left through the async LostFocus, and a
            // reset before then moves focus from the recycled row back into the table.
            RunOnUIThread.Execute(() => Verify.IsTrue(before.Focus(FocusState.Keyboard), "Precondition: Before takes focus."));
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => Verify.IsTrue(tableView.SortByColumn(tableView.Columns[0], SortDirection.Descending), "Precondition: the Name column sorts."));
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreSame(before, FocusManager.GetFocusedElement(tableView.XamlRoot), "Precondition: the sort leaves focus on Before.");
                Verify.IsTrue(FocusManager.TryMoveFocus(FocusNavigationDirection.Next,
                    new FindNextElementOptions { SearchRoot = tableView.XamlRoot.Content }), "Body Tab entry must move focus.");
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var focused = FocusManager.GetFocusedElement(tableView.XamlRoot) as TableViewRow;
                Verify.IsNotNull(focused, "Body Tab entry must land on a row.");
                Verify.AreSame(remembered, focused?.DataContext, "Entry must return to the remembered record, not the unchanged selection.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies body Tab entry at cell level, with the remembered record scrolled away, lands on the first viewport row at row level.")]
        public void VerifyBodyTabEntryAtCellLevelLandsOnFirstViewportRow()
        {
            TableView tableView = null;
            Button before = null;
            int expectedIndex = -1;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableViewWithColumns(MakeManyItems(200), height: 200, columns: new[]
                {
                    ("Name", new GridLength(150.0, GridUnitType.Pixel)),
                    ("Role", new GridLength(150.0, GridUnitType.Pixel)),
                });
                // Headers hidden: the body is the table's tab stop.
                tableView.HeadersVisibility = TableViewHeadersVisibility.None;
                MakeCellsActionable(tableView);
                before = new Button { Content = "Before" };
                var panel = new StackPanel();
                panel.Children.Add(before);
                panel.Children.Add(tableView);
                panel.Children.Add(new Button { Content = "After" });
                LoadContent(panel);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() => GetCellPeer(RequireFirstRow(tableView), 1).SetFocus());
            SettleLayout(tableView);
            ScrollBodyTo(tableView, ScrollAxis.Vertical, 2000.0);

            // Settle after focus leaves so the repeater stops pinning the previously focused row.
            RunOnUIThread.Execute(() => Verify.IsTrue(before.Focus(FocusState.Keyboard), "Precondition: Before takes focus."));
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(GetRowsRepeater(tableView).TryGetElement(0), "Precondition: the remembered row is no longer realized.");
                expectedIndex = GetFirstFullyVisibleIndex(tableView);
                Verify.IsGreaterThanOrEqual(expectedIndex, 0, "Precondition: an element is fully visible.");
                Verify.IsTrue(FocusManager.TryMoveFocus(FocusNavigationDirection.Next,
                    new FindNextElementOptions { SearchRoot = tableView.XamlRoot.Content }), "Body Tab entry must move focus.");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var row = GetRowsRepeater(tableView).TryGetElement(expectedIndex) as TableViewRow;
                Verify.IsNotNull(row, "The first fully visible element must still be a realized row.");
                var focused = FocusManager.GetFocusedElement(tableView.XamlRoot);
                Log.Comment($"Focused {focused?.GetType().Name}.");
                Verify.IsTrue(ReferenceEquals(row, focused),
                    "Entry must land on the first fully visible row at row level, never in a cell of a different record.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a cell's GotFocus raised after focus already left the table still records that cell and keeps its row at cell level (GH #12442).")]
        public void VerifyLateCellGotFocusKeepsCellLevelAndRecordsColumn()
        {
            TableView tableView = null;
            TableViewRow row = null;
            Button after = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableViewWithColumns(MakeManyItems(20), height: 300, columns: new[]
                {
                    ("A", new GridLength(120.0, GridUnitType.Pixel)),
                    ("B", new GridLength(120.0, GridUnitType.Pixel)),
                    ("C", new GridLength(120.0, GridUnitType.Pixel)),
                });
                tableView.HeadersVisibility = TableViewHeadersVisibility.None;
                MakeCellsActionable(tableView);
                after = new Button { Content = "After" };
                var panel = new StackPanel();
                panel.Children.Add(tableView);
                panel.Children.Add(after);
                LoadContent(panel);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                row = GetRowsRepeater(tableView).TryGetElement(2) as TableViewRow;
                Verify.IsNotNull(row, "Precondition: row 2 is realized.");
                GetCellPeer(row, 0).SetFocus();
            });

            SettleLayout(tableView);

            // Raise the cell's GotFocus after focus has moved on, as when a context menu opens.
            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(GetRowCell(row, 2).Focus(FocusState.Keyboard), "Precondition: cell 2 takes focus.");
                Verify.IsTrue(after.Focus(FocusState.Keyboard), "Precondition: the button takes focus.");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(row.IsTabStop, "The row must stay at cell level.");
                Verify.IsTrue(GetRowCell(row, 2).IsTabStop, "Cell 2 must stay focusable.");
                Verify.IsTrue(FocusManager.TryMoveFocus(FocusNavigationDirection.Previous,
                    new FindNextElementOptions { SearchRoot = tableView.XamlRoot.Content }), "Shift+Tab from the button must move focus.");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
                Verify.IsTrue(ReferenceEquals(GetRowCell(row, 2), FocusManager.GetFocusedElement(tableView.XamlRoot)),
                    "Shift+Tab back in must land on cell 2, the cell that last got focus."));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a row's GotFocus raised after focus already left the table still releases cell level, so re-entry lands on that row (GH #12442).")]
        public void VerifyLateRowGotFocusLeavesCellLevel()
        {
            TableView tableView = null;
            TableViewRow drilledRow = null;
            TableViewRow row = null;
            Button after = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableViewWithColumns(MakeManyItems(20), height: 300, columns: new[]
                {
                    ("A", new GridLength(120.0, GridUnitType.Pixel)),
                    ("B", new GridLength(120.0, GridUnitType.Pixel)),
                    ("C", new GridLength(120.0, GridUnitType.Pixel)),
                });
                tableView.HeadersVisibility = TableViewHeadersVisibility.None;
                MakeCellsActionable(tableView);
                after = new Button { Content = "After" };
                var panel = new StackPanel();
                panel.Children.Add(tableView);
                panel.Children.Add(after);
                LoadContent(panel);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                drilledRow = GetRowsRepeater(tableView).TryGetElement(2) as TableViewRow;
                row = GetRowsRepeater(tableView).TryGetElement(4) as TableViewRow;
                Verify.IsNotNull(drilledRow, "Precondition: row 2 is realized.");
                Verify.IsNotNull(row, "Precondition: row 4 is realized.");
                GetCellPeer(drilledRow, 2).SetFocus();
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(drilledRow.IsTabStop, "Precondition: row 2 is at cell level.");
                Verify.IsTrue(row.IsTabStop, "Precondition: row 4 is at row level.");
                Verify.IsTrue(row.Focus(FocusState.Programmatic), "Precondition: row 4 takes focus.");
                Verify.IsTrue(after.Focus(FocusState.Keyboard), "Precondition: the button takes focus.");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(drilledRow.IsTabStop, "Row 2 must be back at row level.");
                Verify.IsTrue(FocusManager.TryMoveFocus(FocusNavigationDirection.Previous,
                    new FindNextElementOptions { SearchRoot = tableView.XamlRoot.Content }), "Shift+Tab from the button must move focus.");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
                Verify.AreSame(row, FocusManager.GetFocusedElement(tableView.XamlRoot),
                    $"Shift+Tab back in must land on row 4 itself; was {FocusManager.GetFocusedElement(tableView.XamlRoot)}."));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies body Tab entry resumes the last focused row or cell while it is only partly in view, rather than the viewport edge row, and does not scroll before landing (GH #12447).")]
        [TestProperty("data:Level", "{Row, Cell}")]
        public void VerifyBodyTabEntryResumesPartlyVisibleRememberedRow()
        {
            bool cellLevel = ((string)TestContext.DataRow["Level"]).Trim() == "Cell";
            TableView tableView = null;
            TableViewRow remembered = null;
            Button before = null;
            double offset = 0.0;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableViewWithColumns(MakeManyItems(200), height: 400, columns: new[]
                {
                    ("Name", new GridLength(150.0, GridUnitType.Pixel)),
                    ("Role", new GridLength(150.0, GridUnitType.Pixel)),
                });
                // Headers hidden: the body is the table's tab stop.
                tableView.HeadersVisibility = TableViewHeadersVisibility.None;
                tableView.IsReadOnly = false;
                before = new Button { Content = "Before" };
                var panel = new StackPanel();
                panel.Children.Add(before);
                panel.Children.Add(tableView);
                LoadContent(panel);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                remembered = GetRowsRepeater(tableView).TryGetElement(5) as TableViewRow;
                Verify.IsNotNull(remembered, "Precondition: row 5 is realized.");
                if (cellLevel)
                {
                    GetCellPeer(remembered, 1).SetFocus();
                }
                else
                {
                    Verify.IsTrue(remembered.Focus(FocusState.Keyboard), "Precondition: row 5 takes focus.");
                }
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(before.Focus(FocusState.Keyboard), "Precondition: the button before the table takes focus.");
                offset = remembered.ActualOffset.Y + remembered.ActualHeight / 2.0;
            });

            SettleLayout(tableView);

            // Half of row 5 scrolls above the viewport, so row 6 is the first fully visible row.
            ScrollBodyTo(tableView, ScrollAxis.Vertical, offset);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreSame(remembered, GetRowsRepeater(tableView).TryGetElement(5), "Precondition: row 5 is still realized.");
                var top = remembered.TransformToVisual(GetBodyScroller(tableView)).TransformPoint(new Point(0, 0)).Y;
                Verify.IsLessThan(top, 0.0, "Precondition: row 5 is only partly in view.");
                Verify.AreEqual(6, GetFirstFullyVisibleIndex(tableView), "Precondition: row 6 is the viewport edge row.");
                Verify.IsTrue(FocusManager.TryMoveFocus(FocusNavigationDirection.Next,
                    new FindNextElementOptions { SearchRoot = tableView.XamlRoot.Content }), "Tab from the button must move focus.");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var focused = FocusManager.GetFocusedElement(tableView.XamlRoot);
                Log.Comment($"Focused {focused?.GetType().Name}.");
                object expected = cellLevel ? GetRowCell(remembered, 1) : remembered;
                Verify.IsTrue(ReferenceEquals(expected, focused),
                    "Tab into the body must resume the partly visible " + (cellLevel ? "cell (5, 1)." : "row 5."));
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies body Tab entry lands on the group header that last had focus, not on an earlier focused row (GH #12447).")]
        public void VerifyBodyTabEntryReturnsToLastFocusedGroupHeader()
        {
            TableView tableView = null;
            TableViewRow row = null;
            TableViewGroupHeader groupHeader = null;
            Button before = null;

            RunOnUIThread.Execute(() =>
            {
                // One row per group, so headers and rows alternate.
                var source = TableViewSource.From(MakeManyItems(200));
                source.GroupBy(o => ((Person)o).Role);
                tableView = CreateTableViewWithColumns(source, height: 400, columns: new[]
                {
                    ("Name", new GridLength(150.0, GridUnitType.Pixel)),
                    ("Role", new GridLength(150.0, GridUnitType.Pixel)),
                });
                tableView.HeadersVisibility = TableViewHeadersVisibility.None;
                before = new Button { Content = "Before" };
                var panel = new StackPanel();
                panel.Children.Add(before);
                panel.Children.Add(tableView);
                LoadContent(panel);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                row = GetRowsRepeater(tableView).TryGetElement(5) as TableViewRow;
                Verify.IsNotNull(row, "Precondition: element 5 is a realized data row.");
                Verify.IsTrue(row.Focus(FocusState.Keyboard), "Precondition: row 5 takes focus.");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
                Verify.IsTrue(FocusManager.TryMoveFocus(FocusNavigationDirection.Up,
                    new FindNextElementOptions { SearchRoot = tableView.XamlRoot.Content }), "Up from row 5 must move focus."));

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                groupHeader = FocusManager.GetFocusedElement(tableView.XamlRoot) as TableViewGroupHeader;
                Verify.IsNotNull(groupHeader, "Precondition: Up from row 5 lands on its group header.");
                Verify.IsGreaterThan(GetRowsRepeater(tableView).GetElementIndex(groupHeader), 0, "Precondition: the remembered header is not the viewport edge.");
                Verify.IsTrue(before.Focus(FocusState.Keyboard), "Precondition: the button before the table takes focus.");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
                Verify.IsTrue(FocusManager.TryMoveFocus(FocusNavigationDirection.Next,
                    new FindNextElementOptions { SearchRoot = tableView.XamlRoot.Content }), "Tab from the button must move focus."));

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var focused = FocusManager.GetFocusedElement(tableView.XamlRoot) as UIElement;
                Log.Comment($"Focused {focused?.GetType().Name} at index {(focused == null ? -1 : GetRowsRepeater(tableView).GetElementIndex(focused))}.");
                Verify.IsTrue(ReferenceEquals(groupHeader, focused),
                    "Tab into the body must return to the focused group header, not to row 5.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies Tab from outside the table still lands on the last focused group header after a source change rebuilt the groups (GH #12447).")]
        public void VerifyTabFromOutsideReturnsToLastFocusedGroupHeaderAfterARegroup()
        {
            TableView tableView = null;
            ObservableCollection<Person> items = null;
            Button before = null;
            int headerIndex = -1;

            RunOnUIThread.Execute(() =>
            {
                // One row per group, so headers and rows alternate.
                items = new ObservableCollection<Person>(MakeManyItems(200));
                var source = TableViewSource.From(items);
                source.GroupBy(o => ((Person)o).Role);
                tableView = CreateTableViewWithColumns(source, height: 400, columns: new[]
                {
                    ("Name", new GridLength(150.0, GridUnitType.Pixel)),
                    ("Role", new GridLength(150.0, GridUnitType.Pixel)),
                });
                tableView.HeadersVisibility = TableViewHeadersVisibility.None;
                before = new Button { Content = "Before" };
                var panel = new StackPanel();
                panel.Children.Add(before);
                panel.Children.Add(tableView);
                LoadContent(panel);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var row = GetRowsRepeater(tableView).TryGetElement(5) as TableViewRow;
                Verify.IsNotNull(row, "Precondition: element 5 is a realized data row.");
                Verify.IsTrue(row.Focus(FocusState.Keyboard), "Precondition: row 5 takes focus.");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
                Verify.IsTrue(FocusManager.TryMoveFocus(FocusNavigationDirection.Up,
                    new FindNextElementOptions { SearchRoot = tableView.XamlRoot.Content }), "Up from row 5 must move focus."));

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var groupHeader = FocusManager.GetFocusedElement(tableView.XamlRoot) as TableViewGroupHeader;
                Verify.IsNotNull(groupHeader, "Precondition: Up from row 5 lands on its group header.");
                headerIndex = GetRowsRepeater(tableView).GetElementIndex(groupHeader);
                Verify.IsTrue(before.Focus(FocusState.Keyboard), "Precondition: the button before the table takes focus.");
            });

            SettleLayout(tableView);

            // Rebuilds every group; the new group lands far below the viewport.
            RunOnUIThread.Execute(() => items.Add(new Person { Name = "Person 200", Role = "Role 200" }));

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreSame(before, FocusManager.GetFocusedElement(tableView.XamlRoot), "Precondition: the button keeps focus.");
                Verify.IsTrue(FocusManager.TryMoveFocus(FocusNavigationDirection.Next,
                    new FindNextElementOptions { SearchRoot = tableView.XamlRoot.Content }), "Tab from the button must move focus.");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var focused = FocusManager.GetFocusedElement(tableView.XamlRoot) as UIElement;
                Log.Comment($"Focused {focused?.GetType().Name} at index {(focused == null ? -1 : GetRowsRepeater(tableView).GetElementIndex(focused))}.");
                Verify.IsTrue(focused is TableViewGroupHeader, "Tab into the body must land on a group header.");
                Verify.AreEqual(headerIndex, GetRowsRepeater(tableView).GetElementIndex(focused),
                    "Tab into the body must return to the still-visible group header that last had focus.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies Tab from outside the table does not resume a group header remembered from a replaced ItemsSource with the same group keys (GH #12447).")]
        public void VerifyTabFromOutsideForgetsGroupHeaderOfAReplacedSource()
        {
            TableView tableView = null;
            Button before = null;
            int headerIndex = -1;

            RunOnUIThread.Execute(() =>
            {
                // One row per group, so headers and rows alternate.
                var source = TableViewSource.From(MakeManyItems(200));
                source.GroupBy(o => ((Person)o).Role);
                tableView = CreateTableViewWithColumns(source, height: 400, columns: new[]
                {
                    ("Name", new GridLength(150.0, GridUnitType.Pixel)),
                    ("Role", new GridLength(150.0, GridUnitType.Pixel)),
                });
                tableView.HeadersVisibility = TableViewHeadersVisibility.None;
                before = new Button { Content = "Before" };
                var panel = new StackPanel();
                panel.Children.Add(before);
                panel.Children.Add(tableView);
                LoadContent(panel);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var row = GetRowsRepeater(tableView).TryGetElement(5) as TableViewRow;
                Verify.IsNotNull(row, "Precondition: element 5 is a realized data row.");
                Verify.IsTrue(row.Focus(FocusState.Keyboard), "Precondition: row 5 takes focus.");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
                Verify.IsTrue(FocusManager.TryMoveFocus(FocusNavigationDirection.Up,
                    new FindNextElementOptions { SearchRoot = tableView.XamlRoot.Content }), "Up from row 5 must move focus."));

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var groupHeader = FocusManager.GetFocusedElement(tableView.XamlRoot) as TableViewGroupHeader;
                Verify.IsNotNull(groupHeader, "Precondition: Up from row 5 lands on its group header.");
                headerIndex = GetRowsRepeater(tableView).GetElementIndex(groupHeader);
                Verify.IsGreaterThan(headerIndex, 0, "Precondition: the remembered header is not the viewport edge.");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
                Verify.IsTrue(before.Focus(FocusState.Keyboard), "Precondition: the button before the table takes focus."));

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                // Same group keys, so matching by key alone would find the remembered header again.
                var replacement = TableViewSource.From(new ObservableCollection<Person>(MakeManyItems(200)));
                replacement.GroupBy(o => ((Person)o).Role);
                tableView.ItemsSource = replacement;
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreSame(before, FocusManager.GetFocusedElement(tableView.XamlRoot), "Precondition: the button keeps focus.");
                Verify.IsTrue(FocusManager.TryMoveFocus(FocusNavigationDirection.Next,
                    new FindNextElementOptions { SearchRoot = tableView.XamlRoot.Content }), "Tab from the button must move focus.");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var focused = FocusManager.GetFocusedElement(tableView.XamlRoot) as UIElement;
                var index = focused == null ? -1 : GetRowsRepeater(tableView).GetElementIndex(focused);
                Log.Comment($"Focused {focused?.GetType().Name} at index {index}.");
                Verify.IsTrue(focused is TableViewGroupHeader, "Tab into the body must land on a group header.");
                Verify.AreEqual(0, index, "Tab into the new source must land on the viewport edge.");
                Verify.AreNotEqual(headerIndex, index, "A group header remembered from the replaced source must not be resumed.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies Tab from outside a grouped table with no header band, which XAML aims at a group header, resumes the last focused row or cell (GH #12447).")]
        [TestProperty("data:Level", "{Row, Cell}")]
        public void VerifyTabFromOutsideOntoGroupHeaderResumesLastFocusedRow()
        {
            bool cellLevel = ((string)TestContext.DataRow["Level"]).Trim() == "Cell";
            TableView tableView = null;
            TableViewRow remembered = null;
            Button before = null;

            RunOnUIThread.Execute(() =>
            {
                // One row per group, so headers and rows alternate and the first tab stop is a group header.
                var source = TableViewSource.From(MakeManyItems(200));
                source.GroupBy(o => ((Person)o).Role);
                tableView = CreateTableViewWithColumns(source, height: 400, columns: new[]
                {
                    ("Name", new GridLength(150.0, GridUnitType.Pixel)),
                    ("Role", new GridLength(150.0, GridUnitType.Pixel)),
                });
                tableView.HeadersVisibility = TableViewHeadersVisibility.None;
                // Editable, so cell (5, 1) is actionable.
                tableView.IsReadOnly = false;
                before = new Button { Content = "Before" };
                var panel = new StackPanel();
                panel.Children.Add(before);
                panel.Children.Add(tableView);
                LoadContent(panel);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                remembered = GetRowsRepeater(tableView).TryGetElement(5) as TableViewRow;
                Verify.IsNotNull(remembered, "Precondition: element 5 is a realized data row.");
                if (cellLevel)
                {
                    GetCellPeer(remembered, 1).SetFocus();
                }
                else
                {
                    Verify.IsTrue(remembered.Focus(FocusState.Keyboard), "Precondition: row 5 takes focus.");
                }
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() => Verify.IsTrue(before.Focus(FocusState.Keyboard), "Precondition: the button before the table takes focus."));

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
                Verify.IsTrue(FocusManager.TryMoveFocus(FocusNavigationDirection.Next,
                    new FindNextElementOptions { SearchRoot = tableView.XamlRoot.Content }), "Tab from the button must move focus."));

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var focused = FocusManager.GetFocusedElement(tableView.XamlRoot) as UIElement;
                Log.Comment($"Focused {focused?.GetType().Name}.");
                object expected = cellLevel ? GetRowCell(remembered, 1) : remembered;
                Verify.IsTrue(ReferenceEquals(expected, focused),
                    "Tab into the body must resume the last focused " + (cellLevel ? "cell (5, 1)." : "row 5."));
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies body Tab entry at cell level that lands on a viewport group header leaves cell level.")]
        public void VerifyBodyTabEntryOntoGroupHeaderLeavesCellLevel()
        {
            TableView tableView = null;
            Button before = null;
            bool edgeIsHeader = false;

            RunOnUIThread.Execute(() =>
            {
                // One row per group, so headers and rows alternate.
                var source = TableViewSource.From(MakeManyItems(200));
                source.GroupBy(o => ((Person)o).Role);
                tableView = CreateTableViewWithColumns(source, height: 200, columns: new[]
                {
                    ("Name", new GridLength(150.0, GridUnitType.Pixel)),
                    ("Role", new GridLength(150.0, GridUnitType.Pixel)),
                });
                // Headers hidden: the body is the table's tab stop.
                tableView.HeadersVisibility = TableViewHeadersVisibility.None;
                MakeCellsActionable(tableView);
                before = new Button { Content = "Before" };
                var panel = new StackPanel();
                panel.Children.Add(before);
                panel.Children.Add(tableView);
                panel.Children.Add(new Button { Content = "After" });
                LoadContent(panel);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() => GetCellPeer(RequireFirstRow(tableView), 1).SetFocus());
            SettleLayout(tableView);

            // Find an offset whose first fully visible element is a group header with a cache element above it.
            for (double target = 2000.0; target < 2200.0 && !edgeIsHeader; target += 8.0)
            {
                ScrollBodyTo(tableView, ScrollAxis.Vertical, target);
                RunOnUIThread.Execute(() =>
                {
                    var repeater = GetRowsRepeater(tableView);
                    var edgeIndex = GetFirstFullyVisibleIndex(tableView);
                    var firstRealized = Enumerable.Range(0, VisualTreeHelper.GetChildrenCount(repeater))
                        .Select(i => repeater.GetElementIndex(VisualTreeHelper.GetChild(repeater, i) as UIElement))
                        .Where(index => index >= 0)
                        .DefaultIfEmpty(-1)
                        .Min();
                    edgeIsHeader = edgeIndex >= 0 && firstRealized >= 0 && firstRealized < edgeIndex &&
                        repeater.TryGetElement(edgeIndex) is TableViewGroupHeader;
                });
            }

            Verify.IsTrue(edgeIsHeader, "Precondition: the first fully visible element is a group header.");

            RunOnUIThread.Execute(() => Verify.IsTrue(before.Focus(FocusState.Keyboard), "Precondition: Before takes focus."));
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(GetRowsRepeater(tableView).TryGetElement(0), "Precondition: the remembered row is no longer realized.");
                Verify.IsTrue(FocusManager.TryMoveFocus(FocusNavigationDirection.Next,
                    new FindNextElementOptions { SearchRoot = tableView.XamlRoot.Content }), "Body Tab entry must move focus.");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(FocusManager.GetFocusedElement(tableView.XamlRoot) is TableViewGroupHeader,
                    "Precondition: Body Tab entry lands on the viewport group header.");

                // A focus move from within the table onto a row re-enters a cell only while the cell cursor is active.
                Verify.IsTrue(FocusManager.TryMoveFocus(FocusNavigationDirection.Down,
                    new FindNextElementOptions { SearchRoot = tableView.XamlRoot.Content }), "Down from the group header must move focus.");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var focused = FocusManager.GetFocusedElement(tableView.XamlRoot);
                Log.Comment($"Focused {focused?.GetType().Name}.");
                Verify.IsTrue(focused is TableViewRow,
                    "Landing on a group header must leave cell level, so the next row takes focus at row level.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies body Tab entry at cell level onto an already visible group header in an unscrolled table leaves cell level.")]
        public void VerifyBodyTabEntryOntoVisibleGroupHeaderLeavesCellLevel()
        {
            TableView tableView = null;
            Button before = null;

            RunOnUIThread.Execute(() =>
            {
                var source = TableViewSource.From(MakeManyItems(200));
                source.GroupBy(o => ((Person)o).Role);
                tableView = CreateTableViewWithColumns(source, height: 200, columns: new[]
                {
                    ("Name", new GridLength(150.0, GridUnitType.Pixel)),
                    ("Role", new GridLength(150.0, GridUnitType.Pixel)),
                });
                // Headers hidden: the body is the table's tab stop.
                tableView.HeadersVisibility = TableViewHeadersVisibility.None;
                MakeCellsActionable(tableView);
                before = new Button { Content = "Before" };
                var panel = new StackPanel();
                panel.Children.Add(before);
                panel.Children.Add(tableView);
                panel.Children.Add(new Button { Content = "After" });
                LoadContent(panel);
            });

            SettleLayout(tableView);
            ScrollBodyTo(tableView, ScrollAxis.Vertical, 2000.0);

            // Cell level on a record far below the top, which is then scrolled away.
            RunOnUIThread.Execute(() => GetCellPeer(RequireFirstRow(tableView), 1).SetFocus());
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => Verify.IsTrue(before.Focus(FocusState.Keyboard), "Precondition: Before takes focus."));
            ScrollBodyTo(tableView, ScrollAxis.Vertical, 0.0);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(GetRowsRepeater(tableView).TryGetElement(0) is TableViewGroupHeader,
                    "Precondition: group header 0 is the first element.");
                Verify.IsTrue(FocusManager.TryMoveFocus(FocusNavigationDirection.Next,
                    new FindNextElementOptions { SearchRoot = tableView.XamlRoot.Content }), "Body Tab entry must move focus.");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var header = FocusManager.GetFocusedElement(tableView.XamlRoot) as TableViewGroupHeader;
                Verify.IsNotNull(header, "Precondition: body Tab entry lands on a group header.");
                Verify.AreEqual(0, GetRowsRepeater(tableView).GetElementIndex(header),
                    "Precondition: body Tab entry lands on the visible group header 0.");
                Verify.IsTrue(FocusManager.TryMoveFocus(FocusNavigationDirection.Down,
                    new FindNextElementOptions { SearchRoot = tableView.XamlRoot.Content }), "Down from the group header must move focus.");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var focused = FocusManager.GetFocusedElement(tableView.XamlRoot);
                Log.Comment($"Focused {focused?.GetType().Name}.");
                Verify.IsTrue(focused is TableViewRow,
                    "Landing on a visible group header must leave cell level, so the next row takes focus at row level.");
            });
        }

        // The lowest repeater index among realized, enabled rows and group headers fully inside the body viewport.
        private static int GetFirstFullyVisibleIndex(TableView tableView)
        {
            var repeater = GetRowsRepeater(tableView);
            var scroller = GetBodyScroller(tableView);
            return Enumerable.Range(0, VisualTreeHelper.GetChildrenCount(repeater))
                .Select(i => VisualTreeHelper.GetChild(repeater, i) as Control)
                .Where(e => (e is TableViewRow || e is TableViewGroupHeader) &&
                    e.Visibility == Visibility.Visible && e.IsEnabled && e.ActualHeight > 0.0 &&
                    repeater.GetElementIndex(e) >= 0)
                .Where(e =>
                {
                    var top = e.TransformToVisual(scroller).TransformPoint(new Point(0.0, 0.0)).Y;
                    return top >= -0.5 && top + e.ActualHeight <= scroller.ViewportHeight + 0.5;
                })
                .Select(e => repeater.GetElementIndex(e))
                .DefaultIfEmpty(-1)
                .Min();
        }

        [TestMethod]
        [TestProperty("Description", "Verifies body Tab entry into a scrolled grouped body lands inside the viewport when a cache group header is the first realized element.")]
        public void VerifyBodyTabEntryLandsInViewportInGroupedTable()
        {
            TableView tableView = null;
            Button before = null;
            double offset = 0.0;
            bool cachedHeaderFirst = false;

            RunOnUIThread.Execute(() =>
            {
                // One row per group, so headers and rows alternate.
                var source = TableViewSource.From(MakeManyItems(200));
                source.GroupBy(o => ((Person)o).Role);
                tableView = CreateTableViewWithColumns(source, height: 200);
                // Headers hidden: the body is the table's tab stop.
                tableView.HeadersVisibility = TableViewHeadersVisibility.None;
                MakeCellsActionable(tableView);
                before = new Button { Content = "Before" };
                var panel = new StackPanel();
                panel.Children.Add(before);
                panel.Children.Add(tableView);
                panel.Children.Add(new Button { Content = "After" });
                LoadContent(panel);
            });

            SettleLayout(tableView);

            // Find an offset whose first realized element is a group header above the viewport.
            for (double target = 2000.0; target < 2200.0 && !cachedHeaderFirst; target += 8.0)
            {
                ScrollBodyTo(tableView, ScrollAxis.Vertical, target);
                RunOnUIThread.Execute(() =>
                {
                    var repeater = GetRowsRepeater(tableView);
                    var scroller = GetBodyScroller(tableView);
                    var first = Enumerable.Range(0, VisualTreeHelper.GetChildrenCount(repeater))
                        .Select(i => VisualTreeHelper.GetChild(repeater, i) as FrameworkElement)
                        .Where(e => e != null && repeater.GetElementIndex(e) >= 0)
                        .OrderBy(e => repeater.GetElementIndex(e))
                        .FirstOrDefault();
                    cachedHeaderFirst = first is TableViewGroupHeader header &&
                        header.TransformToVisual(scroller).TransformPoint(new Point(0.0, 0.0)).Y + header.ActualHeight <= 0.5;
                });
            }

            Verify.IsTrue(cachedHeaderFirst, "Precondition: a cache group header is the first realized element.");

            RunOnUIThread.Execute(() =>
            {
                offset = GetBodyScroller(tableView).VerticalOffset;
                Verify.IsTrue(before.Focus(FocusState.Keyboard), "Precondition: Before takes focus.");
                Verify.IsTrue(FocusManager.TryMoveFocus(FocusNavigationDirection.Next,
                    new FindNextElementOptions { SearchRoot = tableView.XamlRoot.Content }), "Body Tab entry must move focus.");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var scroller = GetBodyScroller(tableView);
                var focused = FocusManager.GetFocusedElement(tableView.XamlRoot) as Control;
                Log.Comment($"Focused {focused?.GetType().Name}.");
                Verify.IsTrue(focused is TableViewRow || focused is TableViewGroupHeader,
                    "Body Tab entry must land on a row or group header.");
                Verify.IsLessThanOrEqual(Math.Abs(scroller.VerticalOffset - offset), 20.5, "Body Tab entry must not scroll the body.");

                var top = focused.TransformToVisual(scroller).TransformPoint(new Point(0.0, 0.0)).Y;
                Verify.IsTrue(top >= -0.5 && top + focused.ActualHeight <= scroller.ViewportHeight + 0.5,
                    "Body Tab entry must land inside the viewport, not on a cache group header.");
            });
        }

        private (TableView Table, Button Before, StackPanel Panel) LoadFocusFixture(TableView tableView)
        {
            var before = new Button { Content = "Before" };
            var panel = new StackPanel();
            panel.Children.Add(before);
            panel.Children.Add(tableView);
            panel.Children.Add(new Button { Content = "After" });
            LoadContent(panel);
            return (tableView, before, panel);
        }

        private static bool IsWithin(DependencyObject element, DependencyObject ancestor)
        {
            for (var node = element; node != null; node = VisualTreeHelper.GetParent(node))
            {
                if (node == ancestor)
                {
                    return true;
                }
            }
            return false;
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that in a template without a body ScrollViewer, hiding the column headers while a header is focused moves focus to a row.")]
        public void VerifyHidingHeadersWithoutBodyScrollerMovesFocusToRow()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableViewWithColumns(height: 200);
                tableView.Columns[0].HeaderToolTip = "Tip";
                tableView.Template = (ControlTemplate)XamlReader.Load(
                    @"<ControlTemplate xmlns=""http://schemas.microsoft.com/winfx/2006/xaml/presentation""
                                       xmlns:x=""http://schemas.microsoft.com/winfx/2006/xaml""
                                       xmlns:t=""using:Microsoft.UI.Xaml.Controls.Tabular""
                                       TargetType=""t:TableView"">
                          <Grid>
                              <Grid.RowDefinitions><RowDefinition Height=""Auto""/><RowDefinition Height=""*""/></Grid.RowDefinitions>
                              <Border x:Name=""PART_HeaderRow"">
                                  <ScrollViewer x:Name=""PART_HeaderScroller"" HorizontalScrollMode=""Disabled"" VerticalScrollMode=""Disabled""
                                                HorizontalScrollBarVisibility=""Hidden"" VerticalScrollBarVisibility=""Disabled"">
                                      <t:TableViewCellsPanel x:Name=""PART_HeaderHost"" HorizontalAlignment=""Left""/>
                                  </ScrollViewer>
                              </Border>
                              <Grid Grid.Row=""1"">
                                  <ItemsRepeater x:Name=""PART_RowsRepeater""><ItemsRepeater.Layout><StackLayout/></ItemsRepeater.Layout></ItemsRepeater>
                                  <ContentControl x:Name=""PART_EmptyStatePresenter"" Visibility=""Collapsed"" IsTabStop=""False""/>
                              </Grid>
                          </Grid>
                      </ControlTemplate>");
                LoadFocusFixture(tableView);
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(tableView.FindVisualChildByName("PART_BodyScroller"), "Precondition: the template has no body scroller.");
                Verify.IsTrue(((Control)GetHeaderCell(tableView, 0)).Focus(FocusState.Keyboard), "Precondition: the header takes focus.");
                tableView.HeadersVisibility = TableViewHeadersVisibility.None;
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var focused = FocusManager.GetFocusedElement(tableView.XamlRoot) as DependencyObject;
                Log.Comment($"Focused {focused?.GetType().Name}.");
                Verify.IsTrue(focused is TableViewRow && IsWithin(focused, tableView), "Focus must move to a row of the table.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that hiding the column headers of an empty table while a header is focused moves focus to an EmptyTemplate Hyperlink.")]
        public void VerifyHidingHeadersOverEmptyStateFocusesHyperlink()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                var emptyTemplate = (DataTemplate)XamlReader.Load(
                    @"<DataTemplate xmlns=""http://schemas.microsoft.com/winfx/2006/xaml/presentation"">
                          <TextBlock>No people. <Hyperlink><Run Text=""Add one""/></Hyperlink></TextBlock>
                      </DataTemplate>");
                tableView = CreateTableView(itemsSource: new List<Person>(), emptyTemplate: emptyTemplate, height: 200);
                tableView.Columns[0].HeaderToolTip = "Tip";
                LoadFocusFixture(tableView);
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(((Control)GetHeaderCell(tableView, 0)).Focus(FocusState.Keyboard), "Precondition: the header takes focus.");
                tableView.HeadersVisibility = TableViewHeadersVisibility.None;
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var focused = FocusManager.GetFocusedElement(tableView.XamlRoot);
                Log.Comment($"Focused {focused?.GetType().Name}.");
                Verify.IsTrue(focused is Microsoft.UI.Xaml.Documents.Hyperlink, "Focus must move to the empty-state Hyperlink.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that once focus has left a header being hidden for the body, a later Tab out of the body in the same turn is not redirected back into the table.")]
        public void VerifyHeaderCollapseDoesNotRedirectLaterAppFocus()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableViewWithColumns(height: 200);
                tableView.Columns[0].HeaderToolTip = "Tip";
                // Local tab navigation makes XAML's rescue off the hidden header land in the body.
                tableView.TabNavigation = KeyboardNavigationMode.Local;
                LoadFocusFixture(tableView);
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(((Control)GetHeaderCell(tableView, 0)).Focus(FocusState.Keyboard), "Precondition: the header takes focus.");
                tableView.HeadersVisibility = TableViewHeadersVisibility.None;
                // The last row, not the first: a stale handler would redirect to the first row in view.
                Verify.IsTrue(((TableViewRow)GetRowsRepeater(tableView).TryGetElement(2)).Focus(FocusState.Programmatic), "Precondition: focus moves into the body.");
                FocusManager.TryMoveFocus(FocusNavigationDirection.Next, new FindNextElementOptions { SearchRoot = tableView.XamlRoot.Content });
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var focused = FocusManager.GetFocusedElement(tableView.XamlRoot) as Button;
                Log.Comment($"Focused {focused?.Content}.");
                Verify.AreEqual("After", focused?.Content as string, "A later Tab out of the body must not be redirected back into the table.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that hiding the column headers while a Button inside a header's HeaderTemplate has focus moves focus to the body entry row.")]
        public void VerifyHidingHeadersWithHeaderContentFocusedMovesFocusToBody()
        {
            TableView tableView = null;
            Button headerButton = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableViewWithColumns(height: 200);
                tableView.Columns[0].HeaderTemplate = (DataTemplate)XamlReader.Load(
                    @"<DataTemplate xmlns=""http://schemas.microsoft.com/winfx/2006/xaml/presentation"">
                          <Button Content=""Filter""/>
                      </DataTemplate>");
                LoadFocusFixture(tableView);
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                headerButton = FindVisualChildrenByType<Button>(GetHeaderCell(tableView, 0)).FirstOrDefault();
                Verify.IsNotNull(headerButton, "Precondition: the header template hosts a Button.");
                Verify.IsTrue(headerButton.Focus(FocusState.Keyboard), "Precondition: the header Button takes focus.");
                tableView.HeadersVisibility = TableViewHeadersVisibility.None;
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var focused = FocusManager.GetFocusedElement(tableView.XamlRoot) as DependencyObject;
                Log.Comment($"Focused {focused?.GetType().Name}.");
                Verify.IsTrue(focused is TableViewRow && IsWithin(focused, tableView), "Focus must move to a row of the table.");
                Verify.AreEqual(0, GetRowsRepeater(tableView).GetElementIndex((UIElement)focused), "Focus must move to the body entry row.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a cell-level body entry that another GettingFocus handler cancels leaves only the entry row armed at cell level.")]
        public void VerifyCancelledCellEntryLeavesOneCellLevelRow()
        {
            TableView tableView = null;
            Button before = null;
            StackPanel panel = null;
            TableViewRow first = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableViewWithColumns(MakeItems(), height: 300, columns: new[]
                {
                    ("Name", new GridLength(150.0, GridUnitType.Pixel)),
                    ("Role", new GridLength(150.0, GridUnitType.Pixel)),
                });
                tableView.HeadersVisibility = TableViewHeadersVisibility.None;
                MakeCellsActionable(tableView);
                (_, before, panel) = LoadFocusFixture(tableView);
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                first = (TableViewRow)GetRowsRepeater(tableView).TryGetElement(0);
                GetCellPeer(first, 1).SetFocus();
                Verify.IsFalse(first.IsTabStop, "Precondition: the first row is at cell level.");
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var third = (TableViewRow)GetRowsRepeater(tableView).TryGetElement(2);
                var provider = GetRowPeer(third).GetPattern(Microsoft.UI.Xaml.Automation.Peers.PatternInterface.SelectionItem)
                    as Microsoft.UI.Xaml.Automation.Provider.ISelectionItemProvider;
                provider.Select();
                Verify.IsTrue(before.Focus(FocusState.Keyboard), "Precondition: Before takes focus.");
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                TypedEventHandler<UIElement, GettingFocusEventArgs> cancel = (s, e) =>
                {
                    if (e.NewFocusedElement is DependencyObject target && IsWithin(target, tableView))
                    {
                        e.Cancel = true;
                    }
                };
                panel.GettingFocus += cancel;
                try
                {
                    FocusManager.TryMoveFocus(FocusNavigationDirection.Next, new FindNextElementOptions { SearchRoot = tableView.XamlRoot.Content });
                }
                finally
                {
                    panel.GettingFocus -= cancel;
                }
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreSame(before, FocusManager.GetFocusedElement(tableView.XamlRoot), "Precondition: the app cancelled the entry.");
                var armed = GetRealizedRows(tableView).Where(row => !row.IsTabStop).ToList();
                Log.Comment($"Rows at cell level: {armed.Count}.");
                Verify.IsTrue(first.IsTabStop, "The previously armed row must be released when the entry arms another row.");
                Verify.IsLessThanOrEqual(armed.Count, 1, "At most one row may be at cell level.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a one-row, headers-hidden table left at cell level stays reachable by Tab after every cell becomes inactive.")]
        public void VerifyCellLevelRowWithNoActionableCellStaysTabStop()
        {
            TableView tableView = null;
            Button before = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableViewWithColumns(new List<Person> { new Person { Name = "Solo", Role = "Only" } }, height: 200);
                tableView.HeadersVisibility = TableViewHeadersVisibility.None;
                MakeCellsActionable(tableView);
                before = LoadFocusFixture(tableView).Before;
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                GetCellPeer(RequireFirstRow(tableView), 0).SetFocus();
                Verify.IsFalse(FocusManager.GetFocusedElement(tableView.XamlRoot) is TableViewRow, "Precondition: a cell has focus.");
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => Verify.IsTrue(before.Focus(FocusState.Keyboard), "Precondition: Before takes focus."));
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                foreach (var column in tableView.Columns)
                {
                    column.CellContextFlyout = null;
                }
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                FocusManager.TryMoveFocus(FocusNavigationDirection.Next, new FindNextElementOptions { SearchRoot = tableView.XamlRoot.Content });
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var focused = FocusManager.GetFocusedElement(tableView.XamlRoot) as DependencyObject;
                Log.Comment($"Focused {focused?.GetType().Name}.");
                Verify.IsTrue(focused is TableViewRow && IsWithin(focused, tableView), "Tab from Before must enter the table at its row.");
            });
        }
    }

    // Category 5.2 of the TableView test plan: generated cell content.
    [TestClass]
    public class TableViewCellContentTests : TableViewApiTestBase
    {
        [TestMethod]
        [TestProperty("Description", "Verifies FontWeight set on the TableView reaches generated text cells.")]
        public void VerifyTableViewFontWeightReachesTextCells()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableViewShell(MakeItems(), 500, 260);
                tableView.Columns.Add(new TableViewColumn
                {
                    Header = "Name",
                    DisplayMemberBinding = new Binding { Path = new PropertyPath("Name") },
                });
                // Bold, not SemiBold: the header is already SemiBold.
                tableView.FontWeight = Microsoft.UI.Text.FontWeights.Bold;
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var text = GetCellContent(GetRowCell(RequireFirstRow(tableView), 0)) as TextBlock;
                Verify.IsNotNull(text, "DisplayMemberBinding must generate the TextBlock, not a template presenter.");
                Verify.AreEqual<object>(DependencyProperty.UnsetValue, text.ReadLocalValue(TextBlock.FontWeightProperty),
                    "Generated text must leave FontWeight unset so the table's value can inherit.");
                Verify.AreEqual(Microsoft.UI.Text.FontWeights.Bold.Weight, text.FontWeight.Weight,
                    "A text cell must not set a local FontWeight that blocks the TableView's value.");
                tableView.FontWeight = Microsoft.UI.Text.FontWeights.Normal;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var text = (TextBlock)GetCellContent(GetRowCell(RequireFirstRow(tableView), 0));
                Verify.AreEqual(Microsoft.UI.Text.FontWeights.Normal.Weight, text.FontWeight.Weight,
                    "Generated text must also inherit a later change to the table's FontWeight.");
                Verify.AreEqual<object>(DependencyProperty.UnsetValue, text.ReadLocalValue(TextBlock.FontWeightProperty));
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies DisplayMemberBinding generates single-line, vertically centered text whose measured height does not grow for long values.")]
        public void VerifyGeneratedTextCellMetrics()
        {
            TableView tableView = null;
            var items = new List<Person>
            {
                new Person { Name = "Al", Role = "R" },
                new Person { Name = VeryLongText, Role = "R" },
            };

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableViewShell(items, 180, 260);
                tableView.Columns.Add(new TableViewColumn
                {
                    Header = "Name",
                    Width = new GridLength(90),
                    DisplayMemberBinding = new Binding { Path = new PropertyPath("Name") },
                });
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var rows = GetRealizedRows(tableView);
                var shortRow = rows.Single(row => ReferenceEquals(row.DataContext, items[0]));
                var longRow = rows.Single(row => ReferenceEquals(row.DataContext, items[1]));
                var shortText = GetCellContent(GetRowCell(shortRow, 0)) as TextBlock;
                var longText = GetCellContent(GetRowCell(longRow, 0)) as TextBlock;
                Verify.IsNotNull(shortText, "The short binding value must generate a TextBlock.");
                Verify.IsNotNull(longText, "The long binding value must generate a TextBlock.");
                Verify.AreEqual(items[0].Name, shortText.Text);
                Verify.AreEqual(items[1].Name, longText.Text, "The full value must reach the text cell before trimming.");
                Verify.AreEqual(VerticalAlignment.Center, longText.VerticalAlignment);
                Verify.AreEqual(TextWrapping.NoWrap, longText.TextWrapping);
                Verify.AreEqual(TextTrimming.CharacterEllipsis, longText.TextTrimming);
                Verify.IsGreaterThan(shortText.ActualHeight, 0.0, "The comparison must use measured cells.");
                Verify.IsGreaterThan(longText.ActualWidth, 0.0, "The long cell must have been arranged.");
                Verify.IsTrue(longText.ActualWidth <= 90.0, "The long text must be constrained by the narrow column.");
                Verify.AreEqual(shortText.ActualHeight, longText.ActualHeight,
                    "A long value must stay on one line rather than increasing the generated cell's height.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a template cell is hosted by the cell wrapper and renders the row's data item.")]
        public void VerifyTemplateCellRendersRowItem()
        {
            TableView tableView = null;
            List<Person> items = null;

            RunOnUIThread.Execute(() =>
            {
                items = MakeItems();
                tableView = CreateTemplateColumnTable(items);
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var row = RequireFirstRow(tableView);
                var wrapper = GetRowCell(row, 0);

                var presenter = GetCellContent(wrapper) as ContentPresenter;
                Verify.IsNotNull(presenter, "A template column generates a ContentPresenter hosted by the cell wrapper.");
                Verify.IsNotNull(presenter.ContentTemplate, "The presenter should carry the column's CellTemplate.");

                // The item reaches the template through the presenter's inherited DataContext. That is
                // asserted directly rather than through ContentPresenter.Content - see the remark in the
                // test plan: the Content binding the product installs never evaluates, and rendering
                // works entirely by inheritance. Asserting Content here would pin a mechanism the
                // product does not actually use.
                Verify.AreEqual(items[0], presenter.DataContext,
                    "A template cell must resolve the row's data item, or its template binds against nothing.");

                var inner = presenter.FindVisualChildByType<TextBlock>();
                Verify.IsNotNull(inner, "The CellTemplate should have inflated inside the presenter.");
                Verify.AreEqual(items[0].Name, inner.Text,
                    "A template cell must render the values of the row's data item.");
            });
        }
    }

    // Category 5.3 of the TableView test plan: recycling.
    [TestClass]
    public class TableViewRowRecyclingTests : TableViewApiTestBase
    {
        [TestMethod]
        [TestProperty("Description", "Verifies recycled text-template and template cells show the values of the items they now represent.")]
        public void VerifyRecycledCellsShowNewItemValues()
        {
            // Both template columns are checked in one table: the text template's TextBlock and the
            // presenter's inherited DataContext. Category 3 covers the other route, an app-authored
            // GenerateElementCore override.
            TableView tableView = null;
            List<Person> items = null;

            RunOnUIThread.Execute(() =>
            {
                items = MakeManyItems(120);
                tableView = CreateMixedColumnTable(items);
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var before = GetRealizedRows(tableView).Select(row => row.DataContext).ToList();
                Verify.IsGreaterThan(before.Count, 0, "Rows should be realized before scrolling.");
                Log.Comment($"{before.Count} rows realized before scrolling.");
            });

            ScrollBodyTo(tableView, ScrollAxis.Vertical, 1600.0);

            RunOnUIThread.Execute(() =>
            {
                var rows = GetRealizedRows(tableView);
                Verify.IsGreaterThan(rows.Count, 0, "Rows should still be realized after scrolling.");

                bool sawRecycledItem = false;

                foreach (var row in rows)
                {
                    var item = row.DataContext as Person;
                    Verify.IsNotNull(item, "Every realized row must carry a data item after scrolling.");

                    if (items.IndexOf(item) > 4)
                    {
                        sawRecycledItem = true;
                    }

                    var text = GetCellTextBlock(GetRowCell(row, 0));
                    Verify.AreEqual(item.Name, text.Text,
                        "A recycled text cell must show the value of the item its row now represents.");

                    var presenter = GetCellContent(GetRowCell(row, 1)) as ContentPresenter;
                    Verify.IsNotNull(presenter, "The template column should generate a ContentPresenter.");

                    // Asserted on the rendered output rather than on ContentPresenter.Content: the
                    // Content binding the product installs never evaluates (see 5.2), so the item
                    // reaches the template purely through the presenter's inherited DataContext. The
                    // rendered text is what the user sees either way.
                    Verify.AreEqual(item, presenter.DataContext,
                        "A recycled template cell must resolve the item its row now represents.");

                    var templateText = presenter.FindVisualChildByType<TextBlock>();
                    Verify.IsNotNull(templateText, "The CellTemplate should have inflated inside the presenter.");
                    Verify.AreEqual(item.Name, templateText.Text,
                        "A recycled template cell must render the values of the item its row now represents.");
                }

                // Without this the loop above would pass on a table that never scrolled and never
                // recycled anything.
                Verify.IsTrue(sawRecycledItem,
                    "Precondition: scrolling must have brought later items into realization.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies banding follows the index a recycled row now occupies, not the one it had before.")]
        public void VerifyRecycledRowRebandsForItsNewIndex()
        {
            // Banding is the one row visual that is index-dependent rather than item-dependent, which is
            // why it needs a recycle test of its own while the rest are covered by the data assertions.
            TableView tableView = null;
            List<Person> items = null;
            // Brushes are DependencyObjects, so they must be created on the UI thread.
            SolidColorBrush baseBrush = null;
            SolidColorBrush alternateBrush = null;

            RunOnUIThread.Execute(() =>
            {
                items = MakeManyItems(120);
                tableView = CreateTableViewWithColumns(items);
                baseBrush = new SolidColorBrush(Colors.LightGray);
                alternateBrush = new SolidColorBrush(Colors.LightBlue);
                tableView.RowBackground = baseBrush;
                tableView.AlternatingRowBackground = alternateBrush;
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() => VerifyBanding(tableView, items, baseBrush, alternateBrush, "before scrolling"));

            ScrollBodyTo(tableView, ScrollAxis.Vertical, 1600.0);

            RunOnUIThread.Execute(() =>
            {
                var indices = GetRealizedRows(tableView)
                    .Select(row => items.IndexOf(row.DataContext as Person))
                    .ToList();
                Log.Comment($"Realized item indices after scrolling: {string.Join(", ", indices)}.");

                Verify.IsTrue(indices.Any(index => index > 4),
                    "Precondition: scrolling must have brought later items into realization.");

                // Both parities must appear, or a banding bug that ignored the index entirely could
                // still pass by accident.
                Verify.IsTrue(indices.Any(index => index % 2 == 0) && indices.Any(index => index % 2 != 0),
                    "Precondition: both even and odd rows must be realized for the parity check to mean anything.");

                VerifyBanding(tableView, items, baseBrush, alternateBrush, "after scrolling");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a recycled row does not carry the selection visual of the row it previously hosted.")]
        public void VerifyRecycledRowDoesNotInheritPreviousSelectionVisual()
        {
            TableView tableView = null;
            List<Person> items = null;

            RunOnUIThread.Execute(() =>
            {
                items = MakeManyItems(120);
                tableView = CreateTableViewWithColumns(items);
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                tableView.Select(0);
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var row = RequireFirstRow(tableView);
                Verify.IsTrue(row.IsSelected, "Precondition: the selected row must report IsSelected before scrolling.");
                var highContrast = new global::Windows.UI.ViewManagement.AccessibilitySettings().HighContrast;
                Verify.AreEqual(highContrast ? "HighContrastSelected" : "Selected", GetCommonState(row),
                    "Precondition: the selected row must be in the Selected state before scrolling.");
            });

            ScrollBodyTo(tableView, ScrollAxis.Vertical, 1600.0);

            RunOnUIThread.Execute(() =>
            {
                var rows = GetRealizedRows(tableView);
                Verify.IsGreaterThan(rows.Count, 0, "Rows should still be realized after scrolling.");

                Verify.IsFalse(rows.Any(row => ReferenceEquals(row.DataContext, items[0])),
                    "Precondition: the selected item must have scrolled out of realization.");

                // Selection belongs to the item, not to the container. If the container kept the visual,
                // rows would highlight and un-highlight as the user scrolls, tracking position rather
                // than data.
                foreach (var row in rows)
                {
                    Verify.IsFalse(row.IsSelected,
                        "A recycled row hosting an unselected item must not report IsSelected.");

                    // The DP and the visual state are updated by two separate calls, so a regression can
                    // leave one correct and the other stale. Both are asserted.
                    Verify.AreEqual("Normal", GetCommonState(row),
                        "A recycled row hosting an unselected item must not keep a Selected* visual state.");
                }
            });
        }
    }

    // Category 5.4 of the TableView test plan: row backgrounds and gridlines.
    [TestClass]
    public class TableViewRowVisualsTests : TableViewApiTestBase
    {
        [TestMethod]
        [TestProperty("Description", "Verifies RowBackground alone fills every row and AlternatingRowBackground then overrides only odd rows.")]
        public void VerifyRowBackgroundAloneFillsEveryRowAndAlternatingStripesOddRows()
        {
            // The interesting behavior is the precedence between the two brushes, which neither of them
            // exhibits alone: RowBackground is the base for every row, and AlternatingRowBackground
            // overrides odd rows only when it is also set (WPF DataGrid parity).
            TableView tableView = null;
            List<Person> items = null;
            // Brushes are DependencyObjects, so they must be created on the UI thread.
            SolidColorBrush baseBrush = null;
            SolidColorBrush alternateBrush = null;

            RunOnUIThread.Execute(() =>
            {
                items = MakeManyItems(6);
                tableView = CreateTableViewWithColumns(items);
                baseBrush = new SolidColorBrush(Colors.LightGray);
                alternateBrush = new SolidColorBrush(Colors.LightBlue);
                tableView.RowBackground = baseBrush;
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var rows = GetRealizedRows(tableView);
                Verify.IsGreaterThan(rows.Count, 1, "Several rows should be realized.");

                // The regression this catches: treating RowBackground as the *even* brush, which stripes
                // the table with the theme background on odd rows even though the app asked for one
                // uniform colour.
                foreach (var row in rows)
                {
                    Verify.AreEqual(baseBrush, row.Background,
                        "RowBackground alone must fill every row uniformly, odd rows included.");
                }

                tableView.AlternatingRowBackground = alternateBrush;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() => VerifyBanding(tableView, items, baseBrush, alternateBrush, "after setting AlternatingRowBackground"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies background brush changes after load repaint realized rows, including clearing back to the theme brush.")]
        public void VerifyRowBackgroundChangeAfterLoadUpdatesLive()
        {
            TableView tableView = null;
            List<Person> items = null;
            // Brushes are DependencyObjects, so they must be created on the UI thread.
            SolidColorBrush firstBrush = null;
            SolidColorBrush secondBrush = null;

            RunOnUIThread.Execute(() =>
            {
                items = MakeManyItems(6);
                tableView = CreateTableViewWithColumns(items);
                firstBrush = new SolidColorBrush(Colors.LightGray);
                secondBrush = new SolidColorBrush(Colors.Khaki);
                tableView.RowBackground = firstBrush;
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                foreach (var row in GetRealizedRows(tableView))
                {
                    Verify.AreEqual(firstBrush, row.Background, "Precondition: the initial brush must be applied.");
                }

                tableView.RowBackground = secondBrush;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                foreach (var row in GetRealizedRows(tableView))
                {
                    Verify.AreEqual(secondBrush, row.Background,
                        "Changing RowBackground on a loaded control must repaint already-realized rows.");
                }

                tableView.RowBackground = null;
                tableView.AlternatingRowBackground = null;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                // Clearing runs a different path from setting - the local value is cleared before the
                // brush is chosen - so it is the only way to exercise the restore-the-theme-brush branch.
                foreach (var row in GetRealizedRows(tableView))
                {
                    Verify.AreNotEqual(secondBrush, row.Background,
                        "Clearing both brushes must release the banding fill and let the theme row background show.");
                }
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies each GridLinesVisibility value draws exactly the separators it names.")]
        public void VerifyGridLinesVisibilityDrawsExpectedSeparators()
        {
            // The two axes are driven by two different mechanisms - the row's own BorderThickness for the
            // horizontal line, a per-cell Border for the vertical ones - so getting one right and the
            // other wrong is the likely regression.
            //
            // The enum is deliberately not in alphabetical or visual order (All=0, Horizontal=1, None=2,
            // Vertical=3) because it mirrors WPF's DataGridGridLinesVisibility for persisted casts, so
            // these cases are walked by name and never by numeric order.
            var cases = new[]
            {
                (Value: TableViewGridLinesVisibility.All, Horizontal: true, Vertical: true),
                (Value: TableViewGridLinesVisibility.Horizontal, Horizontal: true, Vertical: false),
                (Value: TableViewGridLinesVisibility.Vertical, Horizontal: false, Vertical: true),
                (Value: TableViewGridLinesVisibility.None, Horizontal: false, Vertical: false),
            };

            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableViewWithColumns();
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            foreach (var testCase in cases)
            {
                var current = testCase;

                RunOnUIThread.Execute(() =>
                {
                    tableView.GridLinesVisibility = current.Value;
                    Content.UpdateLayout();
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    var row = RequireFirstRow(tableView);
                    var wrapper = GetRowCell(row, 0);

                    Log.Comment($"{current.Value}: row border {row.BorderThickness.Bottom}, cell border {wrapper.BorderThickness.Right}.");

                    // "On" is asserted as non-zero rather than as an exact thickness: it comes from
                    // ClearValue falling back to the TableViewRow style, which an app may legitimately
                    // restyle. Pinning the value would make a restyle look like a product regression.
                    // "Off" is a genuine zero and is asserted exactly.
                    if (current.Horizontal)
                    {
                        Verify.IsGreaterThan(row.BorderThickness.Bottom, 0.0,
                            $"{current.Value} must draw the horizontal row separator.");
                    }
                    else
                    {
                        Verify.AreEqual(0.0, row.BorderThickness.Bottom,
                            $"{current.Value} must draw no horizontal row separator.");
                    }

                    if (current.Vertical)
                    {
                        Verify.IsGreaterThan(wrapper.BorderThickness.Right, 0.0,
                            $"{current.Value} must draw the vertical cell separator.");
                        Verify.IsNotNull(wrapper.BorderBrush,
                            $"{current.Value} must give the vertical separator a brush, or it draws nothing.");
                    }
                    else
                    {
                        Verify.AreEqual(0.0, wrapper.BorderThickness.Right,
                            $"{current.Value} must draw no vertical cell separator.");
                    }
                });
            }
        }
    }

    // Category 5.5 of the TableView test plan: visual states.
    //
    // State is read from VisualStateManager.GetVisualStateGroups(PART_RootBorder) rather than by
    // comparing brushes: the groups live on the template root, and several states share a brush, so the
    // state name is the only unambiguous observable.
    [TestClass]
    public class TableViewRowVisualStateTests : TableViewApiTestBase
    {
        [TestMethod]
        [TestProperty("Description", "Verifies selection enters the Selected state and that disabling a selected row gives SelectedDisabled.")]
        public void VerifyRowSelectedVisualStateAndDisabledPrecedence()
        {
            // The contract worth testing is the precedence between two orthogonal conditions, which
            // neither a selection-only nor a disabled-only test covers. Collapsing them would render a
            // selected row in a disabled table either as interactive-looking, or as plain disabled with
            // the selection invisible.
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableViewWithColumns();
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                tableView.Select(0);
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var rows = GetRealizedRows(tableView);
                Verify.IsGreaterThan(rows.Count, 1, "Several rows should be realized.");

                var highContrast = new global::Windows.UI.ViewManagement.AccessibilitySettings().HighContrast;
                Verify.AreEqual(highContrast ? "HighContrastSelected" : "Selected", GetCommonState(rows[0]),
                    "A selected row enters the theme-specific selected state.");
                Verify.AreEqual("Normal", GetCommonState(rows[1]), "An unselected row stays Normal.");

                // Set on the TableView, not on the rows: that is what an app does, and it additionally
                // asserts IsEnabled reaches the rows at all.
                tableView.IsEnabled = false;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            // Second settle. An ancestor IsEnabled change reaches the rows and updates their visual state
            // one full layout + idle pass LATER than the change itself. With only one settle this test
            // failed in isolation and passed when run after its sibling classes (whose extra pumping hid
            // the gap) - which briefly looked like a product bug. It is not: the state does converge, and
            // a real app simply renders it on the next frame. Do not remove this settle.
            RunOnUIThread.Execute(() => Content.UpdateLayout());
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var rows = GetRealizedRows(tableView);

                // Logged permanently: this separates "IsEnabled never reached the rows" from "the rows
                // know they are disabled but never updated their state".
                Log.Comment($"tableView.IsEnabled={tableView.IsEnabled}; row0.IsEnabled={rows[0].IsEnabled}; row1.IsEnabled={rows[1].IsEnabled}.");
                Verify.IsFalse(rows[0].IsEnabled, "Precondition: disabling the TableView must reach its rows.");

                Verify.AreEqual("SelectedDisabled", GetCommonState(rows[0]),
                    "Disabling a table with a selected row must give SelectedDisabled - not Disabled, which would lose the selection, and not Selected, which would still look interactive.");
                Verify.AreEqual("Disabled", GetCommonState(rows[1]),
                    "An unselected row in a disabled table enters Disabled.");
            });
        }
    }
}
