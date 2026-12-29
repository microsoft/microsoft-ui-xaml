// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using MUXControlsTestApp.Utilities;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Markup;
using System;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using WEX.TestExecution;
using WEX.TestExecution.Markup;
using Windows.Foundation;
using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.NavigationView41BTestHelpers;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    [TestClass]
    public partial class NavigationView41BExpansionTests : ApiTestBase
    {
        [TestMethod]
        public void ExpandedItemDisplaysLateMenuItemsSourceAndMenuItems()
        {
            NavigationView nav = null;
            NavigationViewItem sourceParent = null;
            NavigationViewItem collectionParent = null;

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    nav = CreateLeftNavigation();
                    sourceParent = new NavigationViewItem { Content = "SourceParent", IsExpanded = true };
                    collectionParent = new NavigationViewItem { Content = "CollectionParent", IsExpanded = true };
                    nav.MenuItems.Add(sourceParent);
                    nav.MenuItems.Add(collectionParent);
                    Content = nav;
                    Content.UpdateLayout();
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    sourceParent.MenuItemsSource = new ObservableCollection<NavigationViewItem>
                    {
                        new NavigationViewItem { Content = "SourceChild1" },
                        new NavigationViewItem { Content = "SourceChild2" }
                    };
                    collectionParent.MenuItems.Add(new NavigationViewItem { Content = "CollectionChild1" });
                    nav.UpdateLayout();
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    var sourceRepeater = sourceParent.FindVisualChildByName("NavigationViewItemMenuItemsHost") as ItemsRepeater;
                    Verify.IsNotNull(sourceRepeater, "MenuItemsHost repeater should be loaded after assigning MenuItemsSource.");
                    Verify.AreEqual(Microsoft.UI.Xaml.Visibility.Visible, sourceRepeater.Visibility, "Repeater should be visible when MenuItemsSource is assigned to an already-expanded item.");
                    Verify.IsGreaterThan(sourceRepeater.ActualHeight, 0.0, "Expanded item's MenuItemsSource children should have non-zero rendered height.");

                    var collectionRepeater = collectionParent.FindVisualChildByName("NavigationViewItemMenuItemsHost") as ItemsRepeater;
                    Verify.IsNotNull(collectionRepeater, "MenuItemsHost repeater should be loaded after adding to MenuItems.");
                    Verify.AreEqual(Microsoft.UI.Xaml.Visibility.Visible, collectionRepeater.Visibility, "Repeater should be visible when MenuItems are added to an already-expanded item.");
                    Verify.IsGreaterThan(collectionRepeater.ActualHeight, 0.0, "Expanded item's MenuItems children should have non-zero rendered height.");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() => Content = null);
            }
        }

        [TestMethod]
        public void ExplicitExpansionAndCollapseKeepEventItemsSeparate()
        {
            var snapshots = new List<(string Events, bool FirstExpanded, bool SecondExpanded, bool HasSelection)>();
            var retainedPayload = new List<(bool RemovedModelHasNoContainer, bool OldContainerNoLongerMapsToModel, bool? OriginalPayloadRetained)>();
            ObserveExpansionAndCollapse(snapshots, retainedPayload);
            Verify.AreEqual(2, snapshots.Count, "Both markup and model-backed hierarchies must be observed.");
            foreach (var snapshot in snapshots)
            {
                Verify.AreEqual("expanding,expanding,collapsed", snapshot.Events, "Expected two expansions and one collapse, in order.");
                Verify.IsFalse(snapshot.FirstExpanded, "The explicit Collapse must close the first parent.");
                Verify.IsTrue(snapshot.SecondExpanded, "The sibling must remain expanded.");
                Verify.IsFalse(snapshot.HasSelection, "Expansion and collapse APIs do not select a menu item.");
            }
            Verify.AreEqual(1, retainedPayload.Count, "Observe the retained data-backed notification after removal.");
            if (retainedPayload.Count != 1)
            {
                return;
            }
            Verify.IsTrue(retainedPayload[0].RemovedModelHasNoContainer, "The removed model must no longer resolve to any container.");
            Verify.IsTrue(retainedPayload[0].OldContainerNoLongerMapsToModel, "The old container may be recycled but must not resolve to the removed model.");
            if (retainedPayload[0].OriginalPayloadRetained is bool originalPayloadRetained)
            {
                Verify.IsTrue(originalPayloadRetained, "The same event args must still return the original payload after removal.");
            }
        }

        private void ObserveExpansionAndCollapse(List<(string Events, bool FirstExpanded, bool SecondExpanded, bool HasSelection)> snapshots,
            List<(bool RemovedModelHasNoContainer, bool OldContainerNoLongerMapsToModel, bool? OriginalPayloadRetained)> retainedPayload)
        {
            foreach (bool dataBound in new[] { false, true })
            {
                NavigationView nav = null;
                object removedItem = null;
                NavigationViewItem removedContainer = null;
                NavigationViewItemExpandingEventArgs retainedArgs = null;
                bool removedFromSource = false;
                try
                {
                    RunOnUIThread.Execute(() =>
                    {
                        nav = CreateLeftNavigation();
                        object firstItem;
                        object secondItem;
                        object leafItem;
                        ObservableCollection<object> dataSource = null;
                        if (dataBound)
                        {
                            firstItem = new Category("Parent A", "A", null,
                                new ObservableCollection<Category>
                                {
                                    new Category("Child A", "A child", null, null, true)
                                }, true);
                            secondItem = new Category("Parent B", "B", null,
                                new ObservableCollection<Category>
                                {
                                    new Category("Child B", "B child", null, null, true)
                                }, true);
                            nav.MenuItemTemplate = (DataTemplate)XamlReader.Load(
                                @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                                      <NavigationViewItem Content='{Binding Content}' MenuItemsSource='{Binding Children}'/>
                                  </DataTemplate>");
                            leafItem = new Category("Standalone leaf", "Leaf", null, null, true);
                            dataSource = new ObservableCollection<object> { firstItem, secondItem, leafItem };
                            nav.MenuItemsSource = dataSource;
                        }
                        else
                        {
                            var firstItemContainer = new NavigationViewItem { Content = "Parent A" };
                            firstItemContainer.MenuItems.Add(new NavigationViewItem { Content = "Child A" });
                            var secondItemContainer = new NavigationViewItem { Content = "Parent B" };
                            secondItemContainer.MenuItems.Add(new NavigationViewItem { Content = "Child B" });
                            var leafItemContainer = new NavigationViewItem { Content = "Standalone leaf" };
                            nav.MenuItems.Add(firstItemContainer);
                            nav.MenuItems.Add(secondItemContainer);
                            nav.MenuItems.Add(leafItemContainer);
                            firstItem = firstItemContainer;
                            secondItem = secondItemContainer;
                            leafItem = leafItemContainer;
                        }

                        Content = nav;
                        nav.UpdateLayout();
                        var first = nav.ContainerFromMenuItem(firstItem) as NavigationViewItem;
                        var second = nav.ContainerFromMenuItem(secondItem) as NavigationViewItem;
                        var leaf = nav.ContainerFromMenuItem(leafItem) as NavigationViewItem;
                        Verify.IsNotNull(first, "Parent A must be realized before expansion.");
                        Verify.IsNotNull(second, "Parent B must be realized before expansion.");
                        Verify.IsNotNull(leaf, "The standalone leaf must be realized before exercising the public APIs.");
                        if (first == null || second == null || leaf == null)
                        {
                            return;
                        }
                        Verify.IsFalse(first.IsExpanded);
                        Verify.IsFalse(second.IsExpanded);
                        Verify.IsFalse(leaf.IsExpanded);
                        Verify.IsFalse(leaf.HasUnrealizedChildren);
                        Verify.AreEqual(0, leaf.MenuItems.Count);
                        var events = new List<string>();
                        var expandingArgs = new List<NavigationViewItemExpandingEventArgs>();
                        var collapsedContainers = new List<NavigationViewItemBase>();
                        var firstReads = new List<(object, object)>();

                        TypedEventHandler<NavigationView, NavigationViewItemExpandingEventArgs> expanding = (sender, args) =>
                        {
                            Verify.IsNotNull(args, "Expanding must supply event args.");
                            if (args == null)
                            {
                                return;
                            }
                            firstReads.Add((args.ExpandingItem, args.ExpandingItem));
                            expandingArgs.Add(args);
                            events.Add("expanding");
                        };
                        TypedEventHandler<NavigationView, NavigationViewItemCollapsedEventArgs> collapsed = (sender, args) =>
                        {
                            Verify.IsNotNull(args, "Collapsed must supply event args.");
                            collapsedContainers.Add(args?.CollapsedItemContainer);
                            events.Add("collapsed");
                        };
                        nav.Expanding += expanding;
                        nav.Collapsed += collapsed;
                        try
                        {
                            nav.Expand(first);
                            Verify.IsTrue(first.IsExpanded, "The first Expand call must update the initiating container synchronously.");
                            Verify.AreEqual(1, expandingArgs.Count, "The first Expand call must notify synchronously.");
                            Verify.AreEqual(1, events.Count);
                            Verify.IsFalse(second.IsExpanded, "Expand must not open another parent.");
                            nav.Expand(first);
                            Verify.IsTrue(first.IsExpanded);
                            Verify.AreEqual(1, events.Count, "Repeating Expand on the same state must not raise another event.");
                            nav.Expand(second);
                            Verify.IsTrue(second.IsExpanded, "The second parent's first Expand must update its state synchronously.");
                            Verify.IsTrue(first.IsExpanded);
                            Verify.AreEqual(2, expandingArgs.Count);
                            Verify.AreEqual(2, events.Count);
                            nav.Collapse(first);
                            Verify.IsFalse(first.IsExpanded, "The first Collapse call must update the initiating container synchronously.");
                            Verify.IsTrue(second.IsExpanded);
                            Verify.AreEqual(1, collapsedContainers.Count, "The first Collapse call must notify synchronously.");
                            Verify.AreEqual(3, events.Count);
                            nav.Collapse(first);
                            Verify.IsFalse(first.IsExpanded);
                            Verify.AreEqual(3, events.Count, "Repeating Collapse on the same state must not raise another event.");

                            nav.Expand(leaf);
                            Verify.IsFalse(leaf.IsExpanded, "Expanding a realized leaf without children must leave it closed.");
                            Verify.AreEqual(3, events.Count, "Expanding a leaf must not raise an expansion or collapse notification.");
                            Verify.IsNull(nav.SelectedItem);
                            nav.Collapse(leaf);
                            Verify.IsFalse(leaf.IsExpanded);
                            Verify.AreEqual(3, events.Count, "Collapsing a leaf must not raise an expansion or collapse notification.");

                            Verify.AreEqual(2, expandingArgs.Count, "There must be an expanding notification for each parent.");
                            Verify.AreEqual(1, collapsedContainers.Count, "Only the first parent must report a collapse.");
                            if (expandingArgs.Count == 2 && firstReads.Count == 2)
                            {
                                Verify.IsTrue(first == expandingArgs[0].ExpandingItemContainer);
                                Verify.IsTrue(second == expandingArgs[1].ExpandingItemContainer);
                                Verify.AreEqual(firstItem, firstReads[0].Item1);
                                Verify.AreEqual(firstItem, firstReads[0].Item2, "A second getter read in the same notification must return the same item.");
                                Verify.AreEqual(secondItem, firstReads[1].Item1);
                                Verify.AreEqual(secondItem, firstReads[1].Item2);
                                Verify.AreEqual(firstItem, expandingArgs[0].ExpandingItem, "A later expansion must not replace the first notification's item.");
                                Verify.AreEqual(secondItem, expandingArgs[1].ExpandingItem);
                            }
                            if (collapsedContainers.Count == 1)
                            {
                                Verify.IsTrue(first == collapsedContainers[0]);
                            }
                            snapshots.Add((string.Join(",", events), first.IsExpanded, second.IsExpanded, nav.SelectedItem != null));
                        }
                        finally
                        {
                            nav.Expanding -= expanding;
                            nav.Collapsed -= collapsed;
                        }
                        VerifyExpandedChildlessCollapse(nav, leaf, first, second);
                        if (dataBound)
                        {
                            removedItem = firstItem;
                            removedContainer = first;
                            if (expandingArgs.Count > 0 && expandingArgs[0].ExpandingItemContainer == first)
                            {
                                retainedArgs = expandingArgs[0];
                            }
                            Verify.IsNotNull(retainedArgs, "Retain the first parent's own Expanding event args before removing its model.");
                            removedFromSource = dataSource.Remove(firstItem);
                            Verify.IsTrue(removedFromSource, "Remove the exact original model after its expansion callback has returned.");
                            nav.UpdateLayout();
                        }
                    });
                    if (removedFromSource)
                    {
                        IdleSynchronizer.Wait();
                        RunOnUIThread.Execute(() =>
                        {
                            Verify.IsTrue(nav.IsLoaded, "Check the retained payload while the original control is still hosted.");
                            if (!nav.IsLoaded)
                            {
                                return;
                            }
                            retainedPayload.Add((
                                nav.ContainerFromMenuItem(removedItem) == null,
                                !ReferenceEquals(removedItem, nav.MenuItemFromContainer(removedContainer)),
                                retainedArgs == null ? (bool?)null : ReferenceEquals(removedItem, retainedArgs.ExpandingItem)));
                        });
                    }
                }
                finally
                {
                    RunOnUIThread.Execute(() => Content = null);
                }
            }
        }

        private static void VerifyExpandedChildlessCollapse(NavigationView nav, NavigationViewItem leaf,
            NavigationViewItem first, NavigationViewItem second)
        {
            bool originalState = leaf.IsExpanded;
            try
            {
                // Preset the public property without either of the parent event-order observers.
                // A direct IsExpanded change can raise an event even when the item has no children.
                leaf.IsExpanded = true;
                bool startsExpanded = leaf.IsExpanded;
                int childCount = leaf.MenuItems?.Count ?? -1;
                var childSource = leaf.MenuItemsSource;
                bool hasUnrealizedChildren = leaf.HasUnrealizedChildren;
                Verify.IsTrue(startsExpanded, "The childless leaf must actually start expanded before calling Collapse.");
                Verify.AreEqual(0, childCount, "The expanded leaf must still have no menu items.");
                Verify.IsNull(childSource, "The expanded leaf must not have a bound children source.");
                Verify.IsFalse(hasUnrealizedChildren, "The expanded leaf must not have unrealized children.");
                if (!startsExpanded || childCount != 0 || childSource != null || hasUnrealizedChildren)
                {
                    return;
                }

                int collapseCount = 0;
                TypedEventHandler<NavigationView, NavigationViewItemCollapsedEventArgs> collapsed = (sender, args) => collapseCount++;
                nav.Collapsed += collapsed;
                try
                {
                    nav.Collapse(leaf);
                    Verify.IsTrue(leaf.IsExpanded, "Collapse must leave an already-expanded childless item expanded.");
                    Verify.AreEqual(0, collapseCount, "Collapse must not raise a notification for the already-expanded childless item.");
                    Verify.IsFalse(first.IsExpanded, "Collapsing the childless item must leave the first parent closed.");
                    Verify.IsTrue(second.IsExpanded, "Collapsing the childless item must leave the sibling expanded.");
                    Verify.IsNull(nav.SelectedItem, "Collapsing the childless item must not select a destination.");
                }
                finally
                {
                    nav.Collapsed -= collapsed;
                }
            }
            finally
            {
                leaf.IsExpanded = originalState;
            }
        }
    }
}
