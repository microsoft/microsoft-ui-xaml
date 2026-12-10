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

        // Helpers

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
        private static UIObject GetItemContainerUIObject(int index)
        {
            Dictionary<int, UIObject> realizedItems = GetRealizedItemContainers();
            Verify.IsTrue(realizedItems.ContainsKey(index), $"ItemContainer {index} is realized");
            return realizedItems[index];
        }

        // The realized ItemContainers are the automation children of the ScrollPresenter. Each is keyed by the item index it
        // displays (see GetDisplayedItemIndex), so the lookup does not depend on the order of the automation children.
        private static Dictionary<int, UIObject> GetRealizedItemContainers()
        {
            UIObject scrollPresenter = FindElement.ById("PART_ScrollPresenter");
            Verify.IsNotNull(scrollPresenter, "Verifying that PART_ScrollPresenter was found");
            var realizedItems = new Dictionary<int, UIObject>();
            foreach (UIObject child in scrollPresenter.Children)
            {
                if (child.ClassName.EndsWith("ItemContainer", StringComparison.Ordinal))
                {
                    int itemIndex = GetDisplayedItemIndex(child);
                    Verify.IsFalse(realizedItems.ContainsKey(itemIndex), $"Item {itemIndex} is displayed by a single ItemContainer");
                    realizedItems.Add(itemIndex, child);
                }
            }
            return realizedItems;
        }

        // On the Summary page, the Entity item templates and the ItemContainer items display the item Id, which is the item
        // index, in a TextBlock.
        private static int GetDisplayedItemIndex(UIObject itemContainer)
        {
            foreach (UIObject child in itemContainer.Children)
            {
                int itemIndex;
                if (child.ClassName == "TextBlock" &&
                    int.TryParse(child.Name, System.Globalization.NumberStyles.Integer, System.Globalization.CultureInfo.InvariantCulture, out itemIndex))
                {
                    return itemIndex;
                }
            }
            Verify.IsTrue(false, "The ItemContainer displays its item index in a TextBlock");
            return -1;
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
    }
}
