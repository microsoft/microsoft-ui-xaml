// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using System;
using System.Collections.Generic;
using System.Drawing;
using Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.Infra;
using Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.Common;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

using Microsoft.Windows.Apps.Test.Automation;
using Microsoft.Windows.Apps.Test.Foundation;
using Microsoft.Windows.Apps.Test.Foundation.Controls;
using Microsoft.Windows.Apps.Test.Foundation.Waiters;

namespace Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests
{
    // Keyboard and mouse tests for ItemsView selection policies and keyboard navigation in
    // layout/orientation configurations not exercised by ItemsViewTestsWithInputHelper.
    [TestClass]
    public class ItemsViewCoverageInteractionTests
    {
        private const string c_lightweightSquareItemContainerTemplate = "Lightweight Square ItemContainer (Rectangle + TextBlock)";
        private const string c_smallEntityCollection = "Small ObservableCollection<Entity>";

        [ClassInitialize]
        [TestProperty("RunAs", "User")]
        [TestProperty("Classification", "Integration")]
        [TestProperty("TestPass:IncludeOnlyOn", "Desktop")]
        [TestProperty("IsolationLevel", "Method")]
        public static void ClassInitialize(TestContext testContext)
        {
            TestEnvironment.Initialize(testContext);
        }

        [TestCleanup]
        public void TestCleanup()
        {
            TestCleanupHelper.Cleanup();
        }

        [TestMethod]
        [TestProperty("TestSuite", "A")]
        [TestProperty("Description", "Presses Ctrl+A on a focused item of an ItemsView with Entity items and verifies it selects all items in Multiple and Extended modes only, while the A key alone and Ctrl+A in Single and None modes leave the selection unchanged.")]
        public void CtrlASelectsAllItemsOnlyInMultipleAndExtendedModes()
        {
            using (var setup = new TestSetupHelper(new[] { "ItemsView Tests", "navigateToSummary" }))
            {
                // The UniformGridLayout keeps all 7 Entity items (non-enumerable data items) in the top two rows of the ItemsView.
                SetUpSummaryItemsView("Multiple", "UniformGridLayout", c_lightweightSquareItemContainerTemplate, c_smallEntityCollection);
                string initialExceptionReport = GetEditValue("txtExceptionReport");
                const string allItems = "0, 1, 2, 3, 4, 5, 6, ";

                Verify.AreEqual("", GetSelectedItems(), "No item is selected initially");

                // Each key press directly follows a click on an item: reading the selection invokes a page button, which takes
                // keyboard focus away from the ItemsView.
                Log.Comment("Multiple mode: click item 1, then Ctrl+A.");
                InputHelper.LeftClick(GetItemContainerUIObject(1));
                Verify.AreEqual(1, GetFocusedItemIndex(), "Clicking item 1 gives it keyboard focus");
                KeyboardHelper.PressKey(Key.a, ModifierKey.Control);
                Verify.AreEqual(1, GetFocusedItemIndex(), "Ctrl+A does not move keyboard focus");
                Verify.AreEqual(allItems, GetSelectedItems(), "Ctrl+A selects all items in Multiple mode");

                Log.Comment("Multiple mode: the A key without Ctrl does not change the selection.");
                InvokeButton("btnDeselectAll");
                Verify.AreEqual("", GetSelectedItems(), "DeselectAll clears the selection");
                InputHelper.LeftClick(GetItemContainerUIObject(2));
                Verify.AreEqual(2, GetFocusedItemIndex(), "Clicking item 2 gives it keyboard focus");
                KeyboardHelper.PressKey(Key.a);
                Verify.AreEqual(2, GetFocusedItemIndex(), "The A key does not move keyboard focus");
                Verify.AreEqual("2, ", GetSelectedItems(), "Only the clicked item 2 is selected: the A key without Ctrl does not select all items");

                Log.Comment("Extended mode: click item 4, then Ctrl+A.");
                SelectComboBoxItem("cmbSelectionMode", "Extended");
                InputHelper.LeftClick(GetItemContainerUIObject(4));
                Verify.AreEqual(4, GetFocusedItemIndex(), "Clicking item 4 gives it keyboard focus");
                KeyboardHelper.PressKey(Key.a, ModifierKey.Control);
                Verify.AreEqual(4, GetFocusedItemIndex(), "Ctrl+A does not move keyboard focus");
                Verify.AreEqual(allItems, GetSelectedItems(), "Ctrl+A selects all items in Extended mode");

                Log.Comment("Single mode: click item 3, then Ctrl+A.");
                SelectComboBoxItem("cmbSelectionMode", "Single");
                InputHelper.LeftClick(GetItemContainerUIObject(3));
                Verify.AreEqual(3, GetFocusedItemIndex(), "Clicking item 3 gives it keyboard focus");
                KeyboardHelper.PressKey(Key.a, ModifierKey.Control);
                Verify.AreEqual(3, GetFocusedItemIndex(), "Ctrl+A does not move keyboard focus");
                Verify.AreEqual("3, ", GetSelectedItems(), "Ctrl+A does not select all items in Single mode");

                Log.Comment("None mode: click item 5, then Ctrl+A.");
                SelectComboBoxItem("cmbSelectionMode", "None");
                InputHelper.LeftClick(GetItemContainerUIObject(5));
                Verify.AreEqual(5, GetFocusedItemIndex(), "Clicking item 5 gives it keyboard focus");
                KeyboardHelper.PressKey(Key.a, ModifierKey.Control);
                Verify.AreEqual(5, GetFocusedItemIndex(), "Ctrl+A does not move keyboard focus");
                Verify.AreEqual("", GetSelectedItems(), "Ctrl+A selects nothing in None mode");

                Verify.AreEqual(initialExceptionReport, GetEditValue("txtExceptionReport"), "No exception was reported by the test page");
            }
        }
        [TestMethod]
        [TestProperty("TestSuite", "A")]
        [TestProperty("Description", "Ctrl+clicks items in Single mode and clicks or presses Space on items in None mode, and verifies the resulting selection and current item.")]
        public void CtrlClickAndNoneModeInteractionsFollowSelectorPolicy()
        {
            using (var setup = new TestSetupHelper(new[] { "ItemsView Tests", "navigateToSummary" }))
            {
                SetUpSummaryItemsView("Single", "UniformGridLayout", c_lightweightSquareItemContainerTemplate, c_smallEntityCollection);
                string initialExceptionReport = GetEditValue("txtExceptionReport");

                Log.Comment("Single mode: a plain click selects item 1.");
                InputHelper.LeftClick(GetItemContainerUIObject(1));
                Verify.AreEqual("1, ", GetSelectedItems(), "Clicking item 1 selects it");
                Verify.AreEqual(1, GetCurrentItemIndex(), "Item 1 is the current item");

                Log.Comment("Single mode: Ctrl+click on the selected item 1 deselects it.");
                CtrlClick(GetItemContainerUIObject(1));
                Verify.AreEqual("", GetSelectedItems(), "Ctrl+click on the selected item deselects it");
                Verify.AreEqual(1, GetCurrentItemIndex(), "Item 1 remains the current item");

                Log.Comment("Single mode: Ctrl+click on the unselected item 2 selects it.");
                CtrlClick(GetItemContainerUIObject(2));
                Verify.AreEqual("2, ", GetSelectedItems(), "Ctrl+click on an unselected item selects it");
                Verify.AreEqual(2, GetCurrentItemIndex(), "Item 2 is the current item");

                Log.Comment("Single mode: Ctrl+click on item 3 replaces the selection.");
                CtrlClick(GetItemContainerUIObject(3));
                Verify.AreEqual("3, ", GetSelectedItems(), "Ctrl+click keeps a single selected item in Single mode");

                Log.Comment("None mode: clicks, Ctrl+clicks and the Space key move the current item without selecting.");
                SelectComboBoxItem("cmbSelectionMode", "None");
                Verify.AreEqual("", GetSelectedItems(), "Switching to None mode clears the selection");

                InputHelper.LeftClick(GetItemContainerUIObject(4));
                Verify.AreEqual(4, GetFocusedItemIndex(), "Clicking item 4 gives it keyboard focus");

                // The Space key is pressed before any page button is invoked, so it reaches the focused item 4.
                KeyboardHelper.PressKey(Key.Space);
                Verify.AreEqual(4, GetFocusedItemIndex(), "Item 4 keeps keyboard focus after the Space key");
                Verify.AreEqual("", GetSelectedItems(), "Neither the click nor the Space key selects item 4 in None mode");
                Verify.AreEqual(4, GetCurrentItemIndex(), "Item 4 is the current item after the click and the Space key");

                CtrlClick(GetItemContainerUIObject(5));
                Verify.AreEqual("", GetSelectedItems(), "Ctrl+click selects nothing in None mode");
                Verify.AreEqual(5, GetCurrentItemIndex(), "Item 5 is the current item after the Ctrl+click");

                Verify.AreEqual(initialExceptionReport, GetEditValue("txtExceptionReport"), "No exception was reported by the test page");
            }
        }

        [TestMethod]
        [TestProperty("TestSuite", "A")]
        [TestProperty("Description", "In Multiple mode, deselects an item through ItemContainer.IsSelected and verifies a following Shift+click extends the selection from the preserved anchor.")]
        public void ShiftClickExtendsFromAnchorPreservedByItemContainerDeselection()
        {
            using (var setup = new TestSetupHelper(new[] { "ItemsView Tests", "navigateToSummary" }))
            {
                SetUpSummaryItemsView("Multiple", "UniformGridLayout", c_lightweightSquareItemContainerTemplate, c_smallEntityCollection);
                string initialExceptionReport = GetEditValue("txtExceptionReport");

                Log.Comment("Clicking items 2 then 5 makes item 5 the anchor.");
                InputHelper.LeftClick(GetItemContainerUIObject(2));
                InputHelper.LeftClick(GetItemContainerUIObject(5));
                Verify.AreEqual("2, 5, ", GetSelectedItems(), "Items 2 and 5 are selected");

                Log.Comment("Deselecting item 2 through ItemContainer.IsSelected=false.");
                SetEditValue("txtItemsRepeaterElementPropertyIndex", "2");
                CheckBox chkItemsRepeaterItemContainerIsSelected = new CheckBox(FindElement.ById("chkItemsRepeaterItemContainerIsSelected"));
                Verify.IsNotNull(chkItemsRepeaterItemContainerIsSelected, "Verifying that chkItemsRepeaterItemContainerIsSelected was found");
                chkItemsRepeaterItemContainerIsSelected.Uncheck();
                Wait.ForIdle();
                InvokeButton("btnSetItemsRepeaterItemContainerIsSelected");
                Verify.AreEqual("5, ", GetSelectedItems(), "Only item 5 remains selected");

                Log.Comment("Shift+click on item 3 extends the selection from the selected anchor 5.");
                KeyboardHelper.PressDownModifierKey(ModifierKey.Shift, true, false);
                try
                {
                    InputHelper.LeftClick(GetItemContainerUIObject(3));
                }
                finally
                {
                    KeyboardHelper.ReleaseModifierKey(ModifierKey.Shift, true, false);
                    Wait.ForIdle();
                }

                // With the anchor moved to the deselected item 2, the Shift+click would compare two unselected items and change nothing.
                Verify.AreEqual("3, 4, 5, ", GetSelectedItems(), "Shift+click selects the range between the preserved anchor 5 and item 3");

                Verify.AreEqual(initialExceptionReport, GetEditValue("txtExceptionReport"), "No exception was reported by the test page");
            }
        }

        [TestMethod]
        [TestProperty("TestSuite", "A")]
        [TestProperty("Description", "Navigates a vertical StackLayout with arrow and page keys while an item is disabled, and verifies disabled items are skipped and Left/Right keys do not move the current item.")]
        public void ArrowNavigationSkipsDisabledItemsAndRespectsLayoutAxes()
        {
            using (var setup = new TestSetupHelper(new[] { "ItemsView Tests", "navigateToSummary" }))
            {
                SetUpSummaryItemsView("Single", "StackLayout", c_lightweightSquareItemContainerTemplate, c_smallEntityCollection);
                string initialExceptionReport = GetEditValue("txtExceptionReport");

                Log.Comment("Disabling item 1.");
                SetEditValue("txtItemsRepeaterElementPropertyIndex", "1");
                CheckBox chkItemsRepeaterElementIsEnabled = new CheckBox(FindElement.ById("chkItemsRepeaterElementIsEnabled"));
                Verify.IsNotNull(chkItemsRepeaterElementIsEnabled, "Verifying that chkItemsRepeaterElementIsEnabled was found");
                chkItemsRepeaterElementIsEnabled.Uncheck();
                Wait.ForIdle();
                InvokeButton("btnSetItemsRepeaterElementIsEnabled");
                Verify.IsFalse(GetItemContainerUIObject(1).IsEnabled, "Item 1 is disabled");
                Verify.IsTrue(GetItemContainerUIObject(2).IsEnabled, "Item 2 is enabled");

                InputHelper.LeftClick(GetItemContainerUIObject(0));
                Verify.AreEqual(0, GetFocusedItemIndex(), "Clicking item 0 gives it keyboard focus");

                KeyboardHelper.PressKey(Key.Down);
                Verify.AreEqual(2, GetFocusedItemIndex(), "Down skips the disabled item 1");

                KeyboardHelper.PressKey(Key.Up);
                Verify.AreEqual(0, GetFocusedItemIndex(), "Up skips the disabled item 1");

                KeyboardHelper.PressKey(Key.Down);
                Verify.AreEqual(2, GetFocusedItemIndex(), "Down moves back to item 2");

                KeyboardHelper.PressKey(Key.Left);
                Verify.AreEqual(2, GetFocusedItemIndex(), "Left does not move focus in a vertical StackLayout");

                KeyboardHelper.PressKey(Key.Right);
                Verify.AreEqual(2, GetFocusedItemIndex(), "Right does not move focus in a vertical StackLayout");

                KeyboardHelper.PressKey(Key.PageDown);
                Verify.AreEqual(6, GetFocusedItemIndex(), "PageDown moves to the last item, which is fully visible");

                KeyboardHelper.PressKey(Key.PageUp);
                Verify.AreEqual(0, GetFocusedItemIndex(), "PageUp moves to the first focusable item");
                Verify.AreEqual(0, GetCurrentItemIndex(), "The focused item 0 is the current item");

                Verify.AreEqual(initialExceptionReport, GetEditValue("txtExceptionReport"), "No exception was reported by the test page");
            }
        }

        [TestMethod]
        [TestProperty("TestSuite", "A")]
        [TestProperty("Description", "Forces a StackLayout to report no index-based orientation and verifies arrow and page keys still move the current item to the geometrically closest items.")]
        public void ArrowAndPageNavigationWithNonIndexBasedLayoutOrientation()
        {
            using (var setup = new TestSetupHelper(new[] { "ItemsView Tests", "navigateToSummary" }))
            {
                SetUpSummaryItemsView("Single", "StackLayout", c_lightweightSquareItemContainerTemplate, "List<Entity>");
                string initialExceptionReport = GetEditValue("txtExceptionReport");

                Log.Comment("Spacing the items so neighbors are not adjacent.");
                SetEditValue("txtStackLayoutSpacing", "10");
                InvokeButton("btnSetStackLayoutSpacing");

                Log.Comment("Forcing the StackLayout IndexBasedLayoutOrientation to None.");
                SelectComboBoxItem("cmbLayoutForcedIndexBasedLayoutOrientation", "None");
                InvokeButton("btnSetLayoutForcedIndexBasedLayoutOrientation");

                try
                {
                    InputHelper.LeftClick(GetItemContainerUIObject(0));
                    Verify.AreEqual(0, GetFocusedItemIndex(), "Clicking item 0 gives it keyboard focus");

                    KeyboardHelper.PressKey(Key.Down);
                    Verify.AreEqual(1, GetFocusedItemIndex(), "Down moves to the closest item below");
                    KeyboardHelper.PressKey(Key.Down);
                    Verify.AreEqual(2, GetFocusedItemIndex(), "Down moves to the next closest item below");
                    KeyboardHelper.PressKey(Key.Up);
                    Verify.AreEqual(1, GetFocusedItemIndex(), "Up moves to the closest item above");

                    KeyboardHelper.PressKey(Key.End);
                    Verify.AreEqual(399, GetFocusedItemIndex(), "End moves to the last item");

                    int previousIndex = 399;
                    for (int pageUpCount = 1; pageUpCount <= 3; pageUpCount++)
                    {
                        KeyboardHelper.PressKey(Key.PageUp);
                        int focusedIndex = GetFocusedItemIndex();
                        Log.Comment($"PageUp #{pageUpCount}: focused item {focusedIndex}");
                        Verify.IsLessThan(focusedIndex, previousIndex, $"PageUp #{pageUpCount} moves focus up");
                        Verify.IsGreaterThan(focusedIndex, 0, $"PageUp #{pageUpCount} stays away from the first item");
                        previousIndex = focusedIndex;
                    }

                    KeyboardHelper.PressKey(Key.Down);
                    Verify.AreEqual(previousIndex + 1, GetFocusedItemIndex(), "Down from the middle of the list moves to the closest item below");
                    KeyboardHelper.PressKey(Key.Up);
                    Verify.AreEqual(previousIndex, GetFocusedItemIndex(), "Up from the middle of the list moves to the closest item above");

                    KeyboardHelper.PressKey(Key.PageDown);
                    int pageDownIndex = GetFocusedItemIndex();
                    Verify.IsGreaterThan(pageDownIndex, previousIndex, "PageDown moves focus down");
                    Verify.AreEqual(pageDownIndex, GetCurrentItemIndex(), "The focused item is the current item");
                }
                finally
                {
                    InvokeButton("btnResetLayoutForcedIndexBasedLayoutOrientation");
                }

                Verify.AreEqual(initialExceptionReport, GetEditValue("txtExceptionReport"), "No exception was reported by the test page");
            }
        }

        [TestMethod]
        [TestProperty("TestSuite", "A")]
        [TestProperty("Description", "Navigates a horizontally scrolling, column-major UniformGridLayout with Left/Right and PageDown/PageUp keys and verifies rows are preserved and pages move forward and backward.")]
        public void PageNavigationInHorizontallyScrollingVerticalUniformGrid()
        {
            using (var setup = new TestSetupHelper(new[] { "ItemsView Tests", "navigateToSummary" }))
            {
                SetUpSummaryItemsView("Single", "UniformGridLayout", c_lightweightSquareItemContainerTemplate, "List<Entity>");
                string initialExceptionReport = GetEditValue("txtExceptionReport");

                SetUpHorizontallyScrollingVerticalUniformGrid();

                UIObject itemsViewUIObject = FindElement.ById("markupItemsView");
                Verify.IsNotNull(itemsViewUIObject, "Verifying that markupItemsView was found");
                Rectangle itemsViewRect = itemsViewUIObject.BoundingRectangle;

                // Realized ItemContainers keyed by the item index they display (identity checked per item, not by child order).
                Dictionary<int, UIObject> realizedItems = GetRealizedItemContainers();
                Verify.IsTrue(realizedItems.ContainsKey(0), "Precondition: item 0 is realized");
                Rectangle item0Rect = realizedItems[0].BoundingRectangle;
                Verify.IsFalse(IsEmptyRectangle(item0Rect), "Precondition: item 0 is on screen");

                int rowCount = GetRowCountOfFirstColumn(realizedItems);
                Log.Comment($"Realized items: {realizedItems.Count}, rows per column: {rowCount}");
                Verify.IsGreaterThan(rowCount, 1, "Each column holds several rows");
                Verify.IsTrue(realizedItems.ContainsKey(rowCount), "Several columns are realized");
                Rectangle nextColumnRect = realizedItems[rowCount].BoundingRectangle;
                Verify.IsFalse(IsEmptyRectangle(nextColumnRect), "Precondition: the first item of the second column is on screen");
                Verify.IsLessThanOrEqual(Math.Abs(nextColumnRect.Y - item0Rect.Y), 1, "Precondition: item rowCount starts the second column on the first row");
                Verify.IsGreaterThan(nextColumnRect.X, item0Rect.X, "Precondition: the second column is to the right of the first one");

                // Last column whose first-row item has a non-empty rectangle lying horizontally inside the ItemsView. An empty
                // rectangle (item realized outside the viewport) is never counted as visible, and since UIA clips the rectangle of a
                // partly visible element to the viewport, the item must also have the full width of the fully visible item 0.
                Log.Comment($"ItemsView bounds: {itemsViewRect}");
                int lastFullyVisibleColumn = 0;
                for (int itemIndex = 0; realizedItems.ContainsKey(itemIndex); itemIndex += rowCount)
                {
                    Rectangle columnRect = realizedItems[itemIndex].BoundingRectangle;
                    bool isFullyVisible =
                        !IsEmptyRectangle(columnRect) &&
                        Math.Abs(columnRect.Width - item0Rect.Width) <= 1 &&
                        columnRect.Left >= itemsViewRect.Left - 1 &&
                        columnRect.Right <= itemsViewRect.Right + 1;
                    Log.Comment($"Column {itemIndex / rowCount} (item {itemIndex}): {columnRect}, fully visible: {isFullyVisible}");
                    if (isFullyVisible)
                    {
                        lastFullyVisibleColumn = itemIndex / rowCount;
                    }
                }
                Log.Comment($"Last fully visible column: {lastFullyVisibleColumn}");
                Verify.IsGreaterThan(lastFullyVisibleColumn, 0, "Several columns are fully visible");

                InputHelper.LeftClick(realizedItems[0]);
                Verify.AreEqual(0, GetFocusedItemIndex(), "Clicking item 0 gives it keyboard focus");

                KeyboardHelper.PressKey(Key.Right);
                Verify.AreEqual(rowCount, GetFocusedItemIndex(), "Right moves to the same row of the next column");

                KeyboardHelper.PressKey(Key.Left);
                Verify.AreEqual(0, GetFocusedItemIndex(), "Left moves back to the same row of the previous column");

                KeyboardHelper.PressKey(Key.PageDown);
                int firstPageDownIndex = GetFocusedItemIndex();
                Verify.AreEqual(lastFullyVisibleColumn * rowCount, firstPageDownIndex, "PageDown moves to the same row of the last fully visible column");

                KeyboardHelper.PressKey(Key.PageDown);
                int secondPageDownIndex = GetFocusedItemIndex();
                Log.Comment($"Second PageDown: focused item {secondPageDownIndex}");
                Verify.IsGreaterThan(secondPageDownIndex, firstPageDownIndex, "A second PageDown moves focus forward");
                Verify.AreEqual(firstPageDownIndex % rowCount, secondPageDownIndex % rowCount, "A second PageDown keeps the current row");
                Verify.IsGreaterThanOrEqual(secondPageDownIndex, firstPageDownIndex + rowCount, "A second PageDown moves at least one full column forward");

                KeyboardHelper.PressKey(Key.PageUp);
                int pageUpIndex = GetFocusedItemIndex();
                Log.Comment($"PageUp: focused item {pageUpIndex}");
                Verify.IsLessThan(pageUpIndex, secondPageDownIndex, "PageUp moves focus backward");
                Verify.AreEqual(secondPageDownIndex % rowCount, pageUpIndex % rowCount, "PageUp keeps the current row");
                Verify.AreEqual(pageUpIndex, GetCurrentItemIndex(), "The focused item is the current item");

                Verify.AreEqual(initialExceptionReport, GetEditValue("txtExceptionReport"), "No exception was reported by the test page");
            }
        }

        [TestMethod]
        [TestProperty("TestSuite", "A")]
        [TestProperty("Description", "Pages down through a horizontally scrolling, column-major UniformGridLayout of 40 items until the last column is reached on the first row, and verifies a further PageDown moves to the last item at the bottom of the last column and a final PageDown keeps it.")]
        public void PageDownOnLastPageOfHorizontallyScrollingVerticalUniformGridMovesToLastItem()
        {
            const int itemCount = 40;

            using (var setup = new TestSetupHelper(new[] { "ItemsView Tests", "navigateToSummary" }))
            {
                SetUpSummaryItemsView("Single", "UniformGridLayout", c_lightweightSquareItemContainerTemplate, "List<Entity>");
                string initialExceptionReport = GetEditValue("txtExceptionReport");
                SetUpHorizontallyScrollingVerticalUniformGrid();

                Log.Comment($"Reducing the data source to {itemCount} items.");
                string itemCountText = itemCount.ToString(System.Globalization.CultureInfo.InvariantCulture);
                SetEditValue("txtDataSourceItemCount", itemCountText);
                InvokeButton("btnDataSourceSetItemCount");
                SetEditValue("txtDataSourceItemCount", "0");
                InvokeButton("btnDataSourceGetItemCount");
                Verify.AreEqual(itemCountText, GetEditValue("txtDataSourceItemCount"), "Precondition: the ItemsSource has 40 items");

                Dictionary<int, UIObject> realizedItems = GetRealizedItemContainers();
                int rowCount = GetRowCountOfFirstColumn(realizedItems);
                int lastColumn = (itemCount - 1) / rowCount;
                Log.Comment($"Rows per column: {rowCount}, last column: {lastColumn}");
                Verify.IsGreaterThan(rowCount, 1, "Each column holds several rows");
                Verify.IsGreaterThan(lastColumn, 1, "Precondition: the items span several columns");
                Verify.IsFalse(
                    realizedItems.ContainsKey(lastColumn * rowCount) && !IsEmptyRectangle(realizedItems[lastColumn * rowCount].BoundingRectangle),
                    "Precondition: the last column is not on screen before paging, so reaching it requires horizontal scrolling");

                InputHelper.LeftClick(realizedItems[0]);
                Verify.AreEqual(0, GetFocusedItemIndex(), "Clicking item 0 gives it keyboard focus");

                // Railed PageDown keeps the first row and moves at least one column per press, so the last column is reached within
                // lastColumn presses.
                int focusedIndex = 0;
                for (int pageDownCount = 1; focusedIndex / rowCount < lastColumn; pageDownCount++)
                {
                    Verify.IsLessThanOrEqual(pageDownCount, lastColumn, "The last column is reached within one PageDown per column");
                    KeyboardHelper.PressKey(Key.PageDown);
                    int newFocusedIndex = GetFocusedItemIndex();
                    Log.Comment($"PageDown #{pageDownCount}: focused item {newFocusedIndex}");
                    Verify.AreEqual(0, newFocusedIndex % rowCount, $"PageDown #{pageDownCount} keeps the first row");
                    Verify.IsGreaterThan(newFocusedIndex, focusedIndex, $"PageDown #{pageDownCount} moves focus forward");
                    focusedIndex = newFocusedIndex;
                }
                Verify.AreEqual(lastColumn * rowCount, focusedIndex, "Railed paging reaches the first-row item of the last column");

                // The last item is the bottom item of the last column.
                KeyboardHelper.PressKey(Key.PageDown);
                Verify.AreEqual(itemCount - 1, GetFocusedItemIndex(), "PageDown on the last page moves to the last item, at the bottom of the last column");

                KeyboardHelper.PressKey(Key.PageDown);
                Verify.AreEqual(itemCount - 1, GetFocusedItemIndex(), "PageDown on the last item keeps it focused");
                Verify.AreEqual(itemCount - 1, GetCurrentItemIndex(), "The last item is the current item");

                Verify.AreEqual(initialExceptionReport, GetEditValue("txtExceptionReport"), "No exception was reported by the test page");
            }
        }

        [TestMethod]
        [TestProperty("TestSuite", "B")]
        [TestProperty("Description", "Tabs into an ItemsView with ItemContainer items, a programmatically selected item and no current item, and verifies the selected item receives keyboard focus.")]
        public void TabIntoItemsViewFocusesSelectedItemContainer()
        {
            using (var setup = new TestSetupHelper(new[] { "ItemsView Tests", "navigateToSummary" }))
            {
                SetUpSummaryItemsView("Single", "StackLayout", "null", "Small ObservableCollection<ItemContainer>");
                string initialExceptionReport = GetEditValue("txtExceptionReport");

                // Tabbing focuses the selected item only with TabNavigation=Once, and only when the ItemsView itself is not a tab
                // stop (the Summary page makes it one by default).
                Log.Comment("Setting TabNavigation to Once and IsTabStop to false.");
                SelectComboBoxItem("cmbTabNavigation", "Once");
                CheckBox chkIsTabStop = new CheckBox(FindElement.ById("chkIsTabStop"));
                Verify.IsNotNull(chkIsTabStop, "Verifying that chkIsTabStop was found");
                chkIsTabStop.Uncheck();
                Wait.ForIdle();
                Verify.AreEqual(ToggleState.Off, chkIsTabStop.ToggleState, "Precondition: the ItemsView is not a tab stop");

                Log.Comment("Selecting item 3 programmatically.");
                SetEditValue("txtSelectionIndex", "3");
                InvokeButton("btnSelect");
                string selectedItemsBeforeTab = GetSelectedItems();
                Verify.AreEqual(1, selectedItemsBeforeTab.Split(new[] { ", " }, StringSplitOptions.RemoveEmptyEntries).Length, "Precondition: one item is selected");
                Verify.AreEqual(-1, GetCurrentItemIndex(), "There is no current item before tabbing into the ItemsView");

                // The CheckBox immediately precedes the ItemsView in tab order. Clicking it twice focuses it with the mouse and
                // restores its original toggle state (it only shows/hides the data source panel).
                CheckBox chkItemsViewDataSource = new CheckBox(FindElement.ById("chkItemsViewDataSource"));
                Verify.IsNotNull(chkItemsViewDataSource, "Verifying that chkItemsViewDataSource was found");
                ToggleState initialToggleState = chkItemsViewDataSource.ToggleState;
                InputHelper.LeftClick(chkItemsViewDataSource);
                InputHelper.LeftClick(chkItemsViewDataSource);
                Wait.ForIdle();
                Verify.AreEqual(initialToggleState, chkItemsViewDataSource.ToggleState, "The CheckBox toggle state is restored");
                Verify.IsTrue(chkItemsViewDataSource.HasKeyboardFocus, "The CheckBox preceding the ItemsView has focus");

                Log.Comment("Pressing Tab key");
                KeyboardHelper.PressKey(Key.Tab);

                Verify.AreEqual(3, GetFocusedItemIndex(), "Tabbing into the ItemsView focuses the selected item 3");
                Verify.IsTrue(GetItemContainerUIObject(3).HasKeyboardFocus, "The ItemContainer of item 3 has keyboard focus");
                Verify.AreEqual(selectedItemsBeforeTab, GetSelectedItems(), "Tabbing into the ItemsView does not change the selection");
                Verify.AreEqual(3, GetCurrentItemIndex(), "The selected item 3 becomes the current item");

                Verify.AreEqual(initialExceptionReport, GetEditValue("txtExceptionReport"), "No exception was reported by the test page");
            }
        }

        [TestMethod]
        [TestProperty("TestSuite", "B")]
        [TestProperty("Description", "Presses PageDown/PageUp on the last/first line of LinedFlowLayout and StackLayout and verifies the current item reaches the last/first item.")]
        public void PageNavigationAtLastLineReleasesRailing()
        {
            using (var setup = new TestSetupHelper(new[] { "ItemsView Tests", "navigateToInteractiveTests" }))
            {
                SelectComboBoxItem("cmbLayout", "LinedFlowLayout");
                SelectComboBoxItem("cmbItemTemplate", "Entity DataTemplate (Medium ItemContainer)");
                SelectComboBoxItem("cmbItemsSource", "List<Entity>");

                UIObject itemsViewUIObject = FindElement.ByName("itemsView");
                Verify.IsNotNull(itemsViewUIObject, "Verifying that itemsView was found");

                try
                {
                    Log.Comment("LinedFlowLayout: PageDown from the item before the last one reaches the last item.");
                    itemsViewUIObject.Click(PointerButtons.Primary, 40.0, 40.0);
                    Wait.ForIdle();
                    Verify.AreEqual(0, GetCurrentItemIndex(), "Item 0 is the current item");

                    KeyboardHelper.PressKey(Key.End);
                    Verify.AreEqual(49, GetCurrentItemIndex(), "End moves to the last item");
                    VerifyItemsShareALine(lastTwo: true);
                    KeyboardHelper.PressKey(Key.Left);
                    Verify.AreEqual(48, GetCurrentItemIndex(), "Left moves to the previous item");
                    KeyboardHelper.PressKey(Key.PageDown);
                    Verify.AreEqual(49, GetCurrentItemIndex(), "PageDown on the last line moves to the last item");

                    Log.Comment("LinedFlowLayout: PageUp from the item after the first one reaches the first item.");
                    KeyboardHelper.PressKey(Key.Home);
                    Verify.AreEqual(0, GetCurrentItemIndex(), "Home moves to the first item");
                    VerifyItemsShareALine(lastTwo: false);
                    KeyboardHelper.PressKey(Key.Right);
                    Verify.AreEqual(1, GetCurrentItemIndex(), "Right moves to the next item");
                    KeyboardHelper.PressKey(Key.PageUp);
                    Verify.AreEqual(0, GetCurrentItemIndex(), "PageUp on the first line moves to the first item");

                    Log.Comment("StackLayout: PageUp on the first item and PageDown on the last item keep the current item.");
                    SelectComboBoxItem("cmbLayout", "StackLayout");
                    itemsViewUIObject.Click(PointerButtons.Primary, 40.0, 40.0);
                    Wait.ForIdle();
                    KeyboardHelper.PressKey(Key.Home);
                    Verify.AreEqual(0, GetCurrentItemIndex(), "Home moves to the first item");
                    KeyboardHelper.PressKey(Key.PageUp);
                    Verify.AreEqual(0, GetCurrentItemIndex(), "PageUp on the first item keeps the first item current");
                    KeyboardHelper.PressKey(Key.End);
                    Verify.AreEqual(49, GetCurrentItemIndex(), "End moves to the last item");
                    KeyboardHelper.PressKey(Key.PageDown);
                    Verify.AreEqual(49, GetCurrentItemIndex(), "PageDown on the last item keeps the last item current");
                }
                finally
                {
                    SelectComboBoxItem("cmbItemsSource", "null");
                    SelectComboBoxItem("cmbLayout", "null");
                }
            }
        }

        [TestMethod]
        [TestProperty("TestSuite", "B")]
        [TestProperty("Description", "Moves the current item with arrow keys past the edges of the viewport of a StackLayout and a UniformGridLayout whose ItemsRepeater caches no items, and verifies each key moves focus to the adjacent item.")]
        public void ArrowKeysMoveToAdjacentItemsOutsideTheViewportWithoutCache()
        {
            using (var setup = new TestSetupHelper(new[] { "ItemsView Tests", "navigateToSummary" }))
            {
                // On the Summary page, a vertical StackLayout gets a VerticalCacheLength of 0, so only the items in the
                // viewport are realized and moving to the next item outside the viewport must realize it first.
                SetUpSummaryItemsView("Single", "StackLayout", c_lightweightSquareItemContainerTemplate, "List<Entity>");
                string initialExceptionReport = GetEditValue("txtExceptionReport");
                SetEditValue("txtItemsRepeaterVerticalCacheLength", "0");
                InvokeButton("btnSetItemsRepeaterVerticalCacheLength");

                InputHelper.LeftClick(GetItemContainerUIObject(0));
                Verify.AreEqual(0, GetFocusedItemIndex(), "Clicking item 0 gives it keyboard focus");
                int lastOnScreenIndex = GetLastEntirelyOnScreenItemIndex();
                Verify.IsGreaterThan(lastOnScreenIndex, 0, "Precondition: several items are on screen");
                Verify.IsFalse(GetRealizedItemContainers().ContainsKey(lastOnScreenIndex + 2), "Precondition: items below the viewport are not realized");

                Log.Comment("StackLayout: Down past the bottom of the viewport.");
                int downCount = 2 * (lastOnScreenIndex + 1) + 1;
                for (int expectedIndex = 1; expectedIndex <= downCount; expectedIndex++)
                {
                    KeyboardHelper.PressKey(Key.Down);
                    Verify.AreEqual(expectedIndex, GetFocusedItemIndex(), $"Down #{expectedIndex} moves focus to the next item");
                }

                Log.Comment("StackLayout: Up past the top of the viewport.");
                for (int expectedIndex = downCount - 1; expectedIndex >= 0; expectedIndex--)
                {
                    KeyboardHelper.PressKey(Key.Up);
                    Verify.AreEqual(expectedIndex, GetFocusedItemIndex(), $"Up moves focus to the previous item {expectedIndex}");
                }

                Log.Comment("UniformGridLayout without cache: Down from the last row that is entirely on screen.");
                SelectComboBoxItem("cmbLayout", "UniformGridLayout");
                SetEditValue("txtItemsRepeaterVerticalCacheLength", "0");
                InvokeButton("btnSetItemsRepeaterVerticalCacheLength");
                InputHelper.LeftClick(GetItemContainerUIObject(0));
                Verify.AreEqual(0, GetFocusedItemIndex(), "Clicking item 0 gives it keyboard focus");
                int columnCount = GetOnScreenItemCountInRowOfItem0();
                Verify.IsGreaterThan(columnCount, 1, "Precondition: the UniformGridLayout shows several items per row");
                lastOnScreenIndex = GetLastEntirelyOnScreenItemIndex();
                int lastRowFirstIndex = lastOnScreenIndex - (lastOnScreenIndex % columnCount);
                Verify.IsGreaterThan(lastRowFirstIndex, 0, "Precondition: several rows are on screen");

                InputHelper.LeftClick(GetItemContainerUIObject(lastRowFirstIndex));
                Verify.AreEqual(lastRowFirstIndex, GetFocusedItemIndex(), $"Clicking item {lastRowFirstIndex} gives it keyboard focus");

                // The row below may not be realized yet: the ItemsView then lets the ScrollView scroll and a further Down press
                // moves focus. At most three presses are allowed.
                int expectedItemBelow = lastRowFirstIndex + columnCount;
                int focusedIndex = lastRowFirstIndex;
                for (int pressCount = 1; pressCount <= 3 && focusedIndex == lastRowFirstIndex; pressCount++)
                {
                    KeyboardHelper.PressKey(Key.Down);
                    focusedIndex = GetFocusedItemIndex();
                    Log.Comment($"Down #{pressCount}: focused item {focusedIndex}");
                }
                Verify.AreEqual(expectedItemBelow, focusedIndex, $"Down moves focus from item {lastRowFirstIndex} to the item below it");

                KeyboardHelper.PressKey(Key.Up);
                Verify.AreEqual(lastRowFirstIndex, GetFocusedItemIndex(), $"Up moves focus back to item {lastRowFirstIndex}");

                Verify.AreEqual(initialExceptionReport, GetEditValue("txtExceptionReport"), "No exception was reported by the test page");
            }
        }

        [TestMethod]
        [TestProperty("TestSuite", "B")]
        [TestProperty("Description", "Moves the columns of a UniformGridLayout by changing its ItemsJustification after an item became current, and verifies Down moves focus to the item below the current item's new position.")]
        public void DownFollowsCurrentItemMovedByItemsJustificationChange()
        {
            using (var setup = new TestSetupHelper(new[] { "ItemsView Tests", "navigateToSummary" }))
            {
                SetUpSummaryItemsView("Single", "UniformGridLayout", c_lightweightSquareItemContainerTemplate, "List<Entity>");
                string initialExceptionReport = GetEditValue("txtExceptionReport");

                // Tabbing into the ItemsView focuses its current item only with TabNavigation=Once, and only when the ItemsView
                // itself is not a tab stop (the Summary page makes it one by default).
                SelectComboBoxItem("cmbTabNavigation", "Once");
                CheckBox chkIsTabStop = new CheckBox(FindElement.ById("chkIsTabStop"));
                Verify.IsNotNull(chkIsTabStop, "Verifying that chkIsTabStop was found");
                chkIsTabStop.Uncheck();
                Wait.ForIdle();
                Verify.AreEqual(ToggleState.Off, chkIsTabStop.ToggleState, "Precondition: the ItemsView is not a tab stop");

                int columnCount = GetOnScreenItemCountInRowOfItem0();
                Verify.IsGreaterThan(columnCount, 2, "Precondition: the UniformGridLayout shows at least three items per row");

                InputHelper.LeftClick(GetItemContainerUIObject(1));
                Verify.AreEqual(1, GetFocusedItemIndex(), "Clicking item 1 makes it the focused, current item");
                Rectangle item1RectBefore = GetItemContainerUIObject(1).BoundingRectangle;

                try
                {
                    Log.Comment("Justifying the items to the end of each row moves every column to the right.");
                    SelectComboBoxItem("cmbUniformGridLayoutItemsJustification", "End");
                    Rectangle item1RectAfter = GetItemContainerUIObject(1).BoundingRectangle;
                    Rectangle item0RectAfter = GetItemContainerUIObject(0).BoundingRectangle;
                    Log.Comment($"Item 1 bounds before: {item1RectBefore}, after: {item1RectAfter}; item 0 bounds after: {item0RectAfter}");
                    Verify.AreEqual(item1RectBefore.Y, item1RectAfter.Y, "Precondition: item 1 stays on the first row");
                    Verify.IsGreaterThan(item1RectAfter.X - item1RectBefore.X, item1RectBefore.X + item1RectBefore.Width / 2 - (item0RectAfter.X + item0RectAfter.Width / 2),
                        "Precondition: item 1 moved right by more than the distance between its old center and the new center of item 0");

                    // The CheckBox immediately precedes the ItemsView in tab order. Clicking it twice focuses it with the mouse and
                    // restores its original toggle state.
                    CheckBox chkItemsViewDataSource = new CheckBox(FindElement.ById("chkItemsViewDataSource"));
                    Verify.IsNotNull(chkItemsViewDataSource, "Verifying that chkItemsViewDataSource was found");
                    ToggleState initialToggleState = chkItemsViewDataSource.ToggleState;
                    InputHelper.LeftClick(chkItemsViewDataSource);
                    InputHelper.LeftClick(chkItemsViewDataSource);
                    Wait.ForIdle();
                    Verify.AreEqual(initialToggleState, chkItemsViewDataSource.ToggleState, "The CheckBox toggle state is restored");

                    KeyboardHelper.PressKey(Key.Tab);
                    Verify.AreEqual(1, GetFocusedItemIndex(), "Tabbing into the ItemsView focuses the current item 1");

                    KeyboardHelper.PressKey(Key.Down);
                    Verify.AreEqual(1 + columnCount, GetFocusedItemIndex(), "Down moves focus to the item below item 1 at its new position");
                }
                finally
                {
                    SelectComboBoxItem("cmbUniformGridLayoutItemsJustification", "Start");
                }

                Verify.AreEqual(initialExceptionReport, GetEditValue("txtExceptionReport"), "No exception was reported by the test page");
            }
        }

        [TestMethod]
        [TestProperty("TestSuite", "B")]
        [TestProperty("Description", "Focuses a ToggleButton inside an item with the mouse and verifies that arrow keys do not move focus while there is no current item, and that they navigate from the current item, bringing it back into view, after it was scrolled out of view.")]
        public void ArrowKeysNavigateFromCurrentItemWhileInnerToggleButtonHasFocus()
        {
            using (var setup = new TestSetupHelper(new[] { "ItemsView Tests", "navigateToInteractiveTests" }))
            {
                // UniformGridLayout lays the items out left to right: Left/Right use the index-based search and Up/Down the
                // geometric search for the next item.
                SelectComboBoxItem("cmbSelectionMode", "Single");
                SelectComboBoxItem("cmbLayout", "UniformGridLayout");
                SelectComboBoxItem("cmbItemTemplate", "Entity DataTemplate (ItemContainer with ToggleButton)");
                SelectComboBoxItem("cmbItemsSource", "Large List<Entity>");

                try
                {
                    int columnCount = GetOnScreenItemCountInRowOfItem0(skipUnboundContainers: true);
                    Verify.IsGreaterThan(columnCount, 1, "Precondition: the UniformGridLayout shows several items per row");

                    // Clicking a ToggleButton inside an item focuses the ToggleButton without making its item the current item:
                    // the ToggleButton handles the pointer input, so the ItemContainer does not process the click.
                    Log.Comment("No current item: arrow keys pressed on the ToggleButton of item 1 do not move focus.");
                    UIObject toggleButtonOfItem1 = GetInnerToggleButton(GetItemContainerUIObject(1, skipUnboundContainers: true));
                    InputHelper.LeftClick(toggleButtonOfItem1);
                    VerifyHasKeyboardFocus(toggleButtonOfItem1, "Clicking the ToggleButton of item 1 gives it focus");
                    KeyboardHelper.PressKey(Key.Right);
                    VerifyHasKeyboardFocus(toggleButtonOfItem1, "Right does not move focus while there is no current item");
                    KeyboardHelper.PressKey(Key.Down);
                    VerifyHasKeyboardFocus(toggleButtonOfItem1, "Down does not move focus while there is no current item");

                    Log.Comment("Making item 0 the current item, then scrolling it out of view.");
                    ScrollInteractiveItemsViewTo(0);
                    InputHelper.LeftClick(GetItemContainerUIObject(0, skipUnboundContainers: true));
                    Verify.AreEqual(0, GetFocusedItemIndex(), "Clicking item 0 gives it keyboard focus");
                    int focusedOwnerIndex = FocusToggleButtonOfOnScreenItemAfterScrollingAway(currentItemIndex: 0);

                    KeyboardHelper.PressKey(Key.Down);
                    Verify.AreEqual(columnCount, GetFocusedItemIndex(), $"Down moves focus to the item below the current item 0, not below item {focusedOwnerIndex} whose ToggleButton had focus");

                    Log.Comment($"Scrolling the current item {columnCount} out of view.");
                    focusedOwnerIndex = FocusToggleButtonOfOnScreenItemAfterScrollingAway(currentItemIndex: columnCount);

                    KeyboardHelper.PressKey(Key.Right);
                    Verify.AreEqual(columnCount + 1, GetFocusedItemIndex(), $"Right moves focus to the item after the current item {columnCount}, not after item {focusedOwnerIndex} whose ToggleButton had focus");
                    Verify.AreEqual(columnCount + 1, GetCurrentItemIndex(), "The focused item is the current item");
                }
                finally
                {
                    SelectComboBoxItem("cmbItemsSource", "null");
                    SelectComboBoxItem("cmbLayout", "null");
                }
            }
        }

        [TestMethod]
        [TestProperty("TestSuite", "B")]
        [TestProperty("Description", "Rotates the vertical mouse wheel over an ItemsView with a horizontal StackLayout, which can only scroll horizontally, and verifies a notch down scrolls it right and a notch up scrolls it back left (#10607).")]
        public void VerticalMouseWheelScrollsHorizontalStackLayout()
        {
            using (var setup = new TestSetupHelper(new[] { "ItemsView Tests", "navigateToSummary" }))
            {
                SetUpSummaryItemsView("Single", "StackLayout", c_lightweightSquareItemContainerTemplate, "List<Entity>");
                string initialExceptionReport = GetEditValue("txtExceptionReport");

                SelectComboBoxItem("cmbStackLayoutOrientation", "Horizontal");
                InvokeButton("btnSetStackLayoutOrientation");
                Wait.ForIdle();

                UIObject itemsViewUIObject = FindElement.ById("markupItemsView");
                Verify.IsNotNull(itemsViewUIObject, "Verifying that markupItemsView was found");
                InvokeButton("btnGetExtentWidth");
                double extentWidth = ParseEditValue("txtExtentWidth");
                Log.Comment($"ExtentWidth={extentWidth}");
                Verify.IsGreaterThan(extentWidth, 500.0, "Precondition: the horizontal StackLayout is wider than the 500px wide ItemsView");
                Verify.AreEqual(0.0, GetSummaryHorizontalOffset(), "Precondition: HorizontalOffset is 0");

                Log.Comment("Rotating the mouse wheel one notch down over item 0.");
                InputHelper.RotateWheel(GetItemContainerUIObject(0), -c_mouseWheelNotch);
                double offsetAfterNotchDown = WaitForSettledOffset(GetSummaryHorizontalOffset);
                Verify.IsGreaterThan(offsetAfterNotchDown, 1.0, "A vertical mouse wheel notch down scrolls the horizontal StackLayout to the right");
                Verify.AreEqual(0.0, GetSummaryVerticalOffset(), "VerticalOffset stays 0");

                Log.Comment("Rotating the mouse wheel one notch up.");
                InputHelper.RotateWheel(GetItemContainerUIObject(3), c_mouseWheelNotch);
                double offsetAfterNotchUp = WaitForSettledOffset(GetSummaryHorizontalOffset);
                Verify.IsLessThan(offsetAfterNotchUp, offsetAfterNotchDown, "A vertical mouse wheel notch up scrolls the horizontal StackLayout back to the left");

                Verify.AreEqual(initialExceptionReport, GetEditValue("txtExceptionReport"), "No exception was reported by the test page");
            }
        }

        [TestMethod]
        [TestProperty("TestSuite", "B")]
        [TestProperty("Description", "Rotates the vertical mouse wheel over an ItemsView with a vertical StackLayout and verifies it keeps scrolling vertically only.")]
        public void VerticalMouseWheelScrollsVerticalStackLayoutVertically()
        {
            using (var setup = new TestSetupHelper(new[] { "ItemsView Tests", "navigateToSummary" }))
            {
                SetUpSummaryItemsView("Single", "StackLayout", c_lightweightSquareItemContainerTemplate, "List<Entity>");

                Log.Comment("Rotating the mouse wheel one notch down over item 0.");
                InputHelper.RotateWheel(GetItemContainerUIObject(0), -c_mouseWheelNotch);
                double verticalOffset = WaitForSettledOffset(GetSummaryVerticalOffset);
                Verify.IsGreaterThan(verticalOffset, 1.0, "A vertical mouse wheel notch down scrolls the vertical StackLayout down");
                Verify.AreEqual(0.0, GetSummaryHorizontalOffset(), "HorizontalOffset stays 0");
            }
        }

        // Helpers

        private const int c_mouseWheelNotch = 120;

        private double ParseEditValue(string editId)
        {
            return double.Parse(GetEditValue(editId), System.Globalization.CultureInfo.CurrentCulture);
        }

        private double GetSummaryHorizontalOffset()
        {
            InvokeButton("btnGetHorizontalOffset");
            double horizontalOffset = ParseEditValue("txtHorizontalOffset");
            Log.Comment($"HorizontalOffset={horizontalOffset}");
            return horizontalOffset;
        }

        private double GetSummaryVerticalOffset()
        {
            InvokeButton("btnGetVerticalOffset");
            double verticalOffset = ParseEditValue("txtVerticalOffset");
            Log.Comment($"VerticalOffset={verticalOffset}");
            return verticalOffset;
        }

        // Polls an offset until two consecutive reads 250ms apart match, so a wheel scroll animation has ended.
        private static double WaitForSettledOffset(Func<double> getOffset)
        {
            double previousOffset = double.NaN;
            for (int attempt = 0; attempt < 20; attempt++)
            {
                Wait.ForMilliseconds(250);
                double offset = getOffset();
                if (offset == previousOffset)
                {
                    return offset;
                }
                previousOffset = offset;
            }
            return previousOffset;
        }

        private void SetUpSummaryItemsView(string selectionMode, string layout, string itemTemplate, string itemsSource)
        {
            Log.Comment($"Setting up the ItemsView: SelectionMode={selectionMode}, Layout={layout}, ItemTemplate={itemTemplate}, ItemsSource={itemsSource}");
            SelectComboBoxItem("cmbSelectionMode", selectionMode);
            SelectComboBoxItem("cmbLayout", layout);
            SelectComboBoxItem("cmbItemTemplate", itemTemplate);
            SelectComboBoxItem("cmbItemsSource", itemsSource);
        }

        private void SelectComboBoxItem(string comboBoxId, string itemName)
        {
            ComboBox comboBox = new ComboBox(FindElement.ById(comboBoxId));
            Verify.IsNotNull(comboBox, $"Verifying that {comboBoxId} was found");
            comboBox.SelectItemByName(itemName);
            Wait.ForIdle();
            Log.Comment($"{comboBoxId} selection is now {comboBox.Selection[0].Name}");
        }

        private void InvokeButton(string buttonId)
        {
            Button button = new Button(FindElement.ById(buttonId));
            Verify.IsNotNull(button, $"Verifying that {buttonId} was found");
            button.Invoke();
            Wait.ForIdle();
        }

        private void SetEditValue(string editId, string value)
        {
            Edit edit = new Edit(FindElement.ById(editId));
            Verify.IsNotNull(edit, $"Verifying that {editId} was found");
            edit.SetValueAndWait(value);
            Wait.ForIdle();
        }

        private string GetEditValue(string editId)
        {
            Edit edit = new Edit(FindElement.ById(editId));
            Verify.IsNotNull(edit, $"Verifying that {editId} was found");
            return edit.Value;
        }

        private string GetSelectedItems()
        {
            InvokeButton("btnGetSelectedItems");
            string selectedItems = GetEditValue("txtSelectedItems");
            Log.Comment($"SelectedItems={selectedItems}");
            return selectedItems;
        }

        private int GetCurrentItemIndex()
        {
            InvokeButton("btnGetCurrentItemIndex");
            string currentItemIndex = GetEditValue("txtCurrentItemIndex");
            Log.Comment($"CurrentItemIndex={currentItemIndex}");
            return int.Parse(currentItemIndex, System.Globalization.CultureInfo.InvariantCulture);
        }

        // Returns the realized ItemContainer that displays the item at the provided index.
        private static UIObject GetItemContainerUIObject(int index, bool skipUnboundContainers = false)
        {
            Dictionary<int, UIObject> realizedItems = GetRealizedItemContainers(skipUnboundContainers);
            Verify.IsTrue(realizedItems.ContainsKey(index), $"ItemContainer {index} is realized");
            return realizedItems[index];
        }

        // The realized ItemContainers are the automation children of the ScrollPresenter. Each is keyed by the item index it
        // displays (see TryGetDisplayedItemIndex), so the lookup does not depend on the order of the automation children.
        // On the Interactive page, a recycled container that is not bound to an item can be listed and displays no item index;
        // callers on that page pass skipUnboundContainers to ignore it. Elsewhere every container must display its item index.
        private static Dictionary<int, UIObject> GetRealizedItemContainers(bool skipUnboundContainers = false)
        {
            UIObject scrollPresenter = FindElement.ById("PART_ScrollPresenter");
            Verify.IsNotNull(scrollPresenter, "Verifying that PART_ScrollPresenter was found");
            var realizedItems = new Dictionary<int, UIObject>();
            foreach (UIObject child in scrollPresenter.Children)
            {
                if (child.ClassName.EndsWith("ItemContainer", StringComparison.Ordinal))
                {
                    int itemIndex;
                    if (skipUnboundContainers)
                    {
                        if (!TryGetDisplayedItemIndex(child, out itemIndex))
                        {
                            Log.Comment("Skipping an ItemContainer that displays no item index");
                            continue;
                        }
                    }
                    else
                    {
                        itemIndex = GetDisplayedItemIndex(child);
                    }
                    Verify.IsFalse(realizedItems.ContainsKey(itemIndex), $"Item {itemIndex} is displayed by a single ItemContainer");
                    realizedItems.Add(itemIndex, child);
                }
            }
            return realizedItems;
        }

        // On the Summary page, the Entity item templates and the ItemContainer items display the item Id, which is the item
        // index, in a TextBlock. On the Interactive page, the item templates display the Entity Description, "<index> - <text>".
        private static int GetDisplayedItemIndex(UIObject itemContainer)
        {
            int itemIndex;
            Verify.IsTrue(TryGetDisplayedItemIndex(itemContainer, out itemIndex), "The ItemContainer displays its item index in a TextBlock");
            return itemIndex;
        }

        private static bool TryGetDisplayedItemIndex(UIObject itemContainer, out int itemIndex)
        {
            foreach (UIObject child in itemContainer.Children)
            {
                if (child.ClassName == "TextBlock")
                {
                    string text = child.Name;
                    int separatorIndex = text.IndexOf(" - ", StringComparison.Ordinal);
                    string indexText = separatorIndex >= 0 ? text.Substring(0, separatorIndex) : text;
                    if (int.TryParse(indexText, System.Globalization.NumberStyles.Integer, System.Globalization.CultureInfo.InvariantCulture, out itemIndex))
                    {
                        return true;
                    }
                }
            }
            itemIndex = -1;
            return false;
        }

        // Keyboard navigation moves keyboard focus to the new current item. The focused item is read through UI Automation, which
        // does not move focus; invoking the page's CurrentItemIndex button moves focus to that button on the Summary page, so key
        // presses that follow GetCurrentItemIndex would not reach the ItemsView.
        private static int GetFocusedItemIndex()
        {
            Wait.ForIdle();
            UIObject focusedElement = UIObject.Focused;
            Verify.IsNotNull(focusedElement, "An element has keyboard focus");
            Verify.IsTrue(focusedElement.ClassName.EndsWith("ItemContainer", StringComparison.Ordinal), $"The focused element is an ItemContainer (class {focusedElement.ClassName}, name {focusedElement.Name})");
            int itemIndex = GetDisplayedItemIndex(focusedElement);
            Log.Comment($"Focused item: {itemIndex}");
            return itemIndex;
        }

        // Lays the Summary page ItemsView items out top-to-bottom in columns that scroll horizontally.
        private void SetUpHorizontallyScrollingVerticalUniformGrid()
        {
            Log.Comment("Laying out items top-to-bottom in columns that scroll horizontally.");
            SelectComboBoxItem("cmbUniformGridLayoutOrientation", "Vertical");
            InvokeButton("btnSetUniformGridLayoutOrientation");
            SelectComboBoxItem("cmbContentOrientation", "Horizontal");
            InvokeButton("btnSetContentOrientation");
            SelectComboBoxItem("cmbVerticalScrollMode", "Disabled");
            InvokeButton("btnSetVerticalScrollMode");
        }

        // Items fill each column top to bottom: counts the on-screen items sharing item 0's column. Realized items outside the
        // viewport report an empty UIA bounding rectangle, which must not be mistaken for an item at X=0.
        private static int GetRowCountOfFirstColumn(Dictionary<int, UIObject> realizedItems)
        {
            Verify.IsTrue(realizedItems.ContainsKey(0), "Precondition: item 0 is realized");
            Rectangle item0Rect = realizedItems[0].BoundingRectangle;
            Verify.IsFalse(IsEmptyRectangle(item0Rect), "Precondition: item 0 is on screen");
            int rowCount = 0;
            while (realizedItems.ContainsKey(rowCount) &&
                   !IsEmptyRectangle(realizedItems[rowCount].BoundingRectangle) &&
                   Math.Abs(realizedItems[rowCount].BoundingRectangle.X - item0Rect.X) <= 1)
            {
                rowCount++;
            }
            return rowCount;
        }

        // UIA reports an empty bounding rectangle for elements that are not on screen.
        private static bool IsEmptyRectangle(Rectangle rectangle)
        {
            return rectangle.Width <= 0 || rectangle.Height <= 0;
        }

        // Verifies that items 48 and 49 (lastTwo) or items 0 and 1 share a LinedFlowLayout line. The automation children are the
        // realized ItemContainers sorted by item index (RepeaterAutomationPeer::GetChildrenCore), and the realized range is
        // contiguous, so the last two children are items 48/49 after End and the first two are items 0/1 after Home.
        private void VerifyItemsShareALine(bool lastTwo)
        {
            UIObject scrollPresenter = FindElement.ById("PART_ScrollPresenter");
            Verify.IsNotNull(scrollPresenter, "Verifying that PART_ScrollPresenter was found");
            int count = scrollPresenter.Children.Count;
            Verify.IsGreaterThanOrEqual(count, 2, "At least two items are realized");
            Rectangle first = scrollPresenter.Children[lastTwo ? count - 2 : 0].BoundingRectangle;
            Rectangle second = scrollPresenter.Children[lastTwo ? count - 1 : 1].BoundingRectangle;
            string pair = lastTwo ? "Items 48 and 49" : "Items 0 and 1";
            Log.Comment($"{pair}: Y={first.Y}/{second.Y}, X={first.X}/{second.X}");
            Verify.IsLessThanOrEqual(Math.Abs(first.Y - second.Y), 1, $"Precondition: {pair} share a line");
            Verify.IsGreaterThan(second.X, first.X, $"Precondition: {pair} are laid out left to right on their line");
        }

        private static void CtrlClick(UIObject uiObject)
        {
            KeyboardHelper.PressDownModifierKey(ModifierKey.Control, true, false);
            try
            {
                InputHelper.LeftClick(uiObject);
            }
            finally
            {
                KeyboardHelper.ReleaseModifierKey(ModifierKey.Control, true, false);
                Wait.ForIdle();
            }
        }

        // Counts the on-screen items that share item 0's row.
        private static int GetOnScreenItemCountInRowOfItem0(bool skipUnboundContainers = false)
        {
            Dictionary<int, UIObject> realizedItems = GetRealizedItemContainers(skipUnboundContainers);
            Verify.IsTrue(realizedItems.ContainsKey(0), "Precondition: item 0 is realized");
            Rectangle item0Rect = realizedItems[0].BoundingRectangle;
            Verify.IsFalse(IsEmptyRectangle(item0Rect), "Precondition: item 0 is on screen");
            int itemCount = 0;
            while (realizedItems.ContainsKey(itemCount) &&
                   !IsEmptyRectangle(realizedItems[itemCount].BoundingRectangle) &&
                   Math.Abs(realizedItems[itemCount].BoundingRectangle.Y - item0Rect.Y) <= 1)
            {
                itemCount++;
            }
            Log.Comment($"Items in the first row: {itemCount}");
            return itemCount;
        }

        // Returns the highest index of the realized items that are entirely within the bounds of the Summary page's ItemsView.
        private static int GetLastEntirelyOnScreenItemIndex()
        {
            UIObject itemsView = FindElement.ById("markupItemsView");
            Verify.IsNotNull(itemsView, "Verifying that markupItemsView was found");
            Rectangle itemsViewRect = itemsView.BoundingRectangle;
            int lastIndex = -1;
            foreach (KeyValuePair<int, UIObject> realizedItem in GetRealizedItemContainers())
            {
                Rectangle itemRect = realizedItem.Value.BoundingRectangle;
                if (!IsEmptyRectangle(itemRect) && itemsViewRect.Contains(itemRect) && realizedItem.Key > lastIndex)
                {
                    lastIndex = realizedItem.Key;
                }
            }
            Log.Comment($"Last item entirely on screen: {lastIndex}");
            return lastIndex;
        }

        // Returns the ToggleButton of an item of the Interactive page's "ItemContainer with ToggleButton" template.
        private static UIObject GetInnerToggleButton(UIObject itemContainer)
        {
            UIObject toggleButton = FindDescendantByClassName(itemContainer, "ToggleButton");
            Verify.IsNotNull(toggleButton, "The ItemContainer contains a ToggleButton");
            return toggleButton;
        }

        private static UIObject FindDescendantByClassName(UIObject parent, string className)
        {
            foreach (UIObject child in parent.Children)
            {
                if (child.ClassName == className)
                {
                    return child;
                }
                UIObject descendant = FindDescendantByClassName(child, className);
                if (descendant != null)
                {
                    return descendant;
                }
            }
            return null;
        }

        private static void VerifyHasKeyboardFocus(UIObject element, string message)
        {
            Wait.ForIdle();
            UIObject focusedElement = UIObject.Focused;
            Log.Comment($"Focused element: class {focusedElement?.ClassName}, name {focusedElement?.Name}");
            Verify.IsTrue(element.HasKeyboardFocus, message);
        }

        // Scrolls the Interactive page's ItemsView without animation through the page's ScrollTo button, and waits until the page
        // reports that the ScrollView completed that scroll request.
        private void ScrollInteractiveItemsViewTo(int verticalOffset)
        {
            string verticalOffsetText = verticalOffset.ToString(System.Globalization.CultureInfo.InvariantCulture);
            SetEditValueIfDifferent("txtScrollViewHorizontalOffset", "0");
            SetEditValueIfDifferent("txtScrollViewVerticalOffset", verticalOffsetText);
            InvokeButton("btnScrollViewScrollTo");
            Verify.IsTrue(WaitForEditValue("txtStatus", "ScrollView scrolled", TimeSpan.FromSeconds(10)), "The ScrollView completes the ScrollTo request");
            Wait.ForIdle();
            // The page writes the ScrollView's offset into this TextBox on every ViewChanged notification.
            Verify.AreEqual(verticalOffsetText, GetEditValue("txtScrollViewVerticalOffset"), $"The ItemsView is scrolled to vertical offset {verticalOffsetText}");
        }

        private static bool WaitForEditValue(string editId, string value, TimeSpan timeout)
        {
            Edit edit = new Edit(FindElement.ById(editId));
            Verify.IsNotNull(edit, $"Verifying that {editId} was found");
            if (edit.Value != value)
            {
                using (var waiter = new ValueChangedEventWaiter(edit, value))
                {
                    waiter.TryWait(timeout);
                }
            }
            Log.Comment($"{editId}={edit.Value}");
            return edit.Value == value;
        }

        private void SetEditValueIfDifferent(string editId, string value)
        {
            if (GetEditValue(editId) != value)
            {
                SetEditValue(editId, value);
            }
        }

        // Moves focus out of the ItemsView, so its ItemsRepeater can recycle the current item, and scrolls far away from that
        // item. Then focuses, with the mouse, the ToggleButton of the first item whose ToggleButton is on screen, which leaves the
        // current item unchanged. Returns the index of the item that owns the focused ToggleButton.
        private int FocusToggleButtonOfOnScreenItemAfterScrollingAway(int currentItemIndex)
        {
            const int scrolledAwayVerticalOffset = 4000;
            const int maxAttempts = 5;

            UIObject buttonBefore = FindElement.ByName("btnBefore");
            Verify.IsNotNull(buttonBefore, "Verifying that btnBefore was found");
            InputHelper.LeftClick(buttonBefore);
            VerifyHasKeyboardFocus(buttonBefore, "Clicking btnBefore moves focus out of the ItemsView");

            ScrollInteractiveItemsViewTo(scrolledAwayVerticalOffset);

            UIObject itemsView = FindElement.ByName("itemsView");
            Verify.IsNotNull(itemsView, "Verifying that itemsView was found");
            Rectangle itemsViewRect = itemsView.BoundingRectangle;
            Log.Comment($"ItemsView bounds: {itemsViewRect}");
            var candidateBounds = new System.Text.StringBuilder();

            // UI Automation may report the bounds of newly realized items once the UI is idle again: the realized items are
            // read again, a bounded number of times.
            for (int attempt = 1; attempt <= maxAttempts; attempt++)
            {
                Dictionary<int, UIObject> realizedItems = GetRealizedItemContainers(skipUnboundContainers: true);
                Verify.IsFalse(realizedItems.ContainsKey(currentItemIndex), $"Precondition: the current item {currentItemIndex} is no longer realized");

                List<int> realizedIndexes = new List<int>(realizedItems.Keys);
                realizedIndexes.Sort();
                candidateBounds.Clear();
                foreach (int itemIndex in realizedIndexes)
                {
                    // Realized items outside the viewport, and parts of items clipped by the viewport, have empty UIA bounds.
                    UIObject toggleButton = GetInnerToggleButton(realizedItems[itemIndex]);
                    Rectangle toggleButtonRect = toggleButton.BoundingRectangle;
                    if (!IsEmptyRectangle(toggleButtonRect) && itemsViewRect.Contains(toggleButtonRect))
                    {
                        Log.Comment($"Clicking the ToggleButton of item {itemIndex} at {toggleButtonRect}");
                        InputHelper.LeftClick(toggleButton);
                        VerifyHasKeyboardFocus(toggleButton, $"Clicking the ToggleButton of item {itemIndex} gives it focus");
                        return itemIndex;
                    }
                    candidateBounds.AppendLine($"Item {itemIndex}: {realizedItems[itemIndex].BoundingRectangle}, ToggleButton: {toggleButtonRect}");
                }
                Log.Comment($"Attempt {attempt}: no ToggleButton is on screen yet.");
                Wait.ForIdle();
            }
            Log.Comment(candidateBounds.ToString());
            Verify.IsTrue(false, "The ToggleButton of a realized item is on screen after scrolling");
            return -1;
        }
    }
}
