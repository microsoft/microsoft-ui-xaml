// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.Infra;
using Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.Common;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

using Microsoft.Windows.Apps.Test.Automation;
using Microsoft.Windows.Apps.Test.Foundation;
using Microsoft.Windows.Apps.Test.Foundation.Controls;
using Microsoft.Windows.Apps.Test.Foundation.Patterns;
using Microsoft.Windows.Apps.Test.Foundation.Waiters;
using System;
using System.Globalization;

namespace Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests
{
    [TestClass]
    public class CommonStylesTests
    {
        [ClassInitialize]
        [TestProperty("RunAs", "User")]
        [TestProperty("Classification", "Integration")]
        [TestProperty("TestPass:IncludeOnlyOn", "Desktop")]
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
        public void SliderDensityTest()
        {
            RunDensityTests("SliderDensityTest");
        }

        [TestMethod]
        public void ToggleSwitchDensityTest()
        {
            RunDensityTests("ToggleSwitchDensityTest");
        }

        [TestMethod]
        public void DatePickerDensityTest()
        {
            RunDensityTests("DatePickerDensityTest");
        }

        [TestMethod]
        public void TimePickerDensityTest()
        {
            RunDensityTests("TimePickerDensityTest");
        }

        [TestMethod]
        public void AutoSuggestBoxDensityTest()
        {
            RunDensityTests("AutoSuggestBoxDensityTest");
        }

        [TestMethod]
        public void ListViewItemDensityTest()
        {
            RunDensityTests("ListViewItemDensityTest");
        }

        [TestMethod]
        public void TextBoxDensityTest()
        {
            RunDensityTests("TextBoxDensityTest");
        }

        [TestMethod]
        public void PasswordBoxDensityTest()
        {
            RunDensityTests("PasswordBoxDensityTest");
        }

        [TestMethod]
        public void ComboBoxDensityTest()
        {
            RunDensityTests("ComboBoxDensityTest");
        }

        [TestMethod]
        public void RichEditBoxDensityTest()
        {
            RunDensityTests("RichEditBoxDensityTest");
        }

        [TestMethod]
        public void AppBarToggleButtonDensityTest()
        {
            RunDensityTests("AppBarToggleButtonDensityTest");
        }

        [TestMethod]
        public void AppBarButtonDensityTest()
        {
            RunDensityTests("AppBarButtonDensityTest");
        }

        private void RunDensityTests(string buttonName)
        {
            using (var setup = new TestSetupHelper("CommonStyles Tests"))
            {
                Log.Comment("Click on " + buttonName);
                var button = new Button(FindElement.ByName(buttonName));
                button.Invoke();
                Wait.ForIdle();

                var densityTestResult = new TextBlock(FindElement.ByName("DensityTestResult")).GetText();
                Verify.AreEqual(densityTestResult, "Pass", "We expect density test result is Pass");
            }
        }

       [TestMethod]
       [TestProperty("TestPass:MaxOSVer", "22621")] // This test is currently failing on 23h2, hence stop at 22h2 which is 22621.
        public void RunCompactTests()
        {
            using (var setup = new TestSetupHelper("Compact Tests"))
            {
                Log.Comment("Click on RunTest");
                var button = new Button(FindElement.ByName("RunTest"));
                button.Invoke();
                Wait.ForIdle();

                var testResult = new TextBlock(FindElement.ById("CompactTestResult")).GetText();
                Verify.AreEqual(testResult, "Pass", "We expect compact test result is Pass"); // "Pass" string matches value used by MUXControlsTestApp.SimpleVerify
            }
        }

        //[TestMethod]
        // Disabled due to: Bug 24013494: DCPP: CommonStylesTests.CornerRadiusTest is failing due to hitting an Assert in TickBar::ArrangeOverride
        public void CornerRadiusTest()
        {
            using (var setup = new TestSetupHelper("CornerRadius Tests"))
            {
                var textBlock = FindElement.ByName("CornerRadius");
                Verify.IsNotNull(textBlock, "Verify corner radius page doesn't crash");
            }
        }

        //[TestMethod]
        // InkToolbar is not presently in WinUI 3.
        public void InkToolbarTest()
        {
            using (var setup = new TestSetupHelper("InkToolbar Tests"))
            {
                var textBlock = FindElement.ByName("InkToolbar");
                Verify.IsNotNull(textBlock, "Verify InkToolbar page doesn't crash");

                var verticalInkToolbar = FindElement.ById("VerticalInkToolbar");
                Verify.IsNotNull(textBlock, "Verify verticalInkToolbar doesn't crash");

                Log.Comment("Click on " + "InkToolbarBallpointPenButton");
                var radioButton = new RadioButton(FindElement.ById("InkToolbarBallpointPenButton"));
                radioButton.Select();
                Wait.ForIdle();
            }
        }

        [TestMethod]
        [TestProperty("TestPass:MaxOSVer", "22621")] // This test is currently failing on 23h2, hence stop at 22h2 which is 22621.
        public void MenuFlyoutItemSizeTest()
        {
            using (var setup = new TestSetupHelper("MenuFlyout Tests"))
            {
                Log.Comment("Mouse click on Button to verify MenuFlyoutItem size.");

                var testMenuFlyoutButton = FindElement.ByName("TestMenuFlyoutButton");
                Verify.IsNotNull(testMenuFlyoutButton, "Verifying that we found a UIElement called TestMenuFlyoutButton");

                InputHelper.LeftClick(testMenuFlyoutButton);
                Wait.ForIdle();

                var testMenuFlyoutItem = FindElement.ByName("TestMenuFlyoutItem");
                Verify.IsNotNull(testMenuFlyoutItem, "Verifying that we found a UIElement called TestMenuFlyoutItem");

                InputHelper.LeftClick(testMenuFlyoutItem);
                Wait.ForIdle();

                var testMenuFlyoutItemHeightTextBlock = FindElement.ByName<TextBlock>("TestMenuFlyoutItemHeightTextBlock");
                var testMenuFlyoutItemWidthTextBlock = FindElement.ByName<TextBlock>("TestMenuFlyoutItemWidthTextBlock");

                Verify.IsNotNull(testMenuFlyoutItemHeightTextBlock, "Verifying that we found a UIElement called TestMenuFlyoutItemHeightTextBlock");
                Verify.IsNotNull(testMenuFlyoutItemWidthTextBlock, "Verifying that we found a UIElement called TestMenuFlyoutItemWidthTextBlock");

                var width = Convert.ToDouble(testMenuFlyoutItemWidthTextBlock.GetText());

                Verify.AreEqual("30", testMenuFlyoutItemHeightTextBlock.GetText(), "Comparing height of MenuFlyoutItem after Flyout was opened with mouse");
                Verify.IsGreaterThan(width, 0.0, "Comparing height of MenuFlyoutItem after Flyout was opened with mouse");
                Verify.IsLessThan(width, 200.0, "Comparing height of MenuFlyoutItem after Flyout was opened with mouse");

                InputHelper.LeftClick(testMenuFlyoutItemHeightTextBlock);
                Wait.ForIdle();
                InputHelper.Tap(testMenuFlyoutButton);
                Wait.ForIdle();
                InputHelper.Tap(testMenuFlyoutItem);
                Wait.ForIdle();

                width = Convert.ToDouble(testMenuFlyoutItemWidthTextBlock.GetText());
                Verify.AreEqual("38", testMenuFlyoutItemHeightTextBlock.GetText(), "Comparing height of MenuFlyoutItem after Flyout was opened with touch");
                Verify.IsGreaterThan(width, 200.0, "Comparing width of MenuFlyoutItem after Flyout was opened with touch");
            }
        }

        [TestMethod]
        public void TopBottomAppBarTest()
        {
            using (var setup = new TestSetupHelper(new[] { "CommandBar Tests", "navigateToCommandBar" }))
            {
                var topAppBar = FindElement.ByName("TopCmdBar");
                Verify.IsNotNull(topAppBar);
                var topBounds = topAppBar.BoundingRectangle;
                Verify.IsTrue(topBounds.Width > 0 && topBounds.Height > 0,
                        string.Format("Top CommandBar bounds are ({0}, {1})", topBounds.Width, topBounds.Height));

                var bottomAppBar = FindElement.ByName("BottomCmdBar");
                Verify.IsNotNull(bottomAppBar);
                var bottomBounds = bottomAppBar.BoundingRectangle;
                Verify.IsTrue(bottomBounds.Width > 0 && bottomBounds.Height > 0,
                        string.Format("Bottom CommandBar bounds are ({0}, {1})", bottomBounds.Width, bottomBounds.Height));

                Log.Comment("Find Restore/Maximize button");
                ElementCache.Clear();
                var maxRestoreButton = new Button(FindElement.ByNameOrId("Restore"));

                maxRestoreButton.Invoke();
                Wait.ForMilliseconds(1000);

                var newTopBounds = topAppBar.BoundingRectangle;
                Verify.IsTrue(newTopBounds.Width != topBounds.Width,
                        string.Format("New top CommandBar bounds are ({0}, {1})", newTopBounds.Width, newTopBounds.Height));

                var newBottomBounds = topAppBar.BoundingRectangle;
                Verify.IsTrue(newBottomBounds.Width != bottomBounds.Width,
                        string.Format("New bottom CommandBar bounds are ({0}, {1})", newBottomBounds.Width, newBottomBounds.Height));

                maxRestoreButton.Invoke();
                Wait.ForMilliseconds(1000);
            }
        }

        [TestMethod]
        public void HyperlinkIsOffscreenTest()
        {
            using (var setup = new TestSetupHelper("TextControls Tests"))
            {
                var hyperlink = FindElement.ByName("hyperlinkText");
                Verify.IsNotNull(hyperlink);
                var hyperlinkStartingBounds = hyperlink.BoundingRectangle;
                Verify.IsTrue(hyperlinkStartingBounds.X > 0 && hyperlinkStartingBounds.Y > 0,
                        string.Format("Hyperlink corner is at ({0}, {1})", hyperlinkStartingBounds.X, hyperlinkStartingBounds.Y));

                Verify.IsTrue(hyperlink.IsOffscreen == false, "IsOffscreen == false");

                var resizeButton = new Button(FindElement.ByName("resizeWindowButton"));
                resizeButton.Invoke();
                Wait.ForIdle();

                var hyperlinkEndingBounds = hyperlink.BoundingRectangle;
                Verify.IsTrue(hyperlinkEndingBounds.X <= 0 && hyperlinkEndingBounds.Y <= 0,
                        string.Format("Hyperlink corner is at ({0}, {1})", hyperlinkEndingBounds.X, hyperlinkEndingBounds.Y));

                Verify.IsTrue(hyperlink.IsOffscreen == true, "IsOffscreen == true");

                resizeButton.Invoke();
                Wait.ForIdle();
            }
        }

        [TestMethod]
        [TestProperty("Description", "Scrolls a vertical grouped GridView with Mandatory snap points and with the mouse-wheel.")]
        public void ScrollGroupedGridViewWithMandatorySnapPointsTest()
        {
            using (var setup = new TestSetupHelper(new[] { "GridView Tests", "navigateToGroupedGridView" }))
            {
                Log.Comment("Retrieving cmbScrollViewerVerticalSnapPointsType");
                UIObject scrollViewerVerticalSnapPointsType = FindElement.ById("cmbScrollViewerVerticalSnapPointsType");
                Verify.IsNotNull(scrollViewerVerticalSnapPointsType, "Verifying that cmbScrollViewerVerticalSnapPointsType was found");
                ComboBox cmbScrollViewerVerticalSnapPointsType = new ComboBox(scrollViewerVerticalSnapPointsType);

                Log.Comment("Changing cmbScrollViewerVerticalSnapPointsType selection to 'Mandatory'");
                cmbScrollViewerVerticalSnapPointsType.SelectItemByName("Mandatory");
                Log.Comment("Selection is now {0}", cmbScrollViewerVerticalSnapPointsType.Selection[0].Name);

                Log.Comment("Retrieving cmbItemsPanelGroupHeaderPlacement");
                UIObject itemsPanelGroupHeaderPlacement = FindElement.ById("cmbItemsPanelGroupHeaderPlacement");
                Verify.IsNotNull(itemsPanelGroupHeaderPlacement, "Verifying that cmbItemsPanelGroupHeaderPlacement was found");
                ComboBox cmbItemsPanelGroupHeaderPlacement = new ComboBox(itemsPanelGroupHeaderPlacement);

                Log.Comment("Changing cmbItemsPanelGroupHeaderPlacement selection to 'Left'");
                cmbItemsPanelGroupHeaderPlacement.SelectItemByName("Left");
                Log.Comment("Selection is now {0}", cmbItemsPanelGroupHeaderPlacement.Selection[0].Name);

                Log.Comment("Retrieving btnSetItemsPanelGroupHeaderPlacement");
                UIObject setItemsPanelGroupHeaderPlacement = FindElement.ById("btnSetItemsPanelGroupHeaderPlacement");
                Verify.IsNotNull(setItemsPanelGroupHeaderPlacement, "Verifying that btnSetItemsPanelGroupHeaderPlacement was found");
                Button btnSetItemsPanelGroupHeaderPlacement = new Button(setItemsPanelGroupHeaderPlacement);

                Log.Comment("Invoking btnSetItemsPanelGroupHeaderPlacement");
                btnSetItemsPanelGroupHeaderPlacement.Invoke();
                Wait.ForIdle();

                Log.Comment("Retrieving btnGetItemsWrapGridItemHeight");
                UIObject getItemsWrapGridItemHeight = FindElement.ById("btnGetItemsWrapGridItemHeight");
                Verify.IsNotNull(getItemsWrapGridItemHeight, "Verifying that btnGetItemsWrapGridItemHeight was found");
                Button btnGetItemsWrapGridItemHeight = new Button(getItemsWrapGridItemHeight);

                Log.Comment("Invoking btnGetItemsWrapGridItemHeight");
                btnGetItemsWrapGridItemHeight.Invoke();
                Wait.ForIdle();
                
                Log.Comment("Retrieving txtItemsWrapGridItemHeight");
                UIObject itemsWrapGridItemHeight = FindElement.ById("txtItemsWrapGridItemHeight");
                Verify.IsNotNull(itemsWrapGridItemHeight);
                Edit txtItemsWrapGridItemHeight = new Edit(itemsWrapGridItemHeight);

                Log.Comment("txtItemsWrapGridItemHeight.Value: " + txtItemsWrapGridItemHeight.Value);
                Verify.AreEqual("150", txtItemsWrapGridItemHeight.Value);

                Log.Comment("Retrieving gridView");
                UIObject gridViewUIObject = FindElement.ById("gridView");
                Verify.IsNotNull(gridViewUIObject, "Verifying that gridView was found");                
                Wait.ForIdle();

                Log.Comment("Scrolling gridView with mouse wheel");
                InputHelper.RotateWheel(gridViewUIObject, -120);
                Wait.ForIdle();

                Log.Comment("Verifying gridView scrolled to mandatory snap point, i.e. a small multiple of 150");
                bool scrolledToMandatorySnapPoint =
                    TryWaitForEditValues(editName: "txtScrollViewerVerticalOffset", editValue: "150") ||
                    TryWaitForEditValues(editName: "txtScrollViewerVerticalOffset", editValue: "300");
                Log.Comment("scrolledToMandatorySnapPoint:" + scrolledToMandatorySnapPoint);
                Verify.IsTrue(scrolledToMandatorySnapPoint);
            }
        }

        [TestMethod]
        public void ListViewBaseItemPageNavigationTest()
        {
            using (var setup = new TestSetupHelper("CommonStyles Tests"))
            {
                Log.Comment("Click on NavigateToNewPageButton");
                var button = new Button(FindElement.ByName("NavigateToNewPageButton"));

                InputHelper.ScrollToElement(button);
                Wait.ForIdle();

                // LeftClick is required in order for PointerCapture to happen
                InputHelper.LeftClick(button);
                Wait.ForIdle();

                Log.Comment("Verify successful page navigation");
                var buttonNavigateToGridView = FindElement.ById("navigateToGridView");
                Verify.IsNotNull(buttonNavigateToGridView, "GridViewPage is expected to be loaded.");

                // Return from GridViewPage so TestSetupHelper.Dispose() navigates back to MainPage
                // instead of leaving the app on CommonStylesPage.
                TestSetupHelper.GoBack();
            }
        }


        [TestMethod]
        public void ListViewKeyboardScrollingDoesNotJump()
        {
            using (var setup = new TestSetupHelper("ListView Keyboard Scrolling Tests"))
            {
                foreach (var configuration in new[]
                {
                    (Vertical: false, CacheLength: "0"), (Vertical: false, CacheLength: "2"),
                    (Vertical: true, CacheLength: "0"), (Vertical: true, CacheLength: "2")
                })
                {
                    bool vertical = configuration.Vertical;
                    SetCheckBox("VerticalScrolling", vertical);
                    new ComboBox(FindElement.ById("CacheLength")).SelectItemByName(configuration.CacheLength);
                    new Button(FindElement.ById("ResetKeyboardScrolling")).Invoke();
                    Wait.ForIdle();

                    int keysProcessed = 0;
                    double previousOffset = 0;
                    int itemSize = vertical ? 100 : 200;
                    int viewportSize = itemSize * 3;
                    int maximumOffset = itemSize * 36;
                    for (int index = 1; index < 39; index++)
                    {
                        KeyboardHelper.PressKey(vertical ? Key.Down : Key.Right);
                        double expectedOffset = Math.Min(maximumOffset, Math.Max(0, (index + 1) * itemSize - viewportSize + 20));
                        VerifyKeyboardScroll(index, previousOffset, expectedOffset, expectedKeysProcessed: ++keysProcessed);
                        previousOffset = expectedOffset;
                    }

                    KeyboardHelper.PressKey(vertical ? Key.Down : Key.Right);
                    VerifyKeyboardScroll(38, maximumOffset, maximumOffset, expectedKeysProcessed: ++keysProcessed);
                    VerifyKeyboardScrollEvents(false, 0);

                    for (int index = 37; index >= 0; index--)
                    {
                        KeyboardHelper.PressKey(vertical ? Key.Up : Key.Left);
                        double expectedOffset = Math.Min(previousOffset, Math.Max(0, index * itemSize - 20));
                        VerifyKeyboardScroll(index, previousOffset, expectedOffset, expectedKeysProcessed: ++keysProcessed);
                        previousOffset = expectedOffset;
                    }
                }
            }
        }

        [TestMethod]
        public void ListViewKeyboardScrollingPageKeysDoNotJump()
        {
            VerifyPageKeyScrolling(partialViewport: false);
        }

        [TestMethod]
        public void ListViewKeyboardScrollingPageKeysWithPartialViewportDoNotJump()
        {
            VerifyPageKeyScrolling(partialViewport: true);
        }

        private void VerifyPageKeyScrolling(bool partialViewport)
        {
            using (var setup = new TestSetupHelper("ListView Keyboard Scrolling Tests"))
            {
                SetCheckBox("PartialViewport", partialViewport);
                foreach (var configuration in new[]
                {
                    (Vertical: false, CacheLength: "0"), (Vertical: false, CacheLength: "2"),
                    (Vertical: true, CacheLength: "0"), (Vertical: true, CacheLength: "2")
                })
                {
                    Log.Comment($"Paging: vertical={configuration.Vertical}, cache={configuration.CacheLength}, partial={partialViewport}.");
                    SetCheckBox("VerticalScrolling", configuration.Vertical);
                    new ComboBox(FindElement.ById("CacheLength")).SelectItemByName(configuration.CacheLength);
                    new Button(FindElement.ById("ResetKeyboardScrolling")).Invoke();
                    Wait.ForIdle();

                    int itemSize = configuration.Vertical ? 100 : 200;
                    int viewportSize = itemSize * 3 - (partialViewport ? 50 : 0);
                    int maximumOffset = 39 * itemSize - viewportSize;
                    int keysProcessed = 0;
                    double previousOffset = 0;
                    int index = 0;
                    while (index < 38)
                    {
                        int lastFullyVisible = (int)Math.Floor((previousOffset + viewportSize) / itemSize) - 1;
                        if (index >= lastFullyVisible)
                        {
                            double pageOffset = Math.Min(maximumOffset, previousOffset + viewportSize);
                            lastFullyVisible = (int)Math.Floor((pageOffset + viewportSize) / itemSize) - 1;
                        }
                        index = Math.Min(38, Math.Max(index + 1, lastFullyVisible));
                        Log.Comment($"PageDown to {index} from offset {previousOffset}.");
                        KeyboardHelper.PressKey(Key.PageDown);
                        double expectedOffset = Math.Min(maximumOffset,
                            Math.Max(previousOffset, (index + 1) * itemSize - viewportSize + 20));
                        var snapshot = VerifyKeyboardScroll(index, previousOffset, expectedOffset,
                            paging: true, expectedKeysProcessed: ++keysProcessed);
                        Verify.AreEqual(index.ToString(CultureInfo.InvariantCulture), snapshot.FocusedIndex);
                        previousOffset = expectedOffset;
                    }
                    KeyboardHelper.PressKey(Key.PageDown);
                    VerifyKeyboardScroll(38, previousOffset, previousOffset,
                        paging: true, expectedKeysProcessed: ++keysProcessed);
                    while (index > 0)
                    {
                        int firstFullyVisible = (int)Math.Ceiling(previousOffset / itemSize);
                        if (index <= firstFullyVisible)
                        {
                            double pageOffset = Math.Max(0, previousOffset - viewportSize);
                            firstFullyVisible = (int)Math.Ceiling(pageOffset / itemSize);
                        }
                        index = Math.Max(0, Math.Min(index - 1, firstFullyVisible));
                        Log.Comment($"PageUp to {index} from offset {previousOffset}.");
                        KeyboardHelper.PressKey(Key.PageUp);
                        double expectedOffset = Math.Min(previousOffset, Math.Max(0, index * itemSize - 20));
                        var snapshot = VerifyKeyboardScroll(index, previousOffset, expectedOffset,
                            paging: true, expectedKeysProcessed: ++keysProcessed);
                        Verify.AreEqual(index.ToString(CultureInfo.InvariantCulture), snapshot.FocusedIndex);
                        previousOffset = expectedOffset;
                    }
                    KeyboardHelper.PressKey(Key.PageUp);
                    VerifyKeyboardScroll(0, 0, 0, paging: true, expectedKeysProcessed: ++keysProcessed);
                }
            }
        }

        [TestMethod]
        public void ListViewKeyboardScrollingHomeEndDoNotJump()
        {
            using (var setup = new TestSetupHelper("ListView Keyboard Scrolling Tests"))
            {
                foreach (bool vertical in new[] { false, true })
                {
                    SetCheckBox("VerticalScrolling", vertical);
                    new Button(FindElement.ById("ResetKeyboardScrolling")).Invoke();
                    Wait.ForIdle();
                    int maximumOffset = vertical ? 3600 : 7200;
                    KeyboardHelper.PressKey(Key.End);
                    VerifyKeyboardScroll(38, 0, maximumOffset, expectedKeysProcessed: 1);
                    KeyboardHelper.PressKey(Key.End);
                    VerifyKeyboardScroll(38, maximumOffset, maximumOffset, expectedKeysProcessed: 2);
                    VerifyKeyboardScrollEvents(false, 0);
                    KeyboardHelper.PressKey(Key.Home);
                    VerifyKeyboardScroll(0, maximumOffset, 0, expectedKeysProcessed: 3);
                    KeyboardHelper.PressKey(Key.Home);
                    VerifyKeyboardScroll(0, 0, 0, expectedKeysProcessed: 4);
                    VerifyKeyboardScrollEvents(false, 0);
                }
            }
        }

        [TestMethod]
        public void ListViewKeyboardScrollingModifiedKeysKeepSelectionSemantics()
        {
            using (var setup = new TestSetupHelper("ListView Keyboard Scrolling Tests"))
            {
                SetCheckBox("ExtendedSelection", true);
                foreach (bool vertical in new[] { false, true })
                {
                    SetCheckBox("VerticalScrolling", vertical);
                    foreach (ModifierKey modifier in new[]
                    {
                        ModifierKey.Control, ModifierKey.Shift, ModifierKey.Control | ModifierKey.Shift
                    })
                    {
                        new Button(FindElement.ById("ResetKeyboardScrolling")).Invoke();
                        Wait.ForIdle();
                        int itemSize = vertical ? 100 : 200;
                        int keysProcessed = 0;
                        double previousOffset = 0;
                        int largestSelectedIndex = 0;
                        foreach (var step in new[]
                        {
                            (Key: Key.PageDown, Index: 2), (Key: Key.PageDown, Index: 5),
                            (Key: vertical ? Key.Down : Key.Right, Index: 6),
                            (Key: vertical ? Key.Up : Key.Left, Index: 5),
                            (Key: Key.PageUp, Index: 2), (Key: Key.Home, Index: 0),
                            (Key: Key.End, Index: 38), (Key: Key.Home, Index: 0)
                        })
                        {
                            KeyboardHelper.PressKey(step.Key, modifier);
                            double expectedOffset = previousOffset;
                            if (step.Index * itemSize - 20 < previousOffset)
                            {
                                expectedOffset = Math.Max(0, step.Index * itemSize - 20);
                            }
                            else if ((step.Index + 1) * itemSize + 20 > previousOffset + 3 * itemSize)
                            {
                                expectedOffset = Math.Min(36 * itemSize, (step.Index - 2) * itemSize + 20);
                            }
                            bool paging = step.Key == Key.PageDown || step.Key == Key.PageUp;
                            var snapshot = VerifyKeyboardScroll(step.Index, previousOffset, expectedOffset, paging,
                                selectedIndex: 0, expectedKeysProcessed: ++keysProcessed);
                            Verify.AreEqual(step.Index.ToString(CultureInfo.InvariantCulture), snapshot.FocusedIndex);
                            largestSelectedIndex = Math.Max(largestSelectedIndex, step.Index);
                            int expectedSelectionCount = modifier == ModifierKey.Control ? 1 :
                                modifier == ModifierKey.Shift ? step.Index + 1 : largestSelectedIndex + 1;
                            Verify.AreEqual(expectedSelectionCount.ToString(CultureInfo.InvariantCulture),
                                new TextBlock(FindElement.ById("KeyboardScrollSelectedCount")).GetText(),
                                "Ctrl moves only focus; Shift replaces the anchor range; Ctrl+Shift adds to it.");
                            previousOffset = expectedOffset;
                        }
                    }
                }
            }
        }

        [TestMethod]
        public void ListViewKeyboardScrollingPageKeysDoNotDuplicateEvents()
        {
            using (var setup = new TestSetupHelper("ListView Keyboard Scrolling Tests"))
            {
                new Button(FindElement.ById("ResetKeyboardScrolling")).Invoke();
                Wait.ForIdle();
                foreach (Key key in new[] { Key.PageDown, Key.PageDown, Key.PageDown, Key.PageUp, Key.PageUp })
                {
                    KeyboardHelper.PressKey(key);
                    VerifyKeyboardScrollEvents(true, 1, paging: true);
                }
            }
        }

        [TestMethod]
        public void ListViewKeyboardScrollingPageAndEndpointKeysHonorFocusHandlers()
        {
            using (var setup = new TestSetupHelper("ListView Keyboard Scrolling Tests"))
            {
                foreach (string setting in new[]
                {
                    "CancelFocusChanges", "RedirectFocusChanges", "DisableFocusScrollingDuringFocus"
                })
                {
                    SetCheckBox("CancelFocusChanges", setting == "CancelFocusChanges");
                    SetCheckBox("RedirectFocusChanges", setting == "RedirectFocusChanges");
                    SetCheckBox("DisableFocusScrollingDuringFocus", setting == "DisableFocusScrollingDuringFocus");
                    foreach (var step in new[]
                    {
                        // The list scrolls the newly selected item to its padded position before focus moves, so focus
                        // handlers that cancel, redirect, or stop focus scrolling do not change where it lands.
                        (Key: Key.PageDown, Index: 5, Offset: 620),
                        (Key: Key.PageUp, Index: 1, Offset: 20),
                        (Key: Key.Home, Index: 0, Offset: 0),
                        (Key: Key.End, Index: 38, Offset: 7200)
                    })
                    {
                        new Button(FindElement.ById("ResetKeyboardScrolling")).Invoke();
                        Wait.ForIdle();
                        KeyboardHelper.PressKey(step.Key);
                        var snapshot = VerifyKeyboardScroll(step.Index, 20, step.Offset,
                            paging: step.Key == Key.PageDown || step.Key == Key.PageUp);
                        int expectedFocus = setting == "CancelFocusChanges" ? 2 :
                            setting == "RedirectFocusChanges" ? -1 : step.Index;
                        Verify.AreEqual(expectedFocus.ToString(CultureInfo.InvariantCulture),
                            snapshot.FocusedIndex,
                            $"Focus handlers must retain control of navigation for {step.Key}.");
                    }
                }
            }
        }

        [TestMethod]
        public void ListViewKeyboardScrollingTabKeepsViewport()
        {
            using (var setup = new TestSetupHelper("ListView Keyboard Scrolling Tests"))
            {
                new Button(FindElement.ById("ResetKeyboardScrolling")).Invoke();
                Wait.ForIdle();
                KeyboardHelper.PressKey(Key.Right);
                KeyboardHelper.PressKey(Key.Right);
                VerifyKeyboardScroll(2, 0, 20);
                KeyboardHelper.PressKey(Key.Tab);
                Verify.AreEqual("-1", new TextBlock(FindElement.ById("KeyboardScrollFocusedIndex")).GetText());
                VerifyKeyboardScrollOffset(20);
                KeyboardHelper.PressKey(Key.Tab, ModifierKey.Shift);
                Verify.AreEqual("2", new TextBlock(FindElement.ById("KeyboardScrollFocusedIndex")).GetText());
                VerifyKeyboardScrollOffset(20,
                    message: "Tab re-entry must restore the focused item without nudging the viewport.");
            }
        }

        [TestMethod]
        public void ListViewFocusEntryPadsVisibleSelectedItemOnce()
        {
            using (var setup = new TestSetupHelper("ListView Keyboard Scrolling Tests"))
            {
                foreach (bool vertical in new[] { false, true })
                foreach (bool fromAfterList in new[] { false, true })
                foreach (string position in new[] { "Leading", "Trailing" })
                {
                    VerifyFocusEntry(vertical, fromAfterList, position);
                }
            }
        }

        [TestMethod]
        public void ListViewFocusEntryScrollsHiddenSelectedItemOnce()
        {
            using (var setup = new TestSetupHelper("ListView Keyboard Scrolling Tests"))
            {
                foreach (bool vertical in new[] { false, true })
                foreach (bool fromAfterList in new[] { false, true })
                foreach (string position in new[] { "Before", "After", "Partial" })
                {
                    VerifyFocusEntry(vertical, fromAfterList, position);
                }
            }
        }

        [TestMethod]
        public void ListViewKeyboardFocusMovesWhenSelectionHandlerRecyclesTarget()
        {
            using (var setup = new TestSetupHelper("ListView Keyboard Scrolling Tests"))
            {
                new CheckBox(FindElement.ById("ExtendedSelection")).Check();
                new CheckBox(FindElement.ById("ScrollAwayOnSelectionChanged")).Check();
                new Button(FindElement.ById("ResetKeyboardScrolling")).Invoke();
                Wait.ForIdle();

                // Shift+Right extends the selection; the app's SelectionChanged handler then scrolls to the end,
                // recycling the target's container before focus moves.
                KeyboardHelper.PressKey(Key.Right, ModifierKey.Shift);
                Wait.RetryUntilEvalFuncSuccessOrTimeout(() =>
                    new TextBlock(FindElement.ById("KeyboardScrollFocusedIndex")).GetText() == "1");
                Verify.AreEqual("1", new TextBlock(FindElement.ById("KeyboardScrollFocusedIndex")).GetText(),
                    "Keyboard focus must reach the new item even when a SelectionChanged handler recycled its container.");
                Verify.AreEqual("2", new TextBlock(FindElement.ById("KeyboardScrollSelectedCount")).GetText());
            }
        }

        [TestMethod]
        public void ListViewKeyboardFocusCompletesPendingSelectionLayout()
        {
            using (var setup = new TestSetupHelper("ListView Keyboard Scrolling Tests"))
            {
                SetCheckBox("VerticalScrolling", true);
                SetCheckBox("ExtendedSelection", true);
                SetCheckBox("CommitLayoutDuringFocus", true);
                foreach (string action in new[] { "Queue distant scroll", "Resize rows" })
                {
                    new ComboBox(FindElement.ById("SelectionScrollAction")).SelectItemByName(action);
                    new Button(FindElement.ById("ResetKeyboardScrolling")).Invoke();
                    Wait.ForIdle();

                    KeyboardHelper.PressKey(Key.Down, ModifierKey.Shift);
                    VerifyKeyboardScrollInput(1);
                    Wait.ForIdle();
                    Verify.AreEqual("1", new TextBlock(FindElement.ById("KeyboardScrollFocusedIndex")).GetText(),
                        $"Focus must reach the intended row after pending selection work: {action}.");
                    Verify.AreEqual("2", new TextBlock(FindElement.ById("KeyboardScrollSelectedCount")).GetText());
                    double focusedTop = double.Parse(
                        new TextBlock(FindElement.ById("KeyboardScrollFocusedTop")).GetText(), CultureInfo.InvariantCulture);
                    Verify.IsTrue(focusedTop >= -0.1 && focusedTop + (action == "Resize rows" ? 200 : 100) <= 300.1,
                        $"Focus must leave the row visible after selection layout completes, not start at {focusedTop}.");
                }
            }
        }

        [TestMethod]
        public void ListViewKeyboardScrollingRevalidatesTargetAfterScrollLayout()
        {
            using (var setup = new TestSetupHelper("ListView Keyboard Scrolling Tests"))
            {
                foreach (string action in new[] { "Remove target", "Insert before target" })
                {
                    new ComboBox(FindElement.ById("ScrollLayoutAction")).SelectItemByName(action);
                    new Button(FindElement.ById("ResetKeyboardScrolling")).Invoke();
                    Wait.ForIdle();
                    KeyboardHelper.PressKey(Key.Right);
                    VerifyKeyboardScrollInput(1);
                    Wait.ForIdle();
                    string selectedIndex = new TextBlock(FindElement.ById("KeyboardScrollSelectedIndex")).GetText();
                    if (action == "Remove target")
                    {
                        Verify.IsTrue(selectedIndex == "2" || selectedIndex == "-1",
                            "Removing the target may clear selection, but must not select its replacement at the stale index.");
                    }
                    else
                    {
                        Verify.AreEqual("4", selectedIndex,
                            "The navigation target must be tracked when a scroll callback shifts its index.");
                    }
                }
            }
        }

        [TestMethod]
        public void ListViewShiftTabPadsPreservedNestedTargetOnce()
        {
            using (var setup = new TestSetupHelper("ListView Keyboard Scrolling Tests"))
            {
                SetCheckBox("VerticalScrolling", true);
                SetCheckBox("NestedFocusTarget", true);
                foreach (string position in new[] { "Leading", "Trailing" })
                {
                    new ComboBox(FindElement.ById("FocusEntryPosition")).SelectItemByName(position);
                    new Button(FindElement.ById("ResetKeyboardScrolling")).Invoke();
                    Wait.ForIdle();
                    new Button(FindElement.ById("PrepareFocusEntryAfter")).Invoke();
                    Wait.ForIdle();
                    double initialOffset = position == "Leading" ? 1000 : 800;
                    Wait.RetryUntilEvalFuncSuccessOrTimeout(() =>
                        IsKeyboardScrollOffsetNear(initialOffset) &&
                        new TextBlock(FindElement.ById("KeyboardScrollChanges")).GetText() == "0");
                    VerifyKeyboardScrollOffset(initialOffset);
                    KeyboardHelper.PressKey(Key.Tab, ModifierKey.Shift);
                    Wait.RetryUntilEvalFuncSuccessOrTimeout(() =>
                        new TextBlock(FindElement.ById("KeyboardScrollFocusedIndex")).GetText() == "10");
                    Wait.ForIdle();
                    Verify.AreEqual("Button", new TextBlock(FindElement.ById("KeyboardScrollFocusedKind")).GetText());
                    Verify.AreEqual("10", new TextBlock(FindElement.ById("KeyboardScrollFocusedIndex")).GetText());
                    double expectedOffset = double.Parse(
                        new TextBlock(FindElement.ById("KeyboardScrollExpectedNestedOffset")).GetText(), CultureInfo.InvariantCulture);
                    VerifyKeyboardScrollOffset(expectedOffset);
                    VerifyKeyboardScrollOffset(expectedOffset, "KeyboardScrollOffsetAtFocus",
                        "The child's 80-pixel focus margin must be applied before focus, without a later correction.");
                    Verify.AreEqual("1", new TextBlock(FindElement.ById("KeyboardScrollChanges")).GetText());
                }
            }
        }

        [TestMethod]
        public void ListViewShiftTabPreservesNestedScrollViewerTargetWithoutPreScrolling()
        {
            using (var setup = new TestSetupHelper("ListView Keyboard Scrolling Tests"))
            {
                SetCheckBox("VerticalScrolling", true);
                SetCheckBox("NestedScrollViewerFocusTarget", true);
                new ComboBox(FindElement.ById("FocusEntryPosition")).SelectItemByName("Centered");
                new Button(FindElement.ById("ResetKeyboardScrolling")).Invoke();
                Wait.ForIdle();
                new Button(FindElement.ById("PrepareFocusEntryAfter")).Invoke();
                Wait.ForIdle();
                Wait.RetryUntilEvalFuncSuccessOrTimeout(() =>
                    IsKeyboardScrollOffsetNear(900) &&
                    new TextBlock(FindElement.ById("KeyboardScrollChanges")).GetText() == "0");
                VerifyKeyboardScrollOffset(900);

                KeyboardHelper.PressKey(Key.Tab, ModifierKey.Shift);
                Wait.RetryUntilEvalFuncSuccessOrTimeout(() =>
                    new TextBlock(FindElement.ById("KeyboardScrollFocusedIndex")).GetText() == "10");
                Wait.ForIdle();

                Verify.AreEqual("Button", new TextBlock(FindElement.ById("KeyboardScrollFocusedKind")).GetText());
                Verify.AreEqual("10", new TextBlock(FindElement.ById("KeyboardScrollFocusedIndex")).GetText());
                VerifyKeyboardScrollOffset(900,
                    message: "The outer ListView must not pre-scroll using the inner ScrollViewer's focus bounds.");
                VerifyKeyboardScrollOffset(900, "KeyboardScrollOffsetAtFocus",
                    "The outer ListView must stay at 900 when the button inside the inner ScrollViewer receives focus.");
                Verify.AreEqual("0", new TextBlock(FindElement.ById("KeyboardScrollChanges")).GetText(),
                    "Item 10 is already centered in the outer ListView, so the outer ListView must not scroll.");
            }
        }

        [TestMethod]
        public void ListViewShiftTabRecoversWhenLayoutCollapsesPreservedNestedTarget()
        {
            using (var setup = new TestSetupHelper("ListView Keyboard Scrolling Tests"))
            {
                SetCheckBox("VerticalScrolling", true);
                SetCheckBox("NestedFocusTarget", true);
                new ComboBox(FindElement.ById("ScrollLayoutAction")).SelectItemByName("Collapse nested button");
                new ComboBox(FindElement.ById("FocusEntryPosition")).SelectItemByName("Leading");
                new Button(FindElement.ById("ResetKeyboardScrolling")).Invoke();
                Wait.ForIdle();
                new Button(FindElement.ById("PrepareFocusEntryAfter")).Invoke();
                Wait.ForIdle();
                Wait.RetryUntilEvalFuncSuccessOrTimeout(() =>
                    IsKeyboardScrollOffsetNear(1000) &&
                    new TextBlock(FindElement.ById("KeyboardScrollChanges")).GetText() == "0");
                VerifyKeyboardScrollOffset(1000);

                KeyboardHelper.PressKey(Key.Tab, ModifierKey.Shift);
                Wait.RetryUntilEvalFuncSuccessOrTimeout(() =>
                    new TextBlock(FindElement.ById("KeyboardScrollFocusedIndex")).GetText() == "10");
                Wait.ForIdle();

                Verify.AreEqual("Item", new TextBlock(FindElement.ById("KeyboardScrollFocusedKind")).GetText(),
                    "When LayoutUpdated collapses the preserved child, focus must fall back to the item container.");
                Verify.AreEqual("10", new TextBlock(FindElement.ById("KeyboardScrollFocusedIndex")).GetText());
            }
        }

        [TestMethod]
        public void ListViewPinnedHeaderFocusScrollsOnce()
        {
            using (var setup = new TestSetupHelper("ListView Keyboard Scrolling Tests"))
            {
                new CheckBox(FindElement.ById("VerticalScrolling")).Check();
                new CheckBox(FindElement.ById("GroupedItems")).Check();
                new Button(FindElement.ById("ResetKeyboardScrolling")).Invoke();
                Wait.ForIdle();
                new Button(FindElement.ById("PrepareStickyHeader")).Invoke();
                Wait.ForIdle();
                KeyboardHelper.PressKey(Key.Up);
                VerifyKeyboardScrollInput(1);
                Wait.ForIdle();
                Verify.AreEqual("Header", new TextBlock(FindElement.ById("KeyboardScrollFocusedKind")).GetText());
                Verify.AreEqual("1", new TextBlock(FindElement.ById("KeyboardScrollChanges")).GetText(),
                    "Focus on an already pinned header must retain the original single-scroll path.");
            }
        }

        [TestMethod]
        public void ListViewKeyboardFocusClearsZoomedStickyHeader()
        {
            using (var setup = new TestSetupHelper("ListView Keyboard Scrolling Tests"))
            {
                new CheckBox(FindElement.ById("VerticalScrolling")).Check();
                new CheckBox(FindElement.ById("GroupedItems")).Check();
                new CheckBox(FindElement.ById("ZoomContent")).Check();
                new CheckBox(FindElement.ById("ExtendedSelection")).Check();
                new ComboBox(FindElement.ById("SelectionScrollAction")).SelectItemByName("Scroll under zoomed header");
                new Button(FindElement.ById("ResetKeyboardScrolling")).Invoke();
                Wait.ForIdle();
                KeyboardHelper.PressKey(Key.Down, ModifierKey.Shift);
                VerifyKeyboardScrollInput(1);
                Wait.ForIdle();
                Verify.AreEqual("1", new TextBlock(FindElement.ById("KeyboardScrollFocusedIndex")).GetText());
                double focusedTop = double.Parse(
                    new TextBlock(FindElement.ById("KeyboardScrollFocusedTop")).GetText(), CultureInfo.InvariantCulture);
                Verify.IsTrue(focusedTop >= 74.9,
                    $"The focused item must clear the 75-pixel zoomed header, not start at {focusedTop}.");
                double topAtFocus = double.Parse(
                    new TextBlock(FindElement.ById("KeyboardScrollTopAtFocus")).GetText(), CultureInfo.InvariantCulture);
                Verify.IsTrue(topAtFocus >= 74.9,
                    $"Header clearance must be correct before focus, not start at {topAtFocus} and scroll again.");
            }
        }

        // Selects item index 10, positions the viewport relative to it, then moves focus into the list with
        // Tab (from before the list) or Shift+Tab (from after it). Focus is redirected to the selected item, which
        // must reach its padded position in one scroll, before it gets focus.
        // Caller must already be on the "ListView Keyboard Scrolling Tests" page.
        private void VerifyFocusEntry(bool vertical, bool fromAfterList, string position)
        {
            Log.Comment($"Focus entry: vertical={vertical}, fromAfterList={fromAfterList}, position={position}.");
            SetCheckBox("VerticalScrolling", vertical);
            new Button(FindElement.ById("ResetKeyboardScrolling")).Invoke();
            Wait.ForIdle();
            new ComboBox(FindElement.ById("FocusEntryPosition")).SelectItemByName(position);
            new Button(FindElement.ById(fromAfterList ? "PrepareFocusEntryAfter" : "PrepareFocusEntryBefore")).Invoke();
            Wait.ForIdle();

            int itemSize = vertical ? 100 : 200;
            int viewportSize = 3 * itemSize;
            bool itemVisible = position == "Leading" || position == "Trailing";
            double initialOffset =
                position == "Leading" ? 10 * itemSize :
                position == "Trailing" ? 11 * itemSize - viewportSize :
                position == "Before" ? 0 :
                position == "After" ? 15 * itemSize :
                10.5 * itemSize;
            // The item lands 20 pixels away from the viewport edge it is brought in from.
            double expectedOffset = position == "Trailing" || position == "Before" ?
                11 * itemSize - viewportSize + 20 :
                10 * itemSize - 20;
            Wait.RetryUntilEvalFuncSuccessOrTimeout(() =>
                IsKeyboardScrollOffsetNear(initialOffset) &&
                new TextBlock(FindElement.ById("KeyboardScrollChanges")).GetText() == "0");
            VerifyKeyboardScrollOffset(initialOffset);
            Verify.AreEqual("10", new TextBlock(FindElement.ById("KeyboardScrollSelectedIndex")).GetText());
            Verify.AreEqual("-1", new TextBlock(FindElement.ById("KeyboardScrollFocusedIndex")).GetText());

            if (fromAfterList)
            {
                KeyboardHelper.PressKey(Key.Tab, ModifierKey.Shift);
            }
            else
            {
                KeyboardHelper.PressKey(Key.Tab);
            }
            Wait.RetryUntilEvalFuncSuccessOrTimeout(() =>
                new TextBlock(FindElement.ById("KeyboardScrollFocusedIndex")).GetText() == "10");
            Wait.ForIdle();

            Verify.AreEqual("10", new TextBlock(FindElement.ById("KeyboardScrollFocusedIndex")).GetText(),
                "Focus entering the list must go to the selected item.");
            double actualOffset = double.Parse(
                new TextBlock(FindElement.ById("KeyboardScrollOffset")).GetText(), CultureInfo.InvariantCulture);
            string diagnostics =
                $"offset changes={new TextBlock(FindElement.ById("KeyboardScrollChanges")).GetText()}, " +
                $"offset history={new TextBlock(FindElement.ById("KeyboardScrollOffsetHistory")).GetText()}, " +
                $"offset at focus={new TextBlock(FindElement.ById("KeyboardScrollOffsetAtFocus")).GetText()}, " +
                $"focus sequence={new TextBlock(FindElement.ById("KeyboardScrollFocusSequence")).GetText()}, " +
                $"prepared={new TextBlock(FindElement.ById("KeyboardScrollPreparedIndices")).GetText()}";
            Verify.IsTrue(Math.Abs(actualOffset - expectedOffset) < 0.1,
                $"Expected offset {expectedOffset} after focus entered the list, actual {actualOffset}; {diagnostics}.");
            double offsetAtFocus = double.Parse(
                new TextBlock(FindElement.ById("KeyboardScrollOffsetAtFocus")).GetText(), CultureInfo.InvariantCulture);
            Verify.IsTrue(Math.Abs(offsetAtFocus - expectedOffset) < 0.1,
                $"The viewport must already be at {expectedOffset} when the item gets focus, not {offsetAtFocus}; " +
                $"a later correction is visible as a jump; {diagnostics}.");
            Verify.AreEqual("1", new TextBlock(FindElement.ById("KeyboardScrollChanges")).GetText(),
                (itemVisible ?
                    "A fully visible item at the viewport edge must only be moved once, by the focus padding" :
                    "A hidden item must be brought to its padded position in one scroll, not aligned with the edge first") +
                $"; {diagnostics}.");
        }

        [TestMethod]
        public void ListViewCanceledFocusEntryDoesNotScroll()
        {
            using (var setup = new TestSetupHelper("ListView Keyboard Scrolling Tests"))
            {
                new Button(FindElement.ById("ResetKeyboardScrolling")).Invoke();
                Wait.ForIdle();
                // Item 11 is flush with the leading edge, so only the focus padding would move it.
                new ComboBox(FindElement.ById("FocusEntryPosition")).SelectItemByName("Leading");
                new CheckBox(FindElement.ById("CancelFocusEntryInScroller")).Check();
                new Button(FindElement.ById("PrepareFocusEntryBefore")).Invoke();
                Wait.RetryUntilEvalFuncSuccessOrTimeout(() =>
                    IsKeyboardScrollOffsetNear(2000) &&
                    new TextBlock(FindElement.ById("KeyboardScrollChanges")).GetText() == "0");
                VerifyKeyboardScrollOffset(2000);

                KeyboardHelper.PressKey(Key.Tab);
                Wait.ForIdle();

                string diagnostics =
                    $"offset history={new TextBlock(FindElement.ById("KeyboardScrollOffsetHistory")).GetText()}, " +
                    $"focus sequence={new TextBlock(FindElement.ById("KeyboardScrollFocusSequence")).GetText()}";
                Verify.AreEqual("-1", new TextBlock(FindElement.ById("KeyboardScrollFocusedIndex")).GetText(),
                    $"The canceled focus change must leave focus outside the list; {diagnostics}.");
                VerifyKeyboardScrollOffset(2000, message: diagnostics);
                Verify.AreEqual("0", new TextBlock(FindElement.ById("KeyboardScrollChanges")).GetText(),
                    $"The list must not pad an item that focus is not moving to; {diagnostics}.");
            }
        }

        [TestMethod]
        public void ListViewFocusEntryPadsMarginedItemSlotOnce()
        {
            using (var setup = new TestSetupHelper("ListView Keyboard Scrolling Tests"))
            {
                foreach (bool vertical in new[] { false, true })
                foreach (string margin in new[] { "Extends 20 past its slot", "Inset 10 in its slot" })
                foreach (string position in new[] { "Before", "After" })
                {
                    Log.Comment($"Margined focus entry: vertical={vertical}, margin={margin}, position={position}.");
                    SetCheckBox("VerticalScrolling", vertical);
                    new ComboBox(FindElement.ById("ItemMargin")).SelectItemByName(margin);
                    new Button(FindElement.ById("ResetKeyboardScrolling")).Invoke();
                    Wait.ForIdle();
                    new ComboBox(FindElement.ById("FocusEntryPosition")).SelectItemByName(position);
                    new Button(FindElement.ById("PrepareFocusEntryBefore")).Invoke();

                    int itemSize = vertical ? 100 : 200;
                    int viewportSize = vertical ? 300 : 600;
                    double initialOffset = position == "Before" ? 0 : 15 * itemSize;
                    Wait.RetryUntilEvalFuncSuccessOrTimeout(() =>
                        IsKeyboardScrollOffsetNear(initialOffset) &&
                        new TextBlock(FindElement.ById("KeyboardScrollChanges")).GetText() == "0");
                    VerifyKeyboardScrollOffset(initialOffset);

                    KeyboardHelper.PressKey(Key.Tab);
                    Wait.RetryUntilEvalFuncSuccessOrTimeout(() =>
                        new TextBlock(FindElement.ById("KeyboardScrollFocusedIndex")).GetText() == "10");
                    Wait.ForIdle();

                    // Item 10's slot is [10, 11) cells. The drawn item either extends 20 past its trailing edge or starts 10
                    // into it, and the focus padding adds 20 around the drawn item.
                    bool extends = margin.StartsWith("Extends");
                    double slotStart = 10 * itemSize;
                    double slotEnd = slotStart + itemSize;
                    double expectedOffset = position == "Before" ?
                        slotEnd + (extends ? 40 : 20) - viewportSize :
                        slotStart - (extends ? 20 : 10);
                    string diagnostics =
                        $"offset history={new TextBlock(FindElement.ById("KeyboardScrollOffsetHistory")).GetText()}, " +
                        $"offset at focus={new TextBlock(FindElement.ById("KeyboardScrollOffsetAtFocus")).GetText()}";
                    Verify.AreEqual("10", new TextBlock(FindElement.ById("KeyboardScrollFocusedIndex")).GetText());
                    VerifyKeyboardScrollOffset(expectedOffset, message: diagnostics);
                    VerifyKeyboardScrollOffset(expectedOffset, "KeyboardScrollOffsetAtFocus", diagnostics);
                    Verify.AreEqual("1", new TextBlock(FindElement.ById("KeyboardScrollChanges")).GetText(),
                        $"The item must land at its padded position in one scroll, measured from the panel's slot; {diagnostics}.");
                }
            }
        }

        [TestMethod]
        public void ListViewLocalTabEntryRealizesItemWithPaddingOnce()
        {
            using (var setup = new TestSetupHelper("ListView Keyboard Scrolling Tests"))
            {
                SetCheckBox("VerticalScrolling", true);
                SetCheckBox("LocalTabNavigation", true);
                SetCheckBox("ListHeaderFooter", true);
                foreach (bool fromAfterList in new[] { false, true })
                {
                    Log.Comment($"Local tab entry: fromAfterList={fromAfterList}.");
                    new Button(FindElement.ById("ResetKeyboardScrolling")).Invoke();
                    Wait.ForIdle();

                    // Scroll far from the target (the first item for Tab, the last for Shift+Tab), so it must be realized.
                    new ComboBox(FindElement.ById("FocusEntryPosition")).SelectItemByName(fromAfterList ? "Before" : "After");
                    new Button(FindElement.ById(fromAfterList ? "PrepareFocusEntryAfter" : "PrepareFocusEntryBefore")).Invoke();
                    double initialOffset = fromAfterList ? 0 : 1500;
                    Wait.RetryUntilEvalFuncSuccessOrTimeout(() =>
                        IsKeyboardScrollOffsetNear(initialOffset) &&
                        new TextBlock(FindElement.ById("KeyboardScrollChanges")).GetText() == "0");
                    VerifyKeyboardScrollOffset(initialOffset);
                    Log.Comment("Target realized before Tab: " + new TextBlock(FindElement.ById(
                        fromAfterList ? "KeyboardScrollLastContainerRealizedNow" : "KeyboardScrollFirstContainerRealizedNow")).GetText());

                    KeyboardHelper.PressKey(Key.Tab, fromAfterList ? ModifierKey.Shift : ModifierKey.None);
                    string targetIndex = fromAfterList ? "38" : "0";
                    Wait.RetryUntilEvalFuncSuccessOrTimeout(() =>
                        new TextBlock(FindElement.ById("KeyboardScrollFocusedIndex")).GetText() == targetIndex);
                    Wait.ForIdle();

                    // The 60-pixel list header and footer leave room for the 20-pixel focus padding beyond the target.
                    double expectedOffset = fromAfterList ? 60 + 39 * 100 + 20 - 300 : 60 - 20;
                    string diagnostics =
                        $"offset history={new TextBlock(FindElement.ById("KeyboardScrollOffsetHistory")).GetText()}, " +
                        $"offset at focus={new TextBlock(FindElement.ById("KeyboardScrollOffsetAtFocus")).GetText()}, " +
                        $"focus sequence={new TextBlock(FindElement.ById("KeyboardScrollFocusSequence")).GetText()}";
                    Verify.AreEqual(targetIndex, new TextBlock(FindElement.ById("KeyboardScrollFocusedIndex")).GetText(),
                        $"Local tab navigation must enter at the edge item; {diagnostics}.");
                    VerifyKeyboardScrollOffset(expectedOffset, message: diagnostics);
                    VerifyKeyboardScrollOffset(expectedOffset, "KeyboardScrollOffsetAtFocus", diagnostics);
                    Verify.AreEqual("1", new TextBlock(FindElement.ById("KeyboardScrollChanges")).GetText(),
                        $"Realizing the tab target must scroll directly to its padded position; {diagnostics}.");
                }
            }
        }

        [TestMethod]
        public void ListViewKeyboardScrollingDoesNotDuplicateEvents()
        {
            using (var setup = new TestSetupHelper("ListView Keyboard Scrolling Tests"))
            {
                new Button(FindElement.ById("ResetKeyboardScrolling")).Invoke();
                Wait.ForIdle();
                int keysProcessed = 0;
                double previousOffset = 0;
                for (int index = 1; index <= 5; index++)
                {
                    KeyboardHelper.PressKey(Key.Right);
                    double expectedOffset = Math.Max(0, (index + 1) * 200 - 600 + 20);
                    VerifyKeyboardScroll(index, previousOffset, expectedOffset, expectedKeysProcessed: ++keysProcessed);
                    VerifyKeyboardScrollEvents(previousOffset != expectedOffset, 1);
                    previousOffset = expectedOffset;
                }
                for (int index = 4; index >= 0; index--)
                {
                    KeyboardHelper.PressKey(Key.Left);
                    double expectedOffset = Math.Min(previousOffset, Math.Max(0, index * 200 - 20));
                    VerifyKeyboardScroll(index, previousOffset, expectedOffset, expectedKeysProcessed: ++keysProcessed);
                    VerifyKeyboardScrollEvents(previousOffset != expectedOffset, 1);
                    previousOffset = expectedOffset;
                }
                KeyboardHelper.PressKey(Key.Left);
                VerifyKeyboardScroll(0, 0, 0, expectedKeysProcessed: ++keysProcessed);
                VerifyKeyboardScrollEvents(false, 0);
            }
        }

        private void VerifyKeyboardScrollEvents(bool scrolled, int focusChanges, bool paging = false,
            int? maximumViewportEvents = null, int? maximumPreparedContainers = null)
        {
            Wait.ForIdle();
            string expectedFocusChanges = focusChanges.ToString(CultureInfo.InvariantCulture);
            foreach (string id in new[]
            {
                "KeyboardScrollBringRequests", "KeyboardScrollAncestorRequests",
                "KeyboardScrollSelectionChanges", "KeyboardScrollFocusChanges"
            })
            {
                string actual = new TextBlock(FindElement.ById(id)).GetText();
                if (actual != expectedFocusChanges)
                {
                    Verify.AreEqual(expectedFocusChanges, actual,
                        $"Each focus change must produce one notification per route, not duplicate {id} notifications. " +
                        $"Focus sequence={new TextBlock(FindElement.ById("KeyboardScrollFocusSequence")).GetText()}.");
                }
            }
            foreach (string id in new[] { "KeyboardScrollViewChangingEvents", "KeyboardScrollViewChangedEvents" })
            {
                string count = new TextBlock(FindElement.ById(id)).GetText();
                if (paging)
                {
                    Verify.IsTrue(int.Parse(count, CultureInfo.InvariantCulture) <= (maximumViewportEvents ?? 4),
                        $"Paging must not exceed its realization/restoration/alignment work: {id}={count}.");
                }
                else
                {
                    Verify.AreEqual(scrolled ? "1" : "0", count,
                        $"Scrolling must produce one {id} notification; no-op navigation must produce none.");
                }
            }
            int preparedContainers = int.Parse(
                new TextBlock(FindElement.ById("KeyboardScrollPreparedContainers")).GetText(), CultureInfo.InvariantCulture);
            int maxPrepared = maximumPreparedContainers ?? (paging ? 12 : 2);
            if (preparedContainers > maxPrepared)
            {
                Verify.IsTrue(preparedContainers <= maxPrepared,
                    $"One navigation key must not cause excessive container preparation: {preparedContainers}; " +
                    $"indices={new TextBlock(FindElement.ById("KeyboardScrollPreparedIndices")).GetText()}.");
            }
        }

        [TestMethod]
        public void ListViewKeyboardScrollingDoesNotForceLayoutWithoutScrolling()
        {
            using (var setup = new TestSetupHelper("ListView Keyboard Scrolling Tests"))
            {
                new CheckBox(FindElement.ById("ProbeLayout")).Check();
                new Button(FindElement.ById("ResetKeyboardScrolling")).Invoke();
                Wait.ForIdle();
                int keysProcessed = 0;
                foreach (var step in new[]
                {
                    (Key: Key.Right, Index: 1, Previous: 0, Offset: 0, Measures: "0"),
                    (Key: Key.Right, Index: 2, Previous: 0, Offset: 20, Measures: "1"),
                    (Key: Key.Left, Index: 1, Previous: 20, Offset: 20, Measures: "0"),
                    (Key: Key.Left, Index: 0, Previous: 20, Offset: 0, Measures: "1"),
                    (Key: Key.Left, Index: 0, Previous: 0, Offset: 0, Measures: "0")
                })
                {
                    KeyboardHelper.PressKey(step.Key);
                    VerifyKeyboardScroll(step.Index, step.Previous, step.Offset, expectedKeysProcessed: ++keysProcessed);
                    Verify.AreEqual(step.Measures, new TextBlock(FindElement.ById("KeyboardScrollLayoutAtKeyDown")).GetText(),
                        "Only a changed viewport may synchronously flush pending layout, once.");
                }
            }
        }

        [TestMethod]
        public void ListViewKeyboardScrollingKeepsStickyHeadersClear()
        {
            using (var setup = new TestSetupHelper("ListView Keyboard Scrolling Tests"))
            {
                new CheckBox(FindElement.ById("VerticalScrolling")).Check();
                new CheckBox(FindElement.ById("GroupedItems")).Check();
                new Button(FindElement.ById("ResetKeyboardScrolling")).Invoke();
                Wait.ForIdle();
                for (int index = 1; index <= 5; index++)
                {
                    KeyboardHelper.PressKey(Key.Down);
                }
                KeyboardHelper.PressKey(Key.Up);
                KeyboardHelper.PressKey(Key.Up);
                Verify.AreEqual("3", new TextBlock(FindElement.ById("KeyboardScrollSelectedIndex")).GetText());
                Verify.AreEqual("3", new TextBlock(FindElement.ById("KeyboardScrollFocusedIndex")).GetText());
                double focusedTop = double.Parse(
                    new TextBlock(FindElement.ById("KeyboardScrollFocusedTop")).GetText(), CultureInfo.InvariantCulture);
                Verify.IsTrue(focusedTop >= 49.9,
                    $"The focused item must clear the 50-pixel sticky header, not start at {focusedTop}.");
            }
        }

        [TestMethod]
        public void ListViewGroupedKeyboardScrollingDoesNotJump()
        {
            VerifyGroupedArrowScrolling(partialViewport: false);
        }

        [TestMethod]
        public void ListViewGroupedKeyboardScrollingWithPartialViewportDoesNotJump()
        {
            VerifyGroupedArrowScrolling(partialViewport: true);
        }

        private void VerifyGroupedArrowScrolling(bool partialViewport)
        {
            using (var setup = new TestSetupHelper("ListView Keyboard Scrolling Tests"))
            {
                SetCheckBox("GroupedItems", true);
                SetCheckBox("PartialViewport", partialViewport);
                foreach (var configuration in new[]
                {
                    (Vertical: true, CacheLength: "0"), (Vertical: true, CacheLength: "2"),
                    (Vertical: false, CacheLength: "0"), (Vertical: false, CacheLength: "2")
                })
                {
                    Log.Comment($"Grouped arrows: vertical={configuration.Vertical}, cache={configuration.CacheLength}, partial={partialViewport}.");
                    SetCheckBox("VerticalScrolling", configuration.Vertical);
                    new ComboBox(FindElement.ById("CacheLength")).SelectItemByName(configuration.CacheLength);
                    new Button(FindElement.ById("ResetKeyboardScrolling")).Invoke();
                    Wait.ForIdle();

                    int itemSize = configuration.Vertical ? 100 : 200;
                    int viewportSize = 3 * itemSize - (partialViewport ? 50 : 0);
                    int maximumOffset = 39 * itemSize + (configuration.Vertical ? 150 : 0) - viewportSize;
                    int keysProcessed = 0;
                    double previousOffset = 0;
                    for (int index = 1; index < 39; index++)
                    {
                        if (index % 13 == 0)
                        {
                            previousOffset = VerifyGroupedHeaderNavigation(
                                configuration.Vertical ? Key.Down : Key.Right, index / 13, index - 1,
                                configuration.Vertical, viewportSize, previousOffset, ++keysProcessed);
                        }
                        int itemStart = index * itemSize + (configuration.Vertical ? 50 * (index / 13 + 1) : 0);
                        double expectedOffset = Math.Min(maximumOffset,
                            itemStart - (configuration.Vertical ? 50 : 20) < previousOffset ?
                                Math.Max(0, itemStart - (configuration.Vertical ? 50 : 20)) :
                                Math.Max(previousOffset, itemStart + itemSize + 20 - viewportSize));
                        KeyboardHelper.PressKey(configuration.Vertical ? Key.Down : Key.Right);
                        VerifyKeyboardScroll(index, previousOffset, expectedOffset, expectedKeysProcessed: ++keysProcessed);
                        if (index == 13 || index == 26)
                        {
                            VerifyKeyboardScrollEvents(previousOffset != expectedOffset, 1);
                        }
                        previousOffset = expectedOffset;
                    }
                    KeyboardHelper.PressKey(configuration.Vertical ? Key.Down : Key.Right);
                    VerifyKeyboardScroll(38, previousOffset, previousOffset, expectedKeysProcessed: ++keysProcessed);
                    VerifyKeyboardScrollEvents(false, 0);

                    for (int index = 37; index >= 0; index--)
                    {
                        if ((index + 1) % 13 == 0)
                        {
                            previousOffset = VerifyGroupedHeaderNavigation(
                                configuration.Vertical ? Key.Up : Key.Left, (index + 1) / 13, index + 1,
                                configuration.Vertical, viewportSize, previousOffset, ++keysProcessed);
                        }
                        int itemStart = index * itemSize + (configuration.Vertical ? 50 * (index / 13 + 1) : 0);
                        double expectedOffset = Math.Min(previousOffset,
                            Math.Max(0, itemStart - (configuration.Vertical ? 50 : 20)));
                        KeyboardHelper.PressKey(configuration.Vertical ? Key.Up : Key.Left);
                        var snapshot = VerifyKeyboardScroll(index, previousOffset, expectedOffset,
                            expectedKeysProcessed: ++keysProcessed);
                        if (configuration.Vertical)
                        {
                            double focusedTop = double.Parse(snapshot.FocusedTop, CultureInfo.InvariantCulture);
                            Verify.IsTrue(focusedTop >= 49.9,
                                $"Item {index} must clear its sticky header, not start at {focusedTop}.");
                        }
                        if (index == 12 || index == 25)
                        {
                            VerifyKeyboardScrollEvents(previousOffset != expectedOffset, 1);
                        }
                        previousOffset = expectedOffset;
                    }
                    KeyboardHelper.PressKey(configuration.Vertical ? Key.Up : Key.Left);
                    var headerSnapshot = VerifyKeyboardScroll(0, 0, 0, expectedKeysProcessed: ++keysProcessed);
                    Verify.AreEqual("Header", headerSnapshot.FocusedKind);
                    KeyboardHelper.PressKey(configuration.Vertical ? Key.Up : Key.Left);
                    VerifyKeyboardScroll(0, 0, 0, expectedKeysProcessed: ++keysProcessed);
                    VerifyKeyboardScrollEvents(false, 0);
                }
            }
        }

        private double VerifyGroupedHeaderNavigation(Key key, int groupIndex, int selectedIndex,
            bool vertical, int viewportSize, double previousOffset, int expectedKeysProcessed)
        {
            int headerStart = groupIndex * (vertical ? 1350 : 2600);
            double expectedOffset = Math.Max(0,
                headerStart - 20 < previousOffset ? headerStart - 20 :
                    Math.Max(previousOffset, headerStart + (vertical ? 50 : 80) + 20 - viewportSize));
            KeyboardHelper.PressKey(key);
            var snapshot = VerifyKeyboardScroll(selectedIndex, previousOffset, expectedOffset,
                expectedKeysProcessed: expectedKeysProcessed);
            if (snapshot.FocusedKind != "Header")
            {
                Verify.AreEqual("Header", snapshot.FocusedKind,
                    $"Group {groupIndex}, key={key}, vertical={vertical}, previousOffset={previousOffset}, " +
                    $"offset={snapshot.Offset}, selected={snapshot.SelectedIndex}, " +
                    $"focus sequence={new TextBlock(FindElement.ById("KeyboardScrollFocusSequence")).GetText()}.");
            }
            return expectedOffset;
        }

        [TestMethod]
        public void ListViewGroupedKeyboardScrollingDoesNotForceLayoutWithoutScrolling()
        {
            using (var setup = new TestSetupHelper("ListView Keyboard Scrolling Tests"))
            {
                new CheckBox(FindElement.ById("GroupedItems")).Check();
                new CheckBox(FindElement.ById("VerticalScrolling")).Check();
                new CheckBox(FindElement.ById("ProbeLayout")).Check();
                new Button(FindElement.ById("ResetKeyboardScrolling")).Invoke();
                Wait.ForIdle();
                int keysProcessed = 0;
                foreach (var step in new[]
                {
                    (Key: Key.Down, Index: 1, Previous: 0, Offset: 0, Measures: "0"),
                    (Key: Key.Down, Index: 2, Previous: 0, Offset: 70, Measures: "1"),
                    (Key: Key.Up, Index: 1, Previous: 70, Offset: 70, Measures: "0"),
                    (Key: Key.Up, Index: 0, Previous: 70, Offset: 0, Measures: "1"),
                    (Key: Key.Up, Index: 0, Previous: 0, Offset: 0, Measures: "0")
                })
                {
                    KeyboardHelper.PressKey(step.Key);
                    VerifyKeyboardScroll(step.Index, step.Previous, step.Offset, expectedKeysProcessed: ++keysProcessed);
                    Verify.AreEqual(step.Measures,
                        new TextBlock(FindElement.ById("KeyboardScrollLayoutAtKeyDown")).GetText(),
                        "Grouped navigation must not flush layout unless it requests an offset change.");
                }
            }
        }

        [TestMethod]
        public void ListViewGroupedKeyboardScrollingHonorsVaryingHeaderHeights()
        {
            using (var setup = new TestSetupHelper("ListView Keyboard Scrolling Tests"))
            {
                new CheckBox(FindElement.ById("GroupedItems")).Check();
                new CheckBox(FindElement.ById("VerticalScrolling")).Check();
                new CheckBox(FindElement.ById("VaryHeaderHeights")).Check();
                new Button(FindElement.ById("ResetKeyboardScrolling")).Invoke();
                Wait.ForIdle();
                // Measure preceding groups so exact offsets do not depend on estimates for unseen headers.
                int keysProcessed = 0;
                double visitedOffset = 0;
                for (int index = 1; index <= 12; index++)
                {
                    double expectedOffset = Math.Max(0, 50 + (index + 1) * 100 + 20 - 300);
                    KeyboardHelper.PressKey(Key.Down);
                    VerifyKeyboardScroll(index, visitedOffset, expectedOffset, expectedKeysProcessed: ++keysProcessed);
                    visitedOffset = expectedOffset;
                }
                KeyboardHelper.PressKey(Key.Down);
                VerifyKeyboardScroll(12, 1070, 1150, expectedKeysProcessed: ++keysProcessed);
                KeyboardHelper.PressKey(Key.Down);
                VerifyKeyboardScroll(13, 1150, 1250, expectedKeysProcessed: ++keysProcessed);
                KeyboardHelper.PressKey(Key.End);
                VerifyKeyboardScroll(38, 1250, 3840, maximumOffsetChanges: 2, expectedKeysProcessed: ++keysProcessed);
                double previousOffset = 3840;
                for (int index = 37; index >= 26; index--)
                {
                    double expectedOffset = Math.Min(previousOffset, index * 100 + 130);
                    KeyboardHelper.PressKey(Key.Up);
                    VerifyKeyboardScroll(index, previousOffset, expectedOffset, expectedKeysProcessed: ++keysProcessed);
                    previousOffset = expectedOffset;
                }
                KeyboardHelper.PressKey(Key.Up);
                var headerSnapshot = VerifyKeyboardScroll(26, previousOffset, 2710, expectedKeysProcessed: ++keysProcessed);
                Verify.AreEqual("Header", headerSnapshot.FocusedKind);
                KeyboardHelper.PressKey(Key.Up);
                var itemSnapshot = VerifyKeyboardScroll(25, 2710, 2550, expectedKeysProcessed: ++keysProcessed);
                double focusedTop = double.Parse(itemSnapshot.FocusedTop, CultureInfo.InvariantCulture);
                Verify.IsTrue(Math.Abs(focusedTop - 80) < 0.1,
                    "Crossing backward into a group must use that group's 80-pixel header, not the previous 110-pixel header.");
            }
        }

        [TestMethod]
        public void ListViewGroupedKeyboardScrollingWithFocusScrollingDisabled()
        {
            using (var setup = new TestSetupHelper("ListView Keyboard Scrolling Tests"))
            {
                new CheckBox(FindElement.ById("GroupedItems")).Check();
                new CheckBox(FindElement.ById("VerticalScrolling")).Check();
                new CheckBox(FindElement.ById("DisableFocusScrolling")).Check();
                new Button(FindElement.ById("ResetKeyboardScrolling")).Invoke();
                Wait.ForIdle();
                double previousOffset = 0;
                for (int index = 1; index <= 5; index++)
                {
                    double expectedOffset = Math.Max(0, 50 + (index + 1) * 100 - 300);
                    KeyboardHelper.PressKey(Key.Down);
                    VerifyKeyboardScroll(index, previousOffset, expectedOffset);
                    previousOffset = expectedOffset;
                }
            }
        }

        [TestMethod]
        public void ListViewGroupedKeyboardScrollingUpFromEndDoesNotJump()
        {
            using (var setup = new TestSetupHelper("ListView Keyboard Scrolling Tests"))
            {
                SetCheckBox("GroupedItems", true);
                SetCheckBox("VerticalScrolling", true);
                foreach (string cacheLength in new[] { "0", "2" })
                {
                    new ComboBox(FindElement.ById("CacheLength")).SelectItemByName(cacheLength);
                    new Button(FindElement.ById("ResetKeyboardScrolling")).Invoke();
                    Wait.ForIdle();
                    KeyboardHelper.PressKey(Key.End);
                    VerifyKeyboardScroll(38, 0, 3750, maximumOffsetChanges: 2);
                    double previousOffset = 3750;
                    for (int index = 37; index >= 26; index--)
                    {
                        double expectedOffset = Math.Min(previousOffset, index * 100 + 100);
                        KeyboardHelper.PressKey(Key.Up);
                        VerifyKeyboardScroll(index, previousOffset, expectedOffset);
                        previousOffset = expectedOffset;
                    }
                }
            }
        }

        [TestMethod]
        public void ListViewGroupedKeyboardScrollingPageAndEndpointKeysDoNotJump()
        {
            using (var setup = new TestSetupHelper("ListView Keyboard Scrolling Tests"))
            {
                SetCheckBox("GroupedItems", true);
                foreach (bool vertical in new[] { false, true })
                {
                    SetCheckBox("VerticalScrolling", vertical);
                    new Button(FindElement.ById("ResetKeyboardScrolling")).Invoke();
                    Wait.ForIdle();
                    int keysProcessed = 0;
                    double previousOffset = 0;
                    foreach (var step in new[]
                    {
                        (Key: Key.PageDown, Index: vertical ? 1 : 2, Offset: vertical ? 0 : 20),
                        (Key: Key.PageDown, Index: vertical ? 4 : 5, Offset: vertical ? 270 : 620),
                        (Key: Key.PageUp, Index: vertical ? 3 : 4, Offset: vertical ? 270 : 620),
                        (Key: Key.Home, Index: 0, Offset: 0),
                        (Key: Key.End, Index: 38, Offset: vertical ? 3750 : 7200),
                        (Key: Key.End, Index: 38, Offset: vertical ? 3750 : 7200),
                        (Key: Key.Home, Index: 0, Offset: 0)
                    })
                    {
                        Log.Comment($"Grouped key: vertical={vertical}, key={step.Key}, target={step.Index}, from={previousOffset}.");
                        bool paging = step.Key == Key.PageDown || step.Key == Key.PageUp;
                        KeyboardHelper.PressKey(step.Key);
                        var snapshot = VerifyKeyboardScroll(step.Index, previousOffset, step.Offset,
                            paging: paging, maximumOffsetChanges: paging ? 5 : 2, expectedKeysProcessed: ++keysProcessed);
                        Verify.AreEqual(step.Index.ToString(CultureInfo.InvariantCulture), snapshot.FocusedIndex);
                        if (paging)
                        {
                            VerifyKeyboardScrollEvents(previousOffset != step.Offset, 1, paging: true,
                                maximumViewportEvents: 5);
                        }
                        previousOffset = step.Offset;
                    }
                }
            }
        }

        [TestMethod]
        public void ListViewGroupedKeyboardScrollingHonorsHeaderAndFocusSettings()
        {
            using (var setup = new TestSetupHelper("ListView Keyboard Scrolling Tests"))
            {
                SetCheckBox("GroupedItems", true);
                SetCheckBox("VerticalScrolling", true);
                SetCheckBox("PartialViewport", true);
                SetCheckBox("LargeFocusMargin", true);
                foreach (bool sticky in new[] { true, false })
                foreach (bool scaled in new[] { false, true })
                {
                    SetCheckBox("DisableStickyHeaders", !sticky);
                    SetCheckBox("ScaleItems", scaled);
                    var baselinePreparations = new int[8];
                    if (scaled)
                    {
                        // Compare against ordinary realization with the synchronous focus path disabled.
                        SetCheckBox("DisableFocusScrolling", true);
                        new Button(FindElement.ById("ResetKeyboardScrolling")).Invoke();
                        Wait.ForIdle();
                        for (int index = 1; index <= 8; index++)
                        {
                            KeyboardHelper.PressKey(Key.Down);
                            VerifyKeyboardScrollInput(index);
                            Wait.ForIdle();
                            Verify.AreEqual(index.ToString(CultureInfo.InvariantCulture),
                                new TextBlock(FindElement.ById("KeyboardScrollSelectedIndex")).GetText());
                            baselinePreparations[index - 1] = int.Parse(
                                new TextBlock(FindElement.ById("KeyboardScrollPreparedContainers")).GetText(),
                                CultureInfo.InvariantCulture);
                            Log.Comment($"Ordinary scaled realization: sticky={sticky}, index={index}, " +
                                $"prepared={baselinePreparations[index - 1]}, " +
                                $"indices={new TextBlock(FindElement.ById("KeyboardScrollPreparedIndices")).GetText()}.");
                            Verify.IsTrue(baselinePreparations[index - 1] <= 3,
                                "Ordinary uncached realization must remain bounded.");
                        }
                        SetCheckBox("DisableFocusScrolling", false);
                    }
                    new Button(FindElement.ById("ResetKeyboardScrolling")).Invoke();
                    Wait.ForIdle();
                    double previousOffset = 0;
                    for (int index = 1; index <= 8; index++)
                    {
                        Log.Comment($"Grouped settings: sticky={sticky}, scaled={scaled}, index={index}.");
                        // Uncached scaled targets first use their 100-pixel layout height for realization.
                        double expectedOffset = Math.Max(previousOffset, 50 + index * 100 + (scaled ? 100 : 140) - 250);
                        KeyboardHelper.PressKey(Key.Down);
                        VerifyKeyboardScroll(index, previousOffset, expectedOffset);
                        VerifyKeyboardScrollEvents(previousOffset != expectedOffset, 1,
                            maximumPreparedContainers: scaled ? baselinePreparations[index - 1] : 2);
                        previousOffset = expectedOffset;
                    }
                    for (int index = 7; index >= 0; index--)
                    {
                        double expectedOffset = Math.Min(previousOffset, 50 + index * 100 - (sticky ? 50 : 40));
                        KeyboardHelper.PressKey(Key.Up);
                        VerifyKeyboardScroll(index, previousOffset, expectedOffset);
                        previousOffset = expectedOffset;
                    }
                }
            }
        }

        [TestMethod]
        public void ListViewGroupedKeyboardScrollingHonorsFocusHandlers()
        {
            using (var setup = new TestSetupHelper("ListView Keyboard Scrolling Tests"))
            {
                SetCheckBox("GroupedItems", true);
                SetCheckBox("VerticalScrolling", true);
                foreach (string setting in new[]
                {
                    "CancelFocusChanges", "RedirectFocusChanges", "DisableFocusScrollingDuringFocus"
                })
                {
                    SetCheckBox("CancelFocusChanges", setting == "CancelFocusChanges");
                    SetCheckBox("RedirectFocusChanges", setting == "RedirectFocusChanges");
                    SetCheckBox("DisableFocusScrollingDuringFocus", setting == "DisableFocusScrollingDuringFocus");
                    foreach (var step in new[]
                    {
                        // The list scrolls the newly selected item to its padded position before focus moves, so focus
                        // handlers that cancel, redirect, or stop focus scrolling do not change where it lands.
                        (Key: Key.Down, Index: 3, Offset: 170),
                        (Key: Key.PageDown, Index: 4, Offset: 270),
                        (Key: Key.PageUp, Index: 1, Offset: 70),
                        (Key: Key.Home, Index: 0, Offset: 0),
                        (Key: Key.End, Index: 38, Offset: 3750)
                    })
                    {
                        new Button(FindElement.ById("ResetKeyboardScrolling")).Invoke();
                        Wait.ForIdle();
                        KeyboardHelper.PressKey(step.Key);
                        bool paging = step.Key == Key.PageDown || step.Key == Key.PageUp;
                        var snapshot = VerifyKeyboardScroll(step.Index, 70, step.Offset,
                            paging: paging, maximumOffsetChanges: paging ? 5 : 2);
                        int expectedFocus = setting == "CancelFocusChanges" ? 2 :
                            setting == "RedirectFocusChanges" ? -1 : step.Index;
                        Verify.AreEqual(expectedFocus.ToString(CultureInfo.InvariantCulture),
                            snapshot.FocusedIndex);
                    }
                }
            }
        }

        [TestMethod]
        public void ListViewKeyboardScrollingToUnrealizedItem()
        {
            using (var setup = new TestSetupHelper("ListView Keyboard Scrolling Tests"))
            {
                new Button(FindElement.ById("ResetKeyboardScrolling")).Invoke();
                Wait.ForIdle();
                Verify.AreEqual("False", new TextBlock(FindElement.ById("KeyboardScrollLastContainerRealized")).GetText(),
                    "The last item must not be realized before navigating to it.");
                KeyboardHelper.PressKey(Key.End);
                Wait.ForIdle();
                Verify.AreEqual("38", new TextBlock(FindElement.ById("KeyboardScrollSelectedIndex")).GetText());
                Verify.AreEqual("38", new TextBlock(FindElement.ById("KeyboardScrollFocusedIndex")).GetText());
                VerifyKeyboardScrollOffset(7200);
                KeyboardHelper.PressKey(Key.Home);
                Wait.ForIdle();
                Verify.AreEqual("0", new TextBlock(FindElement.ById("KeyboardScrollSelectedIndex")).GetText());
                Verify.AreEqual("0", new TextBlock(FindElement.ById("KeyboardScrollFocusedIndex")).GetText());
                VerifyKeyboardScrollOffset(0);
            }
        }

        [TestMethod]
        public void ListViewKeyboardScrollingToUnrealizedItemWithRoomForPaddingScrollsOnce()
        {
            using (var setup = new TestSetupHelper("ListView Keyboard Scrolling Tests"))
            {
                // The 60-pixel list header and footer leave room for the padding, so no clamping hides a second scroll.
                SetCheckBox("ListHeaderFooter", true);
                foreach (bool vertical in new[] { false, true })
                {
                    Log.Comment($"Unrealized Home/End target with a list header and footer: vertical={vertical}.");
                    SetCheckBox("VerticalScrolling", vertical);
                    new Button(FindElement.ById("ResetKeyboardScrolling")).Invoke();
                    Wait.ForIdle();
                    Verify.AreEqual("False", new TextBlock(FindElement.ById("KeyboardScrollLastContainerRealized")).GetText(),
                        "The last item must not be realized before navigating to it.");

                    int itemSize = vertical ? 100 : 200;
                    int viewportSize = vertical ? 300 : 600;
                    double endOffset = 60 + 39 * itemSize + 20 - viewportSize;
                    KeyboardHelper.PressKey(Key.End);
                    VerifyKeyboardScroll(38, 0, endOffset);
                    // Home brings the list's own header into view too.
                    KeyboardHelper.PressKey(Key.Home);
                    VerifyKeyboardScroll(0, endOffset, 0);
                }
            }
        }

        [TestMethod]
        public void ListViewKeyboardScrollingHonorsLargeFocusMargin()
        {
            using (var setup = new TestSetupHelper("ListView Keyboard Scrolling Tests"))
            {
                new CheckBox(FindElement.ById("LargeFocusMargin")).Check();
                new Button(FindElement.ById("ResetKeyboardScrolling")).Invoke();
                Wait.ForIdle();
                double previousOffset = 0;
                for (int index = 1; index <= 5; index++)
                {
                    KeyboardHelper.PressKey(Key.Right);
                    double expectedOffset = Math.Max(0, (index + 1) * 200 - 600 + 40);
                    VerifyKeyboardScroll(index, previousOffset, expectedOffset);
                    previousOffset = expectedOffset;
                }
            }
        }

        [TestMethod]
        public void ListViewKeyboardScrollingWhenFocusIsRedirected()
        {
            using (var setup = new TestSetupHelper("ListView Keyboard Scrolling Tests"))
            {
                new CheckBox(FindElement.ById("RedirectFocusChanges")).Check();
                new Button(FindElement.ById("ResetKeyboardScrolling")).Invoke();
                Wait.ForIdle();
                KeyboardHelper.PressKey(Key.Right);
                // The newly selected item is scrolled to its padded position before the app redirects focus.
                VerifyKeyboardScroll(3, 20, 220);
                Verify.AreEqual("-1", new TextBlock(FindElement.ById("KeyboardScrollFocusedIndex")).GetText(),
                    "App-directed focus must remain outside the list.");
            }
        }

        [TestMethod]
        public void ListViewKeyboardScrollingHonorsFocusHandlerDisablingScrolling()
        {
            using (var setup = new TestSetupHelper("ListView Keyboard Scrolling Tests"))
            {
                new CheckBox(FindElement.ById("DisableFocusScrollingDuringFocus")).Check();
                new Button(FindElement.ById("ResetKeyboardScrolling")).Invoke();
                Wait.ForIdle();
                KeyboardHelper.PressKey(Key.Right);
                // The newly selected item is scrolled to its padded position before GettingFocus runs.
                VerifyKeyboardScroll(3, 20, 220);
            }
        }

        // Animated setup scrolls can settle a fraction of a pixel away from the requested offset.
        private static bool IsKeyboardScrollOffsetNear(double expectedOffset, string elementId = "KeyboardScrollOffset")
        {
            return double.TryParse(new TextBlock(FindElement.ById(elementId)).GetText(), NumberStyles.Float,
                CultureInfo.InvariantCulture, out double offset) && Math.Abs(offset - expectedOffset) < 0.1;
        }

        private static void VerifyKeyboardScrollOffset(double expectedOffset,
            string elementId = "KeyboardScrollOffset", string message = null)
        {
            Verify.IsTrue(IsKeyboardScrollOffsetNear(expectedOffset, elementId),
                $"{message} Expected {elementId} near {expectedOffset}, actual " +
                $"{new TextBlock(FindElement.ById(elementId)).GetText()}.");
        }

        private struct KeyboardScrollSnapshot
        {
            public string SelectedIndex;
            public string Offset;
            public string Changes;
            public string ChangesAtKeyDown;
            public string OffsetAtKeyDown;
            public string FocusedKind;
            public string FocusedIndex;
            public string FocusedTop;
            public string KeysProcessed;
        }

        private static KeyboardScrollSnapshot ReadKeyboardScrollSnapshot()
        {
            string raw = new TextBlock(FindElement.ById("KeyboardScrollSnapshot")).GetText();
            string[] parts = raw.Split('|');
            Verify.AreEqual(9, parts.Length, $"Unexpected KeyboardScrollSnapshot format: '{raw}'.");
            return new KeyboardScrollSnapshot
            {
                SelectedIndex = parts[0],
                Offset = parts[1],
                Changes = parts[2],
                ChangesAtKeyDown = parts[3],
                OffsetAtKeyDown = parts[4],
                FocusedKind = parts[5],
                FocusedIndex = parts[6],
                FocusedTop = parts[7],
                KeysProcessed = parts[8],
            };
        }

        private KeyboardScrollSnapshot VerifyKeyboardScroll(int index, double previousOffset, double expectedOffset,
            bool paging = false, int? selectedIndex = null, int? maximumOffsetChanges = null,
            int? expectedKeysProcessed = null)
        {
            string expectedSelectedIndex = (selectedIndex ?? index).ToString(CultureInfo.InvariantCulture);
            string expectedKeys = expectedKeysProcessed?.ToString(CultureInfo.InvariantCulture);
            KeyboardScrollSnapshot snapshot = default;
            // Input delivery can follow the idle handshake. Scrolling must still finish inside the key handler.
            Wait.RetryUntilEvalFuncSuccessOrTimeout(() =>
            {
                snapshot = ReadKeyboardScrollSnapshot();
                return snapshot.SelectedIndex == expectedSelectedIndex &&
                    (expectedKeys == null || snapshot.KeysProcessed == expectedKeys);
            });
            if (expectedKeys != null)
            {
                Verify.AreEqual(expectedKeys, snapshot.KeysProcessed,
                    "The test app must receive each injected navigation key before its behavior is checked.");
            }
            Verify.AreEqual(expectedSelectedIndex, snapshot.SelectedIndex,
                $"Navigation to {index} from offset {previousOffset}; focused kind " +
                $"{snapshot.FocusedKind}, focused index {snapshot.FocusedIndex}, offset at key return " +
                $"{snapshot.OffsetAtKeyDown}.");
            double actualOffset = double.Parse(snapshot.Offset, CultureInfo.InvariantCulture);
            Verify.IsTrue(Math.Abs(actualOffset - expectedOffset) < 0.1,
                $"Expected offset {expectedOffset}, actual offset {actualOffset}, selected index {index}, " +
                $"focused index {snapshot.FocusedIndex}, offset at key return {snapshot.OffsetAtKeyDown}.");
            if (paging || maximumOffsetChanges.HasValue)
            {
                int changeCount = int.Parse(snapshot.Changes, CultureInfo.InvariantCulture);
                Verify.IsTrue(changeCount <= (maximumOffsetChanges ?? 4),
                    $"Navigation must stay within its bounded realization/restoration/alignment work: {changeCount} changes.");
            }
            else
            {
                Verify.AreEqual(previousOffset == expectedOffset ? "0" : "1", snapshot.Changes,
                    "Navigation must scroll directly to the padded focus bounds, without a second edge correction.");
            }
            Verify.AreEqual(snapshot.Changes, snapshot.ChangesAtKeyDown,
                "No offset change may be deferred until after keyboard navigation returns.");
            double offsetAtKeyDown = double.Parse(snapshot.OffsetAtKeyDown, CultureInfo.InvariantCulture);
            Verify.IsTrue(Math.Abs(offsetAtKeyDown - expectedOffset) < 0.1,
                $"The viewport must already be at {expectedOffset} when keyboard navigation returns, not {offsetAtKeyDown}.");
            return snapshot;
        }

        private void VerifyKeyboardScrollInput(int expectedCount)
        {
            string expected = expectedCount.ToString(CultureInfo.InvariantCulture);
            string actual = null;
            Wait.RetryUntilEvalFuncSuccessOrTimeout(() =>
            {
                actual = new TextBlock(FindElement.ById("KeyboardScrollKeysProcessed")).GetText();
                return actual == expected;
            });
            Verify.AreEqual(expected, actual,
                "The test app must receive each injected navigation key before its behavior is checked.");
        }

        [TestMethod]
        public void ListViewKeyboardScrollingWithFocusScrollingDisabled()
        {
            using (var setup = new TestSetupHelper("ListView Keyboard Scrolling Tests"))
            {
                new CheckBox(FindElement.ById("DisableFocusScrolling")).Check();
                new Button(FindElement.ById("ResetKeyboardScrolling")).Invoke();
                Wait.ForIdle();

                double previousOffset = 0;
                for (int index = 1; index < 10; index++)
                {
                    KeyboardHelper.PressKey(Key.Right);
                    double expectedOffset = Math.Max(0, (index + 1) * 200 - 600);
                    VerifyKeyboardScroll(index, previousOffset, expectedOffset);
                    previousOffset = expectedOffset;
                }
            }
        }

        [TestMethod]
        public void ListViewKeyboardScrollingWhenFocusIsCanceled()
        {
            using (var setup = new TestSetupHelper("ListView Keyboard Scrolling Tests"))
            {
                new CheckBox(FindElement.ById("CancelFocusChanges")).Check();
                new Button(FindElement.ById("ResetKeyboardScrolling")).Invoke();
                Wait.ForIdle();

                KeyboardHelper.PressKey(Key.Right);
                // The newly selected item is scrolled to its padded position before the app cancels focus.
                VerifyKeyboardScroll(3, 20, 220);
                Verify.AreEqual("2", new TextBlock(FindElement.ById("KeyboardScrollFocusedIndex")).GetText(),
                    "Canceled navigation must leave focus on the previous item.");
            }
        }

        [TestMethod]
        public void ListViewPublicScrollIntoViewKeepsDefaultAlignment()
        {
            using (var setup = new TestSetupHelper("ListView Keyboard Scrolling Tests"))
            {
                new Button(FindElement.ById("ResetKeyboardScrolling")).Invoke();
                Wait.ForIdle();
                new Button(FindElement.ById("PublicScrollIntoView")).Invoke();
                Wait.ForIdle();

                VerifyKeyboardScrollOffset(1600,
                    message: "Public ScrollIntoView must keep its unpadded default alignment.");
                Verify.AreEqual("0", new TextBlock(FindElement.ById("KeyboardScrollSelectedIndex")).GetText(),
                    "Public ScrollIntoView must not change selection.");
            }
        }

        private bool TryWaitForEditValues(string editName, string editValue)
        {
            UIObject editUIObject = FindElement.ById(editName);
            Verify.IsNotNull(editUIObject);
            Edit edit = new Edit(editUIObject);

            Log.Comment("Current value for " + editName + ": " + edit.Value);
            if (edit.Value != editValue)
            {
                using (var waiter = new ValueChangedEventWaiter(edit, editValue))
                {
                    Log.Comment("Waiting for " + editName + " to be set to " + editValue);

                    bool success = waiter.TryWait(TimeSpan.FromSeconds(2.0));
                    Log.Comment("Current value for " + editName + ": " + edit.Value + ", (success:" + success + ")");
                    return success;
                }
            }
            return true;
        }

        // A padded selected item must be the initial Tab target, not its partly visible neighbor.
        [TestMethod]
        public void ListViewTabEntryTargetsSelectedItemWithoutScrollingNeighbor()
        {
            using (var setup = new TestSetupHelper("ListView Focus Entry Tests"))
            {
                foreach (bool neverFocused in new[] { false, true })
                foreach (bool vertical in new[] { false, true })
                foreach (bool fromAfterList in new[] { false, true })
                foreach (string position in new[] { "Leading with padding", "Trailing with padding" })
                {
                    VerifyListViewFocusEntry(vertical, fromAfterList, position, neverFocused);
                }
            }
        }

        [TestMethod]
        public void ListViewTabEntryPreservesFocusPadding()
        {
            using (var setup = new TestSetupHelper("ListView Focus Entry Tests"))
            {
                foreach (bool neverFocused in new[] { false, true })
                foreach (bool vertical in new[] { false, true })
                foreach (bool fromAfterList in new[] { false, true })
                foreach (string position in new[] { "Leading", "Trailing" })
                {
                    VerifyListViewFocusEntry(vertical, fromAfterList, position, neverFocused);
                }
            }
        }

        // Items that were not visible keep their existing behavior: they end with the usual focus padding.
        [TestMethod]
        public void ListViewFocusEntryStillPadsHiddenSelectedItem()
        {
            using (var setup = new TestSetupHelper("ListView Focus Entry Tests"))
            {
                foreach (bool neverFocused in new[] { false, true })
                foreach (bool vertical in new[] { false, true })
                foreach (bool fromAfterList in new[] { false, true })
                foreach (string position in new[] { "Before", "After", "Partial" })
                {
                    VerifyListViewFocusEntry(vertical, fromAfterList, position, neverFocused);
                }
            }
        }

        [TestMethod]
        public void ListViewTabEntryIgnoresUnfocusableSelectedItem()
        {
            using (var setup = new TestSetupHelper("ListView Focus Entry Tests"))
            {
                // Five items with a cache keep every container realized, so the disabled selected item is known to be unfocusable.
                SetCheckBox("FiveItems", true);
                new ComboBox(FindElement.ById("CacheLength")).SelectItemByName("2");

                foreach (bool fromAfterList in new[] { false, true })
                {
                    Log.Comment($"Unfocusable selected item: fromAfterList={fromAfterList}.");
                    new Button(FindElement.ById("ResetFocusEntryList")).Invoke();
                    Wait.ForIdle();

                    // Select the last (Tab) or first (Shift+Tab) item, then use Ctrl+arrows to move only focus to item 2.
                    if (!fromAfterList)
                    {
                        KeyboardHelper.PressKey(Key.End);
                        Wait.RetryUntilEvalFuncSuccessOrTimeout(() => GetFocusEntryText("FocusEntrySelectedIndex") == "4");
                    }
                    Key towardItem2 = fromAfterList ? Key.Right : Key.Left;
                    KeyboardHelper.PressKey(towardItem2, ModifierKey.Control);
                    KeyboardHelper.PressKey(towardItem2, ModifierKey.Control);
                    Wait.RetryUntilEvalFuncSuccessOrTimeout(() => GetFocusEntryText("FocusEntryFocusedIndex") == "2");
                    Verify.AreEqual(fromAfterList ? "0" : "4", GetFocusEntryText("FocusEntrySelectedIndex"));

                    // Make the selected item unable to take focus and move focus out of the list.
                    new Button(FindElement.ById(fromAfterList ? "DisableSelectedItemFocusAfter" : "DisableSelectedItemFocusBefore")).Invoke();
                    Wait.ForIdle();
                    Verify.AreEqual("-1", GetFocusEntryText("FocusEntryFocusedIndex"));

                    PressTabIntoList(fromAfterList);
                    Wait.RetryUntilEvalFuncSuccessOrTimeout(() => GetFocusEntryText("FocusEntryFocusedIndex") == "2");
                    Verify.AreEqual("2", GetFocusEntryText("FocusEntryFocusedIndex"),
                        "Tab must enter the list at the last focused item when the selected item cannot take focus.");
                }
            }
        }

        [TestMethod]
        public void ListViewTabReentryWithDifferentSelectedAndLastFocusedItems()
        {
            using (var setup = new TestSetupHelper("ListView Focus Entry Tests"))
            {
                SetCheckBox("FiveItems", true);
                new ComboBox(FindElement.ById("CacheLength")).SelectItemByName("2");

                foreach (bool focusableChildren in new[] { false, true })
                foreach (bool fromAfterList in new[] { false, true })
                {
                    Log.Comment($"Tab reentry: focusableChildren={focusableChildren}, fromAfterList={fromAfterList}.");
                    SetCheckBox("FocusableChildren", focusableChildren);
                    new Button(FindElement.ById("ResetFocusEntryList")).Invoke();
                    Wait.ForIdle();

                    KeyboardHelper.PressKey(Key.Right, ModifierKey.Control);
                    KeyboardHelper.PressKey(Key.Right, ModifierKey.Control);
                    Wait.RetryUntilEvalFuncSuccessOrTimeout(() => GetFocusEntryText("FocusEntryFocusedIndex") == "2");
                    Verify.AreEqual("0", GetFocusEntryText("FocusEntrySelectedIndex"));

                    new Button(FindElement.ById(fromAfterList ? "AfterListFocusTarget" : "BeforeListFocusTarget")).Invoke();
                    Wait.RetryUntilEvalFuncSuccessOrTimeout(() => GetFocusEntryText("FocusEntryFocusedIndex") == "-1");
                    PressTabIntoList(fromAfterList);
                    Wait.RetryUntilEvalFuncSuccessOrTimeout(() => GetFocusEntryText("FocusEntryFocusedIndex") == "0");
                    Verify.AreEqual("0", GetFocusEntryText("FocusEntrySelectedIndex"));
                    Verify.AreEqual("0", GetFocusEntryText("FocusEntryFocusedIndex"));
                    Verify.AreEqual("ListViewItem", GetFocusEntryText("FocusEntryFocusedElementType"),
                        "The existing GettingFocus redirection must target the selected container, not a different child tab stop.");
                }
            }
        }

        [TestMethod]
        public void ListViewFocusFromCodeRestoresLastFocusedItem()
        {
            using (var setup = new TestSetupHelper("ListView Focus Entry Tests"))
            {
                new Button(FindElement.ById("ResetFocusEntryList")).Invoke();
                Wait.ForIdle();

                // Ctrl+Right moves focus without changing the selection.
                KeyboardHelper.PressKey(Key.Right, ModifierKey.Control);
                KeyboardHelper.PressKey(Key.Right, ModifierKey.Control);
                Wait.RetryUntilEvalFuncSuccessOrTimeout(() => GetFocusEntryText("FocusEntryFocusedIndex") == "2");
                Verify.AreEqual("0", GetFocusEntryText("FocusEntrySelectedIndex"));

                KeyboardHelper.PressKey(Key.Tab);
                Wait.RetryUntilEvalFuncSuccessOrTimeout(() => GetFocusEntryText("FocusEntryFocusedIndex") == "-1");

                new Button(FindElement.ById("FocusListFromCode")).Invoke();
                Wait.RetryUntilEvalFuncSuccessOrTimeout(() => GetFocusEntryText("FocusEntryFocusedIndex") != "-1");
                Verify.AreEqual("2", GetFocusEntryText("FocusEntryFocusedIndex"),
                    "Focusing the list from code must restore the last focused item, not the selected one.");
            }
        }

        // Selects item index 10, positions the viewport relative to it, then moves focus into the list with
        // Tab (from before the list) or Shift+Tab (from after it). Focus is redirected to the selected item.
        // Caller must already be on the "ListView Focus Entry Tests" page.
        private void VerifyListViewFocusEntry(bool vertical, bool fromAfterList, string position, bool neverFocused)
        {
            Log.Comment($"Focus entry: vertical={vertical}, fromAfterList={fromAfterList}, position={position}, neverFocused={neverFocused}.");
            SetCheckBox("VerticalScrolling", vertical);
            SetCheckBox("ResetWithoutFocus", neverFocused);
            new Button(FindElement.ById("ResetFocusEntryList")).Invoke();
            Wait.ForIdle();
            new ComboBox(FindElement.ById("FocusEntryPosition")).SelectItemByName(position);
            new Button(FindElement.ById(fromAfterList ? "PrepareFocusEntryAfter" : "PrepareFocusEntryBefore")).Invoke();
            Wait.ForIdle();

            int itemSize = vertical ? 100 : 200;
            int viewportSize = 3 * itemSize;
            bool alreadyPadded = position == "Leading with padding" || position == "Trailing with padding";
            double initialOffset =
                position == "Leading with padding" ? 10 * itemSize - 20 :
                position == "Trailing with padding" ? 11 * itemSize - viewportSize + 20 :
                position == "Leading" ? 10 * itemSize :
                position == "Trailing" ? 11 * itemSize - viewportSize :
                position == "Before" ? 0 :
                position == "After" ? 15 * itemSize :
                10.5 * itemSize;
            double expectedOffset =
                alreadyPadded ? initialOffset :
                position == "Before" || position == "Trailing" ? 11 * itemSize - viewportSize + 20 :
                10 * itemSize - 20;
            Wait.RetryUntilEvalFuncSuccessOrTimeout(() =>
                IsFocusEntryOffsetNear(initialOffset) && GetFocusEntryText("FocusEntryChanges") == "0");
            Verify.IsTrue(IsFocusEntryOffsetNear(initialOffset),
                $"Expected initial offset {initialOffset}, actual {GetFocusEntryText("FocusEntryOffset")}.");
            Verify.AreEqual("10", GetFocusEntryText("FocusEntrySelectedIndex"));
            Verify.AreEqual("-1", GetFocusEntryText("FocusEntryFocusedIndex"));
            Verify.AreEqual(neverFocused ? "False" : "True", GetFocusEntryText("FocusEntryListEverFocused"),
                neverFocused
                    ? "ResetWithoutFocus must leave the recreated ListView unfocused until Tab enters it."
                    : "Reset without ResetWithoutFocus must focus item 0 before Tab entry.");

            PressTabIntoList(fromAfterList);
            Wait.RetryUntilEvalFuncSuccessOrTimeout(() => GetFocusEntryText("FocusEntryFocusedIndex") == "10");
            Wait.RetryUntilEvalFuncSuccessOrTimeout(() => IsFocusEntryOffsetNear(expectedOffset));
            Wait.ForIdle();

            string diagnostics =
                $"offset={GetFocusEntryText("FocusEntryOffset")}, offset changes={GetFocusEntryText("FocusEntryChanges")}, " +
                $"offset history={GetFocusEntryText("FocusEntryOffsetHistory")}, offset at focus={GetFocusEntryText("FocusEntryOffsetAtFocus")}";
            Verify.AreEqual("10", GetFocusEntryText("FocusEntryFocusedIndex"), "Focus entering the list must go to the selected item.");
            Verify.IsTrue(IsFocusEntryOffsetNear(expectedOffset),
                $"Expected offset {expectedOffset} after focus entered the list; {diagnostics}.");
            if (alreadyPadded)
            {
                Verify.AreEqual("0", GetFocusEntryText("FocusEntryChanges"),
                    $"Tab entry must not scroll a neighboring item when the selected item already has focus padding; {diagnostics}.");
            }
        }

        private static void SetCheckBox(string automationId, bool isChecked)
        {
            var checkBox = new CheckBox(FindElement.ById(automationId));
            if (isChecked)
            {
                if (checkBox.ToggleState != ToggleState.On)
                {
                    checkBox.Check();
                }
            }
            else if (checkBox.ToggleState != ToggleState.Off)
            {
                checkBox.Uncheck();
            }
        }

        private static void PressTabIntoList(bool backward)
        {
            if (backward)
            {
                KeyboardHelper.PressKey(Key.Tab, ModifierKey.Shift);
            }
            else
            {
                KeyboardHelper.PressKey(Key.Tab);
            }
        }

        private static string GetFocusEntryText(string automationId)
        {
            return new TextBlock(FindElement.ById(automationId)).GetText();
        }

        // Animated views can settle a fraction of a pixel away from the requested offset (e.g. 999.993 instead of 1000).
        private static bool IsFocusEntryOffsetNear(double expectedOffset)
        {
            return double.TryParse(GetFocusEntryText("FocusEntryOffset"), System.Globalization.NumberStyles.Float,
                       System.Globalization.CultureInfo.InvariantCulture, out double offset) &&
                Math.Abs(offset - expectedOffset) < 0.5;
        }

        [TestMethod]
        public void ContentDialogOpenedFromPointerPressedRetainsFocusAndClosesOnEscape()
        {
            VerifyContentDialogOpenedDuringPointerPressRetainsFocus(deferShowAsync: false, capturePointer: false, inPlace: false);
        }

        [TestMethod]
        public void ContentDialogDeferredFromPointerPressedRetainsFocusAndClosesOnEscape()
        {
            VerifyContentDialogOpenedDuringPointerPressRetainsFocus(deferShowAsync: true, capturePointer: false, inPlace: false);
        }

        [TestMethod]
        public void ContentDialogOpenedFromPointerPressedWithCaptureRetainsFocusAndClosesOnEscape()
        {
            VerifyContentDialogOpenedDuringPointerPressRetainsFocus(deferShowAsync: false, capturePointer: true, inPlace: false);
        }

        [TestMethod]
        public void ContentDialogInPlaceOpenedFromPointerPressedRetainsFocusAndClosesOnEscape()
        {
            VerifyContentDialogOpenedDuringPointerPressRetainsFocus(deferShowAsync: false, capturePointer: false, inPlace: true);
        }

        [TestMethod]
        public void NonTabStopScrollViewerPreservesDescendantFocusedDuringPointerPressed()
        {
            VerifyScrollViewerPreservesFocusMovedDuringPointerPressed(isTabStop: false, moveFocusToSibling: false);
        }

        [TestMethod]
        public void NonTabStopScrollViewerPreservesSiblingFocusedDuringPointerPressed()
        {
            VerifyScrollViewerPreservesFocusMovedDuringPointerPressed(isTabStop: false, moveFocusToSibling: true);
        }

        [TestMethod]
        public void TabStopScrollViewerPreservesDescendantFocusedDuringPointerPressed()
        {
            VerifyScrollViewerPreservesFocusMovedDuringPointerPressed(isTabStop: true, moveFocusToSibling: false);
        }

        [TestMethod]
        public void TabStopScrollViewerPreservesSiblingFocusedDuringPointerPressed()
        {
            VerifyScrollViewerPreservesFocusMovedDuringPointerPressed(isTabStop: true, moveFocusToSibling: true);
        }

        // Scenario: click a ScrollViewer that is not a tab stop while its PointerPressed handler moves focus to a sibling.
        // Expected: the ScrollViewer handles the release only if Focus() would have succeeded. Focus() would go to the child button,
        // so the AllowFocusOnInteraction of that button counts and not the one of the ScrollViewer.
        [TestMethod]
        public void NonTabStopScrollViewerHandlesReleaseOnlyIfItsChildAllowsFocusOnInteraction()
        {
            using (var setup = new TestSetupHelper("ContentDialog Tests"))
            {
                var initialFocusButton = FindElement.ById("RightTapInitialFocusButton");
                var siblingButton = FindElement.ById("SiblingButton");
                var releaseStatus = new TextBlock(FindElement.ById("InnerScrollViewerReleaseStatus"));
                SetCheckBox("MoveFocusToSiblingCheckBox", true);

                foreach (bool childAllowsFocus in new[] { true, false })
                {
                    SetCheckBox("InnerScrollViewerAllowsFocusCheckBox", !childAllowsFocus);
                    SetCheckBox("InnerScrollViewerChildAllowsFocusCheckBox", childAllowsFocus);
                    Wait.ForIdle();
                    InputHelper.LeftClick(initialFocusButton);
                    Verify.IsTrue(initialFocusButton.HasKeyboardFocus, "Expected initial focus outside the inner ScrollViewer.");

                    InputHelper.LeftClick(FindElement.ById("InnerScrollViewerPressTarget"));
                    Verify.AreEqual(childAllowsFocus ? "None" : "ReachedParent", releaseStatus.GetText(),
                        $"Unexpected PointerReleased routing for a child button with AllowFocusOnInteraction={childAllowsFocus}.");
                    if (childAllowsFocus)
                    {
                        Verify.IsTrue(siblingButton.HasKeyboardFocus, "An ancestor ScrollViewer should not take focus from the button that got it during PointerPressed.");
                    }
                }
            }
        }

        // Scenario: click the content of a flyout. Its ScrollViewer cannot get focus, neither itself nor its content. In the second round
        // the app moves focus from one button of the flyout to another one during PointerPressed.
        // Expected: the popup of the flyout takes focus only if focus did not move. The release is handled both times.
        [TestMethod]
        public void FlyoutHandlesReleaseAndTakesFocusUnlessFocusMovedDuringPointerPressed()
        {
            using (var setup = new TestSetupHelper("ContentDialog Tests"))
            {
                var releaseStatus = new TextBlock(FindElement.ById("InnerScrollViewerReleaseStatus"));

                foreach (bool moveFocus in new[] { false, true })
                {
                    SetCheckBox("MoveFocusToSiblingCheckBox", moveFocus);
                    InputHelper.LeftClick(FindElement.ById("FocusFlyoutButton"));
                    ElementCache.Clear();

                    var firstButton = FindElement.ById("FocusFlyoutFirstButton");
                    InputHelper.LeftClick(firstButton);
                    Verify.IsTrue(firstButton.HasKeyboardFocus, "Expected initial focus on the first button of the flyout.");

                    InputHelper.LeftClick(FindElement.ById("FocusFlyoutPressTarget"));
                    Verify.IsFalse(firstButton.HasKeyboardFocus, "The first button should have lost focus.");
                    Verify.AreEqual(moveFocus, FindElement.ById("FocusFlyoutSecondButton").HasKeyboardFocus,
                        $"The second button should have focus only if it got it during PointerPressed (moveFocus={moveFocus}).");
                    Verify.AreEqual("None", releaseStatus.GetText(),
                        $"The parents of the ScrollViewer should not get PointerReleased (moveFocus={moveFocus}).");

                    KeyboardHelper.PressKey(Key.Escape);
                    ElementCache.Clear();
                }
            }
        }

        // Scenario: touch and hold inside a ScrollViewer, once with focus unchanged and once with a Holding handler that moves focus.
        // Expected: the unhandled right tap gives focus to the ScrollViewer only if focus did not move while the finger was down.
        [TestMethod]
        public void TouchRightTapFocusesScrollViewerUnlessFocusMoved()
        {
            using (var setup = new TestSetupHelper("ContentDialog Tests"))
            {
                var initialFocusButton = FindElement.ById("RightTapInitialFocusButton");
                var touchArea = FindElement.ById("ReentrantLeftPressArea");

                InputHelper.LeftClick(initialFocusButton);
                Verify.IsTrue(initialFocusButton.HasKeyboardFocus, "Expected initial focus outside RightTapFocusScrollViewer.");

                InputHelper.TapAndHold(touchArea, 1500);
                Verify.IsTrue(FindElement.ById("RightTapFocusScrollViewer").HasKeyboardFocus, "An unhandled right tap should give focus to the ScrollViewer.");

                SetCheckBox("MoveFocusToSiblingCheckBox", true);
                InputHelper.TapAndHold(touchArea, 1500);
                Verify.IsTrue(FindElement.ById("SiblingButton").HasKeyboardFocus, "The ScrollViewer should not take focus from the button that got it while the finger was down.");
            }
        }

        [TestMethod]
        public void RightTappedReentrantLeftPressStillFocusesScrollViewerOnRelease()
        {
            using (var setup = new TestSetupHelper("ContentDialog Tests"))
            {
                var initialFocusButton = FindElement.ById("RightTapInitialFocusButton");
                var rightTapArea = FindElement.ById("RightTapArea");
                var leftPressArea = FindElement.ById("ReentrantLeftPressArea");
                var scrollViewer = FindElement.ById("RightTapFocusScrollViewer");

                InputHelper.LeftClick(initialFocusButton);
                Verify.IsTrue(initialFocusButton.HasKeyboardFocus, "Expected initial focus outside RightTapFocusScrollViewer.");

                bool mouseDown = false;
                try
                {
                    InputHelper.Click(rightTapArea, PointerButtons.Secondary, skipWait: true);

                    Wait.RetryUntilEvalFuncSuccessOrTimeout(() =>
                    {
                        var status = TryFindElement.ById("RightTapReentrantStatus");
                        return status != null && new TextBlock(status).GetText() == "Waiting";
                    });
                    Verify.AreEqual("Waiting", new TextBlock(FindElement.ById("RightTapReentrantStatus")).GetText(),
                        "Expected RightTapped handler to wait for a reentrant left press.");

                    mouseDown = true;
                    InputHelper.LeftMouseButtonDown(leftPressArea);

                    Wait.RetryUntilEvalFuncSuccessOrTimeout(() =>
                    {
                        var status = TryFindElement.ById("RightTapReentrantStatus");
                        return status != null && new TextBlock(status).GetText() == "Completed";
                    });
                    Verify.AreEqual("Completed", new TextBlock(FindElement.ById("RightTapReentrantStatus")).GetText(),
                        "Expected RightTapped to complete while the new left press remained active.");

                    InputHelper.LeftMouseButtonUp();
                    mouseDown = false;
                    Wait.ForIdle();

                    Verify.IsTrue(scrollViewer.HasKeyboardFocus,
                        "OnRightTappedUnhandled must not clear an unrelated left press focus snapshot when no right-tap focus is pending.");
                }
                finally
                {
                    if (mouseDown)
                    {
                        InputHelper.LeftMouseButtonUp();
                    }
                }
            }
        }

        private static void VerifyScrollViewerPreservesFocusMovedDuringPointerPressed(bool isTabStop, bool moveFocusToSibling)
        {
            using (var setup = new TestSetupHelper("ContentDialog Tests"))
            {
                SetCheckBox("InnerScrollViewerIsTabStopCheckBox", isTabStop);
                SetCheckBox("MoveFocusToSiblingCheckBox", moveFocusToSibling);
                Wait.ForIdle();
                Verify.AreEqual(isTabStop, FindElement.ById("InnerScrollViewer").IsKeyboardFocusable,
                    "Expected the CheckBox to set IsTabStop on the inner ScrollViewer.");

                var initialFocusButton = FindElement.ById("RightTapInitialFocusButton");
                var pressTarget = FindElement.ById("InnerScrollViewerPressTarget");
                var focusedButton = FindElement.ById(moveFocusToSibling ? "SiblingButton" : "InnerScrollViewerChildButton");

                InputHelper.LeftClick(initialFocusButton);
                Verify.IsTrue(initialFocusButton.HasKeyboardFocus, "Expected initial focus outside the inner ScrollViewer.");

                InputHelper.LeftClick(pressTarget);
                Verify.IsTrue(focusedButton.HasKeyboardFocus,
                    $"A ScrollViewer with IsTabStop={isTabStop} must handle PointerReleased when a button took focus during PointerPressed so an ancestor ScrollViewer does not steal focus.");
            }
        }

        private static void VerifyContentDialogOpenedDuringPointerPressRetainsFocus(bool deferShowAsync, bool capturePointer, bool inPlace)
        {
            using (var setup = new TestSetupHelper("ContentDialog Tests"))
            {
                SetCheckBox("DeferPointerPressedDialogCheckBox", deferShowAsync);
                SetCheckBox("CapturePointerOnDialogPressCheckBox", capturePointer);
                SetCheckBox("ShowInPlaceOnDialogPressCheckBox", inPlace);
                Wait.ForIdle();

                var triggerArea = FindElement.ById("PointerPressedDialogArea");
                Verify.IsNotNull(triggerArea, "Expected PointerPressedDialogArea trigger element.");

                bool mouseDown = false;
                try
                {
                    mouseDown = true;
                    InputHelper.LeftMouseButtonDown(triggerArea);

                    // Wait for both ContentDialog.Opened and initial focus inside the dialog while
                    // the mouse button remains held down so pointer release always lands after initial focus.
                    Wait.RetryUntilEvalFuncSuccessOrTimeout(() =>
                    {
                        var marker = TryFindElement.ById("PointerPressedDialogOpenedMarker");
                        var focus = TryFindElement.ById("PointerPressedDialogFocusStatus");
                        return marker != null &&
                            focus != null &&
                            new TextBlock(marker).GetText() == "Opened" &&
                            new TextBlock(focus).GetText() == "InsideDialog";
                    });

                    var openedMarker = TryFindElement.ById("PointerPressedDialogOpenedMarker");
                    Verify.IsNotNull(openedMarker, "Expected ContentDialog to open while pointer button is held down.");
                    Verify.AreEqual("Opened", new TextBlock(openedMarker).GetText(), "Expected ContentDialog.Opened event to have fired before pointer release.");

                    var focusBeforeRelease = TryFindElement.ById("PointerPressedDialogFocusStatus");
                    Verify.IsNotNull(focusBeforeRelease, "Expected ContentDialog focus status element before pointer release.");
                    Verify.AreEqual("InsideDialog", new TextBlock(focusBeforeRelease).GetText(), "Expected initial focus inside ContentDialog before pointer release.");

                    InputHelper.LeftMouseButtonUp();
                    mouseDown = false;
                    Wait.ForIdle();

                    var focusStatusElement = TryFindElement.ById("PointerPressedDialogFocusStatus");
                    Verify.IsNotNull(focusStatusElement, "Expected ContentDialog focus status element while dialog is open.");
                    string focusStatusAfterRelease = new TextBlock(focusStatusElement).GetText();
                    Verify.AreEqual("InsideDialog", focusStatusAfterRelease,
                        $"Pointer release while ContentDialog is open must not steal focus out of the dialog (actual: {focusStatusAfterRelease}).");

                    KeyboardHelper.PressKey(Key.Escape);

                    Wait.RetryUntilEvalFuncSuccessOrTimeout(() =>
                    {
                        var resultElement = TryFindElement.ById("PointerPressedDialogResult");
                        return resultElement != null && new TextBlock(resultElement).GetText() == "Closed:None";
                    });

                    var finalResult = new TextBlock(FindElement.ById("PointerPressedDialogResult")).GetText();
                    Verify.AreEqual("Closed:None", finalResult, "Escape must dismiss the ContentDialog and complete ShowAsync().");
                }
                finally
                {
                    if (mouseDown)
                    {
                        InputHelper.LeftMouseButtonUp();
                    }
                }
            }
        }
    }
}
