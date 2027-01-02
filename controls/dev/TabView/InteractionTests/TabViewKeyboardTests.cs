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
using MUXTestInfra.Shared.Infra;

namespace Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests
{
    // Keyboard navigation of TabView (Ctrl+Tab / Ctrl+Shift+Tab selection and Left/Right focus movement across
    // tabs, close buttons and the add-tab button) on the "TabView Keyboard" test page.
    //
    // Page layout (KeyTabs, all tabs realized, reordering off, AddTabButtonClick only counts clicks):
    //   KeyTab0 (closable, focusable content), KeyTab1 (closable, focusable content), KeyTab2 (not closable,
    //   no focusable content), KeyTab3 (disabled), KeyTab4 (closable, can be collapsed), KeyTab5 (closable).
    // IterableTabs: TabItemsSource is an IEnumerable<object> only (IterTab0..IterTab3), no add-tab button.
    // HeaderContentTabs: HeaderTab0's header contains a Button (HeaderButton) and a Hyperlink (HeaderLink); HeaderTab1.
    // UntypedTabs: TabItemsSource is an ArrayList (UntypedTab0..UntypedTab2), no add-tab button.
    // NoTabListTabs: TabItemsSource has three strings, but the template is only a Button (NoTabListButton).
    [TestClass]
    public class TabViewKeyboardTests
    {
        [ClassInitialize]
        [TestProperty("RunAs", "User")]
        [TestProperty("Classification", "Integration")]
        [TestProperty("Platform", "Any")]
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
        [TestProperty("Description", "Ctrl+Tab and Ctrl+Shift+Tab select the next/previous selectable tab, skip disabled and collapsed tabs and wrap around; focus in content moves to the new tab when its content has nothing focusable.")]
        public void CtrlTabAndCtrlShiftTabCycleThroughSelectableTabs()
        {
            using (var setup = new TestSetupHelper("TabView Keyboard Tests"))
            {
                Log.Comment("Collapse KeyTab4 so that forward selection has to skip a disabled and a collapsed tab.");
                FindElement.ByName<CheckBox>("HideKeyTab4CheckBox").Check();
                Wait.ForIdle();

                FocusAndVerify(FindElement.ByName<Button>("KeyTab0ContentButton"));
                Verify.AreEqual("0", GetKeyTabsSelectedIndex(), "Unexpected KeyTabs.SelectedIndex.");

                PressKeyAndWait(Key.Tab, ModifierKey.Control);
                Verify.AreEqual("1", GetKeyTabsSelectedIndex(), "Unexpected KeyTabs.SelectedIndex.");
                Verify.IsTrue(FindTab("KeyTab1").IsSelected, "Ctrl+Tab should select KeyTab1.");
                Verify.IsFalse(FindTab("KeyTab0").IsSelected, "KeyTab0 should no longer be selected.");

                Log.Comment("Put focus in KeyTab1's content before moving to a tab without focusable content.");
                FocusAndVerify(FindElement.ByName<Button>("KeyTab1ContentButton"));

                PressKeyAndWait(Key.Tab, ModifierKey.Control);
                Verify.AreEqual("2", GetKeyTabsSelectedIndex(), "Unexpected KeyTabs.SelectedIndex.");
                Verify.IsTrue(FindTab("KeyTab2").HasKeyboardFocus,
                    "KeyTab2's content has nothing focusable, so focus should move to the KeyTab2 tab itself.");

                PressKeyAndWait(Key.Tab, ModifierKey.Control);
                Verify.AreEqual("5", GetKeyTabsSelectedIndex(), "Unexpected KeyTabs.SelectedIndex.");
                Verify.IsTrue(FindTab("KeyTab5").IsSelected, "Ctrl+Tab should skip disabled KeyTab3 and collapsed KeyTab4.");

                PressKeyAndWait(Key.Tab, ModifierKey.Control);
                Verify.AreEqual("0", GetKeyTabsSelectedIndex(), "Unexpected KeyTabs.SelectedIndex.");
                Verify.IsTrue(FindTab("KeyTab0").IsSelected, "Ctrl+Tab on the last selectable tab should wrap to the first tab.");

                Log.Comment("Make KeyTab4 visible again and go backwards.");
                FindElement.ByName<CheckBox>("HideKeyTab4CheckBox").Uncheck();
                Wait.ForIdle();
                FocusAndVerify(FindElement.ByName<Button>("KeyTab0ContentButton"));

                PressKeyAndWait(Key.Tab, ModifierKey.Control | ModifierKey.Shift);
                Verify.AreEqual("5", GetKeyTabsSelectedIndex(), "Unexpected KeyTabs.SelectedIndex.");
                Verify.IsTrue(FindTab("KeyTab5").IsSelected, "Ctrl+Shift+Tab on the first tab should wrap to the last tab.");

                PressKeyAndWait(Key.Tab, ModifierKey.Control | ModifierKey.Shift);
                Verify.AreEqual("4", GetKeyTabsSelectedIndex(), "Unexpected KeyTabs.SelectedIndex.");
                Verify.IsTrue(FindTab("KeyTab4").IsSelected, "Ctrl+Shift+Tab should select the visible KeyTab4.");

                PressKeyAndWait(Key.Tab, ModifierKey.Control | ModifierKey.Shift);
                Verify.AreEqual("2", GetKeyTabsSelectedIndex(), "Unexpected KeyTabs.SelectedIndex.");
                Verify.IsTrue(FindTab("KeyTab2").IsSelected, "Ctrl+Shift+Tab should skip disabled KeyTab3.");

                PressKeyAndWait(Key.Tab, ModifierKey.Control | ModifierKey.Shift);
                Verify.AreEqual("1", GetKeyTabsSelectedIndex(), "Unexpected KeyTabs.SelectedIndex.");
                Verify.IsTrue(FindTab("KeyTab1").IsSelected, "Ctrl+Shift+Tab should select KeyTab1.");
                Verify.IsFalse(FindTab("KeyTab2").IsSelected, "KeyTab2 should no longer be selected.");
            }
        }

        [TestMethod]
        [TestProperty("Description", "Ctrl+Tab and Ctrl+Shift+Tab keep the selection when no other tab can be selected.")]
        public void CtrlTabKeepsSelectionWhenNoOtherTabIsSelectable()
        {
            using (var setup = new TestSetupHelper("TabView Keyboard Tests"))
            {
                FindElement.ByName<Button>("DisableOtherKeyTabsButton").InvokeAndWait();

                FocusAndVerify(FindElement.ByName<Button>("KeyTab0ContentButton"));

                PressKeyAndWait(Key.Tab, ModifierKey.Control);
                Verify.AreEqual("0", GetKeyTabsSelectedIndex(), "Unexpected KeyTabs.SelectedIndex.");
                Verify.IsTrue(FindTab("KeyTab0").IsSelected, "Ctrl+Tab should keep KeyTab0 selected when every other tab is disabled.");

                FocusAndVerify(FindElement.ByName<Button>("KeyTab0ContentButton"));
                PressKeyAndWait(Key.Tab, ModifierKey.Control | ModifierKey.Shift);
                Verify.AreEqual("0", GetKeyTabsSelectedIndex(), "Unexpected KeyTabs.SelectedIndex.");
                Verify.IsTrue(FindTab("KeyTab0").IsSelected, "Ctrl+Shift+Tab should keep KeyTab0 selected when every other tab is disabled.");
            }
        }

        [TestMethod]
        [TestProperty("Description", "Left/Right move focus in the order tab, its close button, next tab, ..., add-tab button, and wrap around; disabled tabs and tabs without a close button are skipped.")]
        public void ArrowKeysMoveFocusAcrossTabsCloseButtonsAndAddButton()
        {
            using (var setup = new TestSetupHelper("TabView Keyboard Tests"))
            {
                UIObject keyTab0 = FindTab("KeyTab0");
                UIObject keyTab0Close = FindCloseButton(keyTab0);
                UIObject keyTab1 = FindTab("KeyTab1");
                UIObject keyTab1Close = FindCloseButton(keyTab1);
                UIObject keyTab2 = FindTab("KeyTab2");
                UIObject keyTab4 = FindTab("KeyTab4");
                UIObject keyTab5 = FindTab("KeyTab5");
                UIObject keyTab5Close = FindCloseButton(keyTab5);
                UIObject addButton = FindAddButton();

                FocusAndVerify(keyTab0);

                PressKeyAndWait(Key.Right);
                Verify.IsTrue(keyTab0Close.HasKeyboardFocus, "Right on KeyTab0 should focus its close button.");
                Verify.IsFalse(keyTab0Close.IsKeyboardFocusable,
                    "The close button should stay out of the tab order (IsTabStop restored to false) after it receives focus.");

                PressKeyAndWait(Key.Right);
                Verify.IsTrue(keyTab1.HasKeyboardFocus, "Right on KeyTab0's close button should focus KeyTab1.");

                PressKeyAndWait(Key.Right);
                Verify.IsTrue(keyTab1Close.HasKeyboardFocus, "Right on KeyTab1 should focus its close button.");

                PressKeyAndWait(Key.Right);
                Verify.IsTrue(keyTab2.HasKeyboardFocus, "Right on KeyTab1's close button should focus KeyTab2.");

                PressKeyAndWait(Key.Right);
                Verify.IsTrue(keyTab4.HasKeyboardFocus,
                    "KeyTab2 has no close button and KeyTab3 is disabled, so Right on KeyTab2 should focus KeyTab4.");

                PressKeyAndWait(Key.Left);
                Verify.IsTrue(keyTab2.HasKeyboardFocus, "Left on KeyTab4 should go back to KeyTab2.");

                FocusAndVerify(keyTab5);

                PressKeyAndWait(Key.Right);
                Verify.IsTrue(keyTab5Close.HasKeyboardFocus, "Right on KeyTab5 should focus its close button.");

                PressKeyAndWait(Key.Right);
                Verify.IsTrue(addButton.HasKeyboardFocus, "Right on the last close button should focus the add-tab button.");

                PressKeyAndWait(Key.Right);
                Verify.IsTrue(keyTab0.HasKeyboardFocus, "Right on the add-tab button should wrap to KeyTab0.");

                PressKeyAndWait(Key.Left);
                Verify.IsTrue(addButton.HasKeyboardFocus, "Left on KeyTab0 should wrap to the add-tab button.");

                PressKeyAndWait(Key.Left);
                Verify.IsTrue(keyTab5Close.HasKeyboardFocus, "Left on the add-tab button should focus the last close button.");

                Verify.AreEqual("0", GetKeyTabsSelectedIndex(), "Unexpected KeyTabs.SelectedIndex.");
                Verify.AreEqual("0", FindElement.ByName<TextBlock>("AddTabButtonClickCountTextBlock").DocumentText,
                    "Moving focus with the arrow keys should not invoke the add-tab button.");
            }
        }

        [TestMethod]
        [TestProperty("Description", "Left/Right skip collapsed tabs and close buttons hidden by CloseButtonOverlayMode.OnPointerOver.")]
        public void ArrowKeysSkipCollapsedTabsAndHiddenCloseButtons()
        {
            using (var setup = new TestSetupHelper("TabView Keyboard Tests"))
            {
                FindElement.ByName<CheckBox>("HideKeyTab4CheckBox").Check();
                FindElement.ByName<CheckBox>("CloseButtonOnPointerOverCheckBox").Check();
                Wait.ForIdle();

                UIObject keyTab0Close = FindCloseButton(FindTab("KeyTab0"));
                UIObject keyTab1 = FindTab("KeyTab1");
                UIObject keyTab2 = FindTab("KeyTab2");
                UIObject keyTab5 = FindTab("KeyTab5");
                UIObject addButton = FindAddButton();

                FocusAndVerify(keyTab1);

                PressKeyAndWait(Key.Right);
                Verify.IsTrue(keyTab2.HasKeyboardFocus, "Unselected KeyTab1 shows no close button in OnPointerOver mode, so Right should focus KeyTab2.");

                PressKeyAndWait(Key.Right);
                Verify.IsTrue(keyTab5.HasKeyboardFocus, "Right on KeyTab2 should skip disabled KeyTab3 and collapsed KeyTab4.");

                PressKeyAndWait(Key.Right);
                Verify.IsTrue(addButton.HasKeyboardFocus, "Unselected KeyTab5 shows no close button, so Right should focus the add-tab button.");

                PressKeyAndWait(Key.Left);
                Verify.IsTrue(keyTab5.HasKeyboardFocus, "Left on the add-tab button should focus KeyTab5.");

                PressKeyAndWait(Key.Left);
                Verify.IsTrue(keyTab2.HasKeyboardFocus, "Left on KeyTab5 should skip the collapsed and disabled tabs.");

                PressKeyAndWait(Key.Left);
                Verify.IsTrue(keyTab1.HasKeyboardFocus, "Left on KeyTab2 should focus KeyTab1.");

                PressKeyAndWait(Key.Left);
                Verify.IsTrue(keyTab0Close.HasKeyboardFocus, "Selected KeyTab0 keeps its close button, so Left on KeyTab1 should focus it.");
                Verify.AreEqual("0", FindElement.ByName<TextBlock>("AddTabButtonClickCountTextBlock").DocumentText,
                    "Moving focus onto and off the add-tab button with the arrow keys should not invoke it.");
            }
        }

        [TestMethod]
        [TestProperty("Description", "In right-to-left flow direction Left moves focus forward and Right moves it backward, on tabs and on the add-tab button.")]
        public void ArrowKeysFollowRightToLeftFlowDirection()
        {
            using (var setup = new TestSetupHelper("TabView Keyboard Tests"))
            {
                FindElement.ByName<CheckBox>("RightToLeftCheckBox").Check();
                Wait.ForIdle();

                UIObject keyTab0 = FindTab("KeyTab0");
                UIObject keyTab0Close = FindCloseButton(keyTab0);
                UIObject keyTab1 = FindTab("KeyTab1");
                UIObject keyTab5Close = FindCloseButton(FindTab("KeyTab5"));
                UIObject addButton = FindAddButton();

                FocusAndVerify(keyTab0);

                PressKeyAndWait(Key.Left);
                Verify.IsTrue(keyTab0Close.HasKeyboardFocus, "In RTL, Left on KeyTab0 should move forward to its close button.");

                PressKeyAndWait(Key.Left);
                Verify.IsTrue(keyTab1.HasKeyboardFocus, "In RTL, Left on KeyTab0's close button should move forward to KeyTab1.");

                PressKeyAndWait(Key.Right);
                Verify.IsTrue(keyTab0Close.HasKeyboardFocus, "In RTL, Right on KeyTab1 should move back to KeyTab0's close button.");

                PressKeyAndWait(Key.Right);
                Verify.IsTrue(keyTab0.HasKeyboardFocus, "In RTL, Right on KeyTab0's close button should move back to KeyTab0.");

                PressKeyAndWait(Key.Right);
                Verify.IsTrue(addButton.HasKeyboardFocus, "In RTL, Right on the first tab should wrap back to the add-tab button.");

                PressKeyAndWait(Key.Right);
                Verify.IsTrue(keyTab5Close.HasKeyboardFocus, "In RTL, Right on the add-tab button should move back to the last close button.");

                PressKeyAndWait(Key.Left);
                Verify.IsTrue(addButton.HasKeyboardFocus, "In RTL, Left on the last close button should move forward to the add-tab button.");

                PressKeyAndWait(Key.Left);
                Verify.IsTrue(keyTab0.HasKeyboardFocus, "In RTL, Left on the add-tab button should wrap forward to KeyTab0.");
                Verify.AreEqual("0", FindElement.ByName<TextBlock>("AddTabButtonClickCountTextBlock").DocumentText,
                    "Arrow keys on the add-tab button should move focus without invoking it.");
            }
        }

        [TestMethod]
        [TestProperty("Description", "Alt+Arrow and Shift+Arrow move focus between tab elements, Alt+Shift+Arrow does not, and keys other than Left/Right on the add-tab button keep their normal behavior.")]
        public void ArrowKeyModifiersAndOtherKeysOnAddButton()
        {
            using (var setup = new TestSetupHelper("TabView Keyboard Tests"))
            {
                UIObject keyTab1 = FindTab("KeyTab1");
                UIObject keyTab1Close = FindCloseButton(keyTab1);
                UIObject addButton = FindAddButton();
                TextBlock addTabButtonClickCount = FindElement.ByName<TextBlock>("AddTabButtonClickCountTextBlock");

                FocusAndVerify(keyTab1);

                PressKeyAndWait(Key.Right, ModifierKey.Alt);
                Verify.IsTrue(keyTab1Close.HasKeyboardFocus, "Alt+Right should move focus to KeyTab1's close button.");

                PressKeyAndWait(Key.Left, ModifierKey.Shift);
                Verify.IsTrue(keyTab1.HasKeyboardFocus, "Shift+Left should move focus back to KeyTab1.");

                PressKeyAndWait(Key.Right, ModifierKey.Alt | ModifierKey.Shift);
                Verify.IsFalse(keyTab1Close.HasKeyboardFocus,
                    "Alt+Shift+Right is the reorder gesture, so TabView must not move focus to KeyTab1's close button.");

                FocusAndVerify(addButton);

                PressKeyAndWait(Key.F2);
                Verify.IsTrue(addButton.HasKeyboardFocus, "A key other than Left/Right should not move focus away from the add-tab button.");
                Verify.AreEqual("0", addTabButtonClickCount.DocumentText, "F2 should not invoke the add-tab button.");

                PressKeyAndWait(Key.Enter);
                Verify.AreEqual("1", addTabButtonClickCount.DocumentText, "Enter on the add-tab button should still raise AddTabButtonClick once.");
                Verify.IsTrue(addButton.HasKeyboardFocus, "The add-tab button should keep focus after Enter.");
            }
        }

        [TestMethod]
        [TestProperty("Description", "Ctrl+Tab and the arrow keys use the item count of a TabItemsSource that is only an IEnumerable<object>.")]
        public void KeyboardNavigationWithEnumerableOnlyItemsSource()
        {
            using (var setup = new TestSetupHelper("TabView Keyboard Tests"))
            {
                UIObject iterTab0 = FindTab("IterTab0");
                TabItem iterTab3 = FindTab("IterTab3");
                UIObject iterTab3Close = FindCloseButton(iterTab3);
                TextBlock selectedIndex = FindElement.ByName<TextBlock>("IterableTabsSelectedIndexTextBlock");

                FocusAndVerify(iterTab0);

                PressKeyAndWait(Key.Tab, ModifierKey.Control);
                Verify.AreEqual("1", selectedIndex.DocumentText, "Ctrl+Tab should select the second item.");
                Verify.IsTrue(FindTab("IterTab1").IsSelected, "IterTab1 should be selected.");

                PressKeyAndWait(Key.Tab, ModifierKey.Control | ModifierKey.Shift);
                Verify.AreEqual("0", selectedIndex.DocumentText, "Ctrl+Shift+Tab should select the first item again.");

                PressKeyAndWait(Key.Tab, ModifierKey.Control | ModifierKey.Shift);
                Verify.AreEqual("3", selectedIndex.DocumentText, "Ctrl+Shift+Tab on the first item should wrap to the fourth (last) item.");
                Verify.IsTrue(iterTab3.IsSelected, "IterTab3 should be selected.");

                FocusAndVerify(iterTab3);

                PressKeyAndWait(Key.Right);
                Verify.IsTrue(iterTab3Close.HasKeyboardFocus, "Right on IterTab3 should focus its close button.");

                // Not covered here: Right on the last close button of this TabView (no add-tab button) would wrap to
                // IterTab0, but that hits PC-1 (MUX_ASSERT(focusResult) in TabView::MoveFocus fails on chk).
                PressKeyAndWait(Key.Left);
                Verify.IsTrue(iterTab3.HasKeyboardFocus, "Left on IterTab3's close button should focus IterTab3.");
                Verify.IsFalse(iterTab0.HasKeyboardFocus, "IterTab0 should not have focus.");

                Verify.AreEqual("0", FindElement.ByName<TextBlock>("KeyTabsSelectedIndexTextBlock").DocumentText,
                    "Keyboard navigation in IterableTabs should not change the selection of KeyTabs.");
            }
        }

        [TestMethod]
        [TestProperty("Description", "Ctrl+Tab, Ctrl+Shift+Tab and the arrow keys reach every tab and close button when TabItemsSource is a list without a generic interface.")]
        public void KeyboardNavigationWithUntypedItemsSource()
        {
            using (var setup = new TestSetupHelper("TabView Keyboard Tests"))
            {
                TabItem untypedTab0 = FindTab("UntypedTab0");
                TabItem untypedTab1 = FindTab("UntypedTab1");
                TabItem untypedTab2 = FindTab("UntypedTab2");
                UIObject untypedTab0Close = FindCloseButton(untypedTab0);

                FocusAndVerify(untypedTab0);

                PressKeyAndWait(Key.Tab, ModifierKey.Control);
                Verify.IsTrue(untypedTab1.IsSelected, "Ctrl+Tab should select UntypedTab1.");

                PressKeyAndWait(Key.Tab, ModifierKey.Control | ModifierKey.Shift);
                Verify.IsTrue(untypedTab0.IsSelected, "Ctrl+Shift+Tab should select UntypedTab0 again.");

                PressKeyAndWait(Key.Tab, ModifierKey.Control | ModifierKey.Shift);
                Verify.IsTrue(untypedTab2.IsSelected, "Ctrl+Shift+Tab on the first tab should wrap to UntypedTab2, the last tab.");

                FocusAndVerify(untypedTab0);

                PressKeyAndWait(Key.Right);
                Verify.IsTrue(untypedTab0Close.HasKeyboardFocus, "Right on UntypedTab0 should focus its close button.");

                PressKeyAndWait(Key.Right);
                Verify.IsTrue(untypedTab1.HasKeyboardFocus, "Right on UntypedTab0's close button should focus UntypedTab1.");

                PressKeyAndWait(Key.Left);
                Verify.IsTrue(untypedTab0Close.HasKeyboardFocus, "Left on UntypedTab1 should go back to UntypedTab0's close button.");
            }
        }

        [TestMethod]
        [TestProperty("Description", "The app still answers after Ctrl+Shift+Tab in a TabView whose template has no list for the tabs.")]
        public void CtrlShiftTabWithoutTabListDoesNotHang()
        {
            using (var setup = new TestSetupHelper("TabView Keyboard Tests"))
            {
                FocusAndVerify(FindElement.ByName<Button>("NoTabListButton"));

                PressKeyAndWait(Key.Tab, ModifierKey.Control | ModifierKey.Shift);

                Log.Comment("Only an app that still answers can move the focus.");
                FocusAndVerify(FindTab("KeyTab0"));
            }
        }

        [TestMethod]
        [TestProperty("Description", "Left/Right on a Button or a Hyperlink inside a tab's header are not part of TabView's tab/close-button focus order: TabView leaves the key to the tab list, whose own arrow-key navigation moves focus to the next tab.")]
        public void ArrowKeysOnElementsInsideTabHeaderAreLeftToTheTabList()
        {
            using (var setup = new TestSetupHelper("TabView Keyboard Tests"))
            {
                TabItem headerTab0 = FindTab("HeaderTab0");
                TabItem headerTab1 = FindTab("HeaderTab1");
                UIObject headerTab0Close = FindCloseButton(headerTab0);
                UIObject headerButton = FindElement.ByName("HeaderButton");
                Verify.IsNotNull(headerButton, "HeaderButton");

                FocusAndVerify(headerButton);
                PressKeyAndWait(Key.Right);
                Log.Comment("Focus after Right on HeaderButton: " + UIObject.Focused.Name);
                Verify.IsFalse(headerTab0Close.HasKeyboardFocus, "Right on a Button in the header should not move focus to HeaderTab0's close button.");
                Verify.IsTrue(headerTab1.HasKeyboardFocus, "TabView leaves Right on a Button in the header unhandled, so the tab list moves focus to the next tab.");

                Log.Comment("Tab from the header button to the Hyperlink in the same header (a focusable element that is not a Control).");
                FocusAndVerify(headerButton);
                PressKeyAndWait(Key.Tab);
                Log.Comment("Focus after Tab on HeaderButton: " + UIObject.Focused.Name);
                Verify.AreEqual("HeaderLink", UIObject.Focused.Name, "Tab should move focus from the header button to the header hyperlink.");

                PressKeyAndWait(Key.Right);
                Log.Comment("Focus after Right on HeaderLink: " + UIObject.Focused.Name);
                Verify.IsFalse(headerTab0Close.HasKeyboardFocus, "Right on a Hyperlink in the header should not move focus to HeaderTab0's close button.");
                Verify.IsTrue(headerTab1.HasKeyboardFocus, "TabView leaves Right on a Hyperlink in the header unhandled, so the tab list moves focus to the next tab.");

                Log.Comment("For comparison, Right on HeaderTab0 itself follows TabView's focus order.");
                FocusAndVerify(headerTab0);
                PressKeyAndWait(Key.Right);
                Verify.IsTrue(headerTab0Close.HasKeyboardFocus, "Right on HeaderTab0 moves focus to its close button.");
                Verify.IsTrue(headerTab0.IsSelected, "HeaderTab0 stays selected.");
            }
        }

        private static TabItem FindTab(string name)
        {
            TabItem tab = FindElement.ByName<TabItem>(name);
            Verify.IsNotNull(tab, "Tab '" + name + "' should be in the UIA tree.");
            return tab;
        }

        private static UIObject FindCloseButton(UIObject tab)
        {
            UIObject closeButton = tab.Descendants.Find(UICondition.CreateFromId("CloseButton"));
            Verify.IsNotNull(closeButton, "Tab '" + tab.Name + "' should have a visible close button.");
            return closeButton;
        }

        private static UIObject FindAddButton()
        {
            UIObject keyTabs = FindElement.ByName("KeyTabs");
            Verify.IsNotNull(keyTabs, "KeyTabs should be in the UIA tree.");
            UIObject addButton = keyTabs.Descendants.Find(UICondition.CreateFromId("AddButton"));
            Verify.IsNotNull(addButton, "KeyTabs should have an add-tab button.");
            return addButton;
        }

        private static void FocusAndVerify(UIObject element)
        {
            element.SetFocus();
            Wait.ForIdle();
            Verify.IsTrue(element.HasKeyboardFocus, "'" + element.Name + "' should have keyboard focus.");
        }

        private static void PressKeyAndWait(Key key, ModifierKey modifiers = ModifierKey.None)
        {
            Log.Comment("Press " + (modifiers == ModifierKey.None ? "" : modifiers + "+") + key);
            KeyboardHelper.PressKey(key, modifiers);
            Wait.ForIdle();
        }

        private static string GetKeyTabsSelectedIndex()
        {
            return FindElement.ByName<TextBlock>("KeyTabsSelectedIndexTextBlock").DocumentText;
        }
    }
}
