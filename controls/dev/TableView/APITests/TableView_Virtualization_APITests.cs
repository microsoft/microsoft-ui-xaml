// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Tabular;
using Microsoft.UI.Xaml.Data;
using MUXControlsTestApp.Utilities;
using System;
using System.Collections.Generic;
using System.Linq;

using WEX.Logging.Interop;
using WEX.TestExecution;
using WEX.TestExecution.Markup;

using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.TableViewTestHelpers;
using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.TableViewRowTestHelpers;
using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.TableViewShapingTestHelpers;
using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.TableViewVirtualizationTestHelpers;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    // Category 15 of the TableView test plan: virtualization safety.
    //
    // SUBJECT. Only the ways TableView could DEFEAT the virtualization it sits on, plus the one axis
    // it deliberately does not virtualize. Row virtualization itself is ItemsRepeater + StackLayout,
    // and scrolling is ScrollViewer; re-asserting either here would test another control. Plan
    // section 15.0 lists the four backlog items dropped on that basis.
    [TestClass]
    public class TableViewVirtualizationTests : TableViewApiTestBase
    {
        #region 15.1 Row virtualization is not defeated

        [TestMethod]
        [TestProperty("Description", "Verifies a source of thousands of items realizes only a viewport-sized set of rows.")]
        public void VerifyLargeSourceRealizesBoundedRowCount()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateVirtualizationTable(MakeManyItems(LargeSourceCount));
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var realized = RealizedElementCount(tableView);
                var bound = RealizationBound(tableView);

                if (bound <= 0)
                {
                    return;
                }

                Log.Comment($"Source {LargeSourceCount}, realized {realized}, bound {bound}.");

                Verify.IsGreaterThan(realized, 0, "The viewport must be filled.");
                Verify.IsLessThanOrEqual(realized, bound,
                    $"Realization must stay inside the viewport-plus-cache bound; realized {realized}, bound {bound}.");
                Verify.IsLessThan(realized, LargeSourceCount,
                    "A large source must not realize one container per item.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a long scroll grows neither the realized set nor the container pool.")]
        public void VerifyRealizedRowCountStaysBoundedAfterLongScroll()
        {
            TableView tableView = null;
            var bound = 0;
            var containersAtStart = 0;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateVirtualizationTable(MakeManyItems(LargeSourceCount));
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                bound = RealizationBound(tableView);
                containersAtStart = GetRealizedRows(tableView).Count;
                Log.Comment($"Before scrolling: realized {RealizedElementCount(tableView)}, containers {containersAtStart}, bound {bound}.");
            });

            if (bound <= 0)
            {
                return;
            }

            var scrollable = 0.0;
            RunOnUIThread.Execute(() => scrollable = GetBodyScroller(tableView)?.ScrollableHeight ?? 0.0);

            // Ten hops across the whole source. A retained container shows up as a pool that grows
            // with the distance scrolled, which a single scroll would not expose.
            for (var hop = 1; hop <= 10; hop++)
            {
                ScrollBodyTo(tableView, ScrollAxis.Vertical, scrollable * hop / 11.0);

                RunOnUIThread.Execute(() =>
                {
                    var realized = RealizedElementCount(tableView);
                    var containers = GetRealizedRows(tableView).Count;
                    Log.Comment($"Hop {hop}: realized {realized}, containers {containers}.");

                    Verify.IsGreaterThan(realized, 0, $"Rows must still be realized at hop {hop}.");
                    Verify.IsLessThanOrEqual(realized, bound,
                        $"Realization must stay bounded at hop {hop}; realized {realized}, bound {bound}.");
                });
            }

            RunOnUIThread.Execute(() =>
            {
                var containersAtEnd = GetRealizedRows(tableView).Count;

                // GetRealizedRows walks the visual tree deliberately here: a cleared container stays
                // parented to the repeater's panel, so this counts the POOL, which is exactly the
                // number that leaks if the prepare/clear path retains rows.
                Log.Comment($"Containers parented: {containersAtStart} at start, {containersAtEnd} after ten hops.");

                Verify.IsLessThanOrEqual(containersAtEnd, bound,
                    $"The container pool must not grow with the distance scrolled; {containersAtStart} at start, {containersAtEnd} at end, bound {bound}.");
            });
        }

        #endregion

        #region 15.2 Columns are deliberately not virtualized

        [TestMethod]
        [TestProperty("Description", "Verifies every column keeps a header and a cell on every realized row at the supported column ceiling.")]
        public void VerifySupportedColumnCountRealizesEveryCell()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateVirtualizationTable(MakeManyItems(60), SupportedColumnCeiling);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() => VerifyEveryColumnIsRealized(tableView, "before scrolling"));

            var scroller = default(ScrollViewer);
            RunOnUIThread.Execute(() =>
            {
                scroller = GetBodyScroller(tableView);
                if (scroller == null)
                {
                    return;
                }

                Verify.IsGreaterThan(scroller.ScrollableWidth, 0.0,
                    "Precondition: 50 columns must overflow the viewport horizontally.");

                scroller.ChangeView(scroller.ScrollableWidth, null, null, true);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() => VerifyEveryColumnIsRealized(tableView, "scrolled to the far edge"));
        }

        #endregion

        #region StartBringItemIntoView

        [TestMethod]
        [TestProperty("Description", "Verifies StartBringItemIntoView realizes a far row and scrolls it fully into the body viewport.")]
        public void VerifyStartBringItemIntoViewRealizesAndShowsAFarRow()
        {
            const int target = 400;
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateVirtualizationTable(MakeManyItems(500));
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(GetRowsRepeater(tableView).TryGetElement(target), "Precondition: the target row starts unrealized.");
                tableView.StartBringItemIntoView(target, new BringIntoViewOptions { AnimationDesired = false });
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var row = GetRowsRepeater(tableView).TryGetElement(target) as TableViewRow;
                Verify.IsNotNull(row, "The target row must be realized.");
                Verify.AreEqual($"Person {target}", (row?.DataContext as Person)?.Name, "The realized row must be the target item.");

                var scroller = GetBodyScroller(tableView);
                var top = row.TransformToVisual(scroller).TransformPoint(new global::Windows.Foundation.Point(0, 0)).Y;
                Log.Comment($"Target row top {top}, height {row.ActualHeight}, viewport {scroller.ViewportHeight}.");
                Verify.IsTrue(top >= -0.5 && top + row.ActualHeight <= scroller.ViewportHeight + 0.5,
                    "The target row must lie fully inside the body viewport.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies StartBringItemIntoView rejects an index outside the displayed projection.")]
        public void VerifyStartBringItemIntoViewRejectsAnInvalidIndex()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateVirtualizationTable(MakeManyItems(20));
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.Throws<ArgumentException>(() => tableView.StartBringItemIntoView(-1, null), "A negative index must throw.");
                Verify.Throws<ArgumentException>(() => tableView.StartBringItemIntoView(20, null), "An index past the last row must throw.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies StartBringItemIntoView honours VerticalAlignmentRatio 0.5 by centring the row in the body viewport.")]
        public void VerifyStartBringItemIntoViewCentresWithAlignmentRatio()
        {
            const int target = 250;
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateVirtualizationTable(MakeManyItems(500));
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() => tableView.StartBringItemIntoView(target,
                new BringIntoViewOptions { AnimationDesired = false, VerticalAlignmentRatio = 0.5 }));

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var row = RequireVisibleRow(tableView, target);
                var scroller = GetBodyScroller(tableView);
                var centre = RowTop(row, scroller) + row.ActualHeight / 2;
                Log.Comment($"Row centre {centre}, viewport centre {scroller.ViewportHeight / 2}.");
                Verify.IsTrue(Math.Abs(centre - scroller.ViewportHeight / 2) <= row.ActualHeight,
                    "A 0.5 vertical alignment ratio must centre the row in the viewport.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies StartBringItemIntoView with a frozen leading column scrolls only vertically, leaving HorizontalOffset unchanged.")]
        public void VerifyStartBringItemIntoViewKeepsHorizontalOffsetWithFrozenColumns()
        {
            const int target = 300;
            TableView tableView = null;
            double horizontalBefore = 0.0;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateVirtualizationTable(MakeManyItems(500), columnCount: 10);
                tableView.Columns[0].FrozenEdge = TableViewFrozenEdge.Leading;
                LoadContent(tableView);
            });

            SettleLayout(tableView);
            ScrollBodyTo(tableView, ScrollAxis.Horizontal, 200);

            RunOnUIThread.Execute(() =>
            {
                horizontalBefore = GetBodyScroller(tableView).HorizontalOffset;
                tableView.StartBringItemIntoView(target, new BringIntoViewOptions { AnimationDesired = false });
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                RequireVisibleRow(tableView, target);
                Verify.IsTrue(Math.Abs(GetBodyScroller(tableView).HorizontalOffset - horizontalBefore) < 0.5,
                    "Bringing a row into view must not scroll horizontally.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies StartBringItemIntoView takes a grouped projection index from IndexOf and shows that item's row.")]
        public void VerifyStartBringItemIntoViewWithGroupedIndex()
        {
            TableView tableView = null;
            List<Person> items = null;

            RunOnUIThread.Execute(() =>
            {
                items = MakeManyItems(300);
                for (var i = 0; i < items.Count; i++)
                {
                    items[i].Role = $"Mod {i % 3}";
                }

                tableView = CreateVirtualizationTable(new List<Person>());
                tableView.ItemsSource = TableViewShapingTestHelpers.MakeShapingView(items, "Role").View;
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            int index = -1;
            RunOnUIThread.Execute(() =>
            {
                index = tableView.IndexOf(items[250]);
                Verify.IsGreaterThan(index, 100, "Precondition: the item sits in the second group, below the first group's rows.");
                tableView.StartBringItemIntoView(index, new BringIntoViewOptions { AnimationDesired = false });
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
                Verify.AreSame(items[250], RequireVisibleRow(tableView, index).DataContext, "The row at the grouped index must be the target item."));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies StartBringItemIntoView called before Loaded shows the row after a single idle, with no forced layout pass.")]
        public void VerifyStartBringItemIntoViewBeforeLoaded()
        {
            const int target = 300;
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateVirtualizationTable(MakeManyItems(500));
                tableView.StartBringItemIntoView(target, new BringIntoViewOptions { AnimationDesired = false });
                // Hosted without LoadContent's synchronous UpdateLayout, so only the normal layout passes run.
                EnsureTabularControlsResources();
                Content = tableView;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() => RequireVisibleRow(tableView, target));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies an ItemsSource swap before layout cancels a pending StartBringItemIntoView.")]
        public void VerifyItemsSourceSwapCancelsPendingBringIntoView()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateVirtualizationTable(MakeManyItems(500));
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                tableView.StartBringItemIntoView(400, new BringIntoViewOptions { AnimationDesired = false });
                tableView.ItemsSource = MakeManyItems(500);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(0.0, GetBodyScroller(tableView).VerticalOffset, "The request for the old source must not scroll the new one.");
                Verify.IsNull(GetRowsRepeater(tableView).TryGetElement(400), "The old request must not realize the far row.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a StartBringItemIntoView request replaced by app code while the far row it realized is laid out releases that row as the repeater's anchor: the viewport keeps its rows and the realized rows follow a later scroll.")]
        public void VerifyBringIntoViewReplacedDuringLayoutReleasesAnchor()
        {
            VerifyBringIntoViewInterruptedDuringLayoutReleasesAnchor(
                tableView => tableView.StartBringItemIntoView(0, new BringIntoViewOptions { AnimationDesired = false }));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a StartBringItemIntoView request cancelled by an ItemsSource swap while the far row it realized is laid out releases that row as the repeater's anchor: the viewport keeps its rows and the realized rows follow a later scroll.")]
        public void VerifyBringIntoViewCancelledDuringLayoutReleasesAnchor()
        {
            VerifyBringIntoViewInterruptedDuringLayoutReleasesAnchor(tableView => tableView.ItemsSource = MakeManyItems(500));
        }

        // interrupt runs from LayoutUpdated, which the attempt's UpdateLayout of the far row it realized raises.
        private void VerifyBringIntoViewInterruptedDuringLayoutReleasesAnchor(Action<TableView> interrupt)
        {
            const int target = 400;
            TableView tableView = null;
            bool interrupted = false;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateVirtualizationTable(MakeManyItems(500));
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var repeater = GetRowsRepeater(tableView);
                Verify.IsNull(repeater.TryGetElement(target), "Precondition: the target row starts unrealized.");
                EventHandler<object> onLayoutUpdated = null;
                onLayoutUpdated = (sender, args) =>
                {
                    if (!interrupted && repeater.TryGetElement(target) != null)
                    {
                        interrupted = true;
                        tableView.LayoutUpdated -= onLayoutUpdated;
                        interrupt(tableView);
                    }
                };
                tableView.LayoutUpdated += onLayoutUpdated;
                tableView.StartBringItemIntoView(target, new BringIntoViewOptions { AnimationDesired = false });
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(interrupted, "Precondition: the request was interrupted while its row was laid out.");
                Verify.IsTrue(GetBodyScroller(tableView).VerticalOffset < 0.5, "The interrupted request must not scroll.");
                Verify.IsNotNull(GetRowsRepeater(tableView).TryGetElement(0), "The top rows must be realized.");
            });

            ScrollBodyTo(tableView, ScrollAxis.Vertical, 2000.0);

            RunOnUIThread.Execute(() =>
            {
                var repeater = GetRowsRepeater(tableView);
                var scroller = GetBodyScroller(tableView);
                var visible = GetRealizedRows(tableView).Where(row =>
                {
                    if (repeater.GetElementIndex(row) < 0)
                    {
                        return false;
                    }
                    var top = RowTop(row, scroller);
                    return top + row.ActualHeight > 0.5 && top < scroller.ViewportHeight - 0.5;
                }).ToList();
                Verify.IsGreaterThan(visible.Count, 0, "The realized rows must follow the scroll; a stuck anchor leaves the viewport blank.");
            });

            ScrollBodyTo(tableView, ScrollAxis.Vertical, 0.0);

            RunOnUIThread.Execute(() =>
            {
                var repeater = GetRowsRepeater(tableView);
                Verify.IsNull(repeater.TryGetElement(target), "The row the interrupted request realized must have been released.");
                Verify.IsNotNull(repeater.TryGetElement(0), "The top rows must stay realized; a stuck anchor leaves the viewport blank.");
            });
        }

        private static double RowTop(FrameworkElement row, ScrollViewer scroller)
            => row.TransformToVisual(scroller).TransformPoint(new global::Windows.Foundation.Point(0, 0)).Y;

        private static TableViewRow RequireVisibleRow(TableView tableView, int index)
        {
            var row = GetRowsRepeater(tableView).TryGetElement(index) as TableViewRow;
            Verify.IsNotNull(row, $"Row {index} must be realized.");
            var scroller = GetBodyScroller(tableView);
            var top = row == null ? double.NaN : RowTop(row, scroller);
            Verify.IsTrue(row != null && top >= -0.5 && top + row.ActualHeight <= scroller.ViewportHeight + 0.5,
                $"Row {index} must lie fully inside the body viewport (top {top}).");
            return row;
        }

        #endregion
    }

    internal static class TableViewVirtualizationTestHelpers
    {
        internal const int LargeSourceCount = 5000;

        // TableView-dev-spec.md:141 sets the supported range at ~5-50 columns and says the control is
        // explicitly not designed past it, so 50 is the ceiling to test, not a starting point.
        internal const int SupportedColumnCeiling = 50;

        internal static TableView CreateVirtualizationTable(IList<Person> items, int columnCount = 3)
        {
            var tableView = CreateTableViewShell(items, 600, 400);

            for (var i = 0; i < columnCount; i++)
            {
                tableView.Columns.Add(MakeTextTemplateColumn($"Column {i}", "Name", new GridLength(120)));
            }

            return tableView;
        }

        // Counts what the repeater has actually realized. NOT a visual-tree walk: cleared containers
        // stay parented to the repeater's panel and are arranged off-screen at (-10000, -10000), so a
        // visual-tree count measures the pool rather than realization.
        internal static int RealizedElementCount(TableView tableView)
            => GetProjectedElements(tableView, requireAllRealized: false).Count(element => element != null);

        // The documented bound: rows intersecting the viewport, plus two viewports of cache on each
        // side (TableView-dev-spec.md:137). Derived from a realized row's height so a density change
        // cannot silently invalidate it; the slack covers partial rows at both edges.
        internal static int RealizationBound(TableView tableView)
        {
            var rows = GetRealizedRows(tableView);
            var rowHeight = rows.Select(row => row.ActualHeight).FirstOrDefault(height => height > 0.0);

            if (rowHeight <= 0.0)
            {
                Verify.Fail("The fixture must realize at least one row with a non-zero height.");
                return 0;
            }

            var scroller = GetBodyScroller(tableView);
            if (scroller == null || scroller.ViewportHeight <= 0.0)
            {
                Verify.Fail("PART_BodyScroller should report a viewport height once laid out.");
                return 0;
            }

            var viewportRows = (int)Math.Ceiling(scroller.ViewportHeight / rowHeight);
            Log.Comment($"Row height {rowHeight}, viewport {scroller.ViewportHeight}, viewport rows {viewportRows}.");

            return (viewportRows * 5) + 4;
        }

        internal static void VerifyEveryColumnIsRealized(TableView tableView, string context)
        {
            Verify.AreEqual(SupportedColumnCeiling, GetHeaderColumns(tableView).Count,
                $"Every column must keep a header cell ({context}).");

            var rows = GetRealizedRows(tableView);
            Verify.IsGreaterThan(rows.Count, 0, $"The fixture must realize rows ({context}).");

            foreach (var row in rows)
            {
                var columns = GetRowCellColumns(row);

                // Every non-null column gets a cell on every realized row - collapsed columns get a
                // hidden one - because columns are deliberately not virtualized.
                Verify.AreEqual(SupportedColumnCeiling, columns.Count,
                    $"Every realized row must carry one cell per column ({context}).");
            }
        }
    }
}
