// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections.ObjectModel;
using System.Linq;
using Common;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;
using MUXControlsTestApp.Utilities;
using WEX.TestExecution;
using WEX.TestExecution.Markup;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    public partial class NavigationViewCoveragePart1Tests
    {
        [TestMethod]
        public void RemovedAncestorDoesNotSelectPreselectedEntry()
        {
            NavigationView nav = null;
            NavigationViewItem remaining = null;
            NavigationViewItem retiredParent = null;
            NavigationViewItem retired = null;
            RunFixtureAction(() =>
            {
                nav = CreateNavigationView();
                remaining = Item("Live item");
                var ancestor = Item("Ancestor");
                retiredParent = Item("Nested parent");
                ancestor.MenuItems.Add(retiredParent);
                nav.MenuItems.Add(remaining);
                nav.MenuItems.Add(ancestor);
                Show(nav);
                nav.Expand(ancestor);
                nav.UpdateLayout();
                Verify.IsNotNull(VisualTreeHelper.GetParent(retiredParent), "The nested parent must be realized before its ancestor is removed.");
                Verify.AreSame(retiredParent, nav.MenuItemFromContainer(retiredParent), "The nested parent initially belongs to this menu.");
                Verify.IsNull(nav.SelectedItem, "The fixture starts without a selection.");

                retired = new NavigationViewItem { Content = "Preselected child of the retired subtree", IsSelected = true };
                retiredParent.MenuItems.Add(retired);
                Verify.IsTrue(nav.MenuItems.Remove(ancestor), "Remove the ancestor before the queued adoption of its preselected child.");
            });
            bool drained = WaitForChildSelectionScan();
            GC.KeepAlive(retiredParent);
            if (!drained)
            {
                return;
            }
            RunFixtureAction(() =>
            {
                Verify.IsNull(nav.SelectedItem, "Removing a subtree before its preselection scan must not select a retired item.");
                Verify.IsTrue(retired.IsSelected, "The old menu must not overwrite an app-owned retired item's selection flag.");
                remaining.IsSelected = true;
                Verify.AreSame(remaining, nav.SelectedItem, "Item-originated selection still works in the live menu.");
                Verify.IsTrue(remaining.IsSelected);
            });
        }

        [TestMethod]
        public void PromoteNewOverflowItemAfterRenamingPrimary()
        {
            NavigationView nav = null;
            NavigationViewItem wide = null;
            NavigationViewItem promoted = null;
            ObservableCollection<NavigationViewItem> source = null;
            Button overflowButton = null;
            Flyout flyout = null;
            ItemsRepeater primary = null;
            ItemsRepeater overflow = null;
            bool opened = false;
            try
            {
                RunFixtureAction(() =>
                {
                    wide = new NavigationViewItem { Content = "Wide primary", Width = 320 };
                    promoted = new NavigationViewItem { Content = "New overflow", Width = 160 };
                    source = new ObservableCollection<NavigationViewItem>
                    {
                        wide, promoted, TopItem("Earlier overflow 1"), TopItem("Earlier overflow 2"), TopItem("Earlier overflow 3")
                    };
                    nav = CreateTopFixture(source);
                    nav.SelectedItem = wide;
                    nav.Width = 600;
                    nav.UpdateLayout();
                    if (!TryGetTopPartition(nav, out primary, out overflow, out overflowButton, out flyout) ||
                        !TryGetPartitionViews(primary, overflow, out var initialPrimary, out var initialOverflow))
                    {
                        return;
                    }
                    var initialPair = initialPrimary.Count == 2 && ReferenceEquals(initialPrimary.GetAt(0), wide) &&
                        ReferenceEquals(initialPrimary.GetAt(1), promoted) && initialOverflow.Count > 0;
                    Verify.IsTrue(initialPair, "The initial partition must have the two leading items in primary and earlier overflow entries.");
                    if (!initialPair)
                    {
                        return;
                    }

                    var topGrid = nav.FindVisualChildByName("TopNavGrid") as Grid;
                    Verify.IsNotNull(topGrid, "The top menu must have a layout host.");
                    if (topGrid == null)
                    {
                        return;
                    }
                    topGrid.Measure(new global::Windows.Foundation.Size((float)double.PositiveInfinity, (float)double.PositiveInfinity));
                    var narrowWidth = topGrid.DesiredSize.Width - promoted.Width / 2;
                    Verify.IsTrue(narrowWidth > wide.Width && narrowWidth < nav.Width, "Narrow between the one-item and two-item fit bounds.");
                    if (narrowWidth <= wide.Width || narrowWidth >= nav.Width)
                    {
                        return;
                    }

                    wide.Content = "Renamed wide primary";
                    nav.Width = narrowWidth;
                    nav.UpdateLayout();
                    if (!TryGetPartitionViews(primary, overflow, out var narrowPrimary, out var narrowOverflow))
                    {
                        return;
                    }
                    var moved = narrowPrimary.Count == 1 && ReferenceEquals(narrowPrimary.GetAt(0), wide) &&
                        narrowOverflow.Count > 1 && ReferenceEquals(narrowOverflow.GetAt(0), promoted);
                    Verify.IsTrue(moved, "Narrowing must move the former second primary item ahead of the earlier overflow items.");
                    if (!moved)
                    {
                        return;
                    }
                    flyout.ShowAt(overflowButton);
                    opened = true;
                });
                if (!opened)
                {
                    return;
                }
                IdleSynchronizer.Wait();
                bool selected = false;
                RunFixtureAction(() =>
                {
                    var realized = overflow.TryGetElement(0) as NavigationViewItem;
                    Verify.IsTrue(flyout.IsOpen, "Select from the actual open overflow.");
                    Verify.AreSame(promoted, realized, "Use the formerly primary item's realized overflow container.");
                    if (flyout.IsOpen && ReferenceEquals(promoted, realized))
                    {
                        realized.IsSelected = true;
                        selected = true;
                    }
                });
                if (!selected)
                {
                    return;
                }
                IdleSynchronizer.Wait();
                RunFixtureAction(() =>
                {
                    Verify.AreSame(promoted, nav.SelectedItem, "The newly promoted item must own selection after layout.");
                    Verify.IsTrue(promoted.IsSelected);
                    Verify.IsFalse(wide.IsSelected);
                    Verify.IsFalse(flyout.IsOpen, "Choosing the item must close the overflow flyout.");
                    Verify.AreEqual(Visibility.Visible, overflowButton.Visibility, "The narrow menu still has an overflow affordance.");
                    if (!TryGetPartitionViews(primary, overflow, out var settledPrimary, out var settledOverflow))
                    {
                        return;
                    }
                    var primaryItems = PartitionItems(settledPrimary).ToArray();
                    var overflowItems = PartitionItems(settledOverflow).ToArray();
                    Verify.IsTrue(primaryItems.Contains(promoted), "The selected item becomes a primary entry.");
                    Verify.IsFalse(primaryItems.Contains(wide), "The wide previous selection no longer fits beside the promoted item.");
                    Verify.IsTrue(overflowItems.Contains(wide), "The displaced item moves to overflow.");
                    Verify.IsTrue(source.Where(item => primaryItems.Contains(item)).SequenceEqual(primaryItems),
                        "The remaining primary items keep their source order.");
                    Verify.IsTrue(source.Where(item => overflowItems.Contains(item)).SequenceEqual(overflowItems),
                        "The displaced item joins the other overflow entries in source order.");
                    var all = primaryItems.Concat(overflowItems).ToArray();
                    Verify.AreEqual(source.Count, all.Length, "The two menus must partition the source.");
                    foreach (var item in source)
                    {
                        Verify.AreEqual(1, all.Count(entry => ReferenceEquals(entry, item)), "Each menu item must appear exactly once.");
                    }
                });
            }
            finally
            {
                RunFixtureAction(() =>
                {
                    if (flyout?.IsOpen == true)
                    {
                        flyout.Hide();
                    }
                });
                IdleSynchronizer.Wait();
            }
        }
    }
}
