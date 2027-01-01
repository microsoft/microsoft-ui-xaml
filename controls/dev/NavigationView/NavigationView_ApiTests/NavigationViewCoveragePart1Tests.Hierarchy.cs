// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Collections.ObjectModel;
using System.Linq;
using System;
using Common;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation.Provider;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using MUXControlsTestApp.Utilities;
using WEX.Logging.Interop;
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
        [TestProperty("Description", "Verifies the app's own menu items are not reused for templated MenuItemsSource data, and come back unchanged when the data is removed.")]
        public void OwnMenuItemsAreNotReusedForTemplatedData()
        {
            foreach (var (markup, useSelector) in new[]
            {
                ("<NavigationViewItem Content='{Binding}'/>", false),
                ("<TextBlock Text='{Binding}'/>", false),
                ("<TextBlock Text='{Binding}'/>", true),
            })
            {
                Log.Comment($"Template {markup}, selector {useSelector}.");
                NavigationView nav = null;
                NavigationViewItem[] own = null;
                NavigationViewItem footer = null;
                var data = new[] { "Fruit", "Bread", "Milk" };

                RunOnUIThread.Execute(() =>
                {
                    nav = CreateNavigationView();
                    own = new[] { Item("Inbox"), Item("Sent"), Item("Archive") };
                    foreach (var item in own)
                    {
                        nav.MenuItems.Add(item);
                    }
                    footer = Item("Help");
                    nav.FooterMenuItems.Add(footer);
                    Show(nav);
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    if (useSelector)
                    {
                        nav.MenuItemTemplateSelector = new MenuSelector { TextRoot = Template(markup) };
                    }
                    else
                    {
                        nav.MenuItemTemplate = Template(markup);
                    }
                    nav.MenuItemsSource = data;
                    nav.UpdateLayout();
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    foreach (var text in data)
                    {
                        var container = nav.ContainerFromMenuItem(text) as NavigationViewItem;
                        Verify.IsNotNull(container, $"{text} must have a container.");
                        Verify.IsFalse(own.Contains(container), $"{text} must not use one of the app's own items.");
                        Verify.AreEqual(text, container?.Content);
                    }
                    nav.MenuItemsSource = null;
                    nav.UpdateLayout();
                });
                IdleSynchronizer.Wait();

                foreach (var mode in new[] { NavigationViewPaneDisplayMode.Top, NavigationViewPaneDisplayMode.LeftCompact, NavigationViewPaneDisplayMode.Left })
                {
                    RunOnUIThread.Execute(() =>
                    {
                        nav.PaneDisplayMode = mode;
                        nav.UpdateLayout();
                    });
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        var isTop = mode == NavigationViewPaneDisplayMode.Top;
                        var menu = nav.FindVisualChildByName(isTop ? "TopNavMenuItemsHost" : "MenuItemsHost") as ItemsRepeater;
                        var footerMenu = nav.FindVisualChildByName(isTop ? "TopFooterMenuItemsHost" : "FooterMenuItemsHost") as ItemsRepeater;
                        for (int i = 0; i < own.Length; i++)
                        {
                            Verify.AreSame(own[i], menu.TryGetElement(i), $"{mode}: the app's own item at {i}.");
                        }
                        Verify.AreSame(footer, footerMenu.TryGetElement(0), $"{mode}: the app's own footer item.");
                        Verify.AreEqual("Inbox,Sent,Archive,Help", string.Join(",", own.Append(footer).Select(item => item.Content)));
                    });
                }
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies containers are reused by the MenuItemTemplate that made them, and not by a different template.")]
        public void MenuItemContainersAreOnlyReusedByTheirOwnTemplate()
        {
            NavigationView nav = null;
            var firstContainers = new NavigationViewItem[3];
            var second = new[] { "Four", "Five", "Six" };
            var third = new[] { "Seven", "Eight", "Nine" };
            RunOnUIThread.Execute(() =>
            {
                var first = new[] { "One", "Two", "Three" };
                nav = CreateNavigationView();
                nav.MenuItemTemplate = Template("<NavigationViewItem Tag='first' Content='{Binding}'/>");
                nav.MenuItemsSource = first;
                Show(nav);
                for (int i = 0; i < first.Length; i++)
                {
                    firstContainers[i] = nav.ContainerFromMenuItem(first[i]) as NavigationViewItem;
                    Verify.IsNotNull(firstContainers[i]);
                }

                nav.MenuItemsSource = second;
                nav.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                foreach (var text in second)
                {
                    var container = nav.ContainerFromMenuItem(text) as NavigationViewItem;
                    Verify.IsTrue(firstContainers.Contains(container), $"{text} reuses a container of the same template.");
                    Verify.AreEqual(text, container?.Content);
                }

                nav.MenuItemTemplate = Template("<NavigationViewItem Tag='second' Content='{Binding}'/>");
                nav.MenuItemsSource = third;
                nav.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                foreach (var text in third)
                {
                    var container = nav.ContainerFromMenuItem(text) as NavigationViewItem;
                    Verify.AreEqual("second", container?.Tag, $"{text} uses the new template.");
                    Verify.AreEqual(text, container?.Content);
                }
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a recycled container the app supplies in MenuItemsSource is not handed out for other data.")]
        public void RecycledContainersSuppliedAsOwnItemsAreNotReused()
        {
            foreach (var (markup, recycleFirst) in new[]
            {
                ("<NavigationViewItem Content='{Binding}'/>", true),
                ("<NavigationViewItem Content='{Binding}'/>", false),
                (null, true),
                (null, false),
            })
            {
                Log.Comment($"Template {markup ?? "none"}, recycled before the source change {recycleFirst}.");
                NavigationView nav = null;
                NavigationViewItem own = null;

                RunOnUIThread.Execute(() =>
                {
                    nav = CreateNavigationView();
                    if (markup != null)
                    {
                        nav.MenuItemTemplate = Template(markup);
                    }
                    nav.MenuItemsSource = new[] { "One", "Two" };
                    Show(nav);
                    own = nav.ContainerFromMenuItem("One") as NavigationViewItem;
                    Verify.IsNotNull(own);
                    if (recycleFirst)
                    {
                        nav.MenuItemsSource = null;
                        nav.UpdateLayout();
                    }
                });
                IdleSynchronizer.Wait();

                // Data both before and after the item must not get its container.
                RunOnUIThread.Execute(() =>
                {
                    own.Content = "Mine";
                    nav.MenuItemsSource = new object[] { "Three", own, "Four" };
                    nav.UpdateLayout();
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    VerifyMenuContainers(nav, own, "Three", "Mine", "Four");

                    // Removing the app's item must not put it back into a pool.
                    nav.MenuItemsSource = new[] { "Five", "Six", "Seven", "Eight" };
                    nav.UpdateLayout();
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    VerifyMenuContainers(nav, own, "Five", "Six", "Seven", "Eight");
                    Verify.AreEqual("Mine", own.Content);
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a parent item moved to another NavigationView uses that view's template and handlers for its data children.")]
        public void MovedParentItemUsesTheNewNavigationViewForItsChildren()
        {
            var children = new[] { "Child", "Other" };
            NavigationView first = null;
            NavigationView second = null;
            NavigationViewItem parent = null;
            int firstInvoked = 0;
            object secondInvoked = null;

            RunOnUIThread.Execute(() =>
            {
                first = CreateNavigationView();
                first.MenuItemTemplate = Template("<NavigationViewItem Tag='first' Content='{Binding}'/>");
                first.ItemInvoked += (sender, args) => firstInvoked++;
                second = CreateNavigationView();
                second.MenuItemTemplate = Template("<NavigationViewItem Tag='second' Content='{Binding}'/>");
                second.ItemInvoked += (sender, args) => secondInvoked = args.InvokedItem;
                parent = Item("Parent");
                parent.MenuItemsSource = children;
                parent.IsExpanded = true;
                first.MenuItems.Add(parent);
                var panel = new StackPanel();
                panel.Children.Add(first);
                panel.Children.Add(second);
                Content = panel;
                panel.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var host = parent.FindVisualChildByName("NavigationViewItemMenuItemsHost") as ItemsRepeater;
                Verify.AreEqual("first", (host.TryGetElement(0) as NavigationViewItem)?.Tag);

                first.MenuItems.Remove(parent);
                second.MenuItems.Add(parent);
                second.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var host = parent.FindVisualChildByName("NavigationViewItemMenuItemsHost") as ItemsRepeater;
                for (int i = 0; i < children.Length; i++)
                {
                    var container = host.TryGetElement(i) as NavigationViewItem;
                    Verify.AreEqual("second", container?.Tag, $"{children[i]} uses the new view's template.");
                    Verify.AreEqual(children[i], container?.Content);
                }

                var child = host.TryGetElement(0) as NavigationViewItem;
                (FrameworkElementAutomationPeer.CreatePeerForElement(child) as IInvokeProvider).Invoke();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(children[0], secondInvoked);
                Verify.AreEqual(children[0], second.SelectedItem);
                Verify.AreEqual(0, firstInvoked);
                Verify.IsNull(first.SelectedItem);
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the app's own items in MenuItemsSource and FooterMenuItemsSource are not templated on first display.")]
        public void OwnItemsInItemsSourcesAreNotTemplatedOnFirstDisplay()
        {
            foreach (var useSelector in new[] { false, true })
            {
                Log.Comment($"Selector {useSelector}.");
                RunOnUIThread.Execute(() =>
                {
                    var selector = new MenuSelector { TextRoot = Template("<NavigationViewItem Content='{Binding}'/>") };
                    var nav = CreateNavigationView();
                    nav.IsSettingsVisible = true;
                    if (useSelector)
                    {
                        nav.MenuItemTemplateSelector = selector;
                    }
                    else
                    {
                        nav.MenuItemTemplate = selector.TextRoot;
                    }
                    var menu = new object[] { new NavigationViewItemHeader { Content = "Header" }, Item("Inbox"), new NavigationViewItemSeparator(), "Fruit" };
                    var footer = new object[] { new NavigationViewItemSeparator(), Item("Help"), new NavigationViewItemHeader { Content = "About" }, "Bread" };
                    nav.MenuItemsSource = menu;
                    nav.FooterMenuItemsSource = footer;
                    Show(nav);

                    foreach (var (hostName, source) in new[] { ("MenuItemsHost", menu), ("FooterMenuItemsHost", footer) })
                    {
                        var host = nav.FindVisualChildByName(hostName) as ItemsRepeater;
                        for (int i = 0; i < 3; i++)
                        {
                            Verify.AreSame(source[i], host.TryGetElement(i), $"{hostName}: the app's own item at {i}.");
                        }
                        Verify.AreEqual(source[3], (host.TryGetElement(3) as NavigationViewItem)?.Content);
                    }

                    Verify.IsTrue(selector.Requested.All(item => item is string), "The selector must only be asked about data.");
                    Verify.AreEqual(useSelector, selector.Requested.Contains("Fruit") && selector.Requested.Contains("Bread"));
                });
                IdleSynchronizer.Wait();
            }
        }

        private static void VerifyMenuContainers(NavigationView nav, NavigationViewItem own, params string[] expected)
        {
            var host = nav.FindVisualChildByName("MenuItemsHost") as ItemsRepeater;
            var containers = expected.Select((text, i) => host.TryGetElement(i) as NavigationViewItem).ToArray();
            Verify.AreEqual(expected.Length, containers.Distinct().Count(), "Each item has its own container.");
            for (int i = 0; i < expected.Length; i++)
            {
                Verify.AreEqual(expected[i], containers[i]?.Content);
                Verify.AreEqual(expected[i] == "Mine", ReferenceEquals(own, containers[i]), $"{expected[i]}: only the app's item uses its container.");
            }
        }
    }
}
