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

namespace Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests
{
    // Gamepad, keyboard and mouse input on the "TreeView Coverage" test page: a node mode TreeView
    // Root(Root.0, Root.1(Root.1.0), Root.2) with Root expanded; each row's automation name is its node's content.
    // "Get state" writes "order=<Root's children>;expanded=<expanded nodes>;selected=<selected nodes>" to StateTextBlock.
    // The drag handlers record "<items>;Cancel=<before>-><after>" and "<items>;DropResult=<result>".
    //
    // Not covered here: drops on a TreeView row or between rows. With injected input on the test VMs no drop target
    // receives the drag (TreeViewDragAndDropOnNode_NodeMode fails there: the drop onto Root.1 never happens).
    [TestClass]
    public class TreeViewCoverageInteractionTests
    {
        [ClassInitialize]
        [TestProperty("RunAs", "User")]
        [TestProperty("Classification", "Integration")]
        [TestProperty("TestPass:IncludeOnlyOn", "Desktop")]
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
        [TestProperty("Description", "In Multiple selection mode, gamepad A on a leaf toggles its selection (selected, then unselected) without changing the order or the expanded nodes.")]
        public void GamepadAOnALeafTogglesItsSelectionInMultipleMode()
        {
            using (var setup = new TestSetupHelper("TreeView Coverage Tests"))
            {
                ClickButton("SetMultipleSelectionButton");
                Verify.AreEqual("order=Root.0,Root.1,Root.2;expanded=Root;selected=", GetState(), "Precondition: nothing selected");

                PressGamepadA("Root.0");
                Verify.AreEqual("order=Root.0,Root.1,Root.2;expanded=Root;selected=Root.0", GetState(),
                    "The first A on the leaf Root.0 selects it");

                PressGamepadA("Root.0");
                Verify.AreEqual("order=Root.0,Root.1,Root.2;expanded=Root;selected=", GetState(),
                    "The second A on the leaf Root.0 unselects it");
            }
        }

        [TestMethod]
        [TestProperty("Description", "Alt+Shift+Down and Alt+Shift+Up on an expanded node that is not at the end of its siblings collapse it and move it one place down and up.")]
        public void KeyboardReorderCollapsesAnExpandedNodeBeforeMovingIt()
        {
            using (var setup = new TestSetupHelper("TreeView Coverage Tests"))
            {
                FocusItem("Root.1");
                PressKey(Key.Right);
                Verify.AreEqual("order=Root.0,Root.1,Root.2;expanded=Root,Root.1", GetOrderAndExpanded(), "Right expands Root.1");

                FocusItem("Root.1");
                PressKey(Key.Down, ModifierKey.Alt | ModifierKey.Shift);
                Verify.AreEqual("order=Root.0,Root.2,Root.1;expanded=Root", GetOrderAndExpanded(), "Alt+Shift+Down collapses Root.1 and moves it after Root.2");

                FocusItem("Root.1");
                PressKey(Key.Right);
                Verify.AreEqual("order=Root.0,Root.2,Root.1;expanded=Root,Root.1", GetOrderAndExpanded(), "Right expands Root.1 again");

                FocusItem("Root.1");
                PressKey(Key.Up, ModifierKey.Alt | ModifierKey.Shift);
                Verify.AreEqual("order=Root.0,Root.1,Root.2;expanded=Root", GetOrderAndExpanded(), "Alt+Shift+Up collapses Root.1 and moves it before Root.2");
            }
        }

        [TestMethod]
        [TestProperty("Description", "A mouse drag of a row that no drop target accepts raises DragItemsStarting with Cancel false and DragItemsCompleted with DropResult None; the tree is unchanged.")]
        public void DragItemsStartingAndCompletedReportCancelAndDropResult()
        {
            using (var setup = new TestSetupHelper("TreeView Coverage Tests"))
            {
                DragTo("Root.2", "NoDropAreaText");

                Verify.AreEqual("Root.2;Cancel=False->False", GetText("DragStartingTextBlock"),
                    "DragItemsStarting reports the dragged node and Cancel false (the handler doesn't cancel)");
                Verify.AreEqual("Root.2;DropResult=None", GetText("DragCompletedTextBlock"),
                    "DragItemsCompleted reports the dragged node and DropResult None");
                Verify.AreEqual("order=Root.0,Root.1,Root.2;expanded=Root;selected=", GetState(), "The tree is unchanged");
            }
        }

        [TestMethod]
        [TestProperty("Description", "Setting Cancel in DragItemsStarting cancels the drag: the handler reads back Cancel true and DragItemsCompleted is not raised; the tree is unchanged.")]
        public void CancelingDragItemsStartingPreventsTheDrag()
        {
            using (var setup = new TestSetupHelper("TreeView Coverage Tests"))
            {
                FindElement.ByName<CheckBox>("CancelDragCheckBox").Check();
                Wait.ForIdle();

                DragTo("Root.2", "NoDropAreaText");

                Verify.AreEqual("Root.2;Cancel=False->True", GetText("DragStartingTextBlock"),
                    "DragItemsStarting was raised for Root.2 and reports the Cancel value set by the handler");
                Verify.AreEqual("none", GetText("DragCompletedTextBlock"), "A canceled drag does not raise DragItemsCompleted");
                Verify.AreEqual("order=Root.0,Root.1,Root.2;expanded=Root;selected=", GetState(), "The tree is unchanged");
            }
        }

        [TestMethod]
        [TestProperty("Description", "After the page removes its DragItemsStarting and DragItemsCompleted handlers and attaches replacements, a drag calls only the replacements.")]
        public void RemovedDragHandlersAreNotCalledForALaterDrag()
        {
            using (var setup = new TestSetupHelper("TreeView Coverage Tests"))
            {
                ClickButton("ReplaceDragHandlersButton");
                Verify.AreEqual("attached", GetText("ReplacementDragTextBlock"), "Precondition: the replacement handlers are attached");

                DragTo("Root.0", "NoDropAreaText");

                Verify.AreEqual("starting=Root.0;completed=Root.0;DropResult=None", GetText("ReplacementDragTextBlock"),
                    "The replacement handlers get DragItemsStarting and DragItemsCompleted for Root.0");
                Verify.AreEqual("none", GetText("DragStartingTextBlock"), "The removed DragItemsStarting handler is not called");
                Verify.AreEqual("none", GetText("DragCompletedTextBlock"), "The removed DragItemsCompleted handler is not called");
                Verify.AreEqual("order=Root.0,Root.1,Root.2;expanded=Root;selected=", GetState(), "The tree is unchanged");
            }
        }

        private static void ClickButton(string name)
        {
            var button = new Button(FindElement.ByName(name));
            button.InvokeAndWait();
            Wait.ForIdle();
        }

        private static string GetState()
        {
            ClickButton("GetStateButton");
            return GetText("StateTextBlock");
        }

        // The order and expanded parts of the state (the selection in Single mode follows the focus and is not checked).
        private static string GetOrderAndExpanded()
        {
            string state = GetState();
            Log.Comment("State: " + state);
            int selectedIndex = state.IndexOf(";selected=", System.StringComparison.Ordinal);
            return selectedIndex >= 0 ? state.Substring(0, selectedIndex) : state;
        }

        private static UIObject FindItem(string name)
        {
            ElementCache.Refresh();
            UIObject item = FindElement.ByName(name);
            Verify.IsNotNull(item, "Found the row " + name);
            return item;
        }

        private static void FocusItem(string name)
        {
            FindItem(name).SetFocus();
            Wait.ForIdle();
        }

        private static void PressKey(Key key, ModifierKey modifiers = ModifierKey.None)
        {
            KeyboardHelper.PressKey(key, modifiers);
            Wait.ForIdle();
        }

        private static void PressGamepadA(string name)
        {
            UIObject item = FindItem(name);
            item.SetFocus();
            Wait.ForIdle();
            GamepadHelper.PressButton(item, GamepadButton.A);
            Wait.ForIdle();
        }

        // Presses the left mouse button on the source, moves to the target over two seconds and releases the button there
        // (test infra mouse drag helper).
        private static void DragTo(string sourceName, string targetName)
        {
            UIObject source = FindItem(sourceName);
            UIObject target = FindItem(targetName);
            Log.Comment("Mouse drag from {0} to {1}.", sourceName, targetName);
            InputHelper.MouseDragToTarget(source, target);
            ElementCache.Refresh();
        }

        private static string GetText(string name)
        {
            TextBlock textBlock = FindElement.ByName<TextBlock>(name);
            Verify.IsNotNull(textBlock, name);
            return textBlock?.DocumentText;
        }
    }
}
