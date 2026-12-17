// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using System;
using System.Threading;
using Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.Infra;
using Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.Common;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

using Microsoft.UI.Xaml.Tests.MUXControls.ScrollViewShared;

using Microsoft.Windows.Apps.Test.Automation;
using Microsoft.Windows.Apps.Test.Foundation;
using Microsoft.Windows.Apps.Test.Foundation.Controls;
using Microsoft.Windows.Apps.Test.Foundation.Waiters;
using Point = System.Drawing.Point;
using Rectangle = System.Drawing.Rectangle;

namespace Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests
{
    // Covers ScrollView input routes that need real mouse/keyboard input: dragging ScrollBar thumbs (with and without
    // a ScrollPresenter handling the ScrollBar requests), rapid repeated Up keys and the keyboard scrolling route used when OS animations are turned off.
    [TestClass]
    public class ScrollViewCoverageInteractionTests
    {
        // OS animations toggle/restore and its recovery marker live in ScrollViewCoverageAnimationSettings, shared with
        // ScrollViewCoverageTests. Restore points in this class: the toggling test's finally, TestCleanup, ClassCleanup and
        // ClassInitialize (after an interrupted run).

        [ClassInitialize]
        [TestProperty("RunAs", "User")]
        [TestProperty("Classification", "Integration")]
        [TestProperty("TestPass:IncludeOnlyOn", "Desktop")]
        public static void ClassInitialize(TestContext testContext)
        {
            ScrollViewCoverageAnimationSettings.RestoreClientAreaAnimationFromRecoveryMarker();
            TestEnvironment.Initialize(testContext);
        }

        [ClassCleanup]
        public static void ClassCleanup()
        {
            ScrollViewCoverageAnimationSettings.RestoreClientAreaAnimationIfNeeded();
        }

        [TestCleanup]
        public void TestCleanup()
        {
            ScrollViewCoverageAnimationSettings.RestoreClientAreaAnimationIfNeeded();
            TestCleanupHelper.Cleanup();
        }

        [TestMethod]
        [TestProperty("Description", "Drags the horizontal ScrollBar thumb of a ScrollView with the mouse: the view follows the thumb forward and back while the button is held, by the thumb-to-offset ratio, and stays put after the pointer leaves.")]
        public void DragHorizontalScrollBarThumbWithMouse()
        {
            using (var setup = new TestSetupHelper(new[] { "ScrollView Tests", "navigateToSimpleContents" }))
            {
                UIObject img51;
                ScrollPresenter scrollPresenter51;
                SetupScrollViewTestWithImage("51", out img51, out scrollPresenter51);
                WaitForScrollViewOffsets(0.0, 0.0);

                // scrollView51 shows an 800x800 image in a 300x400 viewport.
                const double contentWidth = 800.0;
                double scrollableWidth = contentWidth * (1.0 - scrollPresenter51.HorizontalViewSize / 100.0);

                // With OS animations on, track scrollView51's indicator/separator states and its horizontal controller's
                // IsScrollingWithMouse through the page readouts, with auto-hiding scroll controllers (ScrollViewTestHooks).
                bool trackIndicators = GetAppAnimationsEnabled();
                if (trackIndicators)
                {
                    new Button(FindElement.ById("btnTrackSelectedScrollView")).InvokeAndWait();
                    WaitForEditValue("txtHorizontalScrollingWithMouse", "False/0");
                }
                else
                {
                    Log.Warning("OS animations are off in the test app: the indicator/separator readout checks are skipped.");
                }

                ThumbGeometry thumb = GetThumbGeometry(scrollPresenter51, isHorizontal: true, viewSizePercent: scrollPresenter51.HorizontalViewSize, scrollableLength: scrollableWidth);
                const int dragDistance = 30;
                double expectedOffsetForDrag = dragDistance * thumb.OffsetPerPixel;
                Log.Comment($"Expected HorizontalOffset for a {dragDistance} px thumb drag: ~{expectedOffsetForDrag}; a track press would scroll by a page (300).");

                if (trackIndicators)
                {
                    // Moving over the horizontal ScrollBar of an auto-hiding ScrollView with both ScrollBars shown expands the
                    // separator between them (pointer over a scroll controller + mouse indicators).
                    Log.Comment("Moving the mouse along the horizontal ScrollBar");
                    InputHelper.MoveMouse(scrollPresenter51, thumb.PressOffsetX + 2, thumb.PressOffsetY);
                    Verify.IsTrue(WaitForEditValue("txtSeparatorState", "ScrollBarsSeparatorExpanded", 3.0 /*secondsTimeout*/, false /*throwOnError*/),
                        "The separator expands while the pointer is over the horizontal ScrollBar of auto-hiding scroll controllers");
                }

                bool buttonDown = false;
                try
                {
                    Log.Comment("Left mouse button down over the horizontal ScrollBar thumb");
                    // Armed before the call: LeftMouseButtonDown injects the press before its idle wait, which can throw.
                    buttonDown = true;
                    InputHelper.LeftMouseButtonDown(scrollPresenter51, thumb.PressOffsetX, thumb.PressOffsetY);

                    Log.Comment("Dragging the thumb to the right with the button held");
                    InputHelper.MoveMouse(scrollPresenter51, thumb.PressOffsetX + dragDistance, thumb.PressOffsetY);
                    double offsetAfterForwardDrag = WaitForStableHorizontalOffset();
                    VerifyIsWithin(expectedOffsetForDrag * 0.6, expectedOffsetForDrag * 1.6, offsetAfterForwardDrag,
                        "HorizontalOffset follows the dragged thumb by the thumb-to-offset ratio");

                    if (trackIndicators)
                    {
                        Verify.IsTrue(WaitForEditValue("txtHorizontalScrollingWithMouse", "True/1", 3.0 /*secondsTimeout*/, false /*throwOnError*/),
                            "The horizontal scroll controller reports IsScrollingWithMouse=True (one change) while its thumb is dragged");

                        // Observation window longer than the NoIndicator transition (ScrollViewScrollBarsSeparatorContractDelay = 2 s):
                        // while the thumb is held the ScrollView keeps the indicators showing.
                        Thread.Sleep(3000);
                        Verify.AreEqual("MouseIndicator", new Edit(FindElement.ById("txtIndicatorState")).Value,
                            "Auto-hiding indicators stay shown while the thumb is held");
                    }

                    Log.Comment("Dragging the thumb back to its start position with the button still held");
                    InputHelper.MoveMouse(scrollPresenter51, thumb.PressOffsetX, thumb.PressOffsetY);
                    double offsetAfterBackwardDrag = WaitForStableHorizontalOffset();
                    Verify.IsLessThan(offsetAfterBackwardDrag, offsetAfterForwardDrag - expectedOffsetForDrag * 0.5,
                        "HorizontalOffset decreases when the thumb is dragged back (a track press would not follow the pointer back)");
                    VerifyIsWithin(0.0, expectedOffsetForDrag * 0.25, offsetAfterBackwardDrag, "Dragging the thumb back to its start position returns near offset 0");

                    Log.Comment("Dragging forward again and releasing the button");
                    InputHelper.LeftMouseButtonUp(scrollPresenter51, thumb.PressOffsetX + dragDistance, thumb.PressOffsetY);
                    buttonDown = false;
                }
                finally
                {
                    if (buttonDown)
                    {
                        InputHelper.LeftMouseButtonUp();
                    }
                }

                if (trackIndicators)
                {
                    Verify.IsTrue(WaitForEditValue("txtHorizontalScrollingWithMouse", "False/2", 3.0 /*secondsTimeout*/, false /*throwOnError*/),
                        "Releasing the thumb ends the mouse scrolling: IsScrollingWithMouse=False after exactly two changes");
                    Verify.IsTrue(WaitForEditValue("txtIndicatorState", "NoIndicator", 6.0 /*secondsTimeout*/, false /*throwOnError*/),
                        "After the thumb is released, auto-hiding indicators are hidden");
                }

                double horizontalOffset;
                double verticalOffset;
                float zoomFactor;
                double finalOffset = WaitForStableHorizontalOffset();
                GetScrollPresenterView(out horizontalOffset, out verticalOffset, out zoomFactor);
                VerifyIsWithin(expectedOffsetForDrag * 0.6, expectedOffsetForDrag * 1.6, finalOffset, "HorizontalOffset after releasing the dragged thumb");
                Verify.AreEqual(0.0, verticalOffset, "Dragging the horizontal thumb does not scroll vertically");
                Verify.AreEqual(1.0f, zoomFactor, "Dragging the horizontal thumb does not zoom");
                Verify.AreEqual(0.0, scrollPresenter51.VerticalScrollPercent, "VerticalScrollPercent unchanged");

                Log.Comment("Moving the mouse off the horizontal ScrollBar into the content, then out of the ScrollView");
                InputHelper.MoveMouse(scrollPresenter51, 0, 0);
                InputHelper.MoveMouse(scrollPresenter51, 0, -scrollPresenter51.BoundingRectangle.Height / 2 - 30);
                VerifyScrollViewRemainsAtView(finalOffset, 0.0, 1.0f);
            }
        }

        [TestMethod]
        [TestProperty("Description", "Drags the vertical ScrollBar thumb of a ScrollView whose ScrollBar controller was detached from its ScrollPresenter: the unhandled request leaves the view unchanged; after re-attaching, the same drag scrolls.")]
        public void VerifyThumbDragIgnoredWhileVerticalScrollControllerDetached()
        {
            using (var setup = new TestSetupHelper(new[] { "ScrollView Tests", "navigateToSimpleContents" }))
            {
                UIObject img51;
                ScrollPresenter scrollPresenter51;
                SetupScrollViewTestWithImage("51", out img51, out scrollPresenter51);
                WaitForScrollViewOffsets(0.0, 0.0);

                const double contentHeight = 800.0;
                double scrollableHeight = contentHeight * (1.0 - scrollPresenter51.VerticalViewSize / 100.0);
                ThumbGeometry thumb = GetThumbGeometry(scrollPresenter51, isHorizontal: false, viewSizePercent: scrollPresenter51.VerticalViewSize, scrollableLength: scrollableHeight);
                const int dragDistance = 30;

                Button toggleButton = new Button(FindElement.ById("btnToggleScrollView51VerticalScrollController"));
                bool detached = false;
                try
                {
                    Log.Comment("Detaching scrollView51's vertical ScrollBar controller from its ScrollPresenter");
                    toggleButton.InvokeAndWait();
                    detached = true;
                    WaitForEditValue("txtScrollView51VerticalScrollController", "Detached");

                    DragThumb(scrollPresenter51, thumb, 0, dragDistance);
                    VerifyScrollViewRemainsAtView(0.0, 0.0, 1.0f);
                    Verify.AreEqual(0.0, scrollPresenter51.VerticalScrollPercent, "A thumb drag without a ScrollPresenter handler does not scroll");

                    Log.Comment("Re-attaching the controller");
                    toggleButton.InvokeAndWait();
                    detached = false;
                    WaitForEditValue("txtScrollView51VerticalScrollController", "Attached");

                    Log.Comment("Positive control: the same drag scrolls once the controller is attached");
                    DragThumb(scrollPresenter51, thumb, 0, dragDistance);
                    double expectedOffsetForDrag = dragDistance * thumb.OffsetPerPixel;
                    double horizontalOffset;
                    double verticalOffset;
                    float zoomFactor;
                    Wait.ForIdle();
                    GetScrollPresenterView(out horizontalOffset, out verticalOffset, out zoomFactor);
                    VerifyIsWithin(expectedOffsetForDrag * 0.6, expectedOffsetForDrag * 1.6, verticalOffset, "Attached controller: the thumb drag scrolls vertically");
                    Verify.AreEqual(0.0, horizontalOffset, "The vertical thumb drag does not scroll horizontally");
                }
                finally
                {
                    if (detached)
                    {
                        Log.Comment("Re-attaching the controller after a failure");
                        toggleButton.InvokeAndWait();
                    }
                }
            }
        }

        [TestMethod]
        [TestProperty("Description", "Presses the Up key three times in rapid succession from the end of a ScrollView: each press adds to the in-flight upward scroll.")]
        public void ScrollUpRapidlyWithRepeatedArrowKeys()
        {
            using (var setup = new TestSetupHelper(new[] { "ScrollView Tests", "navigateToSimpleContents" }))
            {
                UIObject buttonInScrollView11;
                ScrollPresenter scrollPresenter11;
                SetupSimpleSingleScrollViewTest(out buttonInScrollView11, out scrollPresenter11);

                // The rapid-repeat accumulation only exists on the animated AddScrollVelocity route (ScrollView::DoScroll),
                // so the test app's own view of the OS animations setting gates this scenario.
                if (!AreAppAnimationsEnabledOrLogSkip())
                {
                    return;
                }

                buttonInScrollView11.Click();
                Wait.ForIdle();

                double scrollAmountForDownOrUpKey = scrollPresenter11.BoundingRectangle.Height * 0.15;
                double maxScrollOffset = 2000 - scrollPresenter11.BoundingRectangle.Height;

                Log.Comment("Pressing End key");
                KeyboardHelper.PressKey(buttonInScrollView11, Key.End, modifierKey: ModifierKey.None, numPresses: 1, useDebugMode: true);
                WaitForScrollViewOffsets(0.0, maxScrollOffset);

                ClearTraces();
                Log.Comment("Pressing Up key three times");
                KeyboardHelper.PressKey(buttonInScrollView11, Key.Up, modifierKey: ModifierKey.None, numPresses: 3, useDebugMode: true);
                WaitForScrollViewOffsets(0.0, maxScrollOffset - 3.0 * scrollAmountForDownOrUpKey);

                // Animated key scrolls run as inertia and raise a series of ViewChanged events (a non-animated ScrollBy
                // raises one, see ScrollWithArrowKeysWithOsAnimationsDisabled).
                Verify.IsGreaterThan(ViewChangeCount(), 1, "The rapid Up keys scrolled through the animated (inertia) route");
            }
        }

        [TestMethod]
        [TestProperty("Description", "Turns OS animations off (SPI_SETCLIENTAREAANIMATION), verifies the test app sees it, then scrolls a ScrollView with arrow keys: each key is one immediate, exact, non-animated view change. Restores the OS setting.")]
        public void ScrollWithArrowKeysWithOsAnimationsDisabled()
        {
            bool? originalClientAreaAnimation = null;

            try
            {
                originalClientAreaAnimation = ScrollViewCoverageAnimationSettings.TurnOffClientAreaAnimation();
                Verify.IsFalse(ScrollViewCoverageAnimationSettings.GetClientAreaAnimation(), "SPI_GETCLIENTAREAANIMATION reports animations off");

                using (var setup = new TestSetupHelper(new[] { "ScrollView Tests", "navigateToSimpleContents" }))
                {
                    UIObject buttonInScrollView11;
                    ScrollPresenter scrollPresenter11;
                    SetupSimpleSingleScrollViewTest(out buttonInScrollView11, out scrollPresenter11);

                    Log.Comment("Reading UISettings.AnimationsEnabled in the test app process");
                    new Button(FindElement.ById("btnGetAnimationsEnabled")).InvokeAndWait();
                    if (!WaitForEditValue("txtAnimationsEnabled", "False", 2.0 /*secondsTimeout*/, false /*throwOnError*/))
                    {
                        Verify.Fail("The test app still reports UISettings.AnimationsEnabled=" + new Edit(FindElement.ById("txtAnimationsEnabled")).Value +
                            " after SPI_SETCLIENTAREAANIMATION(FALSE); the ScrollView animations-off route cannot be exercised.");
                    }

                    buttonInScrollView11.Click();
                    Wait.ForIdle();

                    double scrollAmountForDownOrUpKey = scrollPresenter11.BoundingRectangle.Height * 0.15;
                    double scrollAmountForRightOrLeftKey = scrollPresenter11.BoundingRectangle.Width * 0.15;

                    // Without animations, DoScroll uses ScrollBy with a non-animated view change: the final offset is
                    // reached in a single ViewChanged right away. The animated route (AddScrollVelocity) raises a series
                    // of ViewChanged events while the inertia runs.
                    ClearTraces();
                    Log.Comment("Pressing Down key");
                    KeyboardHelper.PressKey(buttonInScrollView11, Key.Down, modifierKey: ModifierKey.None, numPresses: 1, useDebugMode: true);
                    VerifyImmediateNonAnimatedView(0.0, scrollAmountForDownOrUpKey);

                    ClearTraces();
                    Log.Comment("Pressing Right key");
                    KeyboardHelper.PressKey(buttonInScrollView11, Key.Right, modifierKey: ModifierKey.None, numPresses: 1, useDebugMode: true);
                    VerifyImmediateNonAnimatedView(scrollAmountForRightOrLeftKey, scrollAmountForDownOrUpKey);

                    Log.Comment("Pressing Up key three times: the first press reaches the top, the others cannot scroll further");
                    KeyboardHelper.PressKey(buttonInScrollView11, Key.Up, modifierKey: ModifierKey.None, numPresses: 3, useDebugMode: true);
                    WaitForScrollViewOffsets(scrollAmountForRightOrLeftKey, 0.0);

                    Log.Comment("Tracking scrollView11 with auto-hiding scroll controllers");
                    new Button(FindElement.ById("btnTrackSelectedScrollView")).InvokeAndWait();

                    Log.Comment("Hovering and moving over the vertical ScrollBar");
                    int scrollBarOffsetX = scrollPresenter11.BoundingRectangle.Width / 2 - 8;
                    InputHelper.MoveMouse(scrollPresenter11, scrollBarOffsetX, 0);
                    InputHelper.MoveMouse(scrollPresenter11, scrollBarOffsetX, 20);
                    Verify.IsTrue(WaitForEditValue("txtIndicatorState", "MouseIndicator", 3.0 /*secondsTimeout*/, false /*throwOnError*/),
                        "Moving the mouse over the ScrollBar shows the mouse indicators");

                    // Without animations, the hide timer (2 s, started when the pointer entered the ScrollBar) is stopped by a
                    // pointer move over a scroll controller (ScrollView::OnScrollViewPointerMoved). Resting on the ScrollBar for
                    // longer than the timer plus the 2 s NoIndicator transition must therefore keep the indicators shown.
                    Thread.Sleep(6000);
                    Verify.AreEqual("MouseIndicator", new Edit(FindElement.ById("txtIndicatorState")).Value,
                        "Auto-hiding indicators stay shown while the pointer rests on the ScrollBar");

                    InputHelper.MoveMouse(scrollPresenter11, 0, 0);

                    VerifyScrollViewRemainsAtView(scrollAmountForRightOrLeftKey, 0.0, 1.0f);
                }
            }
            finally
            {
                ScrollViewCoverageAnimationSettings.RestoreClientAreaAnimationIfNeeded();
                if (originalClientAreaAnimation.HasValue)
                {
                    Verify.AreEqual(originalClientAreaAnimation.Value, ScrollViewCoverageAnimationSettings.GetClientAreaAnimation(), "OS animations setting restored");
                }
            }
        }

        // Nested ScrollViews (ScrollViewNestedWheelPage): a horizontal-only inner ScrollView (640px content in a 400px
        // viewport, like a horizontal ItemsView) inside a vertical outer ScrollView. These tests pin the behavior that main
        // already has and that the #10607 fix keeps: the vertical mouse wheel over the inner ScrollView scrolls the outer one
        // vertically and leaves the inner one at its horizontal offset. The InteractionTracker of the inner ScrollPresenter
        // does not take vertical wheel input (its PositionYSourceMode is Disabled) and chains it to the outer
        // ScrollPresenter's InteractionTracker on the compositor thread, so ScrollView::OnPointerWheelChanged is not raised.

        [TestMethod]
        [TestProperty("Description", "With OS animations on, vertical wheel notches over a horizontal-only ScrollView nested in a vertical ScrollView scroll the outer ScrollView and leave the inner one at HorizontalOffset 0, as on main (#10607).")]
        public void NestedHorizontalScrollViewLeavesVerticalWheelToOuterScrollView()
        {
            NestedWheelScenario(isRightToLeft: false, turnOffAnimations: false);
        }

        [TestMethod]
        [TestProperty("Description", "Same as NestedHorizontalScrollViewLeavesVerticalWheelToOuterScrollView with FlowDirection RightToLeft and OS animations on.")]
        public void NestedHorizontalScrollViewLeavesVerticalWheelToOuterScrollViewInRTL()
        {
            NestedWheelScenario(isRightToLeft: true, turnOffAnimations: false);
        }

        [TestMethod]
        [TestProperty("Description", "Same as NestedHorizontalScrollViewLeavesVerticalWheelToOuterScrollView with OS animations turned off (SPI_SETCLIENTAREAANIMATION). Restores the OS setting.")]
        public void NestedHorizontalScrollViewLeavesVerticalWheelToOuterScrollViewWithOsAnimationsDisabled()
        {
            NestedWheelScenario(isRightToLeft: false, turnOffAnimations: true);
        }

        [TestMethod]
        [TestProperty("Description", "Same as NestedHorizontalScrollViewLeavesVerticalWheelToOuterScrollView with FlowDirection RightToLeft and OS animations turned off. Restores the OS setting.")]
        public void NestedHorizontalScrollViewLeavesVerticalWheelToOuterScrollViewInRTLWithOsAnimationsDisabled()
        {
            NestedWheelScenario(isRightToLeft: true, turnOffAnimations: true);
        }

        private void NestedWheelScenario(bool isRightToLeft, bool turnOffAnimations)
        {
            const int c_mouseWheelNotch = 120;
            const int c_notchCount = 2;

            try
            {
                if (turnOffAnimations)
                {
                    ScrollViewCoverageAnimationSettings.TurnOffClientAreaAnimation();
                    Verify.IsFalse(ScrollViewCoverageAnimationSettings.GetClientAreaAnimation(), "SPI_GETCLIENTAREAANIMATION reports animations off");
                }

                using (var setup = new TestSetupHelper(new[] { "ScrollView Tests", "navigateToNestedWheel" }))
                {
                    if (turnOffAnimations)
                    {
                        new Button(FindElement.ById("btnGetAnimationsEnabled")).InvokeAndWait();
                        if (!WaitForEditValue("txtAnimationsEnabled", "False", 2.0 /*secondsTimeout*/, false /*throwOnError*/))
                        {
                            Verify.Fail("The test app still reports UISettings.AnimationsEnabled=" + new Edit(FindElement.ById("txtAnimationsEnabled")).Value +
                                " after SPI_SETCLIENTAREAANIMATION(FALSE); the ScrollView animations-off route cannot be exercised.");
                        }
                    }
                    else if (!AreAppAnimationsEnabledOrLogSkip())
                    {
                        return;
                    }

                    if (isRightToLeft)
                    {
                        Log.Comment("Setting the outer ScrollView's FlowDirection to RightToLeft");
                        new CheckBox(FindElement.ById("chkRightToLeft")).Toggle();
                        Wait.ForIdle();
                    }

                    UIObject innerScrollPresenter = FindElement.ById("innerScrollPresenter");
                    Verify.IsNotNull(innerScrollPresenter, "Verifying that innerScrollPresenter was found");

                    double innerScrollableWidth = ReadDouble("txtInnerScrollableWidth");
                    Log.Comment($"Inner ScrollableWidth={innerScrollableWidth}");
                    Verify.IsGreaterThan(innerScrollableWidth, 1.0, "Precondition: the inner ScrollView can scroll horizontally");
                    double outerVerticalOffset;
                    double innerHorizontalOffset;
                    ReadNestedOffsets(out outerVerticalOffset, out innerHorizontalOffset);
                    Verify.AreEqual(0.0, outerVerticalOffset, "Precondition: outer VerticalOffset is 0");
                    Verify.AreEqual(0.0, innerHorizontalOffset, "Precondition: inner HorizontalOffset is 0");

                    for (int notch = 1; notch <= c_notchCount; notch++)
                    {
                        double previousOuterVerticalOffset = outerVerticalOffset;

                        Log.Comment($"Wheel notch #{notch} down over the inner ScrollView");
                        InputHelper.RotateWheel(innerScrollPresenter, -c_mouseWheelNotch);
                        WaitForSettledOffsets(ReadNestedOffsets, out outerVerticalOffset, out innerHorizontalOffset);

                        Verify.IsGreaterThan(outerVerticalOffset, previousOuterVerticalOffset + 1.0, $"Notch #{notch}: the outer ScrollView scrolls down");
                        Verify.AreEqual(0.0, innerHorizontalOffset, $"Notch #{notch}: the inner ScrollView stays at HorizontalOffset 0");
                    }
                }
            }
            finally
            {
                if (turnOffAnimations)
                {
                    ScrollViewCoverageAnimationSettings.RestoreClientAreaAnimationIfNeeded();
                }
            }
        }

        // ScrollViewNestedWheelPage also hosts the same horizontal-only ScrollView inside a vertical ScrollViewer, like a horizontal
        // ItemsView in a page that scrolls with a ScrollViewer. ScrollViewer processes the wheel on the UI thread when the
        // PointerWheelChanged event reaches it, so the inner ScrollView gets the event first: with the #10607 fix it scrolls
        // horizontally until its edge, then leaves the event unhandled and the ScrollViewer scrolls vertically. On main the
        // ScrollViewer scrolls on the first notch.

        [TestMethod]
        [TestProperty("Description", "With OS animations on, vertical wheel notches over a horizontal-only ScrollView nested in a vertical ScrollViewer scroll the inner ScrollView until its horizontal edge without moving the ScrollViewer; at the edge the next notch scrolls the ScrollViewer (#10607).")]
        public void NestedHorizontalScrollViewInScrollViewerTakesWheelUntilItsEdge()
        {
            NestedInScrollViewerWheelScenario(isRightToLeft: false, turnOffAnimations: false);
        }

        [TestMethod]
        [TestProperty("Description", "Same as NestedHorizontalScrollViewInScrollViewerTakesWheelUntilItsEdge with FlowDirection RightToLeft and OS animations on.")]
        public void NestedHorizontalScrollViewInScrollViewerTakesWheelUntilItsEdgeInRTL()
        {
            NestedInScrollViewerWheelScenario(isRightToLeft: true, turnOffAnimations: false);
        }

        [TestMethod]
        [TestProperty("Description", "Same as NestedHorizontalScrollViewInScrollViewerTakesWheelUntilItsEdge with OS animations turned off (SPI_SETCLIENTAREAANIMATION). Restores the OS setting.")]
        public void NestedHorizontalScrollViewInScrollViewerTakesWheelUntilItsEdgeWithOsAnimationsDisabled()
        {
            NestedInScrollViewerWheelScenario(isRightToLeft: false, turnOffAnimations: true);
        }

        [TestMethod]
        [TestProperty("Description", "Same as NestedHorizontalScrollViewInScrollViewerTakesWheelUntilItsEdge with FlowDirection RightToLeft and OS animations turned off. Restores the OS setting.")]
        public void NestedHorizontalScrollViewInScrollViewerTakesWheelUntilItsEdgeInRTLWithOsAnimationsDisabled()
        {
            NestedInScrollViewerWheelScenario(isRightToLeft: true, turnOffAnimations: true);
        }

        private void NestedInScrollViewerWheelScenario(bool isRightToLeft, bool turnOffAnimations)
        {
            const int c_mouseWheelNotch = 120;
            const int c_maxNotchesToEdge = 10;

            try
            {
                if (turnOffAnimations)
                {
                    ScrollViewCoverageAnimationSettings.TurnOffClientAreaAnimation();
                    Verify.IsFalse(ScrollViewCoverageAnimationSettings.GetClientAreaAnimation(), "SPI_GETCLIENTAREAANIMATION reports animations off");
                }

                using (var setup = new TestSetupHelper(new[] { "ScrollView Tests", "navigateToNestedWheel" }))
                {
                    if (turnOffAnimations)
                    {
                        new Button(FindElement.ById("btnGetAnimationsEnabled")).InvokeAndWait();
                        if (!WaitForEditValue("txtAnimationsEnabled", "False", 2.0 /*secondsTimeout*/, false /*throwOnError*/))
                        {
                            Verify.Fail("The test app still reports UISettings.AnimationsEnabled=" + new Edit(FindElement.ById("txtAnimationsEnabled")).Value +
                                " after SPI_SETCLIENTAREAANIMATION(FALSE); the ScrollView animations-off route cannot be exercised.");
                        }
                    }
                    else if (!AreAppAnimationsEnabledOrLogSkip())
                    {
                        return;
                    }

                    if (isRightToLeft)
                    {
                        Log.Comment("Setting the outer ScrollViewer's FlowDirection to RightToLeft");
                        new CheckBox(FindElement.ById("chkRightToLeft")).Toggle();
                        Wait.ForIdle();
                    }

                    UIObject innerScrollPresenter = FindElement.ById("innerScrollPresenterInScrollViewer");
                    Verify.IsNotNull(innerScrollPresenter, "Verifying that innerScrollPresenterInScrollViewer was found");

                    double innerScrollableWidth = ReadDouble("txtInnerInScrollViewerScrollableWidth");
                    Log.Comment($"Inner ScrollableWidth={innerScrollableWidth}");
                    Verify.IsGreaterThan(innerScrollableWidth, 1.0, "Precondition: the inner ScrollView can scroll horizontally");
                    double outerVerticalOffset;
                    double innerHorizontalOffset;
                    ReadScrollViewerNestedOffsets(out outerVerticalOffset, out innerHorizontalOffset);
                    Verify.AreEqual(0.0, outerVerticalOffset, "Precondition: ScrollViewer VerticalOffset is 0");
                    Verify.AreEqual(0.0, innerHorizontalOffset, "Precondition: inner HorizontalOffset is 0");

                    int notchCount = 0;
                    while (innerHorizontalOffset < innerScrollableWidth - 0.5)
                    {
                        Verify.IsLessThan(notchCount, c_maxNotchesToEdge, "The inner ScrollView reaches its horizontal edge within " + c_maxNotchesToEdge + " notches");
                        double previousInnerHorizontalOffset = innerHorizontalOffset;

                        notchCount++;
                        Log.Comment($"Wheel notch #{notchCount} down over the inner ScrollView");
                        InputHelper.RotateWheel(innerScrollPresenter, -c_mouseWheelNotch);
                        WaitForSettledOffsets(ReadScrollViewerNestedOffsets, out outerVerticalOffset, out innerHorizontalOffset);

                        Verify.IsGreaterThan(innerHorizontalOffset, previousInnerHorizontalOffset, $"Notch #{notchCount}: the inner ScrollView scrolls horizontally");
                        Verify.AreEqual(0.0, outerVerticalOffset, $"Notch #{notchCount}: the ScrollViewer does not scroll while the inner ScrollView can still scroll");
                    }

                    VerifyIsWithin(innerScrollableWidth - 0.5, innerScrollableWidth + 0.5, innerHorizontalOffset, "The inner ScrollView rests at its horizontal edge");

                    Log.Comment("Wheel notch down over the inner ScrollView at its edge");
                    double innerHorizontalOffsetAtEdge = innerHorizontalOffset;
                    InputHelper.RotateWheel(innerScrollPresenter, -c_mouseWheelNotch);
                    WaitForSettledOffsets(ReadScrollViewerNestedOffsets, out outerVerticalOffset, out innerHorizontalOffset);

                    Verify.IsGreaterThan(outerVerticalOffset, 1.0, "At the inner ScrollView's edge, the next notch scrolls the ScrollViewer");
                    VerifyIsWithin(innerHorizontalOffsetAtEdge - 0.5, innerHorizontalOffsetAtEdge + 0.5, innerHorizontalOffset, "The inner ScrollView stays at its edge");
                }
            }
            finally
            {
                if (turnOffAnimations)
                {
                    ScrollViewCoverageAnimationSettings.RestoreClientAreaAnimationIfNeeded();
                }
            }
        }

        private static void ReadScrollViewerNestedOffsets(out double outerVerticalOffset, out double innerHorizontalOffset)
        {
            outerVerticalOffset = ReadDouble("txtOuterScrollViewerVerticalOffset");
            innerHorizontalOffset = ReadDouble("txtInnerInScrollViewerHorizontalOffset");
            Log.Comment($"ScrollViewer VerticalOffset={outerVerticalOffset}, inner HorizontalOffset={innerHorizontalOffset}");
        }

        private delegate void ReadOffsetsDelegate(out double outerVerticalOffset, out double innerHorizontalOffset);

        // Waits until both offsets are unchanged over two reads 250ms apart (about 5 seconds at most), so a wheel
        // scroll, animated or not, has ended.
        private static void WaitForSettledOffsets(ReadOffsetsDelegate readOffsets, out double outerVerticalOffset, out double innerHorizontalOffset)
        {
            double previousOuter = double.NaN;
            double previousInner = double.NaN;
            outerVerticalOffset = double.NaN;
            innerHorizontalOffset = double.NaN;

            for (int attempt = 0; attempt < 20; attempt++)
            {
                Thread.Sleep(250);
                readOffsets(out outerVerticalOffset, out innerHorizontalOffset);
                if (attempt > 0 && outerVerticalOffset == previousOuter && innerHorizontalOffset == previousInner)
                {
                    return;
                }
                previousOuter = outerVerticalOffset;
                previousInner = innerHorizontalOffset;
            }
        }

        private static double ReadDouble(string editId)
        {
            string value = new Edit(FindElement.ById(editId)).Value;
            return String.IsNullOrWhiteSpace(value) ? double.NaN : Convert.ToDouble(value);
        }

        private static void ReadNestedOffsets(out double outerVerticalOffset, out double innerHorizontalOffset)
        {
            outerVerticalOffset = ReadDouble("txtOuterVerticalOffset");
            innerHorizontalOffset = ReadDouble("txtInnerHorizontalOffset");
            Log.Comment($"Outer VerticalOffset={outerVerticalOffset}, inner HorizontalOffset={innerHorizontalOffset}");
        }

        // Reads UISettings.AnimationsEnabled as seen by the test app (ScrollViewsWithSimpleContentsPage) and logs a skip
        // when animations are off, following the repo's AreAnimationsEnabledOrLogSkip convention.
        private bool AreAppAnimationsEnabledOrLogSkip()
        {
            if (!GetAppAnimationsEnabled())
            {
                Log.Warning("Skipping: the test app reports UISettings.AnimationsEnabled=False; this scenario requires OS animations.");
                return false;
            }

            return true;
        }

        private bool GetAppAnimationsEnabled()
        {
            new Button(FindElement.ById("btnGetAnimationsEnabled")).InvokeAndWait();
            Wait.ForIdle();
            string appAnimationsEnabled = new Edit(FindElement.ById("txtAnimationsEnabled")).Value;
            Log.Comment("Test app UISettings.AnimationsEnabled: " + appAnimationsEnabled);
            return appAnimationsEnabled == "True";
        }

        private void VerifyImmediateNonAnimatedView(double expectedHorizontalOffset, double expectedVerticalOffset)
        {
            Wait.ForIdle();

            double actualHorizontalOffset;
            double actualVerticalOffset;
            float actualZoomFactor;
            GetScrollPresenterView(out actualHorizontalOffset, out actualVerticalOffset, out actualZoomFactor);
            Log.Comment($"Offsets right after the key press: {actualHorizontalOffset}, {actualVerticalOffset}");

            int viewChangeCount = ViewChangeCount();
            Verify.IsTrue(AreClose(expectedHorizontalOffset, actualHorizontalOffset) && AreClose(expectedVerticalOffset, actualVerticalOffset),
                String.Format("Without animations the exact offsets are reached immediately (no polling). Expected={0},{1}, Actual={2},{3}.",
                    expectedHorizontalOffset, expectedVerticalOffset, actualHorizontalOffset, actualVerticalOffset));
            Verify.IsGreaterThanOrEqual(viewChangeCount, 1, "The key press changed the view");
            Verify.IsLessThanOrEqual(viewChangeCount, 2, "A non-animated ScrollBy changes the view in one step, not through an inertia animation");
        }

        private void DragThumb(ScrollPresenter scrollPresenter, ThumbGeometry thumb, int startDelta, int endDelta)
        {
            int startX = thumb.PressOffsetX + (thumb.IsHorizontal ? startDelta : 0);
            int startY = thumb.PressOffsetY + (thumb.IsHorizontal ? 0 : startDelta);
            int endX = thumb.PressOffsetX + (thumb.IsHorizontal ? endDelta : 0);
            int endY = thumb.PressOffsetY + (thumb.IsHorizontal ? 0 : endDelta);

            bool buttonDown = false;
            try
            {
                Log.Comment($"Dragging the {(thumb.IsHorizontal ? "horizontal" : "vertical")} thumb from ({startX},{startY}) to ({endX},{endY})");
                // Armed before the call: LeftMouseButtonDown injects the press before its idle wait, which can throw.
                buttonDown = true;
                InputHelper.LeftMouseButtonDown(scrollPresenter, startX, startY);
                InputHelper.MoveMouse(scrollPresenter, (startX + endX) / 2, (startY + endY) / 2);
                InputHelper.LeftMouseButtonUp(scrollPresenter, endX, endY);
                buttonDown = false;
            }
            finally
            {
                if (buttonDown)
                {
                    InputHelper.LeftMouseButtonUp();
                }
            }
        }

        private class ThumbGeometry
        {
            public bool IsHorizontal;
            public int PressOffsetX;   // relative to the ScrollPresenter's clickable point
            public int PressOffsetY;
            public double OffsetPerPixel;
        }

        // Locates the ScrollView's ScrollBar from its UIA bounding rectangle (falling back to the ScrollPresenter's edge,
        // where the ScrollView template places it) and computes the thumb's center at offset 0 and the thumb-to-offset
        // ratio: thumb length = track length * view size, offset per pixel = scrollable length / (track - thumb).
        private ThumbGeometry GetThumbGeometry(ScrollPresenter scrollPresenter, bool isHorizontal, double viewSizePercent, double scrollableLength)
        {
            Rectangle presenterBounds = scrollPresenter.BoundingRectangle;

            Log.Comment("Hovering the ScrollBar so that it expands to its mouse-indicator size");
            if (isHorizontal)
            {
                InputHelper.MoveMouse(scrollPresenter, -presenterBounds.Width / 4, presenterBounds.Height / 2 - 6);
            }
            else
            {
                InputHelper.MoveMouse(scrollPresenter, presenterBounds.Width / 2 - 6, -presenterBounds.Height / 4);
            }
            Wait.ForIdle();

            Rectangle scrollBarBounds = Rectangle.Empty;
            UIObject scrollViewUIObject = scrollPresenter.Parent;
            if (scrollViewUIObject != null)
            {
                try
                {
                    foreach (UIObject scrollBar in scrollViewUIObject.Descendants.FindMultiple(UICondition.CreateFromClassName("ScrollBar")))
                    {
                        Rectangle bounds = scrollBar.BoundingRectangle;
                        if (bounds.Width > 0 && bounds.Height > 0 && (isHorizontal ? bounds.Width > bounds.Height : bounds.Height > bounds.Width))
                        {
                            scrollBarBounds = bounds;
                            break;
                        }
                    }
                }
                catch (Exception e)
                {
                    Log.Warning("ScrollBar lookup through UIA failed: " + e.Message);
                }
            }

            if (scrollBarBounds.IsEmpty)
            {
                const int fallbackThickness = 12;
                Log.Warning("ScrollBar not found through UIA; using the ScrollPresenter edge.");
                scrollBarBounds = isHorizontal ?
                    new Rectangle(presenterBounds.Left, presenterBounds.Bottom - fallbackThickness, presenterBounds.Width - fallbackThickness, fallbackThickness) :
                    new Rectangle(presenterBounds.Right - fallbackThickness, presenterBounds.Top, fallbackThickness, presenterBounds.Height - fallbackThickness);
            }

            Log.Comment($"{(isHorizontal ? "Horizontal" : "Vertical")} ScrollBar bounds: {scrollBarBounds}, ScrollPresenter bounds: {presenterBounds}");

            int thickness = isHorizontal ? scrollBarBounds.Height : scrollBarBounds.Width;
            int length = isHorizontal ? scrollBarBounds.Width : scrollBarBounds.Height;
            double arrowLength = thickness;
            double trackLength = length - 2.0 * arrowLength;
            double thumbLength = trackLength * viewSizePercent / 100.0;
            double thumbCenter = arrowLength + thumbLength / 2.0;

            Point presenterCenter = scrollPresenter.GetClickablePoint();
            ThumbGeometry thumb = new ThumbGeometry();
            thumb.IsHorizontal = isHorizontal;
            thumb.OffsetPerPixel = scrollableLength / (trackLength - thumbLength);
            if (isHorizontal)
            {
                thumb.PressOffsetX = (int)(scrollBarBounds.Left + thumbCenter) - presenterCenter.X;
                thumb.PressOffsetY = (scrollBarBounds.Top + scrollBarBounds.Height / 2) - presenterCenter.Y;
            }
            else
            {
                thumb.PressOffsetX = (scrollBarBounds.Left + scrollBarBounds.Width / 2) - presenterCenter.X;
                thumb.PressOffsetY = (int)(scrollBarBounds.Top + thumbCenter) - presenterCenter.Y;
            }

            Log.Comment($"Thumb length ~{thumbLength:F1} px on a {trackLength:F1} px track; press offset ({thumb.PressOffsetX},{thumb.PressOffsetY}); {thumb.OffsetPerPixel:F2} offset units per dragged pixel");
            return thumb;
        }

        // Reads the HorizontalOffset reported by the test page until two consecutive reads agree (bounded).
        private double WaitForStableHorizontalOffset()
        {
            double horizontalOffset;
            double verticalOffset;
            float zoomFactor;
            Wait.ForIdle();
            GetScrollPresenterView(out horizontalOffset, out verticalOffset, out zoomFactor);

            for (int tries = 0; tries < 10; tries++)
            {
                Thread.Sleep(200);
                double previousOffset = horizontalOffset;
                GetScrollPresenterView(out horizontalOffset, out verticalOffset, out zoomFactor);
                if (AreClose(previousOffset, horizontalOffset))
                {
                    break;
                }
            }

            Log.Comment("Stable HorizontalOffset: " + horizontalOffset);
            return horizontalOffset;
        }

        private void VerifyIsWithin(double minimum, double maximum, double actual, string message)
        {
            Verify.IsTrue(actual >= minimum && actual <= maximum, $"{message}: expected within [{minimum:F1}, {maximum:F1}], actual={actual:F1}");
        }

        // The helpers below mirror the private helpers of ScrollViewTestsWithInputHelper (same waits and trace logging).

        private void SetupSimpleSingleScrollViewTest(out UIObject buttonInScrollView11, out ScrollPresenter scrollPresenter11)
        {
            Log.Comment("Retrieving cmbShowScrollView");
            ComboBox cmbShowScrollView = new ComboBox(FindElement.ByName("cmbShowScrollView"));
            Verify.IsNotNull(cmbShowScrollView, "Verifying that cmbShowScrollView was found");

            Log.Comment("Changing ScrollView selection to scrollView11");
            cmbShowScrollView.SelectItemByName("scrollView_11");
            Log.Comment("Selection is now {0}", cmbShowScrollView.Selection[0].Name);

            Log.Comment("Retrieving buttonInScrollView11");
            buttonInScrollView11 = FindElement.ById("buttonInScrollView11");
            Verify.IsNotNull(buttonInScrollView11, "Verifying that buttonInScrollView11 was found");

            Log.Comment("Retrieving scrollPresenter11");
            scrollPresenter11 = new ScrollPresenter(buttonInScrollView11.Parent);
            Verify.IsNotNull(scrollPresenter11, "Verifying that scrollPresenter11 was found");

            WaitForScrollViewFinalSize(scrollPresenter11, 300.0 /*expectedWidth*/, 400.0 /*expectedHeight*/);

            buttonInScrollView11.Click();
            Wait.ForIdle();
        }

        private void SetupScrollViewTestWithImage(string suffix, out UIObject imageInScrollView, out ScrollPresenter scrollPresenter)
        {
            Log.Comment("Retrieving cmbShowScrollView");
            ComboBox cmbShowScrollView = new ComboBox(FindElement.ByName("cmbShowScrollView"));
            Verify.IsNotNull(cmbShowScrollView, "Verifying that cmbShowScrollView was found");

            Log.Comment("Changing ScrollView selection to scrollView" + suffix);
            cmbShowScrollView.SelectItemByName("scrollView_" + suffix);
            Log.Comment("Selection is now {0}", cmbShowScrollView.Selection[0].Name);

            Log.Comment("Retrieving img" + suffix);
            imageInScrollView = FindElement.ById("img" + suffix);
            Verify.IsNotNull(imageInScrollView, "Verifying that img" + suffix + " was found");

            Log.Comment("Retrieving ScrollPresenter");
            scrollPresenter = new ScrollPresenter(imageInScrollView.Parent);
            Verify.IsNotNull(scrollPresenter, "Verifying that ScrollPresenter was found");

            WaitForScrollViewFinalSize(scrollPresenter, 300.0 /*expectedWidth*/, 400.0 /*expectedHeight*/);

            imageInScrollView.Click();
            Wait.ForIdle();
        }

        private void WaitForScrollViewOffsets(double expectedHorizontalOffset, double expectedVerticalOffset)
        {
            Log.Comment("Waiting for ScrollView offsets: {0}, {1}", expectedHorizontalOffset, expectedVerticalOffset);

            double actualHorizontalOffset;
            double actualVerticalOffset;
            float actualZoomFactor;
            GetScrollPresenterView(out actualHorizontalOffset, out actualVerticalOffset, out actualZoomFactor);

            Func<bool> areOffsetsCorrect = () => AreClose(expectedHorizontalOffset, actualHorizontalOffset) && AreClose(expectedVerticalOffset, actualVerticalOffset);

            int triesRemaining = 10;
            while (!areOffsetsCorrect() && triesRemaining-- > 0)
            {
                Thread.Sleep(500);
                GetScrollPresenterView(out actualHorizontalOffset, out actualVerticalOffset, out actualZoomFactor);
            }

            if (triesRemaining >= 0)
            {
                // Allow the view to settle and the StateChanged, ScrollCompleted or ZoomCompleted events to be raised.
                Thread.Sleep(250);
                GetScrollPresenterView(out actualHorizontalOffset, out actualVerticalOffset, out actualZoomFactor);
            }

            Log.Comment($"Final ScrollView offsets. Expected={expectedHorizontalOffset},{expectedVerticalOffset}, Actual={actualHorizontalOffset},{actualVerticalOffset}.");
            if (!areOffsetsCorrect())
            {
                LogAndClearTraces();
            }
            Verify.IsTrue(areOffsetsCorrect(), String.Format("Verify ScrollView offsets. Expected={0},{1}, Actual={2},{3}.",
                expectedHorizontalOffset, expectedVerticalOffset, actualHorizontalOffset, actualVerticalOffset));
        }

        private void VerifyScrollViewRemainsAtView(double expectedHorizontalOffset, double expectedVerticalOffset, float expectedZoomFactor)
        {
            Log.Comment("Verifying ScrollView view remains at: {0}, {1}, {2}",
                expectedHorizontalOffset, expectedVerticalOffset, expectedZoomFactor);

            double actualHorizontalOffset;
            double actualVerticalOffset;
            float actualZoomFactor;

            GetScrollPresenterView(out actualHorizontalOffset, out actualVerticalOffset, out actualZoomFactor);

            Func<bool> isViewCorrect = () =>
                AreClose(expectedHorizontalOffset, actualHorizontalOffset) &&
                AreClose(expectedVerticalOffset, actualVerticalOffset) &&
                AreClose(expectedZoomFactor, actualZoomFactor);

            Verify.IsTrue(isViewCorrect(), String.Format("Verify ScrollView initial view. Expected={0},{1},{2}, Actual={3},{4},{5}.",
                    expectedHorizontalOffset, expectedVerticalOffset, expectedZoomFactor,
                    actualHorizontalOffset, actualVerticalOffset, actualZoomFactor));

            Thread.Sleep(750);

            GetScrollPresenterView(out actualHorizontalOffset, out actualVerticalOffset, out actualZoomFactor);

            Verify.IsTrue(isViewCorrect(), String.Format("Verify ScrollView final view. Expected={0},{1},{2}, Actual={3},{4},{5}.",
                    expectedHorizontalOffset, expectedVerticalOffset, expectedZoomFactor,
                    actualHorizontalOffset, actualVerticalOffset, actualZoomFactor));
        }

        private bool AreClose(double expected, double actual, double delta = 0.1)
        {
            return Math.Abs(expected - actual) <= delta;
        }

        private void GetScrollPresenterView(out double horizontalOffset, out double verticalOffset, out float zoomFactor)
        {
            Edit viewTextBox = new Edit(FindElement.ById("txtScrollPresenterHorizontalOffset"));
            Log.Comment("Current HorizontalOffset: " + viewTextBox.Value);
            horizontalOffset = String.IsNullOrWhiteSpace(viewTextBox.Value) ? double.NaN : Convert.ToDouble(viewTextBox.Value);

            viewTextBox = new Edit(FindElement.ById("txtScrollPresenterVerticalOffset"));
            Log.Comment("Current VerticalOffset: " + viewTextBox.Value);
            verticalOffset = String.IsNullOrWhiteSpace(viewTextBox.Value) ? double.NaN : Convert.ToDouble(viewTextBox.Value);

            viewTextBox = new Edit(FindElement.ById("txtScrollPresenterZoomFactor"));
            Log.Comment("Current ZoomFactor: " + viewTextBox.Value);
            zoomFactor = String.IsNullOrWhiteSpace(viewTextBox.Value) ? float.NaN : Convert.ToSingle(viewTextBox.Value);
        }

        private void WaitForScrollViewFinalSize(UIObject scrollViewUIObject, double expectedWidth, double expectedHeight)
        {
            int pauses = 0;
            int widthDelta = Math.Abs(scrollViewUIObject.BoundingRectangle.Width - (int)expectedWidth);
            int heightDelta = Math.Abs(scrollViewUIObject.BoundingRectangle.Height - (int)expectedHeight);

            Log.Comment("scrollViewUIObject.BoundingRectangle={0}", scrollViewUIObject.BoundingRectangle);

            while ((widthDelta > 1 || heightDelta > 1) && pauses < 5)
            {
                Wait.ForMilliseconds(60);
                pauses++;
                Log.Comment("scrollViewUIObject.BoundingRectangle={0}", scrollViewUIObject.BoundingRectangle);
                widthDelta = Math.Abs(scrollViewUIObject.BoundingRectangle.Width - (int)expectedWidth);
                heightDelta = Math.Abs(scrollViewUIObject.BoundingRectangle.Height - (int)expectedHeight);
            };

            Verify.IsLessThanOrEqual(widthDelta, 1);
            Verify.IsLessThanOrEqual(heightDelta, 1);
        }

        private void LogEditValue(string editName)
        {
            Edit edit = new Edit(FindElement.ById(editName));
            Verify.IsNotNull(edit);
            LogEditValue(editName, edit);
        }

        private void LogEditValue(string editName, Edit edit)
        {
            Log.Comment("Current value for " + editName + ": " + edit.Value);
        }

        private bool WaitForEditValue(string editName, string editValue, double secondsTimeout = 2.0, bool throwOnError = true)
        {
            Edit edit = new Edit(FindElement.ById(editName));
            Verify.IsNotNull(edit);
            LogEditValue(editName, edit);
            if (edit.Value != editValue)
            {
                using (var waiter = new ValueChangedEventWaiter(edit, editValue))
                {
                    Log.Comment("Waiting for " + editName + " to be set to " + editValue);

                    bool success = waiter.TryWait(TimeSpan.FromSeconds(secondsTimeout));
                    Log.Comment("Current value for " + editName + ": " + edit.Value);

                    if (!success && edit.Value != editValue)
                    {
                        if (throwOnError)
                        {
                            Log.Error("Wait for edit value failed");
                            throw new WaiterException();
                        }

                        Log.Warning("Wait for edit value failed");
                        return false;
                    }
                }
            }
            return true;
        }

        private void WaitForBoxChecked(string checkBoxName)
        {
            Log.Comment($"Waiting for checkbox {checkBoxName} checked...");
            LogEditValue("txtResetStatus");

            UIObject checkBoxUIObject = FindElement.ById(checkBoxName);
            Verify.IsNotNull(checkBoxUIObject);
            CheckBox checkBox = new CheckBox(checkBoxUIObject);
            Verify.IsNotNull(checkBox);

            using (var waiter = checkBox.GetToggledWaiter())
            {
                if (checkBox.ToggleState == ToggleState.On)
                {
                    Log.Comment("CheckBox already checked.");
                }
                else
                {
                    waiter.TryWait();
                    if (checkBox.ToggleState != ToggleState.On)
                    {
                        Log.Warning($"{checkBoxName} was not checked.");
                        throw new WaiterException();
                    }
                    Log.Comment("CheckBox checked.");
                }
            }
        }

        private void UpdateTraces()
        {
            Log.Comment("Updating full log:");
            LogEditValue("txtResetStatus");

            // Triggering ScrollViewsWithSimpleContentsPage.GetFullLog() call.
            TextInput.SendText("g");
            WaitForBoxChecked("chkLogUpdated");
        }

        private void LogTraces()
        {
            UpdateTraces();

            Log.Comment("Reading full log:");

            UIObject fullLogUIObject = FindElement.ById("cmbFullLog");
            Verify.IsNotNull(fullLogUIObject);
            ComboBox cmbFullLog = new ComboBox(fullLogUIObject);
            Verify.IsNotNull(cmbFullLog);

            foreach (ComboBoxItem item in cmbFullLog.AllItems)
            {
                Log.Comment(item.Name);
            }
        }

        private void ClearTraces()
        {
            Log.Comment("Clearing full log.");
            LogEditValue("txtResetStatus");

            // Triggering ScrollViewsWithSimpleContentsPage.ClearFullLog() call.
            TextInput.SendText("c");
            WaitForBoxChecked("chkLogCleared");
        }

        private void LogAndClearTraces()
        {
            LogTraces();
            ClearTraces();
        }

        private int ViewChangeCount()
        {
            int viewChangeCount = 0;

            Log.Comment("Counting ViewChanged events in full log:");

            UpdateTraces();

            UIObject fullLogUIObject = FindElement.ById("cmbFullLog");
            Verify.IsNotNull(fullLogUIObject);
            ComboBox cmbFullLog = new ComboBox(fullLogUIObject);
            Verify.IsNotNull(cmbFullLog);

            foreach (ComboBoxItem item in cmbFullLog.AllItems)
            {
                if (item.Name.Contains("PART_Root.PART_ScrollPresenter ViewChanged"))
                {
                    viewChangeCount++;
                }
            }

            Log.Comment($"Log Entries Count={cmbFullLog.AllItems.Count}.");
            Log.Comment($"ViewChanged Count={viewChangeCount}.");

            ClearTraces();

            return viewChangeCount;
        }
    }
}
