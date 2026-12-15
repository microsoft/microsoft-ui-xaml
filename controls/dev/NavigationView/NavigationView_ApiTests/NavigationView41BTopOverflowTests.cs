// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using MUXControlsTestApp.Utilities;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using System;
using System.Collections.Generic;
using System.Globalization;
using WEX.TestExecution;
using WEX.TestExecution.Markup;
using Windows.Foundation;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
#if CSWINRT3_0
    using NavigationViewItemCollapsedHandler = global::System.EventHandler<NavigationView, NavigationViewItemCollapsedEventArgs>;
#else
    using NavigationViewItemCollapsedHandler = global::Windows.Foundation.TypedEventHandler<NavigationView, NavigationViewItemCollapsedEventArgs>;
#endif

    [TestClass]
    public partial class NavigationView41BTopOverflowTests : ApiTestBase
    {
        [TestMethod]
        public void SelectedOverflowParentMovesAndCollapsesOnlyWhenOverflowCloses()
        {
            var observations = new List<(bool FlyoutOpen, bool ParentSelected, bool ParentExpanded, int PrimaryIndex, int Count)>();
            var collapseMembership = new List<(bool InPrimary, bool InOverflow)>();
            ObserveOverflowParentMove(observations, collapseMembership);
            Verify.AreEqual(2, observations.Count, "Record both sides of the actual flyout dismissal.");
            Verify.AreEqual(1, collapseMembership.Count, "Dismissal must collapse the selected parent exactly once.");
            if (collapseMembership.Count == 1)
            {
                Verify.IsFalse(collapseMembership[0].InPrimary, "The parent must not have been promoted when Collapsed fires.");
                Verify.IsTrue(collapseMembership[0].InOverflow, "The parent must still belong to overflow when Collapsed fires.");
            }
            if (observations.Count != 2)
            {
                return;
            }
            var before = observations[0];
            var after = observations[1];
            Verify.IsTrue(before.FlyoutOpen, "Selecting an expandable parent must not immediately dismiss More.");
            Verify.IsTrue(before.ParentSelected);
            Verify.IsTrue(before.ParentExpanded);
            Verify.AreEqual(-1, before.PrimaryIndex, "Promotion must be deferred until More closes.");
            Verify.IsFalse(after.FlyoutOpen);
            Verify.IsTrue(after.ParentSelected);
            Verify.IsFalse(after.ParentExpanded, "The overflow parent must collapse before it is promoted.");
            Verify.IsGreaterThanOrEqual(after.PrimaryIndex, 0);
            Verify.AreEqual(before.Count, after.Count, "Promotion must not add or remove a source item.");
        }

        private void ObserveOverflowParentMove(List<(bool FlyoutOpen, bool ParentSelected, bool ParentExpanded, int PrimaryIndex, int Count)> observations,
            List<(bool InPrimary, bool InOverflow)> collapseMembership)
        {
            NavigationView nav = null;
            NavigationViewItem parent = null;
            NavigationViewItem previous = null;
            ItemsRepeater primary = null;
            ItemsRepeater overflowRepeater = null;
            Flyout overflow = null;
            NavigationViewItemCollapsedHandler collapsed = null;
            var items = new List<NavigationViewItem>();
            bool selectedInOpenFlyout = false;
            bool dismissalRequested = false;
            try
            {
                RunOnUIThread.Execute(() =>
                {
                    nav = new NavigationView
                    {
                        PaneDisplayMode = NavigationViewPaneDisplayMode.Top,
                        IsSettingsVisible = false,
                        IsBackButtonVisible = NavigationViewBackButtonVisible.Collapsed,
                        Width = 350,
                        Height = 300
                    };
                    for (int i = 0; i < 8; i++)
                    {
                        items.Add(new NavigationViewItem { Content = "Destination " + i.ToString(CultureInfo.InvariantCulture) });
                        nav.MenuItems.Add(items[i]);
                    }
                    previous = items[0];
                    parent = new NavigationViewItem { Content = "Parent" };
                    parent.MenuItems.Add(new NavigationViewItem { Content = "Leaf" });
                    nav.MenuItems.Add(parent);
                    nav.SelectedItem = previous;
                    Content = nav;
                    nav.UpdateLayout();
                });
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    primary = VisualTreeUtils.FindVisualChildByName(nav, "TopNavMenuItemsHost") as ItemsRepeater;
                    var primarySource = primary?.ItemsSourceView;
                    Verify.IsNotNull(primarySource, "The top primary repeater must expose its source before opening More.");
                    if (!TryGetOverflowFlyout(nav, out var more, out var flyout) || primarySource == null)
                    {
                        return;
                    }
                    Verify.AreEqual(Visibility.Visible, more.Visibility);
                    if (more.Visibility != Visibility.Visible)
                    {
                        return;
                    }
                    Verify.IsTrue(previous.IsSelected);
                    Verify.AreEqual(-1, primary.GetElementIndex(parent), "The final parent must start in overflow.");
                    overflow = flyout;
                    overflow.ShowAt(more);
                });
                if (overflow is null)
                {
                    return;
                }
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    overflowRepeater = FindOpenOverflowRepeater(overflow);
                    if (!TryGetPartitionSources(primary, overflowRepeater, out _, out _))
                    {
                        return;
                    }
                    int parentIndex = overflowRepeater.GetElementIndex(parent);
                    Verify.IsGreaterThanOrEqual(parentIndex, 0);
                    if (parentIndex < 0)
                    {
                        return;
                    }
                    nav.Expand(parent);
                    collapsed = (sender, args) =>
                    {
                        Verify.IsNotNull(args, "Collapsed must supply event args.");
                        if (parent == args?.CollapsedItemContainer &&
                            TryGetPartitionSources(primary, overflowRepeater, out var primarySource, out var overflowSource))
                        {
                            collapseMembership.Add((ContainsItem(primarySource, parent), ContainsItem(overflowSource, parent)));
                        }
                    };
                    nav.Collapsed += collapsed;
                    parent.IsSelected = true;
                    Verify.AreEqual(parent, nav.SelectedItem);
                    Verify.IsFalse(previous.IsSelected);
                    nav.UpdateLayout();
                    selectedInOpenFlyout = true;
                });
                if (!selectedInOpenFlyout)
                {
                    return;
                }
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    if (!TryGetPartitionSources(primary, overflowRepeater, out var primarySource, out var overflowSource))
                    {
                        return;
                    }
                    observations.Add((overflow.IsOpen, parent.IsSelected, parent.IsExpanded,
                        primary.GetElementIndex(parent), nav.MenuItems.Count));
                    Verify.IsTrue(overflow.IsOpen, "More must remain open after selection and layout.");
                    Verify.AreEqual(parent, nav.SelectedItem, "Layout before dismissal must retain the selected parent.");
                    Verify.IsTrue(parent.IsExpanded, "Layout before dismissal must retain the expanded parent.");
                    Verify.IsFalse(ContainsItem(primarySource, parent), "Selection and layout must not move the parent into the primary source.");
                    Verify.IsTrue(ContainsItem(overflowSource, parent), "The parent must still be in the overflow source before dismissal.");
                    Verify.AreEqual(0, collapseMembership.Count, "Selecting the parent must not collapse it before dismissal.");
                    if (overflow.IsOpen)
                    {
                        overflow.Hide();
                        dismissalRequested = true;
                    }
                });
                if (!dismissalRequested)
                {
                    return;
                }
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(parent, nav.SelectedItem, "Dismissing More must preserve the selection.");
                    observations.Add((overflow.IsOpen, parent.IsSelected, parent.IsExpanded,
                        primary.GetElementIndex(parent), nav.MenuItems.Count));
                    Verify.AreEqual(items.Count + 1, nav.MenuItems.Count);
                    for (int i = 0; i < Math.Min(items.Count, nav.MenuItems.Count); i++)
                    {
                        Verify.AreEqual(items[i], nav.MenuItems[i], "Promotion must not reorder the application's menu.");
                        Verify.IsFalse(items[i].IsSelected);
                    }
                    if (nav.MenuItems.Count > items.Count)
                    {
                        Verify.AreEqual(parent, nav.MenuItems[items.Count]);
                    }
                    Verify.AreEqual(1, parent.MenuItems.Count);
                    var leaf = parent.MenuItems.Count > 0 ? parent.MenuItems[0] as NavigationViewItem : null;
                    Verify.AreEqual("Leaf", leaf?.Content);
                    var originalOrder = new List<NavigationViewItem>(items) { parent };
                    if (!TryGetPartitionSources(primary, overflowRepeater, out var primarySource, out var overflowSource))
                    {
                        return;
                    }
                    Verify.IsGreaterThan(primarySource.Count, 0);
                    Verify.IsGreaterThan(overflowSource.Count, 0, "The finite-width strip must still overflow after promotion.");
                    var seen = new bool[originalOrder.Count];
                    VerifyPartitionOrder(primarySource, originalOrder, seen);
                    VerifyPartitionOrder(overflowSource, originalOrder, seen);
                    for (int i = 0; i < seen.Length; i++)
                    {
                        Verify.IsTrue(seen[i], "The partitions must retain " + originalOrder[i].Content + ".");
                    }
                    Verify.IsTrue(ContainsItem(primarySource, parent));
                    Verify.IsFalse(ContainsItem(overflowSource, parent), "The selected parent must no longer appear in overflow.");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    try
                    {
                        if (nav != null && collapsed != null)
                        {
                            nav.Collapsed -= collapsed;
                        }
                        if (overflow?.IsOpen == true)
                        {
                            overflow.Hide();
                        }
                    }
                    finally
                    {
                        Content = null;
                    }
                });
            }
        }

        private static bool TryGetOverflowFlyout(NavigationView nav, out Button more, out Flyout flyout)
        {
            more = VisualTreeUtils.FindVisualChildByName(nav, "TopNavOverflowButton") as Button;
            flyout = null;
            Verify.IsNotNull(more, "The top navigation template must expose the More button.");
            if (more == null)
            {
                return false;
            }
            flyout = more.Flyout as Flyout;
            Verify.IsNotNull(flyout, "The More button must expose its overflow Flyout.");
            Verify.IsTrue(more.IsLoaded, "Open More only after the actual button is attached.");
            return flyout != null && more.IsLoaded;
        }

        private static ItemsRepeater FindOpenOverflowRepeater(Flyout flyout)
        {
            Verify.IsTrue(flyout.IsOpen, "The More flyout must open before observing its overflow items.");
            var content = flyout.Content;
            Verify.IsNotNull(content, "The More flyout must expose its template content.");
            if (!flyout.IsOpen || content == null)
            {
                return null;
            }
            return VisualTreeUtils.FindVisualChildByName(content, "TopNavMenuItemsOverflowHost") as ItemsRepeater;
        }

        private static bool TryGetPartitionSources(ItemsRepeater primary, ItemsRepeater overflow,
            out ItemsSourceView primarySource, out ItemsSourceView overflowSource)
        {
            primarySource = primary?.ItemsSourceView;
            overflowSource = overflow?.ItemsSourceView;
            Verify.IsNotNull(primarySource, "The primary items repeater and its source must be available.");
            Verify.IsNotNull(overflowSource, "The overflow items repeater and its source must be available.");
            return primarySource != null && overflowSource != null;
        }

        private static bool ContainsItem(ItemsSourceView source, NavigationViewItem expected)
        {
            for (int i = 0; i < source.Count; i++)
            {
                if (expected == source.GetAt(i) as NavigationViewItem)
                {
                    return true;
                }
            }
            return false;
        }

        private static void VerifyPartitionOrder(ItemsSourceView source, List<NavigationViewItem> originalOrder, bool[] seen)
        {
            int previousIndex = -1;
            for (int i = 0; i < source.Count; i++)
            {
                var item = source.GetAt(i) as NavigationViewItem;
                int index = originalOrder.FindIndex(expected => expected == item);
                Verify.IsGreaterThanOrEqual(index, 0, "Every displayed destination must come from the original application menu.");
                if (index >= 0)
                {
                    Verify.IsFalse(seen[index], "A destination must occur exactly once across both displayed partitions.");
                    Verify.IsGreaterThan(index, previousIndex, "A displayed partition must preserve source-relative order.");
                    seen[index] = true;
                    previousIndex = index;
                }
            }
        }

        [TestMethod]
        public void UnboundedTopMeasureRecoversEveryMenuItemInSourceOrder()
        {
            var observed = new List<(int FinitePrimary, int FiniteOverflow, int OverflowBeforeMeasure, int RecoveredPrimary,
                int RecoveredOverflow, int SourceCount, Visibility MoreBeforeMeasure, Visibility MoreAfterMeasure)>();
            ObserveUnboundedTopMeasure(observed);
            Verify.AreEqual(1, observed.Count, "A final primary partition must be observed.");
            if (observed.Count != 1)
            {
                return;
            }
            var partition = observed[0];
            Verify.IsGreaterThan(partition.FinitePrimary, 0);
            Verify.IsGreaterThan(partition.FiniteOverflow, 0, "The finite-width state must have actual overflow.");
            Verify.AreEqual(partition.SourceCount, partition.FinitePrimary + partition.FiniteOverflow);
            Verify.IsGreaterThan(partition.OverflowBeforeMeasure, 0, "The actual overflow source must still contain items immediately before Measure.");
            Verify.AreEqual(Visibility.Visible, partition.MoreBeforeMeasure, "More must be visible while there is still overflow immediately before Measure.");
            Verify.AreEqual(8, partition.SourceCount, "Measurement must not change source membership.");
            Verify.AreEqual(8, partition.RecoveredPrimary, "All destinations must fit at unconstrained width.");
            Verify.AreEqual(0, partition.RecoveredOverflow, "Recovery must leave no destinations in the actual overflow source.");
            Verify.AreEqual(Visibility.Collapsed, partition.MoreAfterMeasure, "More must collapse when the same Measure moves every destination out of overflow.");
        }

        private void ObserveUnboundedTopMeasure(
            List<(int FinitePrimary, int FiniteOverflow, int OverflowBeforeMeasure, int RecoveredPrimary,
                int RecoveredOverflow, int SourceCount, Visibility MoreBeforeMeasure, Visibility MoreAfterMeasure)> observed)
        {
            NavigationView nav = null;
            Flyout flyout = null;
            ItemsRepeater primary = null;
            ItemsRepeater overflow = null;
            var items = new List<NavigationViewItem>();
            int finitePrimaryCount = 0;
            int finiteOverflowCount = 0;
            bool finitePartitionObserved = false;
            try
            {
                RunOnUIThread.Execute(() =>
                {
                    nav = new NavigationView
                    {
                        PaneDisplayMode = NavigationViewPaneDisplayMode.Top,
                        IsSettingsVisible = false,
                        Width = 350,
                        Height = 300
                    };
                    for (int i = 0; i < 8; i++)
                    {
                        var item = new NavigationViewItem { Content = "Wide destination " + i.ToString(CultureInfo.InvariantCulture), MinWidth = 100 };
                        items.Add(item);
                        nav.MenuItems.Add(item);
                    }
                    nav.SelectedItem = items[0];
                    Content = nav;
                    nav.UpdateLayout();
                });
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    if (!TryGetOverflowFlyout(nav, out var more, out var availableFlyout))
                    {
                        return;
                    }
                    Verify.AreEqual(Visibility.Visible, more.Visibility, "The finite menu must expose More.");
                    if (more.Visibility != Visibility.Visible)
                    {
                        return;
                    }
                    flyout = availableFlyout;
                    flyout.ShowAt(more);
                });
                if (flyout is null)
                {
                    return;
                }
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(flyout.IsOpen, "Observe the actual rendered overflow menu before changing the constraint.");
                    primary = VisualTreeUtils.FindVisualChildByName(nav, "TopNavMenuItemsHost") as ItemsRepeater;
                    overflow = FindOpenOverflowRepeater(flyout);
                    Verify.IsNotNull(primary);
                    Verify.IsNotNull(overflow);
                    if (!TryGetPartitionSources(primary, overflow, out var primarySource, out var overflowSource))
                    {
                        return;
                    }
                    finitePrimaryCount = primarySource.Count;
                    finiteOverflowCount = overflowSource.Count;
                    var seen = new bool[items.Count];
                    VerifyPartitionOrder(primarySource, items, seen);
                    VerifyPartitionOrder(overflowSource, items, seen);
                    for (int i = 0; i < seen.Length; i++)
                    {
                        Verify.IsTrue(seen[i], "The finite partitions must contain " + items[i].Content + ".");
                    }
                    Verify.AreEqual(items[0], nav.SelectedItem);
                    flyout.Hide();
                    finitePartitionObserved = true;
                });
                if (!finitePartitionObserved)
                {
                    return;
                }
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsFalse(flyout.IsOpen, "Measure the closed menu, not the popup.");
                    if (flyout.IsOpen)
                    {
                        return;
                    }
                    nav.ClearValue(FrameworkElement.WidthProperty);
                    var beforeMeasure = overflow.ItemsSourceView;
                    var moreBefore = VisualTreeUtils.FindVisualChildByName(nav, "TopNavOverflowButton") as Button;
                    Verify.IsNotNull(beforeMeasure, "The overflow source must be observable immediately before measure.");
                    Verify.IsNotNull(moreBefore, "The live top navigation template must expose More before measure.");
                    if (beforeMeasure == null || moreBefore == null)
                    {
                        return;
                    }
                    var moreBeforeMeasure = moreBefore.Visibility;
                    int overflowBeforeMeasure = beforeMeasure.Count;
                    nav.Measure(new Size((float)double.PositiveInfinity, 300));
                    var moreAfter = VisualTreeUtils.FindVisualChildByName(nav, "TopNavOverflowButton") as Button;
                    Verify.IsNotNull(moreAfter, "The live top navigation template must expose More after measure.");
                    if (moreAfter == null)
                    {
                        return;
                    }
                    var moreAfterMeasure = moreAfter.Visibility;
                    if (!TryGetPartitionSources(primary, overflow, out var primarySource, out var overflowSource))
                    {
                        return;
                    }
                    var recoveredCount = primarySource.Count;
                    // Inspect the same repeater sources before a bounded parent
                    // layout pass can reapply its finite constraint.
                    observed.Add((finitePrimaryCount, finiteOverflowCount, overflowBeforeMeasure, recoveredCount, overflowSource.Count,
                        nav.MenuItems.Count, moreBeforeMeasure, moreAfterMeasure));
                    for (int i = 0; i < Math.Min(items.Count, recoveredCount); i++)
                    {
                        Verify.AreEqual(items[i], primarySource.GetAt(i), "Recovering from overflow must preserve source order.");
                    }
                    for (int i = 0; i < Math.Min(items.Count, nav.MenuItems.Count); i++)
                    {
                        Verify.AreEqual(items[i], nav.MenuItems[i]);
                        Verify.AreEqual(i == 0, items[i].IsSelected);
                    }
                    Verify.AreEqual(items[0], nav.SelectedItem);
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    try
                    {
                        if (flyout?.IsOpen == true)
                        {
                            flyout.Hide();
                        }
                    }
                    finally
                    {
                        Content = null;
                    }
                });
            }
        }
    }
}
