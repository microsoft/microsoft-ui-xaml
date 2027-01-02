// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Collections.ObjectModel;
using System.Linq;
using System;
using Common;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using MUXControlsTestApp.Utilities;
using WEX.TestExecution.Markup;
using WEX.TestExecution;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    public partial class NavigationViewCoveragePart1Tests
    {
        [TestMethod]
        public void ReplacingChildVectorLoadsAndUsesNewChildren()
        {
            RunOnUIThread.Execute(() =>
            {
                var nav = CreateNavigationView();
                var parent = Item("Parent");
                var original = parent.MenuItems;
                var replacement = Item("Unused vector owner").MenuItems;
                Verify.IsNotNull(original, "The parent must have its original vector.");
                Verify.IsNotNull(replacement, "The fixture must supply a replacement vector.");
                if (original == null || replacement == null)
                {
                    return;
                }
                var first = Item("Already in replacement");
                var added = Item("Added after replacement");
                var oldChild = Item("Must not appear");
                replacement.Add(first);
                nav.MenuItems.Add(parent);
                Show(nav);
                var peer = Peer(parent);
                if (peer == null)
                {
                    return;
                }
                Verify.IsNull(peer.GetPattern(PatternInterface.ExpandCollapse));

                parent.SetValue(NavigationViewItem.MenuItemsProperty, replacement);
                var current = parent.MenuItems;
                Verify.IsNotNull(current, "The parent must expose its replacement vector.");
                if (current == null)
                {
                    return;
                }
                Verify.AreEqual(1, current.Count);
                if (current.Count != 1)
                {
                    return;
                }
                Verify.AreSame(first, current[0]);
                Verify.IsNotNull(peer.GetPattern(PatternInterface.ExpandCollapse));
                nav.Expand(parent);
                nav.UpdateLayout();
                Verify.IsNotNull(VisualTreeHelper.GetParent(first),
                    "Replacing with a populated vector must load the first child before any further vector notification.");
                Verify.AreSame(first, nav.MenuItemFromContainer(first),
                    "The first realized child must map to the replacement vector's menu entry.");
                replacement.Add(added);
                nav.UpdateLayout();
                current = parent.MenuItems;
                Verify.IsNotNull(current, "The live append must leave an active child vector.");
                if (current == null)
                {
                    return;
                }
                Verify.AreEqual(2, current.Count);
                if (current.Count != 2)
                {
                    return;
                }
                Verify.AreSame(first, current[0]);
                Verify.AreSame(added, current[1]);
                Verify.IsNotNull(VisualTreeHelper.GetParent(added),
                    "The live vector notification must realize the new child before the retired vector changes.");
                Verify.AreSame(first, nav.MenuItemFromContainer(first));
                Verify.AreSame(added, nav.MenuItemFromContainer(added),
                    "The newly realized child must map to its own menu entry before the retired vector changes.");

                original.Add(oldChild);
                nav.UpdateLayout();

                Verify.IsTrue(parent.IsExpanded);
                current = parent.MenuItems;
                Verify.IsNotNull(current, "The retired append must leave an active child vector.");
                if (current == null)
                {
                    return;
                }
                Verify.AreEqual(2, current.Count);
                if (current.Count != 2)
                {
                    return;
                }
                Verify.AreSame(first, current[0]);
                Verify.AreSame(added, current[1]);
                Verify.AreSame(first, nav.MenuItemFromContainer(first),
                    "Changing the retired vector must not break the existing child's menu mapping.");
                Verify.AreSame(added, nav.MenuItemFromContainer(added),
                    "Changing the retired vector must not break the appended child's menu mapping.");
                Verify.IsNotNull(VisualTreeHelper.GetParent(added), "The appended child must remain realized.");
                Verify.IsNull(VisualTreeHelper.GetParent(oldChild));
                Verify.IsNull(nav.MenuItemFromContainer(oldChild));

                replacement.Clear();
                nav.UpdateLayout();
                current = parent.MenuItems;
                Verify.IsNotNull(current, "Clearing the live vector must not remove the vector itself.");
                if (current != null)
                {
                    Verify.AreEqual(0, current.Count);
                }
                Verify.IsNull(nav.MenuItemFromContainer(first));
                Verify.IsNull(nav.MenuItemFromContainer(added));
                Verify.IsNull(peer.GetPattern(PatternInterface.ExpandCollapse));
                Verify.AreEqual(1, original.Count, "The retired vector must retain its single entry.");
                if (original.Count > 0)
                {
                    Verify.AreSame(oldChild, original[0], "Updating the live vector must not change the previous vector.");
                }
            });
        }

        [TestMethod]
        public void ReplacingChildSourceViewAdoptsPreselectedChild()
        {
            NavigationView nav = null;
            NavigationViewItem parent = null;
            NavigationViewItem child = null;
            RunFixtureAction(() =>
            {
                nav = CreateNavigationView();
                parent = Item("Parent");
                parent.MenuItemsSource = new[] { Item("Original child") };
                nav.MenuItems.Add(parent);
                Show(nav);
            });
            if (!WaitForChildSelectionScan())
            {
                return;
            }
            RunFixtureAction(() =>
            {
                Verify.IsNull(nav.SelectedItem, "The original source has no preselection.");

                child = new NavigationViewItem { Content = "Preselected replacement", IsSelected = true };
                var source = new ItemsSourceView(new ObservableCollection<NavigationViewItem> { child });
                parent.MenuItemsSource = source;
            });
            if (!WaitForChildSelectionScan())
            {
                return;
            }
            RunFixtureAction(() =>
            {
                Verify.AreSame(child, nav.SelectedItem, "The preselected child from the new view becomes the navigation selection.");
                Verify.IsTrue(parent.IsChildSelected, "The collapsed parent reflects the child selection.");
                Verify.IsFalse(parent.IsExpanded, "Adopting a preselected child must not expand the parent.");
                Verify.IsNull(VisualTreeHelper.GetParent(child), "The selected child does not have to be realized.");
            });
        }

        [TestMethod]
        public void AbortedTopExpansionDoesNotOpenChildFlyout()
        {
            NavigationView nav = null;
            NavigationViewItem parent = null;
            NavigationViewItem child = null;
            NavigationViewItem selected = null;
            FlyoutBase childFlyout = null;
            bool openingRegistered = false;
            int openings = 0;
            EventHandler<object> onOpening = (sender, args) => openings++;
            RunOnUIThread.Execute(() =>
            {
                nav = CreateNavigationView(NavigationViewPaneDisplayMode.Top);
                parent = Item("Parent flyout");
                child = Item("Flyout child");
                child.Name = "CoveragePart1FlyoutChild";
                selected = Item("Unchanged selection");
                nav.MenuItems.Add(parent);
                nav.MenuItems.Add(selected);
                Show(nav);
                nav.SelectedItem = selected;
                Verify.IsNotNull(VisualTreeHelper.GetParent(parent));
                var itemRoot = parent.FindVisualChildByName("NVIRootGrid") as Grid;
                Verify.IsNotNull(itemRoot, "The parent must have its flyout host.");
                if (itemRoot == null)
                {
                    return;
                }
                childFlyout = FlyoutBase.GetAttachedFlyout(itemRoot);
                Verify.IsNotNull(childFlyout, "The parent must have a child flyout, even when it is closed.");
            });
            if (childFlyout == null)
            {
                return;
            }

            try
            {
                RunFixtureAction(() =>
                {
                    parent.MenuItems.Add(child);
                    childFlyout.Opening += onOpening;
                    openingRegistered = true;
                    nav.Expand(parent);
                    Verify.IsTrue(parent.IsExpanded);
                    nav.Collapse(parent);
                    Verify.IsFalse(parent.IsExpanded);
                });
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(0, openings, "The aborted expansion must not raise even a transient Opening.");
                    Verify.IsFalse(childFlyout.IsOpen, "The aborted expansion must not open even an empty child flyout.");
                    Verify.IsFalse(HasOpenPopupFor(child, nav));
                    Verify.IsFalse(parent.IsExpanded);
                    Verify.AreSame(selected, nav.SelectedItem);
                    nav.Expand(parent);
                });
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(1, openings, "The subsequent real expansion must raise one Opening on the same flyout.");
                    Verify.IsTrue(parent.IsExpanded);
                    Verify.IsTrue(childFlyout.IsOpen, "The independent expansion must open the parent's attached flyout.");
                    Verify.IsTrue(HasOpenPopupFor(child, nav), "An independent subsequent expansion must display the actual child.");
                    Verify.AreSame(child, nav.ContainerFromMenuItem(child));
                    Verify.AreSame(child, nav.MenuItemFromContainer(child), "The late child must map back to its menu entry.");
                    Verify.AreSame(selected, nav.SelectedItem);
                    Verify.IsTrue(selected.IsSelected);
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    try
                    {
                        nav.Collapse(parent);
                    }
                    finally
                    {
                        if (openingRegistered)
                        {
                            childFlyout.Opening -= onOpening;
                        }
                    }
                });
                IdleSynchronizer.Wait();
            }
            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(childFlyout.IsOpen, "Collapse closes the attached flyout even when the child is hidden.");
                Verify.IsFalse(HasOpenPopupFor(child, nav), "No open popup may still host the child.");
            });
        }

        [TestMethod]
        public void TopPartitionSurvivesReplaceAndInsert()
        {
            foreach (var replaceInOverflow in new[] { false, true })
            {
                RunOnUIThread.Execute(() =>
                {
                    var source = CreateTopItems();
                    var nav = CreateTopFixture(source);
                    if (!TryGetTopPartition(nav, out var primary, out var overflow, out var overflowButton, out _))
                    {
                        return;
                    }
                    var selected = source[0];
                    nav.SelectedItem = selected;
                    nav.Width = 360;
                    nav.UpdateLayout();
                    if (!TryGetPartitionViews(primary, overflow, out var primaryView, out var overflowView))
                    {
                        return;
                    }
                    int count = primaryView.Count;
                    Verify.IsTrue(count >= 2 && count < source.Count, "The fixture needs an unselected primary item and overflow.");
                    if (count < 2 || count >= source.Count)
                    {
                        return;
                    }
                    VerifyPartition(source, primaryView, overflowView);

                    int index = replaceInOverflow ? count : 1;
                    var removed = source[index];
                    var replacement = TopItem("Replacement");
                    source[index] = replacement;
                    nav.UpdateLayout();
                    if (!TryGetPartitionViews(primary, overflow, out primaryView, out overflowView))
                    {
                        return;
                    }
                    Verify.AreEqual(count, primaryView.Count, "An equal-width replacement stays on the same side of the split.");
                    VerifyPartition(source, primaryView, overflowView);
                    Verify.IsNull(nav.MenuItemFromContainer(removed));
                    var replacementView = replaceInOverflow ? overflowView : primaryView;
                    int replacementIndex = replaceInOverflow ? 0 : 1;
                    Verify.IsTrue(replacementIndex < replacementView.Count, "The replacement's original partition must contain its slot.");
                    if (replacementIndex < replacementView.Count)
                    {
                        Verify.AreSame(replacement, replacementView.GetAt(replacementIndex));
                    }

                    source.Insert(1, TopItem("Inserted before mapped entries"));
                    nav.UpdateLayout();
                    if (!TryGetPartitionViews(primary, overflow, out primaryView, out overflowView))
                    {
                        return;
                    }
                    VerifyPartition(source, primaryView, overflowView);
                    Verify.IsTrue(overflowView.Count > 0, "The narrow layout must still have overflow items after insertion.");
                    Verify.AreEqual(Visibility.Visible, overflowButton.Visibility, "The overflow button must remain visible after insertion at the narrow width.");
                    Verify.AreSame(selected, nav.SelectedItem);
                    Verify.IsTrue(selected.IsSelected);
                    Verify.IsFalse(replacement.IsSelected);

                    nav.Width = 1000;
                    nav.UpdateLayout();
                    if (!TryGetPartitionViews(primary, overflow, out primaryView, out overflowView))
                    {
                        return;
                    }
                    Verify.AreEqual(source.Count, primaryView.Count);
                    Verify.AreEqual(0, overflowView.Count);
                    var settings = nav.TemplateSettings;
                    Verify.IsNotNull(settings, "The navigation view must expose its template settings.");
                    if (settings != null)
                    {
                        Verify.AreEqual(Visibility.Collapsed, settings.OverflowButtonVisibility);
                    }
                    VerifyPartition(source, primaryView, overflowView);
                    Verify.AreSame(selected, nav.SelectedItem);
                });
            }
        }

        [TestMethod]
        public void SelectingOverflowAfterContentChangePreservesPartition()
        {
            double appliedNarrowWidth = 0;
            double grownWidth = 0;
            NavigationView nav = null;
            ObservableCollection<NavigationViewItem> source = null;
            NavigationViewItem oldSelection = null;
            NavigationViewItem neighbor = null;
            NavigationViewItem promoted = null;
            Border wideContent = null;
            ItemsRepeater primary = null;
            ItemsRepeater overflow = null;
            Button overflowButton = null;
            Flyout overflowFlyout = null;
            NavigationViewItem[] expectedOverflow = null;
            bool readyToOpen = false;
            bool invokedRegistered = false;
            bool closingRegistered = false;
            bool selectionAttempted = false;
            int invocationCount = 0;
            int closingCount = 0;
            global::Windows.Foundation.TypedEventHandler<NavigationView, NavigationViewItemInvokedEventArgs> invoked =
                (sender, args) => invocationCount++;
            global::Windows.Foundation.TypedEventHandler<FlyoutBase, FlyoutBaseClosingEventArgs> closing =
                (sender, args) => closingCount++;
            RunOnUIThread.Execute(() =>
            {
                oldSelection = TopItem("Initially selected");
                neighbor = TopItem("Neighbor");
                var shortContent = new Border { Width = 84, Height = 16 };
                wideContent = new Border { Width = 210, Height = 16 };
                promoted = new NavigationViewItem { Content = shortContent };
                AutomationProperties.SetName(promoted, "Naturally sized item");
                var fourth = TopItem("Fourth");
                var fifth = TopItem("Fifth");
                var last = TopItem("Last");
                expectedOverflow = new[] { oldSelection, neighbor, fourth, fifth, last };
                source = new ObservableCollection<NavigationViewItem>
                {
                    oldSelection, neighbor, promoted, fourth, fifth, last
                };
                nav = CreateTopFixture(source);
                if (!TryGetTopPartition(nav, out primary, out overflow, out overflowButton, out overflowFlyout) ||
                    !TryGetPartitionViews(primary, overflow, out var primaryView, out _))
                {
                    return;
                }
                Verify.AreEqual(source.Count, primaryView.Count, "Measure the short and grown target in the primary template.");
                if (primaryView.Count != source.Count)
                {
                    return;
                }
                nav.SelectedItem = oldSelection;
                nav.UpdateLayout();
                double firstWidth = oldSelection.DesiredSize.Width;
                double neighborWidth = neighbor.DesiredSize.Width;
                double shortWidth = promoted.DesiredSize.Width;
                promoted.Content = wideContent;
                nav.UpdateLayout();
                grownWidth = promoted.DesiredSize.Width;
                Verify.IsTrue(grownWidth - shortWidth >= 48, "The real primary template must measure a material width increase.");
                if (!TryGetPartitionViews(primary, overflow, out primaryView, out _))
                {
                    return;
                }
                Verify.AreEqual(source.Count, primaryView.Count);
                promoted.Content = shortContent;
                nav.UpdateLayout();
                bool shortWidthRestored = Math.Abs(promoted.DesiredSize.Width - shortWidth) <= 1;
                Verify.IsTrue(shortWidthRestored, "Restore the short width before creating overflow.");
                if (!(grownWidth - shortWidth >= 48) || !shortWidthRestored)
                {
                    return;
                }

                // Measure the actual overflow affordance and other non-menu chrome instead of assuming theme widths.
                nav.Width = firstWidth + neighborWidth;
                nav.UpdateLayout();
                Verify.AreEqual(Visibility.Visible, overflowButton.Visibility);
                var topGrid = nav.FindVisualChildByName("TopNavGrid") as Grid;
                Verify.IsNotNull(topGrid);
                if (topGrid == null)
                {
                    return;
                }
                var unbounded = new global::Windows.Foundation.Size(double.PositiveInfinity, double.PositiveInfinity);
                topGrid.Measure(unbounded);
                primary.Measure(unbounded);
                double chromeWidth = topGrid.DesiredSize.Width - primary.DesiredSize.Width;

                // At the chosen width the original two primary items and the short target plus neighbor can fit
                // separately. The grown target can fit alone, but no longer fits beside either fixed-width item.
                double lower = Math.Max(firstWidth + neighborWidth, Math.Max(shortWidth + neighborWidth, grownWidth));
                double upper = Math.Min(firstWidth + neighborWidth + shortWidth, grownWidth + Math.Min(firstWidth, neighborWidth));
                Verify.IsTrue(upper - lower >= 8, "Require a fit window safely separated from layout rounding.");
                if (!(upper - lower >= 8))
                {
                    return;
                }
                nav.Width = chromeWidth + (lower + upper) / 2;
                appliedNarrowWidth = nav.Width;
                bool widthFits = appliedNarrowWidth > chromeWidth + lower && appliedNarrowWidth < chromeWidth + upper;
                Verify.IsTrue(widthFits,
                    "The stored width must remain strictly within the measured fit window.");
                if (!widthFits)
                {
                    return;
                }
                nav.UpdateLayout();
                if (!TryGetPartitionViews(primary, overflow, out primaryView, out var overflowView))
                {
                    return;
                }
                Verify.AreEqual(2, primaryView.Count, "The original layout must retain precisely the fixed prefix.");
                Verify.IsTrue(overflowView.Count > 0, "The original layout must overflow the promotion target.");
                if (primaryView.Count != 2 || overflowView.Count == 0)
                {
                    return;
                }
                var first = primaryView.GetAt(0);
                var second = primaryView.GetAt(1);
                var firstOverflow = overflowView.GetAt(0);
                Verify.AreSame(oldSelection, first);
                Verify.AreSame(neighbor, second);
                Verify.AreSame(promoted, firstOverflow);
                Verify.AreEqual(Visibility.Visible, overflowButton.Visibility, "The narrow fixture must expose the overflow button.");
                readyToOpen = ReferenceEquals(oldSelection, first) && ReferenceEquals(neighbor, second) &&
                    ReferenceEquals(promoted, firstOverflow) && overflowButton.Visibility == Visibility.Visible;
            });
            if (!readyToOpen)
            {
                return;
            }
            try
            {
                RunOnUIThread.Execute(() =>
                {
                    nav.ItemInvoked += invoked;
                    invokedRegistered = true;
                    overflowFlyout.Closing += closing;
                    closingRegistered = true;
                    overflowFlyout.ShowAt(overflowButton);
                });
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    var overflowItem = overflow.TryGetElement(0) as NavigationViewItem;
                    Verify.AreSame(promoted, overflowItem, "Change the content of a realized overflow item.");
                    if (!ReferenceEquals(promoted, overflowItem))
                    {
                        return;
                    }
                    Verify.AreSame(oldSelection, nav.SelectedItem);
                    Verify.IsTrue(oldSelection.IsSelected);
                    Verify.IsFalse(overflowItem.IsSelected);
                    promoted.Content = wideContent;

                    // Keep the content change and item-originated selection in one UI turn, before layout can recover the split.
                    Verify.IsTrue(overflowFlyout.IsOpen, "The flyout must still be open after content growth.");
                    var stillRealized = overflow.TryGetElement(0);
                    Verify.AreSame(overflowItem, stillRealized, "The leaf must still be realized in overflow.");
                    Verify.AreEqual(0, closingCount, "Growth alone must not start closing the flyout.");
                    Verify.AreSame(oldSelection, nav.SelectedItem, "Growth alone must not change selection.");
                    if (!ReferenceEquals(overflowItem, stillRealized) || !overflowFlyout.IsOpen)
                    {
                        return;
                    }
                    overflowItem.IsSelected = true;
                    selectionAttempted = true;
                    Verify.AreSame(promoted, nav.SelectedItem, "Item-originated selection changes synchronously.");
                    Verify.AreEqual(1, closingCount, "Selecting the overflow leaf must close its flyout without later layout or input.");
                });
                if (!selectionAttempted)
                {
                    return;
                }
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(appliedNarrowWidth, nav.Width, "Inspect the recovered layout before widening.");
                    Verify.AreSame(promoted, nav.SelectedItem);
                    Verify.IsTrue(promoted.IsSelected);
                    Verify.IsFalse(oldSelection.IsSelected);
                    Verify.IsFalse(overflowFlyout.IsOpen, "The flyout must close automatically before widening or cleanup.");
                    Verify.AreEqual(0, invocationCount, "Selecting via IsSelected must not invoke an item.");
                    if (!TryGetPartitionViews(primary, overflow, out var primaryView, out var overflowView))
                    {
                        return;
                    }
                    Verify.AreEqual(1, primaryView.Count, "Only the grown target fits in primary at this width.");
                    if (primaryView.Count > 0)
                    {
                        Verify.AreSame(promoted, primaryView.GetAt(0));
                    }
                    Verify.IsTrue(Math.Abs(promoted.DesiredSize.Width - grownWidth) <= 1, "The promoted item must occupy its measured grown width.");
                    Verify.IsTrue(overflowView.Count > 0, "The narrow layout must still have overflow items after promotion.");
                    Verify.AreEqual(Visibility.Visible, overflowButton.Visibility, "The remaining overflow items must be accessible.");
                    var actualOverflow = PartitionItems(overflowView).ToArray();
                    Verify.IsTrue(actualOverflow.Contains(neighbor), "The formerly primary neighbor no longer fits beside the grown target.");
                    Verify.AreSame(wideContent, promoted.Content);
                    Verify.AreEqual(expectedOverflow.Length, actualOverflow.Length, "Narrow overflow contains every item except the promoted target.");
                    for (int i = 0; i < Math.Min(expectedOverflow.Length, actualOverflow.Length); i++)
                    {
                        Verify.AreSame(expectedOverflow[i], actualOverflow[i], "Narrow overflow preserves menu order at index " + i + ".");
                    }
                    var partition = PartitionItems(primaryView).Concat(actualOverflow).ToArray();
                    Verify.AreEqual(source.Count, partition.Length);
                    foreach (var item in source)
                    {
                        Verify.AreEqual(1, partition.Count(element => ReferenceEquals(element, item)), "No source item is lost or duplicated.");
                    }
                    nav.Width = 1000;
                    nav.UpdateLayout();
                    if (!TryGetPartitionViews(primary, overflow, out primaryView, out overflowView))
                    {
                        return;
                    }
                    Verify.AreEqual(source.Count, primaryView.Count);
                    VerifyPartition(source, primaryView, overflowView);
                    Verify.AreSame(promoted, nav.SelectedItem);
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    if (invokedRegistered)
                    {
                        nav.ItemInvoked -= invoked;
                    }
                    if (closingRegistered)
                    {
                        overflowFlyout.Closing -= closing;
                    }
                    if (overflowFlyout.IsOpen)
                    {
                        overflowFlyout.Hide();
                    }
                });
            }
        }

        [TestMethod]
        public void SelectorTemplatesPreserveDataAndContainers()
        {
            RunOnUIThread.Execute(() =>
            {
                var boxed = (object)42;
                const string label = "Model text";
                var nav = CreateNavigationView();
                var selector = new MenuSelector
                {
                    ItemRoot = Template("<NavigationViewItem Content='Explicit template container'/>"),
                    TextRoot = Template("<TextBlock x:Name='WrappedLabel' Text='{Binding}'/>")
                };
                nav.MenuItemTemplateSelector = selector;
                nav.MenuItemsSource = new object[] { label, boxed };
                Show(nav);

                var wrapped = nav.ContainerFromMenuItem(label) as NavigationViewItem;
                var direct = nav.ContainerFromMenuItem(boxed) as NavigationViewItem;
                Verify.IsNotNull(wrapped, "The text template must have a NavigationViewItem wrapper.");
                Verify.IsNotNull(direct, "The item template must provide a NavigationViewItem.");
                if (wrapped == null || direct == null)
                {
                    return;
                }

                Verify.AreNotEqual(wrapped, direct);
                Verify.AreEqual("Explicit template container", direct.Content);
                Verify.AreEqual(label, wrapped.Content);
                Verify.AreEqual(label, (wrapped.FindVisualChildByName("WrappedLabel") as TextBlock)?.Text,
                    "The selector's text template must render the source label in a TextBlock named WrappedLabel.");
                Verify.AreEqual(boxed, nav.MenuItemFromContainer(direct));
                Verify.AreEqual(label, nav.MenuItemFromContainer(wrapped));
                nav.SelectedItem = boxed;
                Verify.IsTrue(direct.IsSelected);
                Verify.IsFalse(wrapped.IsSelected);

                var explicitTemplateNav = CreateNavigationView();
                explicitTemplateNav.MenuItemTemplate = Template("<NavigationViewItem Content='Explicit MenuItemTemplate wins'/>");
                explicitTemplateNav.MenuItemTemplateSelector = selector;
                explicitTemplateNav.MenuItemsSource = new[] { label };
                Show(explicitTemplateNav);
                var explicitContainer = explicitTemplateNav.ContainerFromMenuItem(label) as NavigationViewItem;
                Verify.IsNotNull(explicitContainer, "The explicit menu template must provide a NavigationViewItem.");
                if (explicitContainer == null)
                {
                    return;
                }

                Verify.AreEqual("Explicit MenuItemTemplate wins", explicitContainer.Content);
                Verify.AreEqual(label, explicitTemplateNav.MenuItemFromContainer(explicitContainer));
            });
        }

        [TestMethod]
        public void SelectionFollowsFocusOnFlyoutParentDoesNotLoopOrCloseFlyout()
        {
            foreach (var paneMode in new[] { NavigationViewPaneDisplayMode.LeftCompact, NavigationViewPaneDisplayMode.Top })
            {
                NavigationView nav = null;
                NavigationViewItem home = null;
                NavigationViewItem folders = null;
                NavigationViewItem work = null;
                NavigationViewItem family = null;
                int invokedCount = 0;
                int expandingCount = 0;
                int collapsedCount = 0;

                RunOnUIThread.Execute(() =>
                {
                    home = new NavigationViewItem { Content = "Home" };
                    work = new NavigationViewItem { Content = "Work" };
                    family = new NavigationViewItem { Content = "Family" };
                    folders = new NavigationViewItem { Content = "Folders" };
                    folders.MenuItems.Add(work);
                    folders.MenuItems.Add(family);

                    nav = CreateNavigationView();
                    nav.PaneDisplayMode = paneMode;
                    nav.IsPaneOpen = false;
                    nav.SelectionFollowsFocus = NavigationViewSelectionFollowsFocus.Enabled;
                    nav.MenuItems.Add(home);
                    nav.MenuItems.Add(folders);
                    nav.SelectedItem = home;
                    nav.ItemInvoked += (s, e) => invokedCount++;
                    nav.Expanding += (s, e) => expandingCount++;
                    nav.Collapsed += (s, e) => collapsedCount++;
                    Show(nav);
                });
                IdleSynchronizer.Wait();

                try
                {
                    // 1. Moving keyboard focus onto the parent item selects it without opening its flyout or looping.
                    RunOnUIThread.Execute(() =>
                    {
                        invokedCount = 0;
                        expandingCount = 0;
                        collapsedCount = 0;
                        Verify.IsTrue(folders.Focus(FocusState.Keyboard));
                    });
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        Verify.AreSame(folders, nav.SelectedItem, $"{paneMode}: focusing Folders must select it.");
                        Verify.IsFalse(folders.IsExpanded, $"{paneMode}: focusing Folders must not auto-open its ChildrenFlyout.");
                        Verify.AreEqual(0, expandingCount, $"{paneMode}: focusing Folders must not raise Expanding.");
                        Verify.AreEqual(0, collapsedCount, $"{paneMode}: focusing Folders must not raise Collapsed.");
                        Verify.AreEqual(1, invokedCount, $"{paneMode}: focusing Folders must raise ItemInvoked once.");

                        // 2. Explicitly expanding opens ChildrenFlyout and focuses Work without auto-closing or looping.
                        invokedCount = 0;
                        nav.Expand(folders);
                    });
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        Verify.IsTrue(folders.IsExpanded, $"{paneMode}: ChildrenFlyout must stay open after Work receives initial focus.");
                        Verify.AreEqual(1, expandingCount, $"{paneMode}: Expanding must fire once (no open/close loop).");
                        Verify.AreEqual(0, collapsedCount, $"{paneMode}: initial child focus inside flyout must not close the flyout.");
                        Verify.AreEqual(0, invokedCount, $"{paneMode}: initial child focus inside flyout must not auto-invoke.");
                        Verify.AreSame(work, Microsoft.UI.Xaml.Input.FocusManager.GetFocusedElement(nav.XamlRoot),
                            $"{paneMode}: initial focus inside open ChildrenFlyout must land on Work.");

                        // 3. Selecting a child and collapsing returns focus to Folders without clobbering Work or reopening.
                        nav.SelectedItem = work;
                        nav.Collapse(folders);
                    });
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        Verify.IsFalse(folders.IsExpanded, $"{paneMode}: flyout must remain closed after collapse.");
                        Verify.AreSame(work, nav.SelectedItem, $"{paneMode}: returning focus to Folders while a child is selected must preserve Work.");
                        Verify.AreEqual(1, expandingCount, $"{paneMode}: collapsing must not re-expand Folders.");
                        Verify.AreSame(folders, Microsoft.UI.Xaml.Input.FocusManager.GetFocusedElement(nav.XamlRoot),
                            $"{paneMode}: collapsing ChildrenFlyout must return focus to Folders.");
                    });
                }
                finally
                {
                    RunOnUIThread.Execute(() =>
                    {
                        if (nav != null && folders != null && folders.IsExpanded)
                        {
                            nav.Collapse(folders);
                        }
                        Content = null;
                    });
                    IdleSynchronizer.Wait();
                }
            }

            // 4. Positive control: in inline expanded Left mode, focusing a parent item still expands it,
            // focusing its child does not bubble GotFocus to the parent, focusing back to the expanded parent
            // keeps it expanded, and focusing a control inside an item's own Content still selects that item.
            NavigationView leftNav = null;
            NavigationViewItem leftSent = null;
            Button innerButton = null;
            NavigationViewItem leftFolders = null;
            NavigationViewItem leftWork = null;
            try
            {
                RunOnUIThread.Execute(() =>
                {
                    innerButton = new Button { Content = "InnerAction" };
                    leftSent = new NavigationViewItem { Content = innerButton };
                    leftWork = Item("Work");
                    leftFolders = Item("Folders");
                    leftFolders.MenuItems.Add(leftWork);
                    leftNav = CreateNavigationView(NavigationViewPaneDisplayMode.Left);
                    leftNav.SelectionFollowsFocus = NavigationViewSelectionFollowsFocus.Enabled;
                    leftNav.MenuItems.Add(leftSent);
                    leftNav.MenuItems.Add(leftFolders);
                    leftNav.SelectedItem = leftSent;
                    Show(leftNav);
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() => Verify.IsTrue(leftSent.Focus(FocusState.Keyboard)));
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() => Verify.IsTrue(leftFolders.Focus(FocusState.Keyboard)));
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreSame(leftFolders, leftNav.SelectedItem, "Left inline mode: focusing Folders must select it.");
                    Verify.IsTrue(leftFolders.IsExpanded, "Left inline mode: focusing Folders must still expand inline children.");
                    Verify.IsTrue(leftWork.Focus(FocusState.Keyboard));
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreSame(leftWork, leftNav.SelectedItem, "Left inline mode: focusing child Work must not bubble GotFocus to select Folders.");
                    Verify.IsTrue(leftFolders.IsExpanded, "Left inline mode: focusing child Work must keep Folders expanded.");
                    Verify.IsTrue(leftFolders.Focus(FocusState.Keyboard));
                });
                IdleSynchronizer.Wait();

                var leftSentGotFocus = new global::System.Threading.AutoResetEvent(false);
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreSame(leftFolders, leftNav.SelectedItem, "Left inline mode: moving focus back to expanded Folders must select Folders.");
                    Verify.IsTrue(leftFolders.IsExpanded, "Left inline mode: focusing an already-expanded parent must not collapse it.");
                    leftSent.GotFocus += (s, e) => leftSentGotFocus.Set();
                    Verify.IsTrue(innerButton.Focus(FocusState.Keyboard));
                });
                Verify.IsTrue(leftSentGotFocus.WaitOne(TimeSpan.FromSeconds(5)), "Focusing innerButton must raise GotFocus on leftSent.");
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreSame(leftSent, leftNav.SelectedItem, "Left inline mode: focusing a control inside an item's own Content must still select that item.");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() => Content = null);
                IdleSynchronizer.Wait();
            }
        }

        [TestMethod]
        public void SelectionFollowsFocusOnTopOverflowChildKeepsFlyoutOpen()
        {
            NavigationView nav = null;
            NavigationViewItem home = null;
            NavigationViewItem folders = null;
            NavigationViewItem work = null;
            ItemsRepeater overflow = null;
            Flyout flyout = null;
            int invokedCount = 0;

            RunOnUIThread.Execute(() =>
            {
                var items = CreateTopItems();
                home = items[0];
                work = Item("Work");
                folders = TopItem("Folders");
                folders.MenuItems.Add(work);
                items.Add(folders);
                nav = CreateTopFixture(items);
                nav.SelectionFollowsFocus = NavigationViewSelectionFollowsFocus.Enabled;
                nav.SelectedItem = home;
                nav.ItemInvoked += (s, e) => invokedCount++;
                nav.Width = 450;
                nav.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(TryGetTopPartition(nav, out _, out overflow, out var overflowButton, out flyout));
                flyout.ShowAt(overflowButton);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreSame(overflow, VisualTreeHelper.GetParent(folders), "Folders must be in the open overflow menu.");
                nav.Expand(folders);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                invokedCount = 0;
                Verify.IsTrue(work.Focus(FocusState.Keyboard));
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(flyout.IsOpen, "Focusing an expanded child must not dismiss the overflow flyout.");
                Verify.AreSame(home, nav.SelectedItem, "Focus alone must not select a child in the overflow flyout.");
                Verify.AreEqual(0, invokedCount);
                flyout.Hide();
            });
            IdleSynchronizer.Wait();
        }

        [TestMethod]
        public void SelectionFollowsFocusIgnoresBubbledFocusFromDetachedSource()
        {
            NavigationView nav = null;
            NavigationViewItem home = null;
            NavigationViewItem folders = null;
            NavigationViewItem work = null;
            StackPanel panel = null;
            Button innerButton = null;

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    innerButton = new Button { Content = "InnerAction" };
                    panel = new StackPanel();
                    panel.Children.Add(innerButton);
                    work = new NavigationViewItem { Content = panel };
                    folders = Item("Folders");
                    folders.MenuItems.Add(work);
                    folders.IsExpanded = true;
                    home = Item("Home");
                    nav = CreateNavigationView();
                    nav.SelectionFollowsFocus = NavigationViewSelectionFollowsFocus.Enabled;
                    // Takes the focus that XAML moves away from the removed button.
                    nav.Content = new Button { Content = "Outside" };
                    nav.MenuItems.Add(home);
                    nav.MenuItems.Add(folders);
                    nav.SelectedItem = home;
                    Show(nav);
                });
                IdleSynchronizer.Wait();

                // Establish focus inside the NavigationView before moving focus to the child's inner button.
                RunOnUIThread.Execute(() => Verify.IsTrue(home.Focus(FocusState.Keyboard)));
                IdleSynchronizer.Wait();

                var workGotFocus = new global::System.Threading.AutoResetEvent(false);
                RunOnUIThread.Execute(() =>
                {
                    work.GotFocus += (s, e) => workGotFocus.Set();
                    nav.SelectionChanged += (s, e) =>
                    {
                        if (ReferenceEquals(e.SelectedItem, work))
                        {
                            panel.Children.Clear();
                        }
                    };
                    Verify.IsTrue(innerButton.Focus(FocusState.Keyboard));
                });
                Verify.IsTrue(workGotFocus.WaitOne(TimeSpan.FromSeconds(5)), "Focusing innerButton must raise GotFocus on Work.");
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(0, panel.Children.Count, "Selecting Work must have detached the focused button.");
                    Verify.AreSame(work, nav.SelectedItem, "Focus bubbling from a detached child must not select its parent.");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() => Content = null);
                IdleSynchronizer.Wait();
            }
        }

        [TestMethod]
        public void SelectionFollowsFocusIgnoresItemRemovedBeforeGotFocus()
        {
            NavigationView nav = null;
            NavigationViewItem home = null;
            NavigationViewItem folders = null;
            NavigationViewItem work = null;

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    home = Item("Home");
                    folders = Item("Folders");
                    work = Item("Work");
                    folders.MenuItems.Add(work);
                    folders.IsExpanded = true;
                    nav = CreateNavigationView();
                    nav.SelectionFollowsFocus = NavigationViewSelectionFollowsFocus.Enabled;
                    nav.MenuItems.Add(home);
                    nav.MenuItems.Add(folders);
                    nav.SelectedItem = home;
                    Show(nav);
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() => Verify.IsTrue(home.Focus(FocusState.Keyboard)));
                IdleSynchronizer.Wait();

                var workGotFocus = new global::System.Threading.AutoResetEvent(false);
                RunOnUIThread.Execute(() =>
                {
                    work.GotFocus += (s, e) => workGotFocus.Set();
                    Verify.IsTrue(work.Focus(FocusState.Keyboard));
                    // GotFocus is raised after the item has left the tree.
                    Content = null;
                });
                Verify.IsTrue(workGotFocus.WaitOne(TimeSpan.FromSeconds(5)), "Focusing Work must raise GotFocus.");
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() => Verify.AreSame(home, nav.SelectedItem,
                    "Focus on an item removed from the tree must not select it."));
            }
            finally
            {
                RunOnUIThread.Execute(() => Content = null);
                IdleSynchronizer.Wait();
            }
        }

        [TestMethod]
        public void SelectionFollowsFocusKeepsExpansionSetByCallback()
        {
            foreach (var expandInCallback in new[] { true, false })
            {
                NavigationView nav = null;
                NavigationViewItem home = null;
                NavigationViewItem folders = null;

                try
                {
                    RunOnUIThread.Execute(() =>
                    {
                        home = Item("Home");
                        folders = Item("Folders");
                        folders.MenuItems.Add(Item("Work"));
                        folders.IsExpanded = !expandInCallback;
                        nav = CreateNavigationView();
                        nav.SelectionFollowsFocus = NavigationViewSelectionFollowsFocus.Enabled;
                        nav.MenuItems.Add(home);
                        nav.MenuItems.Add(folders);
                        nav.SelectedItem = home;
                        Show(nav);
                    });
                    IdleSynchronizer.Wait();

                    // Establish focus inside the NavigationView before moving focus to Folders.
                    RunOnUIThread.Execute(() => Verify.IsTrue(home.Focus(FocusState.Keyboard)));
                    IdleSynchronizer.Wait();

                    var foldersGotFocus = new global::System.Threading.AutoResetEvent(false);
                    RunOnUIThread.Execute(() =>
                    {
                        Verify.AreEqual(!expandInCallback, folders.IsExpanded);
                        folders.GotFocus += (s, e) => foldersGotFocus.Set();
                        nav.SelectionChanged += (s, e) => folders.IsExpanded = expandInCallback;
                        Verify.IsTrue(folders.Focus(FocusState.Keyboard));
                    });
                    Verify.IsTrue(foldersGotFocus.WaitOne(TimeSpan.FromSeconds(5)), "Focusing Folders must raise GotFocus.");
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        Verify.AreSame(folders, nav.SelectedItem);
                        Verify.AreEqual(expandInCallback, folders.IsExpanded,
                            "Focus must not undo the expansion state set by SelectionChanged.");
                    });
                }
                finally
                {
                    RunOnUIThread.Execute(() => Content = null);
                    IdleSynchronizer.Wait();
                }
            }
        }
    }
}
