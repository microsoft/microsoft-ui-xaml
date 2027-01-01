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
    // Touch drags of content from outside a TreeView onto its rows, on the "TreeView External Drop" test page (GitHub #10246).
    // The TreeView has AllowDrop, CanDragItems and CanReorderItems false (DefaultTreeViewSettingsCheckBox turns AllowDrop
    // and CanReorderItems on); each row is a 50px high TreeViewItem from the item
    // template with AllowDrop true and handlers that accept Copy in DragOver. ItemEventsTextBlock shows, per row,
    // "<row>:enter=<n>,over=<yes|no>,leave=<n>,drop=<n>".
    [TestClass]
    public class TreeViewExternalDropInteractionTests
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
        [TestProperty("Description", "Control: the same content dropped on a Border outside the TreeView is delivered, so drops work in this environment.")]
        public void ExternalContentDropsOnATargetOutsideTheTreeView()
        {
            using (var setup = new TestSetupHelper("TreeView External Drop Tests"))
            {
                DragTo("DragSource", "ControlDropTarget");

                Verify.AreEqual("dropped", GetText("ControlDropTextBlock"), "The Border outside the TreeView gets the Drop");
            }
        }

        [TestMethod]
        [TestProperty("Description", "Dragging external content straight into the middle of the first row raises the row's DragOver handler, so its Copy is accepted and the row's Drop handler runs.")]
        public void ExternalDragStraightOntoARowRaisesItsDragOverAndDrop()
        {
            using (var setup = new TestSetupHelper("TreeView External Drop Tests"))
            {
                DragTo("DragSource", "Item 1");

                Verify.AreEqual("Item 1:enter=1,over=yes,leave=0,drop=1", GetText("ItemEventsTextBlock"),
                    "Item 1's DragOver handler runs and accepts Copy, so the drop is delivered to Item 1's Drop handler");
            }
        }

        [TestMethod]
        [TestProperty("Description", "After external content is dropped on a row and the pointer moves away, the row is back in the Normal visual state, not stuck in PointerOver.")]
        public void RowLeavesThePointerOverStateAfterAnExternalDrop()
        {
            using (var setup = new TestSetupHelper("TreeView External Drop Tests"))
            {
                // The reporter's workaround: also accept in DragEnter, so the drop is delivered even where DragOver isn't raised.
                FindElement.ByName<CheckBox>("AcceptInDragEnterCheckBox").Check();
                Wait.ForIdle();

                DragTo("DragSource", "Item 1");
                Verify.IsTrue(GetText("ItemEventsTextBlock").EndsWith("drop=1", System.StringComparison.Ordinal),
                    "Precondition: the drop was delivered to Item 1");

                InputHelper.MoveMouse(FindElement.ByName("AwayArea"), 0, 0);

                var button = new Button(FindElement.ByName("GetItem1VisualStateButton"));
                button.InvokeAndWait();
                Verify.AreEqual("Normal", GetText("Item1VisualStateTextBlock"),
                    "Item 1's CommonStates state after the drop, with the pointer away from it");
            }
        }

        [TestMethod]
        [TestProperty("Description", "With TreeView's default AllowDrop and CanReorderItems, dragging external content straight into the middle of a row raises the row's DragOver handler, its Copy is kept and the row's Drop handler runs.")]
        public void ExternalDragOntoARowOfADefaultTreeViewRaisesItsDragOverAndDrop()
        {
            using (var setup = new TestSetupHelper("TreeView External Drop Tests"))
            {
                FindElement.ByName<CheckBox>("DefaultTreeViewSettingsCheckBox").Check();
                Wait.ForIdle();

                DragTo("DragSource", "Item 1");

                Verify.AreEqual("Item 1:enter=1,over=yes,leave=0,drop=1", GetText("ItemEventsTextBlock"),
                    "Item 1's DragOver handler runs, the TreeView list doesn't reset its Copy, and Item 1's Drop handler runs");
            }
        }

        [TestMethod]
        [TestProperty("Description", "Control: with TreeView's default AllowDrop and CanReorderItems, a row that accepts Copy in DragEnter (the workaround from #10246) still gets the drop.")]
        public void RowAcceptingInDragEnterGetsTheDropInADefaultTreeView()
        {
            using (var setup = new TestSetupHelper("TreeView External Drop Tests"))
            {
                FindElement.ByName<CheckBox>("DefaultTreeViewSettingsCheckBox").Check();
                FindElement.ByName<CheckBox>("AcceptInDragEnterCheckBox").Check();
                Wait.ForIdle();

                DragTo("DragSource", "Item 1");

                Verify.IsTrue(GetText("ItemEventsTextBlock").EndsWith("drop=1", System.StringComparison.Ordinal),
                    "The drop is delivered to Item 1");
            }
        }

        [TestMethod]
        [TestProperty("Description", "With TreeView.AllowDrop false inside an outer drop zone that rejects drags, a row that accepts external content in DragEnter still gets the Drop when the drag goes into the middle of the row: the row's DragOver doesn't reach the outer zone, as before.")]
        public void RowAcceptingInDragEnterGetsTheDropInsideARejectingOuterDropZone()
        {
            using (var setup = new TestSetupHelper("TreeView External Drop Tests"))
            {
                FindElement.ByName<CheckBox>("OuterDropZoneRejectsCheckBox").Check();
                FindElement.ByName<CheckBox>("AcceptInDragEnterCheckBox").Check();
                Wait.ForIdle();

                // The drag crosses the outer zone's own area before it enters Item 1.
                DragTo("DragSource", "Item 1");

                Verify.AreEqual("rejected", GetText("OuterDropZoneTextBlock"),
                    "Positive control: the outer drop zone got DragOver and rejected the drag where there is no row");
                Verify.IsTrue(GetText("ItemEventsTextBlock").EndsWith("drop=1", System.StringComparison.Ordinal),
                    "Item 1 accepted in DragEnter and its DragOver stays handled at the row, so the outer zone doesn't reject it and the Drop is delivered");
            }
        }

        [TestMethod]
        [TestProperty("Description", "With TreeView's default AllowDrop and CanReorderItems, after external content is dropped on a row and the pointer stays on it, the row is in the PointerOver visual state.")]
        public void RowStaysInPointerOverAfterAnExternalDropInADefaultTreeView()
        {
            using (var setup = new TestSetupHelper("TreeView External Drop Tests"))
            {
                FindElement.ByName<CheckBox>("DefaultTreeViewSettingsCheckBox").Check();
                Wait.ForIdle();

                DragTo("DragSource", "Item 1");
                Verify.IsTrue(GetText("ItemEventsTextBlock").EndsWith("drop=1", System.StringComparison.Ordinal),
                    "Precondition: the drop was delivered to Item 1");

                // UIA invoke, so nothing moves after the drop, which happened on Item 1.
                var button = new Button(FindElement.ByName("GetItem1VisualStateButton"));
                button.InvokeAndWait();
                Verify.AreEqual("PointerOver", GetText("Item1VisualStateTextBlock"),
                    "Item 1's CommonStates state after the drop, with the pointer still on it");

                // PointerOver above also shows if the row were stuck as the list's dragged-over item; moving off the row
                // must leave PointerOver.
                InputHelper.MoveMouse(FindElement.ByName("Item 1"), 0, 0);
                InputHelper.MoveMouse(FindElement.ByName("AwayArea"), 0, 0);
                button.InvokeAndWait();
                Verify.AreEqual("Normal", GetText("Item1VisualStateTextBlock"),
                    "Item 1's CommonStates state after the pointer moved off it");
            }
        }

        [TestMethod]
        [TestProperty("Description", "With TreeView's default AllowDrop and CanReorderItems, a row whose Drop handler holds a deferral across dispatcher turns ends in PointerOver with the pointer on it, as without the deferral: the list's own drop cleanup runs when routing resumes.")]
        public void RowWithADeferredDropStaysInPointerOverInADefaultTreeView()
        {
            using (var setup = new TestSetupHelper("TreeView External Drop Tests"))
            {
                FindElement.ByName<CheckBox>("DefaultTreeViewSettingsCheckBox").Check();
                FindElement.ByName<CheckBox>("DeferDropCheckBox").Check();
                Wait.ForIdle();

                DragTo("DragSource", "Item 1");
                Verify.IsTrue(GetText("ItemEventsTextBlock").EndsWith("drop=1", System.StringComparison.Ordinal),
                    "Precondition: the drop was delivered to Item 1");

                // Wait until the handler completed its deferral and routing resumed to the TreeView list.
                for (int i = 0; i < 20 && GetText("DeferralTextBlock") != "completed"; i++)
                {
                    System.Threading.Thread.Sleep(100);
                    ElementCache.Refresh();
                }
                Verify.AreEqual("completed", GetText("DeferralTextBlock"), "Precondition: the Drop deferral was completed");
                Wait.ForIdle();

                // UIA invoke, so nothing moves after the drop, which happened on Item 1.
                var button = new Button(FindElement.ByName("GetItem1VisualStateButton"));
                button.InvokeAndWait();
                Verify.AreEqual("PointerOver", GetText("Item1VisualStateTextBlock"),
                    "Item 1's CommonStates state after the deferred drop, with the pointer still on it");
            }
        }

        [TestMethod]
        [TestProperty("Description", "After a drag of a TreeView row is canceled in the TreeView's DragItemsStarting handler, dragging external content straight into the middle of a row still raises the row's DragOver and Drop handlers: the canceled drag doesn't count as the TreeView's own drag.")]
        public void ExternalDragOntoARowAfterACanceledTreeViewDragRaisesItsDragOverAndDrop()
        {
            using (var setup = new TestSetupHelper("TreeView External Drop Tests"))
            {
                FindElement.ByName<CheckBox>("CancelTreeViewDragCheckBox").Check();
                Wait.ForIdle();

                DragTo("Item 3", "Item 2");
                Verify.AreEqual("canceled", GetText("TreeViewDragTextBlock"),
                    "Precondition: the TreeView's DragItemsStarting handler canceled the drag of Item 3");

                DragTo("DragSource", "Item 1");

                Verify.IsTrue(GetText("ItemEventsTextBlock").StartsWith("Item 1:enter=1,over=yes,leave=0,drop=1", System.StringComparison.Ordinal),
                    "Item 1's DragOver handler runs and accepts Copy, so the drop is delivered to Item 1's Drop handler");
            }
        }

        // Touch press-and-hold on the source, then a drag to the target and release there (test infra touch drag helper,
        // as in TreeViewTests.DragItemOntoTreeView). Injected mouse drags don't start a drag of a CanDrag element on the test VMs.
        private static void DragTo(string sourceName, string targetName)
        {
            ElementCache.Refresh();
            UIObject source = FindElement.ByName(sourceName);
            Verify.IsNotNull(source, "Found " + sourceName);
            UIObject target = FindElement.ByName(targetName);
            Verify.IsNotNull(target, "Found " + targetName);
            Log.Comment("Touch drag from {0} to {1}.", sourceName, targetName);
            InputHelper.DragToTarget(source, target);
            ElementCache.Refresh();
        }

        private static string GetText(string name)
        {
            TextBlock textBlock = FindElement.ByName<TextBlock>(name);
            Verify.IsNotNull(textBlock, name);
            string text = textBlock?.DocumentText;
            Log.Comment("{0}: {1}", name, text);
            return text;
        }
    }
}
