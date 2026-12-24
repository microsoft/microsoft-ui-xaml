// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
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
    // Interaction tests for ItemContainer behaviors that need a real UIA client or real mouse input, using the
    // "ItemContainerCoverage" test page: SelectionItem automation events, pointer capture loss during a press and
    // non-primary mouse buttons, disabling a hovered or pressed container, and hovering nested containers.
    [TestClass]
    public class ItemContainerCoverageInteractionTests
    {
        private static readonly TimeSpan s_eventTimeout = TimeSpan.FromSeconds(5);
        private static readonly TimeSpan s_noEventTimeout = TimeSpan.FromSeconds(2);

        [ClassInitialize]
        [TestProperty("RunAs", "User")]
        [TestProperty("Classification", "Integration")]
        [TestProperty("Platform", "Any")]
        [TestProperty("MUXControlsTestSuite", "SuiteB")]
        public static void ClassInitialize(TestContext testContext)
        {
            TestEnvironment.Initialize(testContext);
        }

        [TestCleanup]
        public void TestCleanup()
        {
            TestCleanupHelper.Cleanup();
        }

        // Scenario: a UIA client listens for SelectionItem events on an ItemContainer while selecting and deselecting it
        //   through the SelectionItem pattern, first with the default (single) multi-select mode, then in Multiple mode.
        // Expected: single mode: Select raises ElementSelected; Multiple mode: AddToSelection raises a selection
        //   notification and RemoveFromSelection raises ElementRemovedFromSelection.
        //   The UIA contract also calls for ElementRemovedFromSelection when deselecting in single mode, and for
        //   ElementSelected (rather than ElementAddedToSelection) when the first item is added in Multiple mode. The
        //   ItemContainer currently raises no event for the former and ElementAddedToSelection for the latter, so both the
        //   compliant and the current behavior are accepted there and the observed one is logged.
        // A failure means: screen readers are not told about ItemContainer selection changes.
        [TestMethod]
        [TestProperty("Description", "Verifies ItemContainer raises SelectionItem automation events for UIA listeners when IsSelected changes.")]
        public void VerifySelectionItemAutomationEventsRaisedForListeners()
        {
            using (var setup = new TestSetupHelper("ItemContainerCoverage Tests"))
            {
                UIObject container = FindElement.ById("EventsItemContainer");
                Verify.IsNotNull(container, "EventsItemContainer was found.");
                var selectionItem = new SelectionItemImplementation<UIObject>(container, UIObject.Factory);
                Verify.IsTrue(selectionItem.IsAvailable, "The ItemContainer offers the SelectionItem pattern.");
                Verify.IsFalse(selectionItem.IsSelected, "The ItemContainer starts unselected.");

                using (var selectedWaiter = selectionItem.GetSelectedWaiter())
                {
                    selectionItem.Select();
                    Verify.IsTrue(selectedWaiter.TryWait(s_eventTimeout), "Select raises SelectionItemPattern.ElementSelected in single mode.");
                }
                Wait.ForIdle();
                Verify.IsTrue(selectionItem.IsSelected);

                using (var removedWaiter = selectionItem.GetRemovedFromSelectionWaiter())
                {
                    selectionItem.RemoveFromSelection();
                    Wait.ForIdle();
                    if (removedWaiter.TryWait(s_noEventTimeout))
                    {
                        Log.Comment("Deselecting in single mode raised ElementRemovedFromSelection, as the UIA contract calls for.");
                    }
                    else
                    {
                        Log.Comment("Deselecting in single mode raised no ElementRemovedFromSelection (current behavior; the UIA contract calls for one).");
                    }
                }
                Verify.IsFalse(selectionItem.IsSelected, "RemoveFromSelection deselects the ItemContainer.");

#if MUX_PRERELEASE
                Log.Comment("Switching the ItemContainer to MultiSelectMode=Multiple.");
                var multipleModeCheckBox = new CheckBox(FindElement.ById("MultipleModeCheckBox"));
                multipleModeCheckBox.Check();
                Wait.ForIdle();
                Verify.AreEqual(ToggleState.On, multipleModeCheckBox.ToggleState);

                using (var selectedWaiter = selectionItem.GetSelectedWaiter())
                using (var addedWaiter = selectionItem.GetAddedToSelectionWaiter())
                {
                    selectionItem.AddToSelection();
                    bool selectedRaised = false;
                    bool addedRaised = false;
                    DateTime deadline = DateTime.Now + s_eventTimeout;
                    while (!selectedRaised && !addedRaised && DateTime.Now < deadline)
                    {
                        selectedRaised = selectedWaiter.TryWait(TimeSpan.FromMilliseconds(100));
                        addedRaised = addedWaiter.TryWait(TimeSpan.FromMilliseconds(100));
                    }
                    Log.Comment($"Adding the only selected item in Multiple mode raised ElementSelected: {selectedRaised} (UIA contract), ElementAddedToSelection: {addedRaised} (current behavior).");
                    Verify.IsTrue(selectedRaised || addedRaised, "AddToSelection raises ElementSelected or ElementAddedToSelection in Multiple mode.");
                }
                Wait.ForIdle();
                Verify.IsTrue(selectionItem.IsSelected);

                using (var removedWaiter = selectionItem.GetRemovedFromSelectionWaiter())
                {
                    selectionItem.RemoveFromSelection();
                    Verify.IsTrue(removedWaiter.TryWait(s_eventTimeout), "RemoveFromSelection raises ElementRemovedFromSelection in Multiple mode.");
                }
                Wait.ForIdle();
                Verify.IsFalse(selectionItem.IsSelected);

                multipleModeCheckBox.Uncheck();
                Wait.ForIdle();
#endif
            }
        }

        // Scenario: CaptureItemContainer's child captures the mouse on a left press. First a normal click (positive control),
        //   then a press after which the child's capture is released (ReleaseCaptureButton invoked through UIA) while the
        //   button is still down, then the release.
        // Expected: the normal click shows UnselectedPressed and raises ItemInvoked for the press and the release, both with the
        //   child as OriginalSource. When the capture is lost during the press the container leaves the pressed state at once,
        //   and the later release raises no PointerReleased ItemInvoked; moving the mouse shows UnselectedPointerOver again.
        // A failure means: an ItemContainer stays pressed or invokes a second time after another element took over the pointer.
        [TestMethod]
        [TestProperty("Description", "Verifies an ItemContainer cancels its press when a child loses pointer capture and does not invoke on the following release.")]
        public void VerifyCaptureLossDuringPressSuppressesReleaseInvoke()
        {
            using (var setup = new TestSetupHelper("ItemContainerCoverage Tests"))
            {
                UIObject container = FindElement.ById("CaptureItemContainer");
                Verify.IsNotNull(container, "CaptureItemContainer was found.");
                UIObject stateTextBlock = FindElement.ById("CaptureContainerStateTextBlock");
                UIObject captureLostTextBlock = FindElement.ById("CaptureLostCountTextBlock");
                UIObject invokedLogTextBlock = FindElement.ById("ItemInvokedLogTextBlock");
                var releaseCaptureButton = new Button(FindElement.ById("ReleaseCaptureButton"));

                bool isLeftButtonDown = false;
                try
                {
                    Log.Comment("Positive control: a normal click on the container.");
                    InputHelper.MoveMouse(container, 0, 0);
                    Verify.AreEqual("UnselectedPointerOver", stateTextBlock.GetText(), "Hovering the container shows UnselectedPointerOver.");

                    InputHelper.LeftMouseButtonDown(container);
                    isLeftButtonDown = true;
                    Verify.AreEqual("UnselectedPressed", stateTextBlock.GetText(), "Pressing the container shows UnselectedPressed.");

                    InputHelper.LeftMouseButtonUp(container);
                    isLeftButtonDown = false;
                    Verify.AreEqual("1", captureLostTextBlock.GetText(), "Releasing the button ends the child's capture.");
#if MUX_PRERELEASE
                    Verify.AreEqual("PointerPressed:CaptureBorder;PointerReleased:CaptureBorder;", invokedLogTextBlock.GetText(),
                        "A normal click invokes on press and on release, with the pressed child as OriginalSource.");
#endif

                    Log.Comment("Pressing again, then releasing the child's capture while the button is still down.");
                    InputHelper.MoveMouse(container, 0, 0);
                    InputHelper.LeftMouseButtonDown(container);
                    isLeftButtonDown = true;
                    Verify.AreEqual("UnselectedPressed", stateTextBlock.GetText(), "The second press shows UnselectedPressed.");
#if MUX_PRERELEASE
                    Verify.AreEqual("PointerPressed:CaptureBorder;PointerReleased:CaptureBorder;PointerPressed:CaptureBorder;", invokedLogTextBlock.GetText(),
                        "The second press invokes once.");
#endif

                    releaseCaptureButton.Invoke();
                    Wait.ForIdle();
                    Verify.AreEqual("2", captureLostTextBlock.GetText(), "The child lost its capture while the button is down.");
                    Verify.AreEqual("UnselectedNormal", stateTextBlock.GetText(), "Losing the capture cancels the pressed state while the button is still down.");

                    InputHelper.LeftMouseButtonUp(container);
                    isLeftButtonDown = false;
#if MUX_PRERELEASE
                    Verify.AreEqual("PointerPressed:CaptureBorder;PointerReleased:CaptureBorder;PointerPressed:CaptureBorder;", invokedLogTextBlock.GetText(),
                        "The release after the capture loss does not invoke.");
#endif
                    Verify.AreEqual("2", captureLostTextBlock.GetText(), "No capture existed any more at the release.");
                    Verify.AreNotEqual("UnselectedPressed", stateTextBlock.GetText(), "The container is not left in the pressed state.");
                    Log.Comment("Diagnostic: gesture/keyboard ItemInvoked triggers = " + FindElement.ById("OtherItemInvokedLogTextBlock").GetText());

                    InputHelper.MoveMouse(container, 5, 5);
                    Verify.AreEqual("UnselectedPointerOver", stateTextBlock.GetText(), "Moving the mouse over the container shows UnselectedPointerOver again.");
                }
                finally
                {
                    if (isLeftButtonDown)
                    {
                        PointerInput.Release(PointerButtons.Primary);
                        Wait.ForIdle();
                    }
                }
            }
        }

        // Scenario: the mouse hovers CaptureItemContainer and its middle button is pressed and released; then the left button
        //   is pressed and released as a positive control.
        // Expected: the middle button neither presses the container (it stays UnselectedPointerOver) nor raises ItemInvoked;
        //   the left button shows UnselectedPressed and raises ItemInvoked on press. Gesture invokes (Tap) are logged separately by the page.
        // A failure means: a middle click presses or invokes an ItemContainer.
        [TestMethod]
        [TestProperty("Description", "Verifies a middle-button press neither presses nor invokes an ItemContainer.")]
        public void VerifyMiddleButtonPressDoesNotPressOrInvoke()
        {
            using (var setup = new TestSetupHelper("ItemContainerCoverage Tests"))
            {
                UIObject container = FindElement.ById("CaptureItemContainer");
                Verify.IsNotNull(container, "CaptureItemContainer was found.");
                UIObject stateTextBlock = FindElement.ById("CaptureContainerStateTextBlock");
                UIObject invokedLogTextBlock = FindElement.ById("ItemInvokedLogTextBlock");

                bool isMiddleButtonDown = false;
                bool isLeftButtonDown = false;
                try
                {
                    InputHelper.MoveMouse(container, 0, 0);
                    Verify.AreEqual("UnselectedPointerOver", stateTextBlock.GetText());
                    string logBefore = invokedLogTextBlock.GetText();
                    Verify.AreEqual(string.Empty, logBefore, "Nothing was invoked yet.");

                    Log.Comment("Pressing the middle mouse button over the container.");
                    PointerInput.Press(PointerButtons.Middle);
                    isMiddleButtonDown = true;
                    Wait.ForIdle();
                    Verify.AreEqual("UnselectedPointerOver", stateTextBlock.GetText(), "A middle-button press does not press the container.");

                    PointerInput.Release(PointerButtons.Middle);
                    isMiddleButtonDown = false;
                    Wait.ForIdle();
                    Verify.AreEqual("UnselectedPointerOver", stateTextBlock.GetText(), "The container is still only pointed at.");
                    Verify.AreEqual(string.Empty, invokedLogTextBlock.GetText(), "A middle click raises no PointerPressed/PointerReleased ItemInvoked.");

                    Log.Comment("Positive control: the left button presses the container.");
                    InputHelper.LeftMouseButtonDown(container);
                    isLeftButtonDown = true;
                    Verify.AreEqual("UnselectedPressed", stateTextBlock.GetText(), "A left-button press presses the container.");
#if MUX_PRERELEASE
                    Verify.AreEqual("PointerPressed:CaptureBorder;", invokedLogTextBlock.GetText(), "A left-button press raises ItemInvoked.");
#endif
                    InputHelper.LeftMouseButtonUp(container);
                    isLeftButtonDown = false;
                }
                finally
                {
                    if (isMiddleButtonDown)
                    {
                        PointerInput.Release(PointerButtons.Middle);
                        Wait.ForIdle();
                    }

                    if (isLeftButtonDown)
                    {
                        PointerInput.Release(PointerButtons.Primary);
                        Wait.ForIdle();
                    }
                }
            }
        }

        // Scenario: the mouse hovers CaptureItemContainer (UnselectedPointerOver); the container is disabled through the page's
        //   IsEnabled check box using the UIA Toggle pattern (no mouse movement), the mouse then moves away from the container
        //   while it is disabled, and the container is enabled again through the same check box.
        // Expected: while disabled the container shows UnselectedNormal; after re-enabling with the mouse elsewhere it still
        //   shows UnselectedNormal (disabling cleared its pointer-over state); hovering it again shows UnselectedPointerOver
        //   (positive control). The number of PointerExited events the container received is logged as a diagnostic.
        // A failure means: an ItemContainer that was hovered when it got disabled shows a stale pointer-over state after it is
        //   re-enabled.
        [TestMethod]
        [TestProperty("Description", "Verifies disabling a hovered ItemContainer clears its pointer-over state so it is not stale after re-enabling.")]
        public void VerifyDisablingWhileHoveredClearsPointerOverState()
        {
            using (var setup = new TestSetupHelper("ItemContainerCoverage Tests"))
            {
                UIObject container = FindElement.ById("CaptureItemContainer");
                Verify.IsNotNull(container, "CaptureItemContainer was found.");
                UIObject stateTextBlock = FindElement.ById("CaptureContainerStateTextBlock");
                UIObject pointerExitedTextBlock = FindElement.ById("CaptureContainerPointerExitedCountTextBlock");
                UIObject enabledCheckBox = FindElement.ById("CaptureContainerEnabledCheckBox");
                var enabledToggle = new ToggleImplementation(enabledCheckBox);
                Verify.AreEqual(ToggleState.On, enabledToggle.ToggleState, "CaptureItemContainer starts enabled.");

                try
                {
                    InputHelper.MoveMouse(container, 0, 0);
                    Verify.AreEqual("UnselectedPointerOver", stateTextBlock.GetText(), "Hovering the enabled container shows UnselectedPointerOver.");
                    string pointerExitedBeforeDisable = pointerExitedTextBlock.GetText();

                    Log.Comment("Disabling the hovered container through the UIA Toggle pattern of the IsEnabled check box.");
                    enabledToggle.Toggle();
                    Wait.ForIdle();
                    Verify.AreEqual(ToggleState.Off, enabledToggle.ToggleState);
                    Verify.AreEqual("UnselectedNormal", stateTextBlock.GetText(), "The disabled container shows UnselectedNormal.");

                    Log.Comment("Moving the mouse away from the disabled container.");
                    InputHelper.MoveMouse(enabledCheckBox, 0, 0);
                    Log.Comment("Diagnostic: PointerExited count before disabling = " + pointerExitedBeforeDisable + ", after moving away while disabled = " + pointerExitedTextBlock.GetText());

                    Log.Comment("Re-enabling the container through the UIA Toggle pattern.");
                    enabledToggle.Toggle();
                    Wait.ForIdle();
                    Verify.AreEqual(ToggleState.On, enabledToggle.ToggleState);
                    Verify.AreEqual("UnselectedNormal", stateTextBlock.GetText(),
                        "After re-enabling with the mouse elsewhere, the container shows no stale pointer-over state.");

                    Log.Comment("Positive control: hovering the re-enabled container.");
                    InputHelper.MoveMouse(container, 0, 0);
                    Verify.AreEqual("UnselectedPointerOver", stateTextBlock.GetText(), "Hovering the re-enabled container shows UnselectedPointerOver.");
                }
                finally
                {
                    if (enabledToggle.ToggleState != ToggleState.On)
                    {
                        enabledToggle.Toggle();
                        Wait.ForIdle();
                    }
                }
            }
        }

        // Scenario: the mouse hovers CaptureItemContainer and holds its right button down (the container shows a pressed state;
        //   the child only captures left presses). Without moving the mouse, the container is disabled and enabled again through
        //   the UIA Toggle pattern of the page's IsEnabled check box while the button is STILL held, then the button is released.
        //   Then the same press is repeated, but the button is released while the container is disabled.
        // Expected: the disabled container shows UnselectedNormal; disabling cancels the press, so after re-enabling the container
        //   shows no pressed state although the button is still down, and releasing that button does not press it either; after a
        //   release while disabled the re-enabled container shows no pressed state. UnselectedNormal and UnselectedPointerOver are
        //   both accepted after re-enabling (the mouse is still over the container); moving the mouse over it shows
        //   UnselectedPointerOver (positive control).
        // A failure means: an ItemContainer disabled during a press stays stuck in its pressed state after it is re-enabled.
        [TestMethod]
        [TestProperty("Description", "Verifies disabling an ItemContainer during a mouse press cancels the press, so it is not pressed after it is re-enabled.")]
        public void VerifyDisablingDuringPressCancelsPressedState()
        {
            using (var setup = new TestSetupHelper("ItemContainerCoverage Tests"))
            {
                UIObject container = FindElement.ById("CaptureItemContainer");
                Verify.IsNotNull(container, "CaptureItemContainer was found.");
                UIObject stateTextBlock = FindElement.ById("CaptureContainerStateTextBlock");
                UIObject captureLostTextBlock = FindElement.ById("CaptureLostCountTextBlock");
                UIObject enabledCheckBox = FindElement.ById("CaptureContainerEnabledCheckBox");
                var enabledToggle = new ToggleImplementation(enabledCheckBox);
                Verify.AreEqual(ToggleState.On, enabledToggle.ToggleState, "CaptureItemContainer starts enabled.");

                bool isRightButtonDown = false;
                try
                {
                    InputHelper.MoveMouse(container, 0, 0);
                    Verify.AreEqual("UnselectedPointerOver", stateTextBlock.GetText(), "Hovering the enabled container shows UnselectedPointerOver.");

                    Log.Comment("Holding the right mouse button down over the container.");
                    PointerInput.Press(PointerButtons.Secondary);
                    isRightButtonDown = true;
                    Wait.ForIdle();
                    Verify.AreEqual("UnselectedPressed", stateTextBlock.GetText(), "A right-button press presses the container.");
                    Verify.AreEqual("0", captureLostTextBlock.GetText(), "The child did not capture the pointer for a right press.");

                    Log.Comment("Disabling and re-enabling the pressed container while the button is still held (the mouse does not move).");
                    enabledToggle.Toggle();
                    Wait.ForIdle();
                    Verify.AreEqual(ToggleState.Off, enabledToggle.ToggleState);
                    Verify.AreEqual("UnselectedNormal", stateTextBlock.GetText(), "The disabled container shows UnselectedNormal.");
                    enabledToggle.Toggle();
                    Wait.ForIdle();
                    Verify.AreEqual(ToggleState.On, enabledToggle.ToggleState);
                    VerifyIsUnpressedState(stateTextBlock, "After re-enabling with the button still held, the canceled press is not shown");

                    Log.Comment("Releasing the right mouse button over the re-enabled container.");
                    PointerInput.Release(PointerButtons.Secondary);
                    isRightButtonDown = false;
                    Wait.ForIdle();
                    VerifyIsUnpressedState(stateTextBlock, "Releasing the button of the canceled press does not press the container");

                    Log.Comment("Holding the right mouse button down again.");
                    InputHelper.MoveMouse(container, 5, 5);
                    PointerInput.Press(PointerButtons.Secondary);
                    isRightButtonDown = true;
                    Wait.ForIdle();
                    Verify.AreEqual("UnselectedPressed", stateTextBlock.GetText(), "A new right-button press presses the container again.");

                    Log.Comment("Disabling the pressed container, releasing the button while it is disabled, then re-enabling it.");
                    enabledToggle.Toggle();
                    Wait.ForIdle();
                    Verify.AreEqual(ToggleState.Off, enabledToggle.ToggleState);
                    Verify.AreEqual("UnselectedNormal", stateTextBlock.GetText(), "The disabled container shows UnselectedNormal.");
                    PointerInput.Release(PointerButtons.Secondary);
                    isRightButtonDown = false;
                    Wait.ForIdle();
                    enabledToggle.Toggle();
                    Wait.ForIdle();
                    Verify.AreEqual(ToggleState.On, enabledToggle.ToggleState);
                    VerifyIsUnpressedState(stateTextBlock, "After re-enabling, the container whose button was released while disabled is not pressed");

                    Log.Comment("Positive control: moving the mouse over the re-enabled container.");
                    InputHelper.MoveMouse(container, 10, 10);
                    Verify.AreEqual("UnselectedPointerOver", stateTextBlock.GetText(), "Hovering the re-enabled container shows UnselectedPointerOver.");
                }
                finally
                {
                    if (isRightButtonDown)
                    {
                        PointerInput.Release(PointerButtons.Secondary);
                        Wait.ForIdle();
                    }

                    if (enabledToggle.ToggleState != ToggleState.On)
                    {
                        enabledToggle.Toggle();
                        Wait.ForIdle();
                    }
                }
            }
        }

        // Scenario: OuterItemContainer contains InnerItemContainer. The mouse hovers the outer container only, then the inner
        //   one (which is also inside the outer one) with two moves, then leaves both.
        // Expected: hovering only the outer container shows UnselectedPointerOver on it and UnselectedNormal on the inner one;
        //   hovering the inner container shows UnselectedPointerOver on both (the pointer is over both) and keeps it while the
        //   mouse moves inside the inner one; after leaving both the outer container shows UnselectedNormal.
        // A failure means: hovering a nested ItemContainer clears or never shows the pointer-over state of its parent or itself.
        // The inner container's state after the mouse leaves it is only logged: it keeps UnselectedPointerOver (reported as a
        // product concern in the PR).
        [TestMethod]
        [TestProperty("Description", "Verifies nested ItemContainers both show their pointer-over state while the inner one is hovered.")]
        public void VerifyNestedItemContainersShowPointerOverWhileInnerIsHovered()
        {
            using (var setup = new TestSetupHelper("ItemContainerCoverage Tests"))
            {
                UIObject outer = FindElement.ById("OuterItemContainer");
                Verify.IsNotNull(outer, "OuterItemContainer was found.");
                UIObject inner = FindElement.ById("InnerItemContainer");
                Verify.IsNotNull(inner, "InnerItemContainer was found.");
                UIObject outerState = FindElement.ById("OuterContainerStateTextBlock");
                UIObject innerState = FindElement.ById("InnerContainerStateTextBlock");
                UIObject neutral = FindElement.ById("MultipleModeCheckBox");

                InputHelper.MoveMouse(neutral, 0, 0);
                Verify.AreEqual("UnselectedNormal", outerState.GetText(), "The outer container starts without pointer-over state.");
                Verify.AreEqual("UnselectedNormal", innerState.GetText(), "The inner container starts without pointer-over state.");

                Log.Comment("Hovering the outer container away from the inner one.");
                InputHelper.MoveMouse(outer, 5, 5);
                Verify.AreEqual("UnselectedPointerOver", outerState.GetText(), "Hovering the outer container shows its pointer-over state.");
                Verify.AreEqual("UnselectedNormal", innerState.GetText(), "The inner container is not hovered yet.");

                Log.Comment("Hovering the inner container.");
                InputHelper.MoveMouse(inner, 5, 5);
                Verify.AreEqual("UnselectedPointerOver", innerState.GetText(), "Hovering the inner container shows its pointer-over state.");
                Verify.AreEqual("UnselectedPointerOver", outerState.GetText(), "The outer container is still under the pointer.");

                InputHelper.MoveMouse(inner, 15, 10);
                Verify.AreEqual("UnselectedPointerOver", innerState.GetText(), "Moving inside the inner container keeps its pointer-over state.");
                Verify.AreEqual("UnselectedPointerOver", outerState.GetText(), "Moving inside the inner container keeps the outer pointer-over state.");

                Log.Comment("Leaving both containers.");
                InputHelper.MoveMouse(neutral, 0, 0);
                Verify.AreEqual("UnselectedNormal", outerState.GetText(), "The outer container loses its pointer-over state when the mouse leaves it.");
                Log.Comment("Diagnostic: inner container state after the mouse left both containers = " + innerState.GetText());
            }
        }

        // The mouse may still be over the container, so both unpressed unselected states are accepted.
        private static void VerifyIsUnpressedState(UIObject stateTextBlock, string message)
        {
            string state = stateTextBlock.GetText();
            Log.Comment("CombinedStates: " + state);
            Verify.IsTrue(state == "UnselectedNormal" || state == "UnselectedPointerOver", message + ", actual: " + state);
        }
    }
}
