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

using Point = System.Drawing.Point;

namespace Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests
{
    // Mouse input on tabs on the "TabView Pointer" test page.
    //
    // SourceTabs uses TabItemsSource (DragItem0, DragItem1, DragItem2; each tab's automation name is its data item),
    // CanDragTabs, no reordering, and does not accept drops. Below it, NoDropAreaText is in an area where nothing accepts
    // drops. The page records SourceTabs' TabDragStarting (item;tab;Cancel), TabDragCompleted (DropResult;item;tab) and
    // TabDroppedOutside (item;tab). CancelDragCheckBox makes the TabDragStarting handler cancel the drag.
    // CloseTabs has two closable tabs (CloseTab0, CloseTab1); its TabCloseRequested handler only records the tab's name.
    // ReorderTabs (ReorderTab0, ReorderTab1, ReorderTab2) keeps the default CanDragTabs and CanReorderTabs, so its tabs can only
    // be reordered. The page records when a drag of ReorderTab1 is over and, on request, whether its drag visual is shown.
    //
    // Not covered here: dropping a tab on another TabView (TabStripDrop, DragEnter/DragLeave and the room a
    // SizeToContent/Compact TabView reserves while a tab is dragged over it). With injected mouse input on the test VMs the
    // system drag and drop loop ends with DropResult None about 0.1 s after the drag starts, so no other drop target is
    // ever reached.
    [TestClass]
    public class TabViewPointerTests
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
        [TestProperty("Description", "A tab drag that no drop target accepts raises TabDragStarting (data item, tab, Cancel false), TabDragCompleted with DropResult None and TabDroppedOutside, each with the dragged data item and its tab; the tab stays in the TabView.")]
        public void DraggingTabWhereNothingAcceptsTheDropRaisesTabDroppedOutside()
        {
            using (var setup = new TestSetupHelper("TabView Pointer Tests"))
            {
                UIObject dragItem1 = FindElement.ByName("DragItem1");
                UIObject noDropArea = FindElement.ByName("NoDropAreaText");
                Verify.IsNotNull(dragItem1, "DragItem1");
                Verify.IsNotNull(noDropArea, "NoDropAreaText");

                DragTo(dragItem1, noDropArea);

                Verify.AreEqual("DragItem1;DragItem1;Cancel=False", GetText("DragStartingTextBlock"),
                    "TabDragStarting reports the dragged data item and its tab, and the drag is not canceled by default.");
                Verify.AreEqual("None;DragItem1;DragItem1", GetText("DragCompletedTextBlock"),
                    "TabDragCompleted reports DropResult None, the dragged data item and its tab when nothing accepted the drop.");
                Verify.AreEqual("DragItem1;DragItem1", GetText("DroppedOutsideTextBlock"),
                    "TabDroppedOutside reports the dragged data item and its tab.");
                VerifySourceTabs("A tab dropped outside stays in the TabView.");
            }
        }

        [TestMethod]
        [TestProperty("Description", "Setting Cancel in TabDragStarting cancels the drag: the handler reads back Cancel=True, and neither TabDragCompleted nor TabDroppedOutside is raised.")]
        public void CancelingTabDragStartingPreventsTheDrag()
        {
            using (var setup = new TestSetupHelper("TabView Pointer Tests"))
            {
                FindElement.ByName<CheckBox>("CancelDragCheckBox").Check();
                Wait.ForIdle();

                UIObject dragItem2 = FindElement.ByName("DragItem2");
                UIObject noDropArea = FindElement.ByName("NoDropAreaText");
                Verify.IsNotNull(dragItem2, "DragItem2");
                Verify.IsNotNull(noDropArea, "NoDropAreaText");

                DragTo(dragItem2, noDropArea);

                Verify.AreEqual("DragItem2;DragItem2;Cancel=True", GetText("DragStartingTextBlock"),
                    "TabDragStarting was raised for DragItem2 and reports the Cancel value set by the handler.");
                Verify.AreEqual("none", GetText("DragCompletedTextBlock"), "A canceled drag does not raise TabDragCompleted.");
                Verify.AreEqual("none", GetText("DroppedOutsideTextBlock"), "A canceled drag does not raise TabDroppedOutside.");
                VerifySourceTabs("The tabs are unchanged.");
            }
        }

        [TestMethod]
        [TestProperty("Description", "In a TabView with the default CanDragTabs and CanReorderTabs, a dragged tab no longer shows its drag visual after the drag, also when another tab is selected.")]
        public void DragVisualIsHiddenAfterDraggingTabThatCanOnlyBeReordered()
        {
            using (var setup = new TestSetupHelper("TabView Pointer Tests"))
            {
                UIObject reorderTab1 = FindElement.ByName("ReorderTab1");
                UIObject noDropArea = FindElement.ByName("NoDropAreaText");
                Verify.IsNotNull(reorderTab1, "ReorderTab1");
                Verify.IsNotNull(noDropArea, "NoDropAreaText");

                DragTo(reorderTab1, noDropArea);
                Verify.AreEqual("completed", GetText("ReorderDragTextBlock"), "ReorderTab1 was dragged and the drag is over.");

                SelectOtherTabAndVerifyDragVisualIsHidden();
            }
        }

        [TestMethod]
        [TestProperty("Description", "In a TabView with the default CanDragTabs and CanReorderTabs, a tab moved to another place no longer shows its drag visual when another tab is selected.")]
        public void DragVisualIsHiddenAfterReorderingTab()
        {
            using (var setup = new TestSetupHelper("TabView Pointer Tests"))
            {
                UIObject reorderTab1 = FindElement.ByName("ReorderTab1");
                UIObject reorderTab2 = FindElement.ByName("ReorderTab2");
                Verify.IsNotNull(reorderTab1, "ReorderTab1");
                Verify.IsNotNull(reorderTab2, "ReorderTab2");

                Log.Comment("Touch drag, because an injected mouse drag ends before it reaches the other tab.");
                InputHelper.DragToTarget(reorderTab1, reorderTab2, 40);
                ElementCache.Refresh();
                VerifyTabs("ReorderTabs", "ReorderTab0,ReorderTab2,ReorderTab1", "ReorderTab1 was moved behind ReorderTab2.");

                SelectOtherTabAndVerifyDragVisualIsHidden();
            }
        }

        [TestMethod]
        [TestProperty("Description", "A middle-button press on a tab closes it only when released over the tab: released after leaving the tab it requests no close; when the pointer leaves and comes back before the release, it does.")]
        public void MiddleButtonCloseRequiresReleaseOverTheTab()
        {
            using (var setup = new TestSetupHelper("TabView Pointer Tests"))
            {
                UIObject closeTab0 = FindElement.ByName("CloseTab0");
                UIObject closeTab1 = FindElement.ByName("CloseTab1");
                UIObject noDropArea = FindElement.ByName("NoDropAreaText");
                Verify.IsNotNull(closeTab0, "CloseTab0");
                Verify.IsNotNull(closeTab1, "CloseTab1");
                Verify.IsNotNull(noDropArea, "NoDropAreaText");
                Point outside = noDropArea.GetClickablePoint();

                Log.Comment("Middle-button press on CloseTab1, move off the tab and release there.");
                MiddleButtonGesture(closeTab1.GetClickablePoint(), outside, returnToPress: false);
                Verify.AreEqual("none", GetText("CloseRequestsTextBlock"), "A middle-button press released outside the tab does not request a close.");

                Log.Comment("Middle-button press on CloseTab0, move off the tab, come back and release over it.");
                MiddleButtonGesture(closeTab0.GetClickablePoint(), outside, returnToPress: true);
                Verify.AreEqual("CloseTab0", GetText("CloseRequestsTextBlock"),
                    "A middle-button press that leaves the tab and is released back over it requests the tab's close.");
            }
        }

        // Presses the middle mouse button at press, moves to away and, if returnToPress, back to press, then releases the
        // button. The button is always released, even if a step fails.
        private static void MiddleButtonGesture(Point press, Point away, bool returnToPress)
        {
            PointerInput.Move(press);
            PointerInput.Press(PointerButtons.Middle);
            try
            {
                Wait.ForIdle();
                PointerInput.Move(away);
                Wait.ForIdle();
                if (returnToPress)
                {
                    PointerInput.Move(press);
                    Wait.ForIdle();
                }
            }
            finally
            {
                PointerInput.Release(PointerButtons.Middle);
                Wait.ForIdle();
            }
        }

        // Presses the left mouse button on the source, moves to the target over two seconds and releases the button there
        // (test infra mouse drag helper).
        private static void DragTo(UIObject source, UIObject target)
        {
            Log.Comment("Mouse drag from {0} to {1}.", source.Name, target.Name);
            InputHelper.MouseDragToTarget(source, target);
            ElementCache.Refresh();
        }

        private static void SelectOtherTabAndVerifyDragVisualIsHidden()
        {
            Log.Comment("Select another tab without moving the pointer over ReorderTab1.");
            FindElement.ByName<TabItem>("ReorderTab0").Select();
            Wait.ForIdle();

            FindElement.ByName<Button>("GetReorderTab1DragVisualButton").InvokeAndWait();
            Verify.AreEqual("Collapsed", GetText("ReorderTab1DragVisualTextBlock"),
                "The drag visual (a box in the color of a selected tab) is hidden after the drag.");
        }

        private static string GetText(string name)
        {
            TextBlock textBlock = FindElement.ByName<TextBlock>(name);
            Verify.IsNotNull(textBlock, name);
            return textBlock?.DocumentText;
        }

        // Checks the tabs that SourceTabs actually exposes in the UIA tree: DragItem0, DragItem1 and DragItem2, in order.
        private static void VerifySourceTabs(string message)
        {
            VerifyTabs("SourceTabs", "DragItem0,DragItem1,DragItem2", message);
        }

        private static void VerifyTabs(string tabViewName, string expectedTabs, string message)
        {
            UIObject tabView = FindElement.ByName(tabViewName);
            Verify.IsNotNull(tabView, tabViewName);
            if (tabView == null)
            {
                return;
            }

            var tabNames = new global::System.Collections.Generic.List<string>();
            foreach (UIObject element in tabView.Descendants)
            {
                if (element.ControlType == ControlType.TabItem)
                {
                    tabNames.Add(element.Name);
                }
            }
            Verify.AreEqual(expectedTabs, string.Join(",", tabNames), message);
        }
    }
}
