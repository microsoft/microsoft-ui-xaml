// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using System;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.Globalization;
using System.Linq;
using System.Threading;
using Microsoft.UI.Private.Controls;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation.Provider;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Markup;
using MUXControlsTestApp;
using MUXControlsTestApp.Utilities;
using Windows.Foundation;
using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests.Common.HResults;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

using ItemsViewTestHooks = MUXControlsTestApp.Utilities.ItemsViewTestHooksHelper;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    // API-level ItemsView tests for selection policies, keyboard-focus handling, template
    // replacement, bring-into-view validation and automation peer patterns.
    [TestClass]
    public class ItemsViewCoverageTests : ApiTestBase
    {
        // Only a limit for a hang. On the test machines the app sometimes stands still for 3 to 6 seconds, without a new frame, and
        // the event that the test waits for is raised after that.
        private const int c_MaxWaitDuration = 30000;
        private const double c_itemsViewWidth = 200.0;
        private const double c_itemsViewHeight = 400.0;

        [TestMethod]
        [TestProperty("Description", "Verifies ItemsView.Deselect, SelectAll, DeselectAll and InvertSelection, including inversions without item 0 selected and with a single unselected leading item.")]
        public void VerifySelectionApisDeselectSelectAllAndInvertSelection()
        {
            const int itemCount = 10;
            ItemsView itemsView = null;
            int selectionChangedCount = 0;
            TypedEventHandler<ItemsView, ItemsViewSelectionChangedEventArgs> selectionChangedHandler = (sender, args) => selectionChangedCount++;

            RunOnUIThread.Execute(() =>
            {
                // Integer items: the selection APIs operate on a flat list of non-enumerable items. (A string item is
                // enumerable and would be treated as a nested collection by the underlying SelectionModel.)
                itemsView = CreateItemsView(Enumerable.Range(0, itemCount).ToList(), ItemsViewSelectionMode.Multiple);
            });

            LoadContent(itemsView, itemsView);

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    VerifyAllItemsRealized(itemsView, itemCount);
                    VerifySelectedIndexes(itemsView, itemCount, new int[0], "Initial state");
                    itemsView.SelectionChanged += selectionChangedHandler;

                    itemsView.Select(2);
                    itemsView.Select(5);
                    VerifySelectedIndexes(itemsView, itemCount, new[] { 2, 5 }, "After Select(2) and Select(5)");

                    selectionChangedCount = 0;
                    Log.Comment("Deselect(2) removes only item 2.");
                    itemsView.Deselect(2);
                    VerifySelectedIndexes(itemsView, itemCount, new[] { 5 }, "After Deselect(2)");
                    Verify.AreEqual(1, selectionChangedCount, "Deselect(2) raises exactly one SelectionChanged event");

                    Log.Comment("Deselect(7) on an unselected item is a no-op.");
                    itemsView.Deselect(7);
                    VerifySelectedIndexes(itemsView, itemCount, new[] { 5 }, "After Deselect(7)");
                    Verify.AreEqual(1, selectionChangedCount, "Deselecting an unselected item raises no SelectionChanged event");

                    Log.Comment("SelectAll selects every item.");
                    itemsView.SelectAll();
                    VerifySelectedIndexes(itemsView, itemCount, Enumerable.Range(0, itemCount).ToArray(), "After SelectAll");
                    Verify.IsGreaterThan(selectionChangedCount, 1, "SelectAll raises SelectionChanged");

                    itemsView.DeselectAll();
                    VerifySelectedIndexes(itemsView, itemCount, new int[0], "After DeselectAll");

                    Log.Comment("InvertSelection on an empty selection selects every item.");
                    itemsView.InvertSelection();
                    VerifySelectedIndexes(itemsView, itemCount, Enumerable.Range(0, itemCount).ToArray(), "After InvertSelection of an empty selection");

                    Log.Comment("InvertSelection with all items selected deselects every item.");
                    itemsView.InvertSelection();
                    VerifySelectedIndexes(itemsView, itemCount, new int[0], "After InvertSelection of a full selection");

                    Log.Comment("InvertSelection with items 3 and 7 selected selects the complement, including the leading range 0-2.");
                    itemsView.Select(3);
                    itemsView.Select(7);
                    itemsView.InvertSelection();
                    VerifySelectedIndexes(itemsView, itemCount, new[] { 0, 1, 2, 4, 5, 6, 8, 9 }, "After InvertSelection of {3, 7}");

                    itemsView.InvertSelection();
                    VerifySelectedIndexes(itemsView, itemCount, new[] { 3, 7 }, "After inverting the complement back");

                    Log.Comment("InvertSelection with only the last item selected selects the leading range 0-8.");
                    itemsView.DeselectAll();
                    itemsView.Select(9);
                    itemsView.InvertSelection();
                    VerifySelectedIndexes(itemsView, itemCount, Enumerable.Range(0, 9).ToArray(), "After InvertSelection of {9}");

                    Log.Comment("InvertSelection with items 1 and 4 selected selects the complement, including the single leading item 0.");
                    itemsView.DeselectAll();
                    itemsView.Select(1);
                    itemsView.Select(4);
                    VerifySelectedIndexes(itemsView, itemCount, new[] { 1, 4 }, "After Select(1) and Select(4)");
                    itemsView.InvertSelection();
                    VerifySelectedIndexes(itemsView, itemCount, new[] { 0, 2, 3, 5, 6, 7, 8, 9 }, "After InvertSelection of {1, 4}");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    itemsView.SelectionChanged -= selectionChangedHandler;
                    Content = null;
                });
                IdleSynchronizer.Wait();
            }
        }

        [TestMethod]
        [TestProperty("Description", "Deselects items through ItemContainer.IsSelected=false in Multiple, Extended and Single modes and verifies the selection anchor is preserved.")]
        public void VerifyItemContainerDeselectionPreservesSelectionAnchor()
        {
            const int itemCount = 10;
            ItemsView itemsView = null;
            int selectionChangedCount = 0;
            TypedEventHandler<ItemsView, ItemsViewSelectionChangedEventArgs> selectionChangedHandler = (sender, args) => selectionChangedCount++;

            RunOnUIThread.Execute(() =>
            {
                itemsView = CreateItemsView(CreateStringItems(itemCount), ItemsViewSelectionMode.Multiple);
            });

            LoadContent(itemsView, itemsView);

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    VerifyAllItemsRealized(itemsView, itemCount);
                    itemsView.SelectionChanged += selectionChangedHandler;

                    Log.Comment("Multiple mode: Select(2) then Select(5) makes item 5 the anchor.");
                    itemsView.Select(2);
                    itemsView.Select(5);
                    VerifyAnchorIndex(5, itemsView, "The most recently selected item 5 is the anchor");

                    selectionChangedCount = 0;
                    GetItemContainer(itemsView, 2).IsSelected = false;
                    VerifySelectedIndexes(itemsView, itemCount, new[] { 5 }, "Multiple mode, after ItemContainer 2 IsSelected=false");
                    VerifyAnchorIndex(5, itemsView, "Deselecting item 2 through its ItemContainer preserves anchor 5");
                    Verify.AreEqual(1, selectionChangedCount, "Deselecting through the ItemContainer raises exactly one SelectionChanged event");

                    Log.Comment("Multiple mode: deselecting through an ItemContainer after SelectAll removes only that item.");
                    itemsView.SelectAll();
                    GetItemContainer(itemsView, 0).IsSelected = false;
                    VerifySelectedIndexes(itemsView, itemCount, Enumerable.Range(1, itemCount - 1).ToArray(), "Multiple mode, after SelectAll and ItemContainer 0 IsSelected=false");

                    Log.Comment("Extended mode: Select(1) then Select(4), then deselect item 1 through its ItemContainer.");
                    itemsView.SelectionMode = ItemsViewSelectionMode.Extended;
                    itemsView.DeselectAll();
                    itemsView.Select(1);
                    itemsView.Select(4);
                    VerifyAnchorIndex(4, itemsView, "Item 4 is the anchor in Extended mode");
                    GetItemContainer(itemsView, 1).IsSelected = false;
                    VerifySelectedIndexes(itemsView, itemCount, new[] { 4 }, "Extended mode, after ItemContainer 1 IsSelected=false");
                    VerifyAnchorIndex(4, itemsView, "Deselecting item 1 through its ItemContainer preserves anchor 4");

                    Log.Comment("Single mode: deselecting the only selected item through its ItemContainer clears the selection.");
                    itemsView.SelectionMode = ItemsViewSelectionMode.Single;
                    itemsView.DeselectAll();
                    itemsView.Select(6);
                    VerifySelectedIndexes(itemsView, itemCount, new[] { 6 }, "Single mode, after Select(6)");
                    Verify.AreEqual("Item 6", itemsView.SelectedItem as string, "SelectedItem is item 6");
                    GetItemContainer(itemsView, 6).IsSelected = false;
                    VerifySelectedIndexes(itemsView, itemCount, new int[0], "Single mode, after ItemContainer 6 IsSelected=false");
                    Verify.IsNull(itemsView.SelectedItem, "SelectedItem is null once the only selected item is deselected");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    itemsView.SelectionChanged -= selectionChangedHandler;
                    Content = null;
                });
                IdleSynchronizer.Wait();
            }
        }

        [TestMethod]
        [TestProperty("Description", "Sets ItemContainer.IsSelected=true while SelectionMode is None and verifies the selection is rejected.")]
        public void VerifyItemContainerIsSelectedRejectedInNoneMode()
        {
            const int itemCount = 5;
            ItemsView itemsView = null;
            int selectionChangedCount = 0;
            TypedEventHandler<ItemsView, ItemsViewSelectionChangedEventArgs> selectionChangedHandler = (sender, args) => selectionChangedCount++;

            RunOnUIThread.Execute(() =>
            {
                itemsView = CreateItemsView(CreateStringItems(itemCount), ItemsViewSelectionMode.None);
            });

            LoadContent(itemsView, itemsView);

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    VerifyAllItemsRealized(itemsView, itemCount);
                    itemsView.SelectionChanged += selectionChangedHandler;

                    ItemContainer itemContainer = GetItemContainer(itemsView, 1);
                    Verify.IsFalse(itemContainer.IsSelected, "ItemContainer 1 starts unselected");

                    itemContainer.IsSelected = true;

                    Verify.IsFalse(itemContainer.IsSelected, "ItemContainer.IsSelected is reverted to false when SelectionMode is None");
                    VerifySelectedIndexes(itemsView, itemCount, new int[0], "None mode, after ItemContainer 1 IsSelected=true");
                    Verify.IsNull(itemsView.SelectedItem, "SelectedItem remains null");
                    Verify.AreEqual(0, selectionChangedCount, "No SelectionChanged event is raised for a rejected selection");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    itemsView.SelectionChanged -= selectionChangedHandler;
                    Content = null;
                });
                IdleSynchronizer.Wait();
            }
        }

        [TestMethod]
        [TestProperty("Description", "Moves keyboard focus between ItemContainers in every SelectionMode and verifies the current item, the selection policy and the keyboard navigation reference notification.")]
        public void VerifyKeyboardFocusMovesCurrentItemAndAppliesSelectionPolicy()
        {
            const int itemCount = 10;
            ItemsView itemsView = null;
            ObservableCollection<string> items = null;
            int referenceChangedCount = 0;
            ItemsView referenceChangedSender = null;
            TypedEventHandler<ItemsView, object> referenceChangedHandler = (sender, args) =>
            {
                referenceChangedCount++;
                referenceChangedSender = sender;
            };

            RunOnUIThread.Execute(() =>
            {
                items = new ObservableCollection<string>(CreateStringItems(itemCount));
                itemsView = CreateItemsView(items, ItemsViewSelectionMode.None);
            });

            LoadContent(itemsView, itemsView);

            bool isReferenceHandlerAttached = false;

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    VerifyAllItemsRealized(itemsView, itemCount);
                    Verify.AreEqual(-1, itemsView.CurrentItemIndex, "No current item before keyboard focus");

                    if (ItemsViewTestHooks.ArePrivateHooksAvailable)
                    {
                        ItemsViewTestHooks.KeyboardNavigationReferenceOffsetChanged += referenceChangedHandler;
                        isReferenceHandlerAttached = true;
                    }

                    // The keyboard navigation reference (the point Up/Down/PageUp/PageDown keys rail on) has no public API; the
                    // ItemsViewTestHooks offset and change event are the only in-process observation points for it.

                    Log.Comment("None mode: keyboard focus on item 0 makes it the current item and establishes the keyboard navigation reference.");
                    ItemContainer itemContainer0 = GetItemContainer(itemsView, 0);
                    Verify.IsTrue(itemContainer0.Focus(FocusState.Keyboard), "Keyboard focus on ItemContainer 0 succeeds");
                    Verify.AreEqual(0, itemsView.CurrentItemIndex, "Item 0 is the current item");
                    VerifySelectedIndexes(itemsView, itemCount, new int[0], "None mode, after focusing item 0");
                    // ItemsView raises KeyboardNavigationReferenceOffsetChanged only in Debug (DBG) builds of the product.
                    if (PlatformConfiguration.IsDebugBuildConfiguration())
                    {
                        Verify.IsGreaterThanOrEqual(referenceChangedCount, 1, "KeyboardNavigationReferenceOffsetChanged is raised when the reference is established");
                        Verify.AreSame(itemsView, referenceChangedSender, "KeyboardNavigationReferenceOffsetChanged sender is the ItemsView");
                    }
                    VerifyKeyboardNavigationReference(
                        itemsView,
                        offset => VerifyPointsAreClose(GetElementCenterInItemsRepeater(itemsView, itemContainer0), offset, "Reference offset is the center of ItemContainer 0"),
                        "Reference offset is the center of ItemContainer 0");

                    Log.Comment("None mode: moving keyboard focus to item 3 changes the current item but selects nothing.");
                    Verify.IsTrue(GetItemContainer(itemsView, 3).Focus(FocusState.Keyboard), "Keyboard focus on ItemContainer 3 succeeds");
                    Verify.AreEqual(3, itemsView.CurrentItemIndex, "Item 3 is the current item");
                    VerifySelectedIndexes(itemsView, itemCount, new int[0], "None mode, after focusing item 3");

                    Log.Comment("Single mode: selection follows keyboard focus.");
                    itemsView.SelectionMode = ItemsViewSelectionMode.Single;
                    Verify.IsTrue(GetItemContainer(itemsView, 4).Focus(FocusState.Keyboard), "Keyboard focus on ItemContainer 4 succeeds");
                    Verify.AreEqual(4, itemsView.CurrentItemIndex, "Item 4 is the current item");
                    VerifySelectedIndexes(itemsView, itemCount, new[] { 4 }, "Single mode, after focusing item 4");
                    Verify.AreEqual("Item 4", itemsView.SelectedItem as string, "SelectedItem is item 4");

#if MUX_PRERELEASE
                    Log.Comment("Single mode: an item that users cannot select gets focus but no selection.");
                    ItemContainer itemContainer5 = GetItemContainer(itemsView, 5);
                    itemContainer5.CanUserSelect = ItemContainerUserSelectMode.UserCannotSelect;
                    Verify.IsTrue(itemContainer5.Focus(FocusState.Keyboard), "Keyboard focus on ItemContainer 5 succeeds");
                    Verify.AreEqual(5, itemsView.CurrentItemIndex, "Item 5 is the current item");
                    Verify.IsFalse(itemContainer5.IsSelected, "ItemContainer 5 with UserCannotSelect is not selected by keyboard focus");
                    VerifySelectedIndexes(itemsView, itemCount, new int[0], "Single mode, after focusing the unselectable item 5");
                    Verify.IsNull(itemsView.SelectedItem, "SelectedItem is null after focusing the unselectable item 5");
#endif

                    Log.Comment("Multiple mode: keyboard focus does not change the selection.");
                    itemsView.SelectionMode = ItemsViewSelectionMode.Multiple;
                    itemsView.DeselectAll();
                    itemsView.Select(0);
                    Verify.IsTrue(GetItemContainer(itemsView, 6).Focus(FocusState.Keyboard), "Keyboard focus on ItemContainer 6 succeeds");
                    Verify.AreEqual(6, itemsView.CurrentItemIndex, "Item 6 is the current item");
                    VerifySelectedIndexes(itemsView, itemCount, new[] { 0 }, "Multiple mode, after focusing item 6");

                    Log.Comment("Extended mode: keyboard focus replaces the selection with the focused item.");
                    itemsView.SelectionMode = ItemsViewSelectionMode.Extended;
                    Verify.IsTrue(GetItemContainer(itemsView, 7).Focus(FocusState.Keyboard), "Keyboard focus on ItemContainer 7 succeeds");
                    Verify.AreEqual(7, itemsView.CurrentItemIndex, "Item 7 is the current item");
                    VerifySelectedIndexes(itemsView, itemCount, new[] { 7 }, "Extended mode, after focusing item 7");

                    if (isReferenceHandlerAttached)
                    {
                        ItemsViewTestHooks.KeyboardNavigationReferenceOffsetChanged -= referenceChangedHandler;
                        isReferenceHandlerAttached = false;
                    }
                    referenceChangedCount = 0;

                    Log.Comment("Adding an item resets the keyboard navigation reference to the current item on the next layout.");
                    items.Add("Item " + itemCount);
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    VerifyKeyboardNavigationReference(
                        itemsView,
                        offset => VerifyPointsAreClose(GetElementCenterInItemsRepeater(itemsView, GetItemContainer(itemsView, 7)), offset, "Reference offset is reset to the center of the current item 7"),
                        "Reference offset is reset to the center of the current item 7");
                    Verify.AreEqual(0, referenceChangedCount, "A removed KeyboardNavigationReferenceOffsetChanged handler is not invoked");
                    Verify.AreEqual(7, itemsView.CurrentItemIndex, "Item 7 is still the current item");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    if (isReferenceHandlerAttached)
                    {
                        ItemsViewTestHooks.KeyboardNavigationReferenceOffsetChanged -= referenceChangedHandler;
                    }
                    Content = null;
                });
                IdleSynchronizer.Wait();
            }
        }

        [TestMethod]
        [TestProperty("Description", "Moves keyboard focus into the ItemsRepeater while the current item is scrolled off and unrealized, and verifies focus is redirected to the realized current item.")]
        public void VerifyKeyboardFocusIntoRepeaterRedirectsToUnrealizedCurrentItem()
        {
            const int itemCount = 200;
            ItemsView itemsView = null;
            ScrollView scrollView = null;
            Button outsideButton = null;
            ObservableCollection<string> items = null;
            var scrollCompletedEvent = new AutoResetEvent(false);
            TypedEventHandler<ScrollView, ScrollingScrollCompletedEventArgs> scrollCompletedHandler = (sender, args) => scrollCompletedEvent.Set();
            StackPanel root = null;

            RunOnUIThread.Execute(() =>
            {
                items = new ObservableCollection<string>(CreateStringItems(itemCount));
                itemsView = CreateItemsView(items, ItemsViewSelectionMode.Single);
                outsideButton = new Button() { Content = "Outside", Height = 32 };
                root = new StackPanel();
                root.Children.Add(outsideButton);
                root.Children.Add(itemsView);
            });

            LoadContent(root, itemsView);

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    scrollView = ItemsViewTestHooks.GetScrollViewPart(itemsView);
                    Verify.IsNotNull(scrollView, "ScrollView part exists");
                    scrollView.ScrollCompleted += scrollCompletedHandler;

                    Verify.IsTrue(GetItemContainer(itemsView, 0).Focus(FocusState.Keyboard), "Keyboard focus on ItemContainer 0 succeeds");
                    Verify.AreEqual(0, itemsView.CurrentItemIndex, "Item 0 is the current item");
                    VerifyKeyboardNavigationReference(
                        itemsView,
                        offset => Verify.AreNotEqual(-1.0, (double)offset.Y, "The keyboard navigation reference is established for item 0"),
                        "The keyboard navigation reference is established for item 0");

                    Verify.IsTrue(outsideButton.Focus(FocusState.Keyboard), "Keyboard focus moves to the Button outside the ItemsView");
                    Verify.AreEqual(0, itemsView.CurrentItemIndex, "Item 0 remains the current item after focus leaves the ItemsView");

                    scrollCompletedEvent.Reset();
                    itemsView.StartBringItemIntoView(itemCount - 1, new BringIntoViewOptions() { AnimationDesired = false });
                });

                WaitForEvent("Waiting for ScrollView.ScrollCompleted after bringing the last item into view", scrollCompletedEvent);
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsNull(GetItemsRepeater(itemsView).TryGetElement(0), "Item 0 is unrealized after scrolling to the end");
                    Verify.IsGreaterThan(scrollView.VerticalOffset, 0.0, "The ScrollView is scrolled away from the top");

                    Log.Comment("Adding an item triggers a keyboard navigation reference update while the current item is unrealized.");
                    // The keyboard navigation reference has no public API; ItemsViewTestHooks.GetKeyboardNavigationReferenceOffset is the only
                    // observation point for its reset. The behavioral consequence (focus redirection and scroll back) is asserted below.
                    items.Add("Item " + itemCount);
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    VerifyKeyboardNavigationReference(
                        itemsView,
                        offset =>
                        {
                            Verify.AreEqual(-1.0, (double)offset.X, "The keyboard navigation reference is cleared while the current item is unrealized (X)");
                            Verify.AreEqual(-1.0, (double)offset.Y, "The keyboard navigation reference is cleared while the current item is unrealized (Y)");
                        },
                        "The keyboard navigation reference is cleared while the current item is unrealized");
                    Verify.AreEqual(0, itemsView.CurrentItemIndex, "Item 0 remains the current item");

                    int visibleIndex = -1;
                    Verify.IsTrue(itemsView.TryGetItemIndex(0.5, 0.5, out visibleIndex), "A visible item exists");
                    ItemContainer visibleItemContainer = GetItemContainer(itemsView, visibleIndex);
                    Verify.IsTrue(visibleIndex > 100, "The visible item is far from item 0: " + visibleIndex);

                    scrollCompletedEvent.Reset();
                    visibleItemContainer.Focus(FocusState.Keyboard);

                    var focusedItemContainer = FocusManager.GetFocusedElement(itemsView.XamlRoot) as ItemContainer;
                    Verify.IsNotNull(focusedItemContainer, "An ItemContainer has keyboard focus");
                    Verify.AreEqual(0, GetItemsRepeater(itemsView).GetElementIndex(focusedItemContainer), "Focus entering the ItemsRepeater is redirected to the current item 0");
                    Verify.AreNotSame(visibleItemContainer, focusedItemContainer, "The originally targeted ItemContainer does not keep the focus");
                    Verify.AreEqual(0, itemsView.CurrentItemIndex, "Item 0 remains the current item");
                });

                WaitForEvent("Waiting for ScrollView.ScrollCompleted after the current item is brought into view", scrollCompletedEvent);
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsNotNull(GetItemsRepeater(itemsView).TryGetElement(0), "Item 0 is realized");
                    Verify.IsLessThanOrEqual(scrollView.VerticalOffset, 0.5, "The ScrollView is scrolled back to the top to show item 0");
                    int topIndex = -1;
                    Verify.IsTrue(itemsView.TryGetItemIndex(0.0, 0.0, out topIndex), "A top-left item exists");
                    Verify.AreEqual(0, topIndex, "Item 0 is the top-left item in the viewport");
                    VerifySelectedIndexes(itemsView, items.Count, new int[0], "Focus moving into the ItemsRepeater does not select the redirected item");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    if (scrollView != null)
                    {
                        scrollView.ScrollCompleted -= scrollCompletedHandler;
                    }
                    Content = null;
                });
                IdleSynchronizer.Wait();
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies StartBringItemIntoView argument validation (null ItemsSource, out-of-range index) and bringing an item into view without BringIntoViewOptions.")]
        public void VerifyStartBringItemIntoViewValidationAndNullOptions()
        {
            const int itemCount = 100;
            const int targetIndex = 30;
            ItemsView itemsView = null;
            ScrollView scrollView = null;
            int bringingIntoViewCount = 0;
            var scrollCompletedEvent = new AutoResetEvent(false);
            TypedEventHandler<ScrollView, ScrollingBringingIntoViewEventArgs> bringingIntoViewHandler = (sender, args) => bringingIntoViewCount++;
            TypedEventHandler<ScrollView, ScrollingScrollCompletedEventArgs> scrollCompletedHandler = (sender, args) => scrollCompletedEvent.Set();

            RunOnUIThread.Execute(() =>
            {
                itemsView = CreateItemsView(null, ItemsViewSelectionMode.Single);
            });

            LoadContent(itemsView, itemsView);

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    scrollView = ItemsViewTestHooks.GetScrollViewPart(itemsView);
                    Verify.IsNotNull(scrollView, "ScrollView part exists");
                    scrollView.BringingIntoView += bringingIntoViewHandler;
                    scrollView.ScrollCompleted += scrollCompletedHandler;

                    Log.Comment("StartBringItemIntoView without an ItemsSource throws InvalidOperation.");
                    Verify.IsNull(itemsView.ItemsSource, "Precondition: ItemsSource is null");
                    VerifyThrowsHResult(() => itemsView.StartBringItemIntoView(0, null), E_INVALID_OPERATION, "StartBringItemIntoView(0) with a null ItemsSource");

                    itemsView.ItemsSource = CreateStringItems(itemCount);
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("StartBringItemIntoView with an out-of-range index throws E_BOUNDS and does not scroll.");
                    VerifyThrowsHResult(() => itemsView.StartBringItemIntoView(-1, null), E_BOUNDS, "StartBringItemIntoView(-1)");
                    VerifyThrowsHResult(() => itemsView.StartBringItemIntoView(itemCount, null), E_BOUNDS, "StartBringItemIntoView(Count)");
                    Verify.AreEqual(0.0, scrollView.VerticalOffset, "Rejected requests do not scroll");
                    Verify.AreEqual(0, bringingIntoViewCount, "Rejected requests raise no BringingIntoView event");

                    Log.Comment("StartBringItemIntoView with null BringIntoViewOptions scrolls the target item into view.");
                    scrollCompletedEvent.Reset();
                    itemsView.StartBringItemIntoView(targetIndex, null);
                });

                WaitForEvent("Waiting for ScrollView.ScrollCompleted", scrollCompletedEvent);
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsGreaterThanOrEqual(bringingIntoViewCount, 1, "BringingIntoView is raised for the accepted request");
                    Verify.IsGreaterThan(scrollView.VerticalOffset, 0.0, "The ScrollView scrolled down to reach the target item");

                    ItemContainer target = GetItemContainer(itemsView, targetIndex);
                    Point targetTopLeft = target.TransformToVisual(scrollView).TransformPoint(new Point(0, 0));
                    double targetBottom = targetTopLeft.Y + target.ActualHeight;
                    Log.Comment($"Target top={targetTopLeft.Y}, bottom={targetBottom}, viewport height={scrollView.ViewportHeight}");
                    Verify.IsGreaterThanOrEqual(targetTopLeft.Y, -0.5, "The target item top edge is inside the viewport");
                    Verify.IsLessThanOrEqual(targetBottom, scrollView.ViewportHeight + 0.5, "The target item bottom edge is inside the viewport");
                    // Without alignment ratios the item coming from below is brought into view with a minimal scroll,
                    // which places its far edge at the viewport's far edge.
                    Verify.IsGreaterThanOrEqual(targetBottom, scrollView.ViewportHeight - 0.5, "A minimal scroll aligns the target item bottom with the viewport bottom");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    if (scrollView != null)
                    {
                        scrollView.BringingIntoView -= bringingIntoViewHandler;
                        scrollView.ScrollCompleted -= scrollCompletedHandler;
                    }
                    Content = null;
                });
                IdleSynchronizer.Wait();
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies repeated distant forward and backward StartBringItemIntoView calls in an ItemsView with UniformGridLayout align the target row/column at the viewport edge without drifting extent or scrolling to the wrong index across vertical, horizontal, justified, and bounded-column layouts.")]
        public void VerifyStartBringItemIntoViewWithUniformGridLayoutDistantJumps()
        {
            void RunScenario(
                string label,
                int itemCount,
                Orientation orientation,
                UniformGridLayoutItemsStretch stretch,
                UniformGridLayoutItemsJustification justification,
                int maxRowsOrColumns,
                Thickness padding,
                int[] jumps,
                double viewWidth = 1134,
                double itemSize = 160,
                double minColumnSpacing = 2.0,
                double minRowSpacing = 2.0)
            {
                ItemsView itemsView = null;
                ScrollView scrollView = null;
                ItemsRepeater repeater = null;
                double baselineExtent = 0.0;
                int itemsPerLine = 0;
                int pendingCorrelationId = -1;
                using var scrollCompletedEvent = new AutoResetEvent(false);

                TypedEventHandler<ScrollView, ScrollingBringingIntoViewEventArgs> bringingIntoViewHandler = (sender, args) =>
                {
                    pendingCorrelationId = args.CorrelationId;
                };
                TypedEventHandler<ScrollView, ScrollingScrollCompletedEventArgs> scrollCompletedHandler = (sender, args) =>
                {
                    if (pendingCorrelationId != -1 && args.CorrelationId == pendingCorrelationId)
                    {
                        scrollCompletedEvent.Set();
                    }
                };

                RunOnUIThread.Execute(() =>
                {
                    var layout = new UniformGridLayout()
                    {
                        Orientation = orientation,
                        ItemsStretch = stretch,
                        ItemsJustification = justification,
                        MinColumnSpacing = minColumnSpacing,
                        MinRowSpacing = minRowSpacing,
                        MinItemWidth = itemSize,
                        MinItemHeight = itemSize,
                    };
                    if (maxRowsOrColumns > 0)
                    {
                        layout.MaximumRowsOrColumns = maxRowsOrColumns;
                    }

                    itemsView = new ItemsView()
                    {
                        Width = viewWidth,
                        Height = 600,
                        SelectionMode = ItemsViewSelectionMode.None,
                        Padding = padding,
                        Layout = layout,
                        ItemTemplate = (DataTemplate)XamlReader.Load(
                            "<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>" +
                            "  <ItemContainer>" +
                            "    <TextBlock Text='{Binding}' HorizontalAlignment='Center' VerticalAlignment='Center'/>" +
                            "  </ItemContainer>" +
                            "</DataTemplate>"),
                        ItemsSource = CreateStringItems(itemCount),
                    };
                });

                LoadContent(itemsView, itemsView);

                try
                {
                    // UniformGridLayout.Orientation is the line-filling axis, opposite to the scroll axis.
                    bool isVerticalScroll = (orientation == Orientation.Horizontal);
                    if (!isVerticalScroll)
                    {
                        RunOnUIThread.Execute(() =>
                        {
                            scrollView = ItemsViewTestHooks.GetScrollViewPart(itemsView);
                            Verify.IsNotNull(scrollView, $"{label}: ScrollView part exists");
                            if (scrollView == null)
                            {
                                return;
                            }
                            scrollView.ContentOrientation = ScrollingContentOrientation.Horizontal;
                        });
                        IdleSynchronizer.Wait();
                    }

                    RunOnUIThread.Execute(() =>
                    {
                        scrollView = ItemsViewTestHooks.GetScrollViewPart(itemsView);
                        Verify.IsNotNull(scrollView, $"{label}: ScrollView part exists");
                        if (scrollView == null)
                        {
                            return;
                        }
                        scrollView.BringingIntoView += bringingIntoViewHandler;
                        scrollView.ScrollCompleted += scrollCompletedHandler;
                        baselineExtent = isVerticalScroll ? scrollView.ExtentHeight : scrollView.ExtentWidth;
                        Verify.IsGreaterThan(baselineExtent, 10000.0, $"{label}: Baseline extent spans collection");

                        // Derive itemsPerLine from realized line-0 geometry instead of hardcoding a column count.
                        repeater = GetItemsRepeater(itemsView);
                        Verify.IsNotNull(repeater, $"{label}: ItemsRepeater part exists");
                        if (repeater == null)
                        {
                            return;
                        }
                        var firstElem = (FrameworkElement)repeater.TryGetElement(0);
                        Verify.IsNotNull(firstElem, $"{label}: item 0 is realized");
                        if (firstElem == null)
                        {
                            return;
                        }
                        Point p0 = firstElem.TransformToVisual(scrollView).TransformPoint(new Point(0, 0));
                        itemsPerLine = 1;
                        for (int i = 1; i < 32; i++)
                        {
                            var elem = repeater.TryGetElement(i) as FrameworkElement;
                            if (elem == null)
                            {
                                break;
                            }
                            Point pi = elem.TransformToVisual(scrollView).TransformPoint(new Point(0, 0));
                            double majorDelta = isVerticalScroll ? Math.Abs(pi.Y - p0.Y) : Math.Abs(pi.X - p0.X);
                            if (majorDelta > 1.0)
                            {
                                break;
                            }
                            itemsPerLine++;
                        }
                        Verify.IsGreaterThanOrEqual(itemsPerLine, 2, $"{label}: derived itemsPerLine={itemsPerLine}");
                    });

                    if (itemsPerLine == 0)
                    {
                        // A missing prerequisite was reported above.
                        return;
                    }

                    foreach (int targetIndex in jumps)
                    {
                        RunOnUIThread.Execute(() =>
                        {
                            pendingCorrelationId = -1;
                            scrollCompletedEvent.Reset();
                            var options = isVerticalScroll
                                ? new BringIntoViewOptions() { VerticalAlignmentRatio = 0.0 }
                                : new BringIntoViewOptions() { HorizontalAlignmentRatio = 0.0 };
                            itemsView.StartBringItemIntoView(targetIndex, options);
                        });

                        WaitForEvent($"{label}: Waiting for ScrollView.ScrollCompleted on jump to {targetIndex}", scrollCompletedEvent);
                        IdleSynchronizer.Wait();

                        RunOnUIThread.Execute(() =>
                        {
                            double minorStartRatio = (justification == UniformGridLayoutItemsJustification.Start) ? 0.0 : 0.5;
                            double minorEndRatio = (justification == UniformGridLayoutItemsJustification.Start) ? 1.0 : 0.5;
                            double hFirst = isVerticalScroll ? minorStartRatio : 0.0;
                            double vFirst = isVerticalScroll ? 0.0 : minorStartRatio;
                            double hLast = isVerticalScroll ? minorEndRatio : 1.0;
                            double vLast = isVerticalScroll ? 1.0 : minorEndRatio;

                            int firstVisible = -1;
                            int lastVisible = -1;
                            Verify.IsTrue(itemsView.TryGetItemIndex(hFirst, vFirst, out firstVisible), $"{label}: TryGetItemIndex(start) after jump to {targetIndex}");
                            Verify.IsTrue(itemsView.TryGetItemIndex(hLast, vLast, out lastVisible), $"{label}: TryGetItemIndex(end) after jump to {targetIndex}");
                            double currentExtent = isVerticalScroll ? scrollView.ExtentHeight : scrollView.ExtentWidth;
                            Log.Comment($"{label} target={targetIndex}: itemsPerLine={itemsPerLine}, first={firstVisible}, last={lastVisible}, extent={currentExtent:F2}");

                            Verify.IsLessThanOrEqual(Math.Abs(currentExtent - baselineExtent), 1.0, $"{label}: extent stays constant on jump to {targetIndex}");

                            var targetElem = repeater.TryGetElement(targetIndex) as FrameworkElement;
                            Verify.IsNotNull(targetElem, $"{label}: target {targetIndex} container is realized");
                            if (targetElem == null)
                            {
                                return;
                            }
                            Point targetPos = targetElem.TransformToVisual(scrollView).TransformPoint(new Point(0, 0));

                            int expectedLineStart = (targetIndex / itemsPerLine) * itemsPerLine;
                            var lineStartElem = repeater.TryGetElement(expectedLineStart) as FrameworkElement;
                            Verify.IsNotNull(lineStartElem, $"{label}: line start {expectedLineStart} is realized");
                            if (lineStartElem == null)
                            {
                                return;
                            }
                            Point lineStartPos = lineStartElem.TransformToVisual(scrollView).TransformPoint(new Point(0, 0));

                            // Target and its line-start element must share the exact same major coordinate (same row/column),
                            // and a non-zero column index must sit strictly past its line-start element on the minor axis.
                            double sameLineMajorDelta = isVerticalScroll
                                ? Math.Abs(targetPos.Y - lineStartPos.Y)
                                : Math.Abs(targetPos.X - lineStartPos.X);
                            Verify.IsLessThanOrEqual(sameLineMajorDelta, 1.0, $"{label}: target {targetIndex} shares major line with {expectedLineStart}");

                            int columnIndex = targetIndex - expectedLineStart;
                            double minorDelta = isVerticalScroll
                                ? targetPos.X - lineStartPos.X
                                : targetPos.Y - lineStartPos.Y;
                            if (columnIndex == 0)
                            {
                                Verify.IsLessThanOrEqual(Math.Abs(minorDelta), 1.0, $"{label}: column-0 target aligns with line start");
                            }
                            else
                            {
                                Verify.IsGreaterThan(minorDelta, 0.0, $"{label}: mid-line target {targetIndex} (col {columnIndex}) is past line start");
                            }

                            // For unclamped jumps, the requested line sits at the start edge of the viewport.
                            if (targetIndex < itemCount - itemsPerLine * 6)
                            {
                                if (justification == UniformGridLayoutItemsJustification.Start)
                                {
                                    Verify.IsGreaterThanOrEqual(targetIndex, firstVisible, $"{label}: target {targetIndex} >= first {firstVisible}");
                                    Verify.IsLessThanOrEqual(targetIndex, lastVisible, $"{label}: target {targetIndex} <= last {lastVisible}");
                                    Verify.AreEqual(expectedLineStart, firstVisible, $"{label}: first visible matches line start for {targetIndex}");
                                }
                                else
                                {
                                    Verify.IsGreaterThanOrEqual(firstVisible, expectedLineStart, $"{label}: top-center item is on target line");
                                    Verify.IsLessThan(firstVisible, expectedLineStart + itemsPerLine, $"{label}: top-center item is on target line");
                                }
                                double targetMajorEdge = isVerticalScroll ? targetPos.Y : targetPos.X;
                                Verify.IsLessThanOrEqual(Math.Abs(targetMajorEdge), 1.5, $"{label}: target {targetIndex} aligned to viewport start edge (actual={targetMajorEdge:F2})");
                            }
                            else
                            {
                                double targetMajorEdge = isVerticalScroll ? targetPos.Y : targetPos.X;
                                double viewportMajor = isVerticalScroll ? scrollView.ViewportHeight : scrollView.ViewportWidth;
                                Verify.IsGreaterThanOrEqual(targetMajorEdge, -1.5, $"{label}: clamped target inside viewport start");
                                Verify.IsLessThanOrEqual(targetMajorEdge, viewportMajor, $"{label}: clamped target inside viewport end");
                            }
                        });
                    }
                }
                finally
                {
                    RunOnUIThread.Execute(() =>
                    {
                        if (scrollView != null)
                        {
                            scrollView.BringingIntoView -= bringingIntoViewHandler;
                            scrollView.ScrollCompleted -= scrollCompletedHandler;
                        }
                        Content = null;
                    });
                    IdleSynchronizer.Wait();
                }
            }

            RunScenario(
                "Vertical_Uniform_Start", 20000, Orientation.Horizontal,
                UniformGridLayoutItemsStretch.Uniform, UniformGridLayoutItemsJustification.Start,
                0, new Thickness(0, 2, 0, 2), new[] { 5000, 18000, 2500, 19999, 0 });
            RunScenario(
                "Vertical_Max5_Center", 5000, Orientation.Horizontal,
                UniformGridLayoutItemsStretch.None, UniformGridLayoutItemsJustification.Center,
                5, new Thickness(0, 4, 0, 4), new[] { 1003, 3997, 502 });
            RunScenario(
                "Horizontal_Uniform_Start", 5000, Orientation.Vertical,
                UniformGridLayoutItemsStretch.None, UniformGridLayoutItemsJustification.Start,
                0, new Thickness(2, 0, 2, 0), new[] { 1003, 3997, 502 });
            RunScenario(
                "Vertical_Max5_Narrow300", 3000, Orientation.Horizontal,
                UniformGridLayoutItemsStretch.None, UniformGridLayoutItemsJustification.Start,
                5, new Thickness(0), new[] { 1000, 2002, 500 },
                viewWidth: 300, itemSize: 100, minColumnSpacing: 0.0, minRowSpacing: 0.0);
            RunScenario(
                "Vertical_FractionalSpacing_None", 20000, Orientation.Horizontal,
                UniformGridLayoutItemsStretch.None, UniformGridLayoutItemsJustification.Start,
                0, new Thickness(0), new[] { 5000, 18000, 2500 },
                viewWidth: 1134, itemSize: 160, minColumnSpacing: 0.2, minRowSpacing: 2.0);
        }

        [TestMethod]
        [TestProperty("Description", "Changes the item size, ItemsStretch and MaximumRowsOrColumns of a scrolled ItemsView with a UniformGridLayout one after the other, and verifies after each change that the items fill the viewport, sit in the column given by their index, are aligned in rows and do not overlap.")]
        public void VerifyUniformGridLayoutPlacementAfterLayoutPropertyChanges()
        {
            // All sizes are multiples of 4 DIPs, so they are whole pixels at 100%, 125% and 150% scale.
            const double lineSize = 40.0;
            const double spacing = 4.0;

            // steps[0] is the initial configuration. An anchorIndex of -1 turns scroll anchoring off, which makes the layout use its
            // first realized item as the anchor.
            void RunScenario(
                string label,
                ScrollingContentOrientation contentOrientation,
                Size viewSize,
                UniformGridLayoutItemsJustification justification,
                double scrollOffset,
                int anchorIndex,
                params (string Name, Action<UniformGridLayout> Apply, int ItemsPerLine, double ItemSize)[] steps)
            {
                bool isVerticalScroll = contentOrientation != ScrollingContentOrientation.Horizontal;
                UniformGridLayout layout = null;
                ItemsView itemsView = null;
                ScrollView scrollView = null;
                ItemsRepeater repeater = null;
                using var scrollCompletedEvent = new AutoResetEvent(false);

                TypedEventHandler<ScrollView, ScrollingScrollCompletedEventArgs> scrollCompletedHandler = (sender, args) => scrollCompletedEvent.Set();
                TypedEventHandler<ScrollView, ScrollingAnchorRequestedEventArgs> anchorRequestedHandler = (sender, args) => args.AnchorElement = repeater.TryGetElement(anchorIndex);

                void VerifyPlacement(string context, int itemsPerLine, double itemSize)
                {
                    double viewportStart = isVerticalScroll ? scrollView.VerticalOffset : scrollView.HorizontalOffset;
                    double viewportEnd = viewportStart + (isVerticalScroll ? scrollView.ViewportHeight : scrollView.ViewportWidth);
                    double unusedSpace = (isVerticalScroll ? viewSize.Width : viewSize.Height) - (itemsPerLine * (itemSize + spacing) - spacing);
                    double lineStart = justification == UniformGridLayoutItemsJustification.Center ? unusedSpace / 2.0 : 0.0;
                    var problems = new List<string>();

                    bool IsLineRealized(int line) => Enumerable.Range(line * itemsPerLine, itemsPerLine).All(index => repeater.TryGetElement(index) != null);

                    int firstLine = (int)((viewportStart + 1.0) / (lineSize + spacing));
                    int lastLine = (int)((viewportEnd - 1.0) / (lineSize + spacing));
                    for (int line = firstLine; line <= lastLine; line++)
                    {
                        if (!IsLineRealized(line))
                        {
                            problems.Add($"line {line} is in the viewport but not fully realized");
                        }
                    }

                    if (problems.Count == 0)
                    {
                        // Include the lines realized outside the viewport. The layout also keeps an item beyond each end of the
                        // realization window, those are not part of a complete line.
                        while (IsLineRealized(firstLine - 1))
                        {
                            firstLine--;
                        }
                        while (IsLineRealized(lastLine + 1))
                        {
                            lastLine++;
                        }

                        var slots = new List<Rect>();
                        for (int index = firstLine * itemsPerLine; index < (lastLine + 1) * itemsPerLine; index++)
                        {
                            Rect slot = LayoutInformation.GetLayoutSlot((FrameworkElement)repeater.TryGetElement(index));
                            if (!isVerticalScroll)
                            {
                                slot = new Rect(slot.Y, slot.X, slot.Height, slot.Width);
                            }

                            double expectedX = lineStart + (index % itemsPerLine) * (itemSize + spacing);
                            double expectedY = (index / itemsPerLine) * (lineSize + spacing);
                            if (Math.Abs(slot.X - expectedX) > 1.0 || Math.Abs(slot.Y - expectedY) > 1.0 || Math.Abs(slot.Width - itemSize) > 1.0)
                            {
                                problems.Add($"item {index} is at ({slot.X}, {slot.Y}) with size {slot.Width}, expected ({expectedX}, {expectedY}) with size {itemSize}");
                            }
                            if (slots.Any(other =>
                                Math.Min(slot.Right, other.Right) - Math.Max(slot.Left, other.Left) > 1.0 &&
                                Math.Min(slot.Bottom, other.Bottom) - Math.Max(slot.Top, other.Top) > 1.0))
                            {
                                problems.Add($"item {index} overlaps an item before it");
                            }
                            slots.Add(slot);
                        }
                    }

                    Log.Comment($"{context}: lines {firstLine} to {lastLine} of {itemsPerLine} items, viewport {viewportStart} to {viewportEnd}");
                    foreach (string problem in problems.Take(10))
                    {
                        Log.Comment($"{context}: {problem}");
                    }
                    Verify.AreEqual(0, problems.Count, $"{context}: the viewport is filled and each item sits in the cell given by its index");
                }

                RunOnUIThread.Execute(() =>
                {
                    layout = new UniformGridLayout()
                    {
                        Orientation = isVerticalScroll ? Orientation.Horizontal : Orientation.Vertical,
                        ItemsJustification = justification,
                        MinItemWidth = lineSize,
                        MinItemHeight = lineSize,
                        MinRowSpacing = spacing,
                        MinColumnSpacing = spacing,
                    };
                    steps[0].Apply(layout);

                    itemsView = new ItemsView()
                    {
                        Width = viewSize.Width,
                        Height = viewSize.Height,
                        SelectionMode = ItemsViewSelectionMode.None,
                        Layout = layout,
                        ItemsSource = CreateStringItems(2000),
                    };
                });

                LoadContent(itemsView, itemsView);

                try
                {
                    RunOnUIThread.Execute(() =>
                    {
                        scrollView = ItemsViewTestHooks.GetScrollViewPart(itemsView);
                        repeater = GetItemsRepeater(itemsView);
                        Verify.IsNotNull(scrollView, $"{label}: ScrollView part exists");
                        Verify.IsNotNull(repeater, $"{label}: ItemsRepeater part exists");
                        if (scrollView == null || repeater == null)
                        {
                            return;
                        }

                        double anchorRatio = anchorIndex == -1 ? double.NaN : 0.0;
                        scrollView.ContentOrientation = contentOrientation;
                        scrollView.HorizontalAnchorRatio = isVerticalScroll ? double.NaN : anchorRatio;
                        scrollView.VerticalAnchorRatio = isVerticalScroll ? anchorRatio : double.NaN;
                        scrollView.ScrollCompleted += scrollCompletedHandler;
                        scrollView.AnchorRequested += anchorRequestedHandler;
                    });

                    if (scrollView == null || repeater == null)
                    {
                        return;
                    }

                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        scrollView.ScrollTo(
                            isVerticalScroll ? 0.0 : scrollOffset,
                            isVerticalScroll ? scrollOffset : 0.0,
                            new ScrollingScrollOptions(ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Ignore));
                    });

                    WaitForEvent($"{label}: Waiting for ScrollView.ScrollCompleted", scrollCompletedEvent);
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        UIElement anchor = scrollView.CurrentAnchor;
                        Verify.AreEqual(anchorIndex, anchor == null ? -1 : repeater.GetElementIndex(anchor), $"{label}: index of the scroll anchor");
                        VerifyPlacement($"{label}, {steps[0].Name}", steps[0].ItemsPerLine, steps[0].ItemSize);
                    });

                    foreach (var step in steps.Skip(1))
                    {
                        RunOnUIThread.Execute(() => step.Apply(layout));
                        IdleSynchronizer.Wait();
                        RunOnUIThread.Execute(() => VerifyPlacement($"{label}, {step.Name}", step.ItemsPerLine, step.ItemSize));
                    }
                }
                finally
                {
                    RunOnUIThread.Execute(() =>
                    {
                        if (scrollView != null)
                        {
                            scrollView.ScrollCompleted -= scrollCompletedHandler;
                            scrollView.AnchorRequested -= anchorRequestedHandler;
                        }
                        Content = null;
                    });
                    IdleSynchronizer.Wait();
                }
            }

            RunScenario(
                "Vertical", ScrollingContentOrientation.Vertical, new Size(480, 400), UniformGridLayoutItemsJustification.Start, 5500.0, 1035,
                ("MinItemWidth 52", layout => layout.MinItemWidth = 52.0, 8, 52.0),
                ("MinItemWidth 68", layout => layout.MinItemWidth = 68.0, 6, 68.0),
                ("ItemsStretch Fill", layout => layout.ItemsStretch = UniformGridLayoutItemsStretch.Fill, 6, 76.0),
                ("MaximumRowsOrColumns 5", layout => layout.MaximumRowsOrColumns = 5, 5, 92.0),
                ("MaximumRowsOrColumns -1", layout => layout.MaximumRowsOrColumns = -1, 6, 76.0),
                ("MinItemWidth 52 with ItemsStretch Fill", layout => layout.MinItemWidth = 52.0, 8, 56.0));

            RunScenario(
                "Vertical_NoScrollAnchor", ScrollingContentOrientation.Vertical, new Size(480, 400), UniformGridLayoutItemsJustification.Center, 540.0, -1,
                ("MinItemWidth 68, ItemsStretch Fill, MaximumRowsOrColumns 5", layout =>
                {
                    layout.MinItemWidth = 68.0;
                    layout.ItemsStretch = UniformGridLayoutItemsStretch.Fill;
                    layout.MaximumRowsOrColumns = 5;
                }, 5, 92.0),
                ("MaximumRowsOrColumns -1", layout => layout.MaximumRowsOrColumns = -1, 6, 76.0),
                ("ItemsStretch None", layout => layout.ItemsStretch = UniformGridLayoutItemsStretch.None, 6, 68.0),
                ("MinItemWidth 64", layout => layout.MinItemWidth = 64.0, 7, 64.0));

            // The width is unconstrained here, only MaximumRowsOrColumns ends the rows.
            RunScenario(
                "TwoAxes", ScrollingContentOrientation.Both, new Size(480, 400), UniformGridLayoutItemsJustification.Start, 8624.0, 1003,
                ("MinItemWidth 40, MaximumRowsOrColumns 5", layout => layout.MaximumRowsOrColumns = 5, 5, 40.0),
                ("MinItemWidth 88", layout => layout.MinItemWidth = 88.0, 5, 88.0),
                ("MaximumRowsOrColumns 4", layout => layout.MaximumRowsOrColumns = 4, 4, 88.0),
                ("MinItemWidth 60", layout => layout.MinItemWidth = 60.0, 4, 60.0));

            RunScenario(
                "Horizontal", ScrollingContentOrientation.Horizontal, new Size(480, 320), UniformGridLayoutItemsJustification.Start, 5588.0, 1049,
                ("MinItemHeight 36", layout => layout.MinItemHeight = 36.0, 8, 36.0),
                ("MinItemHeight 60", layout => layout.MinItemHeight = 60.0, 5, 60.0),
                ("MaximumRowsOrColumns 3", layout => layout.MaximumRowsOrColumns = 3, 3, 60.0),
                ("MinItemHeight 28", layout => layout.MinItemHeight = 28.0, 3, 28.0));
        }

        [TestMethod]
        [TestProperty("Description", "Calls TryGetItemIndex and StartBringItemIntoView on an ItemsView that has no template parts, and TryGetItemIndex on one templated outside the visual tree, and verifies they fail while the same calls succeed on a loaded ItemsView.")]
        public void VerifyItemsViewApisWithoutTemplateParts()
        {
            const int itemCount = 20;
            ItemsView itemsView = null;

            RunOnUIThread.Execute(() =>
            {
                Log.Comment("A never-loaded ItemsView has no template parts and no Layout.");
                var untemplatedItemsView = new ItemsView() { ItemsSource = CreateStringItems(itemCount) };
                Verify.IsNull(untemplatedItemsView.Layout, "Precondition: the never-loaded ItemsView has no Layout");
                Verify.IsNull(ItemsViewTestHooks.GetItemsRepeaterPart(untemplatedItemsView), "Precondition: the never-loaded ItemsView has no ItemsRepeater part");

                int index = 42;
                Verify.IsFalse(untemplatedItemsView.TryGetItemIndex(0.0, 0.0, out index), "TryGetItemIndex returns false without template parts");
                Verify.AreEqual(-1, index, "TryGetItemIndex outputs -1 without template parts");

                VerifyThrowsHResult(() => untemplatedItemsView.StartBringItemIntoView(0, null), E_INVALID_OPERATION, "StartBringItemIntoView without an ItemsRepeater part");

                Log.Comment("An ItemsView templated outside the visual tree has its template parts, but no XamlRoot and no laid-out item.");
                var detachedItemsView = new ItemsView() { ItemsSource = CreateStringItems(itemCount), Template = LoadItemsViewTemplate() };
                Verify.IsTrue(detachedItemsView.ApplyTemplate(), "Precondition: the template is applied outside the visual tree");
                Verify.IsNotNull(ItemsViewTestHooks.GetItemsRepeaterPart(detachedItemsView), "Precondition: the detached ItemsView has an ItemsRepeater part");
                Verify.IsNotNull(detachedItemsView.ScrollView, "Precondition: the detached ItemsView has a ScrollView part");
                Verify.IsNull(detachedItemsView.XamlRoot, "Precondition: the detached ItemsView has no XamlRoot");

                index = 42;
                Verify.IsFalse(detachedItemsView.TryGetItemIndex(0.5, 0.5, out index), "TryGetItemIndex returns false while no item is laid out");
                Verify.AreEqual(-1, index, "TryGetItemIndex outputs -1 while no item is laid out");

                itemsView = CreateItemsView(CreateStringItems(itemCount), ItemsViewSelectionMode.Single);
            });

            LoadContent(itemsView, itemsView);

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("The same calls succeed once the ItemsView is loaded with its template parts.");
                    Verify.IsNotNull(GetItemsRepeater(itemsView), "Precondition: the loaded ItemsView has an ItemsRepeater part");

                    int topLeftIndex = -1;
                    int bottomRightIndex = -1;
                    Verify.IsTrue(itemsView.TryGetItemIndex(0.0, 0.0, out topLeftIndex), "TryGetItemIndex(0, 0) succeeds with template parts");
                    Verify.IsTrue(itemsView.TryGetItemIndex(1.0, 1.0, out bottomRightIndex), "TryGetItemIndex(1, 1) succeeds with template parts");
                    Verify.AreEqual(0, topLeftIndex, "Item 0 is the top-left item");
                    Verify.IsGreaterThan(bottomRightIndex, 0, "The bottom-right item follows item 0");
                    Verify.IsLessThan(bottomRightIndex, itemCount, "The bottom-right item is a valid item index");

                    Log.Comment("StartBringItemIntoView(0) on the loaded ItemsView is accepted; item 0 is already fully in view.");
                    itemsView.StartBringItemIntoView(0, null);
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsNotNull(itemsView.ScrollView, "The loaded ItemsView exposes its ScrollView");
                    Verify.AreEqual(0.0, itemsView.ScrollView.VerticalOffset, "Bringing the already visible item 0 into view does not scroll");
                    int topLeftIndexAfterBringIntoView = -1;
                    Verify.IsTrue(itemsView.TryGetItemIndex(0.0, 0.0, out topLeftIndexAfterBringIntoView), "TryGetItemIndex(0, 0) succeeds after StartBringItemIntoView(0)");
                    Verify.AreEqual(0, topLeftIndexAfterBringIntoView, "Item 0 is still the top-left item after StartBringItemIntoView(0)");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    Content = null;
                });
                IdleSynchronizer.Wait();
            }
        }

        [TestMethod]
        [TestProperty("Description", "Uses custom layouts without an index-based orientation (a complete grid and an off-grid placement) and verifies TryGetItemIndex picks the Euclidean-closest item, and that Layout.InvalidateArrange re-arranges the items.")]
        public void VerifyTryGetItemIndexWithNonIndexBasedLayout()
        {
            // 12 items in a 3-column grid of 80x60 cells, filling a 240x240 viewport exactly.
            const int itemCount = 12;
            const int columnCount = 3;
            const double cellWidth = 80.0;
            const double cellHeight = 60.0;
            ItemsView itemsView = null;
            ArrangeInvalidatingGridLayout layout = null;
            int measureCount = 0;
            int arrangeCount = 0;

            RunOnUIThread.Execute(() =>
            {
                layout = new ArrangeInvalidatingGridLayout();
                layout.MeasureLayoutFunc = (availableSize, context) =>
                {
                    measureCount++;
                    foreach (UIElement child in context.Children)
                    {
                        child.Measure(new Size(cellWidth, cellHeight));
                    }
                    int rowCount = (context.Children.Count + columnCount - 1) / columnCount;
                    return new Size(columnCount * cellWidth, rowCount * cellHeight);
                };
                layout.ArrangeLayoutFunc = (finalSize, context) =>
                {
                    arrangeCount++;
                    for (int childIndex = 0; childIndex < context.Children.Count; childIndex++)
                    {
                        context.Children[childIndex].Arrange(new Rect(
                            (childIndex % columnCount) * cellWidth,
                            (childIndex / columnCount) * cellHeight,
                            cellWidth,
                            cellHeight));
                    }
                    return finalSize;
                };

                Verify.AreEqual(IndexBasedLayoutOrientation.None, layout.IndexBasedLayoutOrientation, "Precondition: the custom layout has no index-based orientation");

                itemsView = CreateItemsView(CreateStringItems(itemCount), ItemsViewSelectionMode.Single);
                itemsView.Layout = layout;
                itemsView.Width = columnCount * cellWidth;
                itemsView.Height = 4 * cellHeight;
            });

            LoadContent(itemsView, itemsView);

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    VerifyAllItemsRealized(itemsView, itemCount);
                    ScrollView scrollView = ItemsViewTestHooks.GetScrollViewPart(itemsView);
                    Verify.AreEqual(0.0, scrollView.VerticalOffset, "Precondition: no vertical scroll");
                    Verify.AreEqual(0.0, scrollView.HorizontalOffset, "Precondition: no horizontal scroll");

                    // Corners use the item edges nearest to each viewport edge.
                    VerifyTryGetItemIndex(itemsView, 0.0, 0.0, 0);
                    VerifyTryGetItemIndex(itemsView, 1.0, 0.0, 2);
                    VerifyTryGetItemIndex(itemsView, 0.0, 1.0, 9);
                    VerifyTryGetItemIndex(itemsView, 1.0, 1.0, 11);
                    // Target (96, 96) with near edges: item 7 at (80, 120) is closest (16^2 + 24^2 = 832).
                    VerifyTryGetItemIndex(itemsView, 0.4, 0.4, 7);
                    // Target (144, 144) with far edges: item 4 spanning (80..160, 60..120) is closest (16^2 + 24^2 = 832).
                    VerifyTryGetItemIndex(itemsView, 0.6, 0.6, 4);

                    Log.Comment("Layout.InvalidateArrange triggers an arrange pass without a measure pass.");
                    int measureCountBefore = measureCount;
                    int arrangeCountBefore = arrangeCount;
                    layout.InvalidateArrangeForTest();
                    itemsView.UpdateLayout();
                    Verify.IsGreaterThan(arrangeCount, arrangeCountBefore, "ArrangeOverride runs again after InvalidateArrange");
                    Verify.AreEqual(measureCountBefore, measureCount, "MeasureOverride does not run again after InvalidateArrange");
                    VerifyTryGetItemIndex(itemsView, 0.6, 0.6, 4);
                });

                // In a complete grid the closest row and closest column can be picked independently, so the next layout places two
                // items off-grid, where only the squared Euclidean distance (h^2 + v^2) designates the closest item.
                const double sparseExtent = 240.0;
                const double sparseItemSize = 20.0;
                var sparseItemOrigins = new[] { new Point(60.0, 110.0), new Point(100.0, 60.0) };
                ItemsView sparseItemsView = null;

                RunOnUIThread.Execute(() =>
                {
                    var sparseLayout = new RepeaterTests.Common.Mocks.MockNonVirtualizingLayout()
                    {
                        MeasureLayoutFunc = (availableSize, context) =>
                        {
                            foreach (UIElement child in context.Children)
                            {
                                child.Measure(new Size(sparseItemSize, sparseItemSize));
                            }
                            return new Size(sparseExtent, sparseExtent);
                        },
                        ArrangeLayoutFunc = (finalSize, context) =>
                        {
                            for (int childIndex = 0; childIndex < context.Children.Count; childIndex++)
                            {
                                Point origin = sparseItemOrigins[childIndex];
                                context.Children[childIndex].Arrange(new Rect(origin.X, origin.Y, sparseItemSize, sparseItemSize));
                            }
                            return finalSize;
                        }
                    };

                    Verify.AreEqual(IndexBasedLayoutOrientation.None, sparseLayout.IndexBasedLayoutOrientation, "Precondition: the sparse layout has no index-based orientation");

                    sparseItemsView = CreateItemsView(CreateStringItems(sparseItemOrigins.Length), ItemsViewSelectionMode.Single);
                    sparseItemsView.Layout = sparseLayout;
                    sparseItemsView.Width = sparseExtent;
                    sparseItemsView.Height = sparseExtent;
                });

                LoadContent(sparseItemsView, sparseItemsView);

                RunOnUIThread.Execute(() =>
                {
                    VerifyAllItemsRealized(sparseItemsView, sparseItemOrigins.Length);
                    ScrollView sparseScrollView = ItemsViewTestHooks.GetScrollViewPart(sparseItemsView);
                    Verify.AreEqual(0.0, sparseScrollView.VerticalOffset, "Precondition: no vertical scroll in the sparse layout");
                    Verify.AreEqual(0.0, sparseScrollView.HorizontalOffset, "Precondition: no horizontal scroll in the sparse layout");
                    Verify.AreEqual(sparseExtent, sparseScrollView.ViewportWidth, "Precondition: the sparse viewport is 240 wide");
                    Verify.AreEqual(sparseExtent, sparseScrollView.ViewportHeight, "Precondition: the sparse viewport is 240 high");

                    for (int itemIndex = 0; itemIndex < sparseItemOrigins.Length; itemIndex++)
                    {
                        ItemContainer itemContainer = GetItemContainer(sparseItemsView, itemIndex);
                        Point topLeft = itemContainer.TransformToVisual(GetItemsRepeater(sparseItemsView)).TransformPoint(new Point(0, 0));
                        VerifyPointsAreClose(sparseItemOrigins[itemIndex], topLeft, $"Precondition: item {itemIndex} is arranged at its off-grid position");
                    }

                    // Target (60, 60) with near edges: item 1 at (100, 60) is at 40^2 + 0^2 = 1600, item 0 at (60, 110) at 0^2 + 50^2 = 2500.
                    VerifyTryGetItemIndex(sparseItemsView, 0.25, 0.25, 1);
                    // Target (60, 120) with near edges: item 0 is at 0^2 + 10^2 = 100, item 1 at 40^2 + 60^2 = 5200.
                    VerifyTryGetItemIndex(sparseItemsView, 0.25, 0.5, 0);
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    Content = null;
                });
                IdleSynchronizer.Wait();
            }
        }

#if MUX_PRERELEASE
        // ItemContainer.CanUserInvoke/CanUserSelect are MUX_INTERNAL (public only in MUX_PRERELEASE builds), so this test only
        // exists in those builds rather than passing without verifying anything.
        [TestMethod]
        [TestProperty("Description", "Toggles ItemsView.IsItemInvokedEnabled after the ItemContainers are realized and verifies CanUserInvoke is updated only for containers using the Auto mode.")]
        public void VerifyIsItemInvokedEnabledUpdatesRealizedItemContainers()
        {
            const int itemCount = 6;
            ItemsView itemsView = null;

            RunOnUIThread.Execute(() =>
            {
                itemsView = CreateItemsView(CreateStringItems(itemCount), ItemsViewSelectionMode.Single);
            });

            LoadContent(itemsView, itemsView);

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    VerifyAllItemsRealized(itemsView, itemCount);
                    Verify.IsFalse(itemsView.IsItemInvokedEnabled, "IsItemInvokedEnabled is false by default");
                    for (int itemIndex = 0; itemIndex < itemCount; itemIndex++)
                    {
                        Verify.AreEqual(ItemContainerUserInvokeMode.Auto | ItemContainerUserInvokeMode.UserCannotInvoke, GetItemContainer(itemsView, itemIndex).CanUserInvoke, $"Initial CanUserInvoke of ItemContainer {itemIndex}");
                    }

                    ItemContainerUserSelectMode canUserSelectBefore = GetItemContainer(itemsView, 0).CanUserSelect;

                    Log.Comment("ItemContainer 2 opts out of the Auto mode.");
                    GetItemContainer(itemsView, 2).CanUserInvoke = ItemContainerUserInvokeMode.UserCanInvoke;

                    itemsView.IsItemInvokedEnabled = true;
                    for (int itemIndex = 0; itemIndex < itemCount; itemIndex++)
                    {
                        ItemContainerUserInvokeMode expected = itemIndex == 2 ?
                            ItemContainerUserInvokeMode.UserCanInvoke :
                            ItemContainerUserInvokeMode.Auto | ItemContainerUserInvokeMode.UserCanInvoke;
                        Verify.AreEqual(expected, GetItemContainer(itemsView, itemIndex).CanUserInvoke, $"CanUserInvoke of ItemContainer {itemIndex} after IsItemInvokedEnabled=true");
                    }

                    Log.Comment("ItemContainer 3 opts out of the Auto mode.");
                    GetItemContainer(itemsView, 3).CanUserInvoke = ItemContainerUserInvokeMode.UserCannotInvoke;

                    itemsView.IsItemInvokedEnabled = false;
                    for (int itemIndex = 0; itemIndex < itemCount; itemIndex++)
                    {
                        ItemContainerUserInvokeMode expected =
                            itemIndex == 2 ? ItemContainerUserInvokeMode.UserCanInvoke :
                            itemIndex == 3 ? ItemContainerUserInvokeMode.UserCannotInvoke :
                            ItemContainerUserInvokeMode.Auto | ItemContainerUserInvokeMode.UserCannotInvoke;
                        Verify.AreEqual(expected, GetItemContainer(itemsView, itemIndex).CanUserInvoke, $"CanUserInvoke of ItemContainer {itemIndex} after IsItemInvokedEnabled=false");
                    }

                    Verify.AreEqual(canUserSelectBefore, GetItemContainer(itemsView, 0).CanUserSelect, "IsItemInvokedEnabled changes leave CanUserSelect unchanged");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    Content = null;
                });
                IdleSynchronizer.Wait();
            }
        }
#endif

        [TestMethod]
        [TestProperty("Description", "Verifies the ItemsView automation peer patterns for every SelectionMode, including ISelectionProvider.IsSelectionRequired.")]
        public void VerifyAutomationPeerPatternsAndSelectionRequired()
        {
            ItemsView itemsView = null;

            RunOnUIThread.Execute(() =>
            {
                itemsView = CreateItemsView(CreateStringItems(5), ItemsViewSelectionMode.Single);
            });

            LoadContent(itemsView, itemsView);

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    AutomationPeer peer = FrameworkElementAutomationPeer.CreatePeerForElement(itemsView);
                    Verify.IsNotNull(peer, "The ItemsView has an automation peer");
                    Verify.IsTrue(peer is ItemsViewAutomationPeer, "The automation peer is an ItemsViewAutomationPeer");
                    Verify.AreEqual(AutomationControlType.List, peer.GetAutomationControlType(), "The ItemsView automation control type is List");

                    foreach (ItemsViewSelectionMode selectionMode in new[] { ItemsViewSelectionMode.Single, ItemsViewSelectionMode.Multiple, ItemsViewSelectionMode.Extended })
                    {
                        itemsView.SelectionMode = selectionMode;
                        var selectionProvider = peer.GetPattern(PatternInterface.Selection) as ISelectionProvider;
                        Verify.IsNotNull(selectionProvider, $"The Selection pattern is supported in {selectionMode} mode");
                        Verify.IsFalse(selectionProvider.IsSelectionRequired, $"IsSelectionRequired is false in {selectionMode} mode");
                        Verify.IsNull(peer.GetPattern(PatternInterface.Invoke), $"The Invoke pattern is not supported in {selectionMode} mode");
                        Verify.IsNull(peer.GetPattern(PatternInterface.Value), $"The Value pattern is not supported in {selectionMode} mode");
                    }

                    itemsView.SelectionMode = ItemsViewSelectionMode.None;
                    Verify.IsNull(peer.GetPattern(PatternInterface.Selection), "The Selection pattern is not supported in None mode");
                    Verify.IsNull(peer.GetPattern(PatternInterface.Invoke), "The Invoke pattern is not supported in None mode");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    Content = null;
                });
                IdleSynchronizer.Wait();
            }
        }

        [TestMethod]
        [TestProperty("Description", "Replaces the template of a loaded ItemsView that uses a custom VerticalScrollController and an empty ItemsSource (no realized items), and verifies the old parts are restored and released and the new parts present the items and selection set afterwards. Replacing the template while items are realized is not covered.")]
        public void VerifyRetemplatingWithEmptyItemsSourceReleasesOldPartsAndRestoresScrollController()
        {
            const int itemCount = 20;
            ItemsView itemsView = null;
            AnnotatedScrollBar annotatedScrollBar = null;
            IScrollController customScrollController = null;
            ObservableCollection<string> emptyItems = null;
            Grid root = null;

            RunOnUIThread.Execute(() =>
            {
                annotatedScrollBar = new AnnotatedScrollBar() { Width = 40, Height = c_itemsViewHeight };
                customScrollController = annotatedScrollBar.ScrollController;
                Verify.IsNotNull(customScrollController, "Precondition: AnnotatedScrollBar exposes a ScrollController");

                // The template is replaced while no item is realized, so this test does not cover retemplating with realized
                // items: replacing the template after items were realized makes the next layout fail with E_INVALIDARG (a known product
                // issue). A non-null but empty ItemsSource lets
                // the test observe that the original ItemsRepeater's ItemsSource is cleared while no item is realized.
                emptyItems = new ObservableCollection<string>();
                itemsView = CreateItemsView(emptyItems, ItemsViewSelectionMode.Single);
                itemsView.VerticalScrollController = customScrollController;

                root = new Grid();
                root.ColumnDefinitions.Add(new ColumnDefinition() { Width = GridLength.Auto });
                root.ColumnDefinitions.Add(new ColumnDefinition() { Width = GridLength.Auto });
                root.Children.Add(itemsView);
                Grid.SetColumn(annotatedScrollBar, 1);
                root.Children.Add(annotatedScrollBar);
            });

            LoadContent(root, itemsView);

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    ScrollView originalScrollView = ItemsViewTestHooks.GetScrollViewPart(itemsView);
                    ItemsRepeater originalItemsRepeater = GetItemsRepeater(itemsView);
                    Verify.IsNotNull(originalScrollView, "Original ScrollView part exists");
                    Verify.IsNotNull(originalItemsRepeater, "Original ItemsRepeater part exists");

                    Log.Comment("A VerticalScrollController set before Loaded is pushed to the inner ScrollPresenter and hides the inner vertical scrollbar.");
                    Verify.AreEqual(ScrollingScrollBarVisibility.Hidden, originalScrollView.VerticalScrollBarVisibility, "The inner vertical scrollbar is hidden while a custom controller is used");
                    Verify.AreEqual(customScrollController, originalScrollView.ScrollPresenter.VerticalScrollController, "The inner ScrollPresenter uses the custom controller");

                    Verify.AreSame(emptyItems, originalItemsRepeater.ItemsSource, "Precondition: the original ItemsRepeater presents the empty ItemsSource");
                    Verify.IsNotNull(originalItemsRepeater.Layout, "Precondition: the original ItemsRepeater has a Layout");
                    Verify.IsNull(originalItemsRepeater.TryGetElement(0), "Precondition: no item is realized");

                    Log.Comment("Replacing the template.");
                    itemsView.Template = LoadItemsViewTemplate();
                    itemsView.UpdateLayout();

                    ScrollView newScrollView = ItemsViewTestHooks.GetScrollViewPart(itemsView);
                    ItemsRepeater newItemsRepeater = GetItemsRepeater(itemsView);
                    Verify.IsNotNull(newScrollView, "New ScrollView part exists");
                    Verify.IsNotNull(newItemsRepeater, "New ItemsRepeater part exists");
                    Verify.AreNotSame(originalScrollView, newScrollView, "The ScrollView part is replaced");
                    Verify.AreNotSame(originalItemsRepeater, newItemsRepeater, "The ItemsRepeater part is replaced");
                    Verify.AreSame(newScrollView, itemsView.ScrollView, "ItemsView.ScrollView returns the new ScrollView part");
                    Verify.AreEqual(customScrollController, itemsView.VerticalScrollController, "ItemsView.VerticalScrollController keeps its value");

                    Log.Comment("The original parts are restored and released.");
                    Verify.AreEqual(ScrollingScrollBarVisibility.Auto, originalScrollView.VerticalScrollBarVisibility, "The original ScrollView vertical scrollbar visibility is restored to its default Auto value");
                    Verify.IsNotNull(originalScrollView.ScrollPresenter.VerticalScrollController, "The original ScrollPresenter gets its own vertical scroll controller back");
                    Verify.AreNotEqual(customScrollController, originalScrollView.ScrollPresenter.VerticalScrollController, "The original ScrollPresenter no longer uses the custom controller");
                    Verify.IsNull(originalItemsRepeater.ItemsSource, "The original ItemsRepeater ItemsSource is cleared");
                    Verify.IsNull(originalItemsRepeater.ItemTemplate, "The original ItemsRepeater ItemTemplate is cleared");
                    Verify.IsNull(originalItemsRepeater.Layout, "The original ItemsRepeater Layout is cleared");

                    Log.Comment("Items and selection set after the template change are presented by the new parts.");
                    itemsView.ItemsSource = CreateStringItems(itemCount);
                    itemsView.UpdateLayout();
                    itemsView.Select(3);

                    ItemContainer newItemContainer3 = newItemsRepeater.TryGetElement(3) as ItemContainer;
                    Verify.IsNotNull(newItemContainer3, "Item 3 is realized as an ItemContainer in the new ItemsRepeater");
                    Verify.IsTrue(newItemContainer3.IsSelected, "The ItemContainer of the selected item 3 is selected");
                    Verify.IsTrue(itemsView.IsSelected(3), "Item 3 is selected");
                    Verify.AreEqual("Item 3", itemsView.SelectedItem as string, "SelectedItem is item 3");
                });

                IdleSynchronizer.Wait();
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    Content = null;
                });
                IdleSynchronizer.Wait();
            }
        }

        [TestMethod]
        [TestProperty("Description", "Removes items from an ObservableCollection while StartBringItemIntoView lays out its target, so the target index becomes out of range: the request fails with E_INVALID_OPERATION, the ScrollView anchor ratios are restored and no scroll starts.")]
        public void VerifyStartBringItemIntoViewFailsWhenItemsAreRemovedDuringItsLayout()
        {
            const int itemCount = 100;
            const int remainingItemCount = 50;
            const int targetIndex = 80;
            ItemsView itemsView = null;
            ItemsRepeater itemsRepeater = null;
            ScrollView scrollView = null;
            ObservableCollection<string> items = null;
            FrameworkElement targetElement = null;
            int removalCount = 0;
            int bringingIntoViewCount = 0;

            // The removal runs from the target's SizeChanged event, raised by the synchronous UpdateLayout performed by
            // StartBringItemIntoView, i.e. outside the ItemsRepeater's own measure/arrange where source changes are rejected.
            SizeChangedEventHandler targetSizeChangedHandler = (sender, args) =>
            {
                if (removalCount == 0)
                {
                    removalCount++;
                    while (items.Count > remainingItemCount)
                    {
                        items.RemoveAt(items.Count - 1);
                    }
                }
            };
            TypedEventHandler<ItemsRepeater, ItemsRepeaterElementPreparedEventArgs> elementPreparedHandler = (sender, args) =>
            {
                if (args.Index == targetIndex && targetElement == null)
                {
                    targetElement = args.Element as FrameworkElement;
                    targetElement.SizeChanged += targetSizeChangedHandler;
                }
            };
            TypedEventHandler<ScrollView, ScrollingBringingIntoViewEventArgs> bringingIntoViewHandler = (sender, args) => bringingIntoViewCount++;

            RunOnUIThread.Execute(() =>
            {
                items = new ObservableCollection<string>(CreateStringItems(itemCount));
                itemsView = CreateItemsView(items, ItemsViewSelectionMode.Single);
            });

            LoadContent(itemsView, itemsView);

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    itemsRepeater = GetItemsRepeater(itemsView);
                    scrollView = ItemsViewTestHooks.GetScrollViewPart(itemsView);
                    Verify.IsNull(itemsRepeater.TryGetElement(targetIndex), "Precondition: the target item is unrealized");
                    double horizontalAnchorRatio = scrollView.HorizontalAnchorRatio;
                    double verticalAnchorRatio = scrollView.VerticalAnchorRatio;

                    itemsRepeater.ElementPrepared += elementPreparedHandler;
                    scrollView.BringingIntoView += bringingIntoViewHandler;

                    VerifyThrowsHResult(() => itemsView.StartBringItemIntoView(targetIndex, null), E_INVALID_OPERATION, "StartBringItemIntoView whose target index is removed during its layout");
                    Verify.IsNotNull(targetElement, "Precondition: the target element was prepared");
                    Verify.AreEqual(1, removalCount, "Precondition: the items were removed during the synchronous layout");
                    Verify.AreEqual(remainingItemCount, items.Count, "Precondition: the target index is now out of range");

                    VerifyDoublesAreEqualOrBothNaN(horizontalAnchorRatio, scrollView.HorizontalAnchorRatio, "HorizontalAnchorRatio is restored after the failed request");
                    VerifyDoublesAreEqualOrBothNaN(verticalAnchorRatio, scrollView.VerticalAnchorRatio, "VerticalAnchorRatio is restored after the failed request");
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(0, bringingIntoViewCount, "The failed request does not bring anything into view");
                    Verify.AreEqual(0.0, scrollView.VerticalOffset, "The failed request does not scroll");
                    Verify.AreEqual(remainingItemCount, itemsRepeater.ItemsSourceView.Count, "The ItemsRepeater sees only the remaining items");
                    VerifyThrowsHResult(() => itemsView.StartBringItemIntoView(remainingItemCount, null), E_BOUNDS, "StartBringItemIntoView for the first removed index");
                    int topIndex = -1;
                    Verify.IsTrue(itemsView.TryGetItemIndex(0.0, 0.0, out topIndex), "Items remain available after the failed request");
                    Verify.AreEqual(0, topIndex, "Item 0 is still the top item");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    if (itemsRepeater != null)
                    {
                        itemsRepeater.ElementPrepared -= elementPreparedHandler;
                    }
                    if (targetElement != null)
                    {
                        targetElement.SizeChanged -= targetSizeChangedHandler;
                    }
                    if (scrollView != null)
                    {
                        scrollView.BringingIntoView -= bringingIntoViewHandler;
                    }
                    Content = null;
                });
                IdleSynchronizer.Wait();
            }
        }

        // Helpers

        private static List<string> CreateStringItems(int count)
        {
            return new List<string>(Enumerable.Range(0, count).Select(itemIndex => "Item " + itemIndex));
        }

        private static ItemsView CreateItemsView(object itemsSource, ItemsViewSelectionMode selectionMode)
        {
            return new ItemsView()
            {
                Width = c_itemsViewWidth,
                Height = c_itemsViewHeight,
                ItemsSource = itemsSource,
                SelectionMode = selectionMode
            };
        }

        private static ControlTemplate LoadItemsViewTemplate()
        {
            var template = XamlReader.Load(
                @"<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                                   xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                                   TargetType='ItemsView'>
                    <ScrollView x:Name='PART_ScrollView'>
                      <ItemsRepeater x:Name='PART_ItemsRepeater'
                        ItemsSource='{TemplateBinding ItemsSource}'
                        ItemTemplate='{TemplateBinding ItemTemplate}'
                        Layout='{TemplateBinding Layout}'
                        VerticalAlignment='Top'/>
                    </ScrollView>
                  </ControlTemplate>") as ControlTemplate;

            Verify.IsNotNull(template, "Precondition: the ItemsView ControlTemplate was parsed");
            return template;
        }

        // Sets the provided root as the test content and waits for the ItemsView to load and the UI to idle.
        private void LoadContent(UIElement root, ItemsView itemsView)
        {
            var loadedEvent = new AutoResetEvent(false);
            RoutedEventHandler loadedHandler = (sender, args) => loadedEvent.Set();

            RunOnUIThread.Execute(() =>
            {
                itemsView.Loaded += loadedHandler;
                Content = root;
            });

            WaitForEvent("Waiting for ItemsView.Loaded", loadedEvent);

            RunOnUIThread.Execute(() =>
            {
                itemsView.Loaded -= loadedHandler;
            });

            IdleSynchronizer.Wait();
        }

        private static ItemsRepeater GetItemsRepeater(ItemsView itemsView)
        {
            return ItemsViewTestHooks.GetItemsRepeaterPart(itemsView);
        }

        private static ItemContainer GetItemContainer(ItemsView itemsView, int itemIndex)
        {
            ItemsRepeater itemsRepeater = GetItemsRepeater(itemsView);
            Verify.IsNotNull(itemsRepeater, "The ItemsRepeater part exists");
            var itemContainer = itemsRepeater.TryGetElement(itemIndex) as ItemContainer;
            Verify.IsNotNull(itemContainer, $"ItemContainer {itemIndex} is realized");
            return itemContainer;
        }

        private static void VerifyAllItemsRealized(ItemsView itemsView, int itemCount)
        {
            for (int itemIndex = 0; itemIndex < itemCount; itemIndex++)
            {
                GetItemContainer(itemsView, itemIndex);
            }
        }

        // Verifies IsSelected, SelectedItems and the realized ItemContainer.IsSelected values against the expected indexes.
        private static void VerifySelectedIndexes(ItemsView itemsView, int itemCount, int[] expectedIndexes, string context)
        {
            ItemsRepeater itemsRepeater = GetItemsRepeater(itemsView);

            for (int itemIndex = 0; itemIndex < itemCount; itemIndex++)
            {
                bool expectedSelected = expectedIndexes.Contains(itemIndex);
                Verify.AreEqual(expectedSelected, itemsView.IsSelected(itemIndex), $"{context}: ItemsView.IsSelected({itemIndex})");

                var itemContainer = itemsRepeater?.TryGetElement(itemIndex) as ItemContainer;
                if (itemContainer != null)
                {
                    Verify.AreEqual(expectedSelected, itemContainer.IsSelected, $"{context}: ItemContainer {itemIndex} IsSelected");
                }
            }

            // The test sources hold distinct items, so each selected item maps back to a unique source index.
            var source = itemsView.ItemsSource as global::System.Collections.IList;
            Verify.IsNotNull(source, $"{context}: the ItemsSource is a list");
            Verify.AreEqual(expectedIndexes.Length, itemsView.SelectedItems.Count, $"{context}: SelectedItems.Count");
            string expectedSelectedIndexes = string.Join("|", expectedIndexes.OrderBy(itemIndex => itemIndex));
            string actualSelectedIndexes = string.Join("|", itemsView.SelectedItems.Select(item => source.IndexOf(item)).OrderBy(itemIndex => itemIndex));
            Verify.AreEqual(expectedSelectedIndexes, actualSelectedIndexes, $"{context}: SelectedItems are the source items at the selected indexes");

            if (expectedIndexes.Length == 0)
            {
                Verify.IsNull(itemsView.SelectedItem, $"{context}: SelectedItem is null without selection");
            }
            else
            {
                Verify.IsTrue(expectedIndexes.Contains(source.IndexOf(itemsView.SelectedItem)), $"{context}: SelectedItem is one of the selected items");
            }
        }

        // ItemsView exposes no public selection anchor. The anchor lives in the ItemsView's SelectionModel, which the
        // ItemsViewTestHooks surface for tests; it is the only direct observation point for anchor preservation. The observable
        // consequence (Shift+click range extension from the preserved anchor) is verified by
        // ItemsViewCoverageInteractionTests.ShiftClickExtendsFromAnchorPreservedByItemContainerDeselection.
        // Release builds have no ItemsViewTestHooks, so the anchor is only checked in Debug builds.
        private static void VerifyAnchorIndex(int expectedIndex, ItemsView itemsView, string description)
        {
            if (!ItemsViewTestHooks.ArePrivateHooksAvailable)
            {
                Log.Comment("Not checked in Release builds: " + description);
                return;
            }

            SelectionModel selectionModel = ItemsViewTestHooks.GetSelectionModel(itemsView);
            Verify.IsNotNull(selectionModel, "The ItemsView SelectionModel is available");
            IndexPath anchorIndex = selectionModel.AnchorIndex;
            Verify.AreEqual(expectedIndex, anchorIndex == null ? -1 : anchorIndex.GetAt(0), description);
        }

        // Release builds have no ItemsViewTestHooks, so the keyboard navigation reference is only checked in Debug builds.
        private static void VerifyKeyboardNavigationReference(ItemsView itemsView, Action<Point> verify, string description)
        {
            if (!ItemsViewTestHooks.ArePrivateHooksAvailable)
            {
                Log.Comment("Not checked in Release builds: " + description);
                return;
            }

            verify(ItemsViewTestHooks.GetKeyboardNavigationReferenceOffset(itemsView));
        }

        private static Point GetElementCenterInItemsRepeater(ItemsView itemsView, FrameworkElement element)
        {
            Point topLeft = element.TransformToVisual(GetItemsRepeater(itemsView)).TransformPoint(new Point(0, 0));
            return new Point(topLeft.X + element.ActualWidth / 2.0, topLeft.Y + element.ActualHeight / 2.0);
        }

        private static void VerifyPointsAreClose(Point expected, Point actual, string description)
        {
            Log.Comment($"{description}: expected=({expected.X}, {expected.Y}), actual=({actual.X}, {actual.Y})");
            Verify.IsLessThanOrEqual(Math.Abs(expected.X - actual.X), 0.5, description + " (X)");
            Verify.IsLessThanOrEqual(Math.Abs(expected.Y - actual.Y), 0.5, description + " (Y)");
        }

        private static void VerifyDoublesAreEqualOrBothNaN(double expected, double actual, string description)
        {
            if (double.IsNaN(expected))
            {
                Verify.IsTrue(double.IsNaN(actual), $"{description}: expected NaN, actual {actual}");
            }
            else
            {
                Verify.AreEqual(expected, actual, description);
            }
        }

        private static void VerifyTryGetItemIndex(ItemsView itemsView, double horizontalViewportRatio, double verticalViewportRatio, int expectedIndex)
        {
            int index = -1;
            bool found = itemsView.TryGetItemIndex(horizontalViewportRatio, verticalViewportRatio, out index);
            string ratios = horizontalViewportRatio.ToString(CultureInfo.InvariantCulture) + ", " + verticalViewportRatio.ToString(CultureInfo.InvariantCulture);
            Verify.IsTrue(found, $"TryGetItemIndex({ratios}) finds an item");
            Verify.AreEqual(expectedIndex, index, $"TryGetItemIndex({ratios}) returns the closest item");
        }

        private static void VerifyThrowsHResult(Action action, int expectedHResult, string description)
        {
            Exception caughtException = null;

            try
            {
                action();
            }
            catch (Exception ex)
            {
                caughtException = ex;
            }

            Verify.IsNotNull(caughtException, description + " throws");
            if (caughtException != null)
            {
                Log.Comment($"{description} threw {caughtException.GetType().Name} 0x{caughtException.HResult:X8}: {caughtException.Message}");
                Verify.AreEqual(expectedHResult, caughtException.HResult, $"{description} fails with HRESULT 0x{expectedHResult:X8}");
            }
        }

        private static void WaitForEvent(string logComment, EventWaitHandle eventWaitHandle)
        {
            Log.Comment(logComment);
            Verify.IsTrue(eventWaitHandle.WaitOne(TimeSpan.FromMilliseconds(c_MaxWaitDuration)), logComment + " completes within " + c_MaxWaitDuration + " ms");
        }
    }

    // Grid-like test layout that exposes the protected Layout.InvalidateArrange method.
    internal partial class ArrangeInvalidatingGridLayout : RepeaterTests.Common.Mocks.MockNonVirtualizingLayout
    {
        public void InvalidateArrangeForTest()
        {
            InvalidateArrange();
        }
    }
}
