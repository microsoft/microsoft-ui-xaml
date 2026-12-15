// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using MUXControlsTestApp.Utilities;
using System;
using System.Collections.Generic;
using System.Globalization;
using System.Numerics;
using System.Runtime.InteropServices;
using System.Threading;
using Windows.Foundation;
using Windows.UI.ViewManagement;
using Microsoft.UI.Composition;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation.Provider;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Hosting;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Shapes;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

using ScrollPresenter = Microsoft.UI.Xaml.Controls.Primitives.ScrollPresenter;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
#if CSWINRT3_0
    using IScrollControllerObjectHandler = global::System.EventHandler<IScrollController, object>;
    using AnnotatedScrollBarScrollingHandler = global::System.EventHandler<AnnotatedScrollBar, AnnotatedScrollBarScrollingEventArgs>;
    using IScrollControllerScrollControllerAddScrollVelocityRequestedHandler = global::System.EventHandler<IScrollController, ScrollControllerAddScrollVelocityRequestedEventArgs>;
    using IScrollControllerScrollControllerScrollByRequestedHandler = global::System.EventHandler<IScrollController, ScrollControllerScrollByRequestedEventArgs>;
    using IScrollControllerScrollControllerScrollToRequestedHandler = global::System.EventHandler<IScrollController, ScrollControllerScrollToRequestedEventArgs>;
    using ScrollPresenterScrollingScrollCompletedHandler = global::System.EventHandler<ScrollPresenter, ScrollingScrollCompletedEventArgs>;
    using IScrollControllerPanningInfoObjectHandler = global::System.EventHandler<IScrollControllerPanningInfo, object>;
    using AnnotatedScrollBarDetailLabelRequestedHandler = global::System.EventHandler<AnnotatedScrollBar, AnnotatedScrollBarDetailLabelRequestedEventArgs>;
#else
    using IScrollControllerObjectHandler = global::Windows.Foundation.TypedEventHandler<IScrollController, object>;
    using AnnotatedScrollBarScrollingHandler = global::Windows.Foundation.TypedEventHandler<AnnotatedScrollBar, AnnotatedScrollBarScrollingEventArgs>;
    using IScrollControllerScrollControllerAddScrollVelocityRequestedHandler = global::Windows.Foundation.TypedEventHandler<IScrollController, ScrollControllerAddScrollVelocityRequestedEventArgs>;
    using IScrollControllerScrollControllerScrollByRequestedHandler = global::Windows.Foundation.TypedEventHandler<IScrollController, ScrollControllerScrollByRequestedEventArgs>;
    using IScrollControllerScrollControllerScrollToRequestedHandler = global::Windows.Foundation.TypedEventHandler<IScrollController, ScrollControllerScrollToRequestedEventArgs>;
    using ScrollPresenterScrollingScrollCompletedHandler = global::Windows.Foundation.TypedEventHandler<ScrollPresenter, ScrollingScrollCompletedEventArgs>;
    using IScrollControllerPanningInfoObjectHandler = global::Windows.Foundation.TypedEventHandler<IScrollControllerPanningInfo, object>;
    using AnnotatedScrollBarDetailLabelRequestedHandler = global::Windows.Foundation.TypedEventHandler<AnnotatedScrollBar, AnnotatedScrollBarDetailLabelRequestedEventArgs>;
#endif

    // Covers AnnotatedScrollBar behaviors that the existing AnnotatedScrollBar tests do not reach: the public
    // ScrollController (IScrollController) projection and its events, SetValues argument validation, CanScroll tracking
    // of IsEnabled, the RepeatButton-driven scroll requests (with and without OS animations), detaching from and
    // re-templating under a ScrollPresenter (IScrollControllerPanningInfo), label templating/visibility and the
    // detail-label ToolTip Opened handling.
    [TestClass]
    public partial class AnnotatedScrollBarCoverageTests : ApiTestBase
    {
        private const int c_maxWaitDurationInMs = 5000;
        private const int c_noEventWaitDurationInMs = 1000;
        private const int c_maxScrollWaitDurationInMs = 10000; // Inertia of an AddScrollVelocityRequested lasts a few seconds.
        private const double c_annotatedScrollBarHeight = 300.0;
        private const double c_scrollPresenterWidth = 100.0;
        private const double c_scrollPresenterContentHeight = 2000.0;
        private const string c_incrementButtonName = "PART_VerticalIncrementRepeatButton";
        private const string c_decrementButtonName = "PART_VerticalDecrementRepeatButton";
        private const string c_verticalGridName = "PART_VerticalGrid";
        private const string c_labelsGridName = "PART_LabelsGrid";
        private const string c_toolTipRailName = "PART_ToolTipRail";

        // OS animations toggle/restore and its recovery marker live in AnnotatedScrollBarCoverageAnimationSettings.
        // Restore points: the toggling test's finally block, ClassCleanup and ClassInitialize (after an interrupted run).
        // ApiTestBase owns this hierarchy's [TestCleanup] fixture.
        [ClassInitialize]
        public static void ClassInitialize(TestContext context)
        {
            AnnotatedScrollBarCoverageAnimationSettings.RestoreClientAreaAnimationFromRecoveryMarker();
        }

        [ClassCleanup]
        public static void ClassCleanup()
        {
            AnnotatedScrollBarCoverageAnimationSettings.RestoreClientAreaAnimationIfNeeded();
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the AnnotatedScrollBar.ScrollController projection: default CanScroll/IsScrollingWithMouse, PanningInfo rail/orientation/ancestor, GetScrollAnimation returning the supplied default animation, and CanScrollChanged/IsScrollingWithMouseChanged subscriptions that are not raised by non-input changes.")]
        public void VerifyScrollControllerProjectionAndDefaults()
        {
            using var cleanup = new UIThreadCleanup();
            AnnotatedScrollBar annotatedScrollBar = null;
            IScrollController scrollController = null;
            int canScrollChangedCount = 0;
            int isScrollingWithMouseChangedCount = 0;
            IScrollControllerObjectHandler onCanScrollChanged = (sender, args) => { canScrollChangedCount++; };
            IScrollControllerObjectHandler onIsScrollingWithMouseChanged = (sender, args) => { isScrollingWithMouseChangedCount++; };

            RunOnUIThreadChecked(() =>
            {
                annotatedScrollBar = new AnnotatedScrollBar() { Height = c_annotatedScrollBarHeight };

                Log.Comment("Reading AnnotatedScrollBar.ScrollController before the control is templated.");
                scrollController = annotatedScrollBar.ScrollController;
                Verify.IsNotNull(scrollController, "ScrollController is exposed");
                Verify.IsFalse(scrollController.CanScroll, "CanScroll is false before SetIsScrollable(true)");
                Verify.IsFalse(scrollController.IsScrollingWithMouse, "IsScrollingWithMouse is false without mouse input");

                IScrollControllerPanningInfo panningInfo = scrollController.PanningInfo;
                Verify.IsNotNull(panningInfo, "PanningInfo is exposed");
                Verify.IsTrue(panningInfo.IsRailEnabled, "PanningInfo.IsRailEnabled");
                Verify.AreEqual(Orientation.Vertical, panningInfo.PanOrientation, "PanningInfo.PanOrientation");
                Verify.IsNull(panningInfo.PanningElementAncestor, "No panning element ancestor before the template is applied");

                scrollController.CanScrollChanged += onCanScrollChanged;
                scrollController.IsScrollingWithMouseChanged += onIsScrollingWithMouseChanged;
            });
            cleanup.Add(() =>
            {
                scrollController.CanScrollChanged -= onCanScrollChanged;
                scrollController.IsScrollingWithMouseChanged -= onIsScrollingWithMouseChanged;
            });

            LoadAsContent(annotatedScrollBar, cleanup);

            RunOnUIThreadChecked(() =>
            {
                var verticalGrid = annotatedScrollBar.FindVisualChildByName(c_verticalGridName);
                Verify.IsNotNull(verticalGrid, "PART_VerticalGrid found");
                Verify.IsTrue(ReferenceEquals(verticalGrid, scrollController.PanningInfo.PanningElementAncestor),
                    "PanningInfo.PanningElementAncestor is the template's PART_VerticalGrid");

                Log.Comment("GetScrollAnimation returns the consumer's default animation.");
                Compositor compositor = ElementCompositionPreview.GetElementVisual(annotatedScrollBar).Compositor;
                CompositionAnimation defaultAnimation = compositor.CreateVector3KeyFrameAnimation();
                CompositionAnimation animation = scrollController.GetScrollAnimation(
                    12, new Vector2(0.0f, 10.0f), new Vector2(0.0f, 250.0f), defaultAnimation);
                Verify.IsTrue(ReferenceEquals(defaultAnimation, animation), "GetScrollAnimation returns the supplied default animation");
                Verify.IsNull(scrollController.GetScrollAnimation(13, new Vector2(0.0f, 0.0f), new Vector2(0.0f, 1.0f), null),
                    "GetScrollAnimation returns null when the default animation is null");

                Log.Comment("Non-input changes do not raise CanScrollChanged (not scrollable) nor IsScrollingWithMouseChanged.");
                scrollController.SetValues(0.0, 500.0, 100.0, 50.0);
                annotatedScrollBar.IsEnabled = false;
                annotatedScrollBar.IsEnabled = true;
            });

            IdleSynchronizer.Wait();

            RunOnUIThreadChecked(() =>
            {
                Verify.AreEqual(0, canScrollChangedCount, "CanScrollChanged not raised while CanScroll stays false");
                Verify.AreEqual(0, isScrollingWithMouseChangedCount, "IsScrollingWithMouseChanged not raised without mouse input");
                Verify.IsFalse(scrollController.CanScroll, "CanScroll still false");
                Verify.IsFalse(scrollController.IsScrollingWithMouse, "IsScrollingWithMouse still false");

                Log.Comment("After unsubscribing, CanScroll transitions no longer reach the handlers.");
                scrollController.CanScrollChanged -= onCanScrollChanged;
                scrollController.IsScrollingWithMouseChanged -= onIsScrollingWithMouseChanged;
                scrollController.SetIsScrollable(true);
                Verify.IsTrue(scrollController.CanScroll, "CanScroll is true once scrollable and enabled");
                Verify.AreEqual(0, canScrollChangedCount, "Removed CanScrollChanged handler not invoked");
                scrollController.SetIsScrollable(false);
                Verify.IsFalse(scrollController.CanScroll, "CanScroll is false once not scrollable");
                Verify.AreEqual(0, canScrollChangedCount, "Removed CanScrollChanged handler not invoked");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies IScrollController.SetValues rejects maxOffset < minOffset and a negative viewportLength without changing state, and accepts maxOffset == minOffset with a zero viewport.")]
        public void VerifySetValuesRejectsInvalidRanges()
        {
            using var cleanup = new UIThreadCleanup();
            AnnotatedScrollBar annotatedScrollBar = null;
            IScrollController scrollController = null;
            var scrollingEvents = new List<Tuple<AnnotatedScrollBarScrollingEventKind, double>>();
            AnnotatedScrollBarScrollingHandler onScrolling = (sender, args) =>
            {
                scrollingEvents.Add(Tuple.Create(args.ScrollingEventKind, args.ScrollOffset));
            };

            RunOnUIThreadChecked(() =>
            {
                annotatedScrollBar = new AnnotatedScrollBar() { Height = c_annotatedScrollBarHeight };
                scrollController = annotatedScrollBar.ScrollController;
                annotatedScrollBar.Scrolling += onScrolling;
            });
            cleanup.Add(() => { annotatedScrollBar.Scrolling -= onScrolling; });

            LoadAsContent(annotatedScrollBar, cleanup);

            RunOnUIThreadChecked(() =>
            {
                Log.Comment("Valid SetValues(0, 100, 40, 80).");
                scrollController.SetValues(0.0, 100.0, 40.0, 80.0);

                Log.Comment("SetValues with maxOffset < minOffset is rejected.");
                VerifyThrowsArgumentException(() => scrollController.SetValues(60.0, 50.0, 55.0, 40.0), "maxOffset < minOffset");

                Log.Comment("SetValues with a negative viewportLength is rejected.");
                VerifyThrowsArgumentException(() => scrollController.SetValues(0.0, 100.0, 70.0, -8.0), "viewportLength < 0");
            });

            // The rejected calls must not have changed state: the next Decrement uses the last valid viewport and offset.

            InvokeRepeatButtonAndWait(annotatedScrollBar, c_decrementButtonName);

            RunOnUIThreadChecked(() =>
            {
                Verify.AreEqual(10.0, annotatedScrollBar.SmallChange, "SmallChange defaults to the last valid viewport (80) / 8");
                if (scrollingEvents.Count != 1)
                {
                    Verify.Fail("Expected exactly one Scrolling event, got " + scrollingEvents.Count);
                    return;
                }
                Verify.AreEqual(AnnotatedScrollBarScrollingEventKind.DecrementButton, scrollingEvents[0].Item1, "Scrolling kind");
                Verify.AreEqual(50.0, scrollingEvents[0].Item2, "Offset is based on the last valid offset (40) + SmallChange (10)");

                Log.Comment("Boundary: SetValues(30, 30, 99, 0) is accepted and clamps the offset to the single valid value.");
                try
                {
                    scrollController.SetValues(30.0, 30.0, 99.0, 0.0);
                }
                catch (Exception e)
                {
                    Verify.Fail("maxOffset == minOffset and viewportLength == 0 are valid, but SetValues(30, 30, 99, 0) threw " + e.GetType().Name + ": " + e.Message);
                }
            });

            InvokeRepeatButtonAndWait(annotatedScrollBar, c_decrementButtonName);
            InvokeRepeatButtonAndWait(annotatedScrollBar, c_incrementButtonName);

            RunOnUIThreadChecked(() =>
            {
                if (scrollingEvents.Count != 3)
                {
                    Verify.Fail("Expected three Scrolling events, got " + scrollingEvents.Count);
                    return;
                }
                Verify.AreEqual(AnnotatedScrollBarScrollingEventKind.DecrementButton, scrollingEvents[1].Item1, "Second Scrolling kind");
                Verify.AreEqual(30.0, scrollingEvents[1].Item2, "Decrement clamps to Maximum (30)");
                Verify.AreEqual(AnnotatedScrollBarScrollingEventKind.IncrementButton, scrollingEvents[2].Item1, "Third Scrolling kind");
                Verify.AreEqual(30.0, scrollingEvents[2].Item2, "Increment clamps to Minimum (30)");
                Verify.AreEqual(10.0, annotatedScrollBar.SmallChange, "An explicit (already resolved) SmallChange is not recomputed from a zero viewport");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies CanScroll combines IScrollController.SetIsScrollable with IsEnabled and that CanScrollChanged is raised exactly on CanScroll transitions, including those caused by IsEnabled changes.")]
        public void VerifyCanScrollChangedTracksIsScrollableAndIsEnabled()
        {
            using var cleanup = new UIThreadCleanup();
            AnnotatedScrollBar annotatedScrollBar = null;
            IScrollController scrollController = null;
            var canScrollAtEvents = new List<bool>();
            var isEnabledChangedEvent = new AutoResetEvent(false);
            bool senderMatched = true;
            IScrollControllerObjectHandler onCanScrollChanged = (sender, args) =>
            {
                senderMatched &= sender != null && args == null;
                canScrollAtEvents.Add(sender != null && sender.CanScroll);
            };
            DependencyPropertyChangedEventHandler onIsEnabledChanged = (sender, args) => { isEnabledChangedEvent.Set(); };

            RunOnUIThreadChecked(() =>
            {
                annotatedScrollBar = new AnnotatedScrollBar() { Height = c_annotatedScrollBarHeight };
                scrollController = annotatedScrollBar.ScrollController;
                scrollController.CanScrollChanged += onCanScrollChanged;
                annotatedScrollBar.IsEnabledChanged += onIsEnabledChanged;
            });
            cleanup.Add(() =>
            {
                scrollController.CanScrollChanged -= onCanScrollChanged;
                annotatedScrollBar.IsEnabledChanged -= onIsEnabledChanged;
                annotatedScrollBar.IsEnabled = true;
            });

            LoadAsContent(annotatedScrollBar, cleanup);

            RunOnUIThreadChecked(() =>
            {
                Verify.IsFalse(scrollController.CanScroll, "Initially not scrollable");

                scrollController.SetIsScrollable(true);
                Verify.IsTrue(scrollController.CanScroll, "Scrollable and enabled");
                Verify.AreEqual(1, canScrollAtEvents.Count, "CanScrollChanged raised for false -> true");

                scrollController.SetIsScrollable(true);
                Verify.AreEqual(1, canScrollAtEvents.Count, "Repeated SetIsScrollable(true) does not raise CanScrollChanged");

                Log.Comment("Disabling the control.");
                annotatedScrollBar.IsEnabled = false;
            });

            Verify.IsTrue(isEnabledChangedEvent.WaitOne(c_maxWaitDurationInMs), "IsEnabledChanged raised (disable)");
            IdleSynchronizer.Wait();

            RunOnUIThreadChecked(() =>
            {
                Verify.IsFalse(scrollController.CanScroll, "Disabled control cannot scroll");
                Verify.AreEqual(2, canScrollAtEvents.Count, "CanScrollChanged raised for true -> false on disable");

                Log.Comment("Changing IsScrollable while disabled keeps CanScroll false and raises nothing.");
                scrollController.SetIsScrollable(false);
                scrollController.SetIsScrollable(true);
                Verify.IsFalse(scrollController.CanScroll, "Still disabled");
                Verify.AreEqual(2, canScrollAtEvents.Count, "No CanScrollChanged while CanScroll stays false");

                Log.Comment("Re-enabling the control.");
                annotatedScrollBar.IsEnabled = true;
            });

            Verify.IsTrue(isEnabledChangedEvent.WaitOne(c_maxWaitDurationInMs), "IsEnabledChanged raised (enable)");
            IdleSynchronizer.Wait();

            RunOnUIThreadChecked(() =>
            {
                Verify.IsTrue(scrollController.CanScroll, "Enabled and scrollable again");
                Verify.AreEqual(3, canScrollAtEvents.Count, "CanScrollChanged raised for false -> true on enable");
                if (canScrollAtEvents.Count == 3)
                {
                    Verify.IsTrue(canScrollAtEvents[0], "First notification reports CanScroll == true");
                    Verify.IsFalse(canScrollAtEvents[1], "Second notification reports CanScroll == false");
                    Verify.IsTrue(canScrollAtEvents[2], "Third notification reports CanScroll == true");
                }
                Verify.IsTrue(senderMatched, "CanScrollChanged sender is the controller and args are null");

                Log.Comment("After removing the handler, a CanScroll transition caused by disabling is no longer notified.");
                scrollController.CanScrollChanged -= onCanScrollChanged;
                annotatedScrollBar.IsEnabled = false;
            });

            Verify.IsTrue(isEnabledChangedEvent.WaitOne(c_maxWaitDurationInMs), "IsEnabledChanged raised (disable after unsubscribe)");
            IdleSynchronizer.Wait();

            RunOnUIThreadChecked(() =>
            {
                Verify.IsFalse(scrollController.CanScroll, "Disabled again");
                Verify.AreEqual(3, canScrollAtEvents.Count, "Removed CanScrollChanged handler not invoked");
            });
        }

        [TestMethod]
        [TestProperty("Description", "With OS animations enabled, verifies the Increment/Decrement RepeatButtons raise Scrolling with their ScrollingEventKind and a SmallChange-based offset clamped to a non-zero Minimum and to Maximum, followed by an AddScrollVelocityRequested proportional to SmallChange.")]
        public void VerifyRepeatButtonsRaiseScrollingWithKindAndClampedOffset()
        {
            RunWithClientAreaAnimation(true, () =>
            {
                using var cleanup = new UIThreadCleanup();
                AnnotatedScrollBar annotatedScrollBar = null;
                IScrollController scrollController = null;
                var scrollingEvents = new List<Tuple<AnnotatedScrollBarScrollingEventKind, double>>();
                var velocityRequests = new List<Tuple<float, float?>>();
                int scrollByCount = 0;
                int scrollToCount = 0;
                AnnotatedScrollBarScrollingHandler onScrolling = (sender, args) =>
                {
                    scrollingEvents.Add(Tuple.Create(args.ScrollingEventKind, args.ScrollOffset));
                };
                IScrollControllerScrollControllerAddScrollVelocityRequestedHandler onAddScrollVelocityRequested = (sender, args) =>
                {
                    velocityRequests.Add(Tuple.Create(args.OffsetVelocity, args.InertiaDecayRate));
                };
                IScrollControllerScrollControllerScrollByRequestedHandler onScrollByRequested = (sender, args) => { scrollByCount++; };
                IScrollControllerScrollControllerScrollToRequestedHandler onScrollToRequested = (sender, args) => { scrollToCount++; };

                RunOnUIThreadChecked(() =>
                {
                    annotatedScrollBar = new AnnotatedScrollBar() { Height = c_annotatedScrollBarHeight };
                    scrollController = annotatedScrollBar.ScrollController;
                    annotatedScrollBar.Scrolling += onScrolling;
                    scrollController.AddScrollVelocityRequested += onAddScrollVelocityRequested;
                    scrollController.ScrollByRequested += onScrollByRequested;
                    scrollController.ScrollToRequested += onScrollToRequested;
                });
                cleanup.Add(() =>
                {
                    annotatedScrollBar.Scrolling -= onScrolling;
                    scrollController.AddScrollVelocityRequested -= onAddScrollVelocityRequested;
                    scrollController.ScrollByRequested -= onScrollByRequested;
                    scrollController.ScrollToRequested -= onScrollToRequested;
                });

                LoadAsContent(annotatedScrollBar, cleanup);

                Log.Comment("Minimum 50, Maximum 500, offset 55, viewport 80 => default SmallChange 10.");
                RunOnUIThreadChecked(() => { scrollController.SetValues(50.0, 500.0, 55.0, 80.0); });
                InvokeRepeatButtonAndWait(annotatedScrollBar, c_incrementButtonName);

                Log.Comment("Offset 495 => Decrement clamps to Maximum.");
                RunOnUIThreadChecked(() => { scrollController.SetValues(50.0, 500.0, 495.0, 80.0); });
                InvokeRepeatButtonAndWait(annotatedScrollBar, c_decrementButtonName);

                Log.Comment("Offset 200 => unclamped Increment and Decrement.");
                RunOnUIThreadChecked(() => { scrollController.SetValues(50.0, 500.0, 200.0, 80.0); });
                InvokeRepeatButtonAndWait(annotatedScrollBar, c_incrementButtonName);
                InvokeRepeatButtonAndWait(annotatedScrollBar, c_decrementButtonName);

                Log.Comment("Explicit SmallChange 25 is used instead of the viewport-based default.");
                RunOnUIThreadChecked(() => { annotatedScrollBar.SmallChange = 25.0; });
                InvokeRepeatButtonAndWait(annotatedScrollBar, c_incrementButtonName);

                RunOnUIThreadChecked(() =>
                {
                    Verify.AreEqual(25.0, annotatedScrollBar.SmallChange, "Explicit SmallChange kept");
                    Verify.AreEqual(0, scrollByCount, "No ScrollByRequested while OS animations are enabled");
                    Verify.AreEqual(0, scrollToCount, "RepeatButtons never raise ScrollToRequested");

                    var expected = new[]
                    {
                        Tuple.Create(AnnotatedScrollBarScrollingEventKind.IncrementButton, 50.0),   // max(55 - 10, 50)
                        Tuple.Create(AnnotatedScrollBarScrollingEventKind.DecrementButton, 500.0),  // min(495 + 10, 500)
                        Tuple.Create(AnnotatedScrollBarScrollingEventKind.IncrementButton, 190.0),  // 200 - 10
                        Tuple.Create(AnnotatedScrollBarScrollingEventKind.DecrementButton, 210.0),  // 200 + 10
                        Tuple.Create(AnnotatedScrollBarScrollingEventKind.IncrementButton, 175.0),  // 200 - 25
                    };
                    if (scrollingEvents.Count != expected.Length || velocityRequests.Count != expected.Length)
                    {
                        Verify.Fail(string.Format(CultureInfo.InvariantCulture, "Expected {0} Scrolling and AddScrollVelocityRequested events, got {1} and {2}",
                            expected.Length, scrollingEvents.Count, velocityRequests.Count));
                        return;
                    }
                    for (int i = 0; i < expected.Length; i++)
                    {
                        Verify.AreEqual(expected[i].Item1, scrollingEvents[i].Item1, "Scrolling kind #" + i);
                        Verify.AreEqual(expected[i].Item2, scrollingEvents[i].Item2, "Scrolling offset #" + i);
                        Verify.IsTrue(velocityRequests[i].Item2.HasValue, "InertiaDecayRate provided #" + i);
                        if (velocityRequests[i].Item2.HasValue)
                        {
                            Verify.IsTrue(velocityRequests[i].Item2.Value > 0.0f && velocityRequests[i].Item2.Value < 1.0f,
                                "InertiaDecayRate in (0, 1) #" + i + ": " + velocityRequests[i].Item2.Value);
                            Verify.AreEqual(velocityRequests[0].Item2.Value, velocityRequests[i].Item2.Value, "Same InertiaDecayRate for every SmallChange #" + i);
                        }
                    }

                    // The velocity requests point up (negative) for the Increment button and down (positive) for the
                    // Decrement button. Requests whose reported offset was clamped are only checked for direction.
                    float v10 = velocityRequests[2].Item1;
                    Verify.IsTrue(v10 < 0.0f, "Increment requests a negative velocity: " + v10);
                    Verify.IsTrue(velocityRequests[0].Item1 < 0.0f, "Clamped Increment requests a negative velocity: " + velocityRequests[0].Item1);
                    Verify.IsTrue(velocityRequests[1].Item1 > 0.0f, "Clamped Decrement requests a positive velocity: " + velocityRequests[1].Item1);
                    Verify.AreEqual(-v10, velocityRequests[3].Item1, "Decrement requests the opposite velocity");
                    Verify.IsTrue(Math.Abs(velocityRequests[4].Item1 - 2.5f * v10) <= Math.Abs(v10) * 1e-4f,
                        "Velocity is proportional to SmallChange (25 vs 10): " + velocityRequests[4].Item1 + " vs " + v10);
                });
            });
        }

        [TestMethod]
        [TestProperty("Description", "With OS animations disabled (SPI_SETCLIENTAREAANIMATION), verifies the RepeatButtons raise ScrollByRequested with a non-animated, snap-point-ignoring SmallChange delta, and that pending/coalesced correlation ids defer SetValues offsets until NotifyRequestedScrollCompleted.")]
        public void VerifyRepeatButtonsRaiseScrollByRequestedWhenAnimationsDisabled()
        {
            RunWithClientAreaAnimation(false, () =>
            {
                using var cleanup = new UIThreadCleanup();
                AnnotatedScrollBar annotatedScrollBar = null;
                IScrollController scrollController = null;
                var scrollingOffsets = new List<double>();
                var scrollByRequests = new List<Tuple<double, ScrollingAnimationMode, ScrollingSnapPointsMode>>();
                int velocityCount = 0;
                int correlationIdToReturn = -1;
                AnnotatedScrollBarScrollingHandler onScrolling = (sender, args) =>
                {
                    scrollingOffsets.Add(args.ScrollOffset);
                };
                IScrollControllerScrollControllerScrollByRequestedHandler onScrollByRequested = (sender, args) =>
                {
                    scrollByRequests.Add(Tuple.Create(args.OffsetDelta, args.Options.AnimationMode, args.Options.SnapPointsMode));
                    args.CorrelationId = correlationIdToReturn;
                };
                IScrollControllerScrollControllerAddScrollVelocityRequestedHandler onAddScrollVelocityRequested = (sender, args) => { velocityCount++; };

                RunOnUIThreadChecked(() =>
                {
                    annotatedScrollBar = new AnnotatedScrollBar() { Height = c_annotatedScrollBarHeight };
                    scrollController = annotatedScrollBar.ScrollController;
                    annotatedScrollBar.Scrolling += onScrolling;
                    scrollController.ScrollByRequested += onScrollByRequested;
                    scrollController.AddScrollVelocityRequested += onAddScrollVelocityRequested;
                });
                cleanup.Add(() =>
                {
                    annotatedScrollBar.Scrolling -= onScrolling;
                    scrollController.ScrollByRequested -= onScrollByRequested;
                    scrollController.AddScrollVelocityRequested -= onAddScrollVelocityRequested;
                });

                LoadAsContent(annotatedScrollBar, cleanup);

                Log.Comment("Offset 200, viewport 80 => SmallChange 10. The consumer returns correlation id 7 (pending operation).");
                RunOnUIThreadChecked(() =>
                {
                    scrollController.SetValues(0.0, 1000.0, 200.0, 80.0);
                    correlationIdToReturn = 7;
                });
                InvokeRepeatButtonAndWait(annotatedScrollBar, c_incrementButtonName);

                // Completing correlation id 7 below is only valid once a request with that id was actually raised.
                int firstScrollByCount = -1;
                RunOnUIThreadChecked(() => { firstScrollByCount = scrollByRequests.Count; });
                if (firstScrollByCount != 1)
                {
                    Verify.Fail("The first Increment click raises exactly one ScrollByRequested, got " + firstScrollByCount);
                    return;
                }

                Log.Comment("SetValues while the operation is pending does not move the current value.");
                RunOnUIThreadChecked(() => { scrollController.SetValues(0.0, 1000.0, 500.0, 80.0); });
                Log.Comment("A second request coalesced into the same correlation id 7.");
                InvokeRepeatButtonAndWait(annotatedScrollBar, c_decrementButtonName);

                Log.Comment("Completing correlation id 7 applies the last SetValues offset (500). The next request is not tracked (-1).");
                RunOnUIThreadChecked(() =>
                {
                    scrollController.NotifyRequestedScrollCompleted(7);
                    correlationIdToReturn = -1;
                });
                InvokeRepeatButtonAndWait(annotatedScrollBar, c_incrementButtonName);

                Log.Comment("An untracked (-1) request leaves no pending operation: SetValues(300) is applied immediately.");
                RunOnUIThreadChecked(() => { scrollController.SetValues(0.0, 1000.0, 300.0, 80.0); });
                InvokeRepeatButtonAndWait(annotatedScrollBar, c_decrementButtonName);

                Log.Comment("Without a ScrollByRequested listener the button still raises Scrolling.");
                RunOnUIThreadChecked(() => { scrollController.ScrollByRequested -= onScrollByRequested; });
                InvokeRepeatButtonAndWait(annotatedScrollBar, c_decrementButtonName);

                RunOnUIThreadChecked(() =>
                {
                    Verify.AreEqual(0, velocityCount, "No AddScrollVelocityRequested while OS animations are disabled");
                    Verify.AreEqual(10.0, annotatedScrollBar.SmallChange, "SmallChange defaults to viewport / 8");

                    var expectedOffsets = new[] { 190.0, 210.0, 490.0, 310.0, 310.0 };
                    var expectedDeltas = new[] { -10.0, 10.0, -10.0, 10.0 };
                    if (scrollingOffsets.Count != expectedOffsets.Length || scrollByRequests.Count != expectedDeltas.Length)
                    {
                        Verify.Fail(string.Format(CultureInfo.InvariantCulture, "Expected {0} Scrolling and {1} ScrollByRequested events, got {2} and {3}",
                            expectedOffsets.Length, expectedDeltas.Length, scrollingOffsets.Count, scrollByRequests.Count));
                        return;
                    }
                    for (int i = 0; i < expectedOffsets.Length; i++)
                    {
                        Verify.AreEqual(expectedOffsets[i], scrollingOffsets[i], "Scrolling offset #" + i);
                    }
                    for (int i = 0; i < expectedDeltas.Length; i++)
                    {
                        Verify.AreEqual(expectedDeltas[i], scrollByRequests[i].Item1, "ScrollByRequested OffsetDelta #" + i);
                        Verify.AreEqual(ScrollingAnimationMode.Disabled, scrollByRequests[i].Item2, "ScrollByRequested AnimationMode #" + i);
                        Verify.AreEqual(ScrollingSnapPointsMode.Ignore, scrollByRequests[i].Item3, "ScrollByRequested SnapPointsMode #" + i);
                    }
                });
            });
        }

        [TestMethod]
        [TestProperty("Description", "With OS animations enabled, verifies AddScrollVelocityRequested correlation ids: a pending id defers SetValues offsets, a second request coalesced into the same id is tracked once so a single NotifyRequestedScrollCompleted applies the pending offset, and an untracked (-1) request leaves no pending operation.")]
        public void VerifyAddScrollVelocityRequestedCorrelationIdsDeferSetValues()
        {
            RunWithClientAreaAnimation(true, () =>
            {
                using var cleanup = new UIThreadCleanup();
                AnnotatedScrollBar annotatedScrollBar = null;
                IScrollController scrollController = null;
                var scrollingOffsets = new List<double>();
                var velocities = new List<float>();
                int scrollByCount = 0;
                int correlationIdToReturn = -1;
                AnnotatedScrollBarScrollingHandler onScrolling = (sender, args) =>
                {
                    scrollingOffsets.Add(args.ScrollOffset);
                };
                IScrollControllerScrollControllerAddScrollVelocityRequestedHandler onAddScrollVelocityRequested = (sender, args) =>
                {
                    velocities.Add(args.OffsetVelocity);
                    args.CorrelationId = correlationIdToReturn;
                };
                IScrollControllerScrollControllerScrollByRequestedHandler onScrollByRequested = (sender, args) => { scrollByCount++; };

                RunOnUIThreadChecked(() =>
                {
                    annotatedScrollBar = new AnnotatedScrollBar() { Height = c_annotatedScrollBarHeight };
                    scrollController = annotatedScrollBar.ScrollController;
                    annotatedScrollBar.Scrolling += onScrolling;
                    scrollController.AddScrollVelocityRequested += onAddScrollVelocityRequested;
                    scrollController.ScrollByRequested += onScrollByRequested;
                });
                cleanup.Add(() =>
                {
                    annotatedScrollBar.Scrolling -= onScrolling;
                    scrollController.AddScrollVelocityRequested -= onAddScrollVelocityRequested;
                    scrollController.ScrollByRequested -= onScrollByRequested;
                });

                LoadAsContent(annotatedScrollBar, cleanup);

                Log.Comment("Offset 200, viewport 80 => SmallChange 10. The consumer returns correlation id 7 (pending operation).");
                RunOnUIThreadChecked(() =>
                {
                    scrollController.SetValues(0.0, 1000.0, 200.0, 80.0);
                    correlationIdToReturn = 7;
                });
                InvokeRepeatButtonAndWait(annotatedScrollBar, c_incrementButtonName);

                // Completing correlation id 7 below is only valid once a request with that id was actually raised.
                int firstVelocityCount = -1;
                RunOnUIThreadChecked(() => { firstVelocityCount = velocities.Count; });
                if (firstVelocityCount != 1)
                {
                    Verify.Fail("The first Increment click raises exactly one AddScrollVelocityRequested, got " + firstVelocityCount);
                    return;
                }

                Log.Comment("SetValues while the operation is pending does not move the current value.");
                RunOnUIThreadChecked(() => { scrollController.SetValues(0.0, 1000.0, 500.0, 80.0); });
                Log.Comment("A second request coalesced into the same correlation id 7.");
                InvokeRepeatButtonAndWait(annotatedScrollBar, c_decrementButtonName);

                Log.Comment("Completing correlation id 7 once applies the last SetValues offset (500). The next request is not tracked (-1).");
                RunOnUIThreadChecked(() =>
                {
                    scrollController.NotifyRequestedScrollCompleted(7);
                    correlationIdToReturn = -1;
                });
                InvokeRepeatButtonAndWait(annotatedScrollBar, c_incrementButtonName);

                Log.Comment("An untracked (-1) request leaves no pending operation: SetValues(300) is applied immediately.");
                RunOnUIThreadChecked(() => { scrollController.SetValues(0.0, 1000.0, 300.0, 80.0); });
                InvokeRepeatButtonAndWait(annotatedScrollBar, c_decrementButtonName);

                RunOnUIThreadChecked(() =>
                {
                    Verify.AreEqual(0, scrollByCount, "No ScrollByRequested while OS animations are enabled");
                    var expectedOffsets = new[] { 190.0, 210.0, 490.0, 310.0 };
                    if (scrollingOffsets.Count != expectedOffsets.Length || velocities.Count != expectedOffsets.Length)
                    {
                        Verify.Fail(string.Format(CultureInfo.InvariantCulture, "Expected {0} Scrolling and AddScrollVelocityRequested events, got {1} and {2}",
                            expectedOffsets.Length, scrollingOffsets.Count, velocities.Count));
                        return;
                    }
                    for (int i = 0; i < expectedOffsets.Length; i++)
                    {
                        Verify.AreEqual(expectedOffsets[i], scrollingOffsets[i], "Scrolling offset #" + i);
                    }
                    Verify.IsTrue(velocities[0] < 0.0f && velocities[2] < 0.0f, "Increment clicks request negative velocities");
                    Verify.IsTrue(velocities[1] > 0.0f && velocities[3] > 0.0f, "Decrement clicks request positive velocities");
                });
            });
        }

        [TestMethod]
        [TestProperty("Description", "With OS animations enabled, verifies RepeatButton requests without a Scrolling handler, without an AddScrollVelocityRequested listener, and with a Scrolling handler that cancels the request.")]
        public void VerifyRepeatButtonsWithoutListenersOrWhenCanceledRaiseNoRequests()
        {
            RunWithClientAreaAnimation(true, () =>
            {
                using var cleanup = new UIThreadCleanup();
                AnnotatedScrollBar annotatedScrollBar = null;
                IScrollController scrollController = null;
                var scrollingOffsets = new List<double>();
                var velocities = new List<float>();
                bool cancelScrolling = false;
                AnnotatedScrollBarScrollingHandler onScrolling = (sender, args) =>
                {
                    Verify.IsFalse(args.Cancel, "Cancel is false by default");
                    scrollingOffsets.Add(args.ScrollOffset);
                    args.Cancel = cancelScrolling;
                };
                IScrollControllerScrollControllerAddScrollVelocityRequestedHandler onAddScrollVelocityRequested = (sender, args) =>
                {
                    velocities.Add(args.OffsetVelocity);
                };

                RunOnUIThreadChecked(() =>
                {
                    annotatedScrollBar = new AnnotatedScrollBar() { Height = c_annotatedScrollBarHeight };
                    scrollController = annotatedScrollBar.ScrollController;
                });
                cleanup.Add(() =>
                {
                    annotatedScrollBar.Scrolling -= onScrolling;
                    scrollController.AddScrollVelocityRequested -= onAddScrollVelocityRequested;
                });

                LoadAsContent(annotatedScrollBar, cleanup);

                RunOnUIThreadChecked(() => { scrollController.SetValues(0.0, 1000.0, 400.0, 80.0); });

                Log.Comment("No Scrolling handler: the velocity request is still raised.");
                RunOnUIThreadChecked(() => { scrollController.AddScrollVelocityRequested += onAddScrollVelocityRequested; });
                InvokeRepeatButtonAndWait(annotatedScrollBar, c_decrementButtonName);
                RunOnUIThreadChecked(() =>
                {
                    Verify.AreEqual(1, velocities.Count, "AddScrollVelocityRequested raised without a Scrolling handler");
                    if (velocities.Count == 1)
                    {
                        Verify.IsTrue(velocities[0] > 0.0f, "Decrement requests a positive velocity");
                    }
                });

                Log.Comment("Scrolling handler but no AddScrollVelocityRequested listener: Scrolling is raised, nothing else.");
                RunOnUIThreadChecked(() =>
                {
                    scrollController.AddScrollVelocityRequested -= onAddScrollVelocityRequested;
                    annotatedScrollBar.Scrolling += onScrolling;
                });
                InvokeRepeatButtonAndWait(annotatedScrollBar, c_incrementButtonName);
                RunOnUIThreadChecked(() =>
                {
                    Verify.AreEqual(1, velocities.Count, "Removed AddScrollVelocityRequested handler not invoked");
                    Verify.AreEqual(1, scrollingOffsets.Count, "Scrolling raised without request listeners");
                    if (scrollingOffsets.Count == 1)
                    {
                        Verify.AreEqual(390.0, scrollingOffsets[0], "Scrolling offset is Value (400) - SmallChange (10)");
                    }
                });

                Log.Comment("Scrolling canceled: no request is raised; the following uncanceled click raises it.");
                RunOnUIThreadChecked(() =>
                {
                    scrollController.AddScrollVelocityRequested += onAddScrollVelocityRequested;
                    cancelScrolling = true;
                });
                InvokeRepeatButtonAndWait(annotatedScrollBar, c_incrementButtonName);
                RunOnUIThreadChecked(() =>
                {
                    Verify.AreEqual(2, scrollingOffsets.Count, "Scrolling raised for the canceled click");
                    Verify.AreEqual(1, velocities.Count, "Canceled Scrolling suppresses AddScrollVelocityRequested");
                    cancelScrolling = false;
                });
                InvokeRepeatButtonAndWait(annotatedScrollBar, c_incrementButtonName);
                RunOnUIThreadChecked(() =>
                {
                    Verify.AreEqual(3, scrollingOffsets.Count, "Scrolling raised for the uncanceled click");
                    Verify.AreEqual(2, velocities.Count, "Uncanceled Scrolling raises AddScrollVelocityRequested");
                    if (velocities.Count == 2 && scrollingOffsets.Count == 3)
                    {
                        Verify.IsTrue(velocities[1] < 0.0f, "Increment requests a negative velocity");
                        Verify.AreEqual(-velocities[0], velocities[1], "Same magnitude as the earlier Decrement request");
                        Verify.AreEqual(390.0, scrollingOffsets[1], "Canceled click offset");
                        Verify.AreEqual(390.0, scrollingOffsets[2], "Canceled clicks do not change the current value");
                    }
                });
            });
        }

        [TestMethod]
        [TestProperty("Description", "Hosts AnnotatedScrollBar.ScrollController as a ScrollPresenter.VerticalScrollController, verifies RepeatButtons scroll the ScrollPresenter, that detaching (VerticalScrollController = null) stops RepeatButton clicks from scrolling it while the controller keeps its own PanningElementAncestor, and that re-attaching restores scrolling.")]
        public void VerifyDetachingFromScrollPresenterStopsScrollingUntilReattached()
        {
            using var cleanup = new UIThreadCleanup();
            AnnotatedScrollBar annotatedScrollBar = null;
            ScrollPresenter scrollPresenter = null;
            IScrollController scrollController = null;
            var scrollCompletedEvent = new AutoResetEvent(false);
            int scrollingCount = 0;
            ScrollPresenterScrollingScrollCompletedHandler onScrollCompleted = (sender, args) =>
            {
                Log.Comment("ScrollPresenter.ScrollCompleted: VerticalOffset=" + sender.VerticalOffset.ToString(CultureInfo.InvariantCulture));
                scrollCompletedEvent.Set();
            };
            AnnotatedScrollBarScrollingHandler onScrolling = (sender, args) => { scrollingCount++; };

            StackPanel root = null;
            RunOnUIThreadChecked(() =>
            {
                scrollPresenter = new ScrollPresenter()
                {
                    Width = c_scrollPresenterWidth,
                    Height = c_annotatedScrollBarHeight,
                    Content = new Rectangle()
                    {
                        Width = c_scrollPresenterWidth,
                        Height = c_scrollPresenterContentHeight,
                        Fill = new SolidColorBrush(Microsoft.UI.Colors.Orange),
                    },
                };
                annotatedScrollBar = new AnnotatedScrollBar() { Height = c_annotatedScrollBarHeight };
                scrollController = annotatedScrollBar.ScrollController;
                root = new StackPanel() { Orientation = Orientation.Horizontal };
                root.Children.Add(scrollPresenter);
                root.Children.Add(annotatedScrollBar);
                scrollPresenter.ScrollCompleted += onScrollCompleted;
                annotatedScrollBar.Scrolling += onScrolling;
            });
            cleanup.Add(() =>
            {
                scrollPresenter.ScrollCompleted -= onScrollCompleted;
                annotatedScrollBar.Scrolling -= onScrolling;
                scrollPresenter.VerticalScrollController = null;
            });

            LoadAsContent(root, cleanup);

            double smallChange = 0.0;
            RunOnUIThreadChecked(() =>
            {
                Log.Comment("Attaching the AnnotatedScrollBar as the ScrollPresenter's VerticalScrollController.");
                scrollPresenter.VerticalScrollController = scrollController;
            });
            IdleSynchronizer.Wait();

            RunOnUIThreadChecked(() =>
            {
                Verify.IsNotNull(scrollPresenter.VerticalScrollController, "VerticalScrollController attached");
                Verify.IsTrue(scrollController.CanScroll, "ScrollPresenter made the attached controller scrollable");
                Verify.AreEqual(0.0, scrollPresenter.VerticalOffset, "Initial offset");
            });

            double offsetAfterFirstScroll = InvokeRepeatButtonAndWaitForScroll(annotatedScrollBar, scrollPresenter, c_decrementButtonName, scrollCompletedEvent);
            RunOnUIThreadChecked(() =>
            {
                smallChange = annotatedScrollBar.SmallChange;
                Verify.AreEqual(scrollPresenter.ViewportHeight / 8.0, smallChange, "SmallChange defaults to the ScrollPresenter viewport / 8");
                Verify.IsTrue(offsetAfterFirstScroll >= smallChange * 0.75 && offsetAfterFirstScroll <= smallChange * 1.25,
                    "Decrement scrolls the ScrollPresenter by about one SmallChange: " + offsetAfterFirstScroll.ToString(CultureInfo.InvariantCulture));

                Log.Comment("Detaching the controller.");
                scrollPresenter.VerticalScrollController = null;
                Verify.IsNull(scrollPresenter.VerticalScrollController, "VerticalScrollController detached");
                Verify.IsTrue(ReferenceEquals(annotatedScrollBar.FindVisualChildByName(c_verticalGridName), scrollController.PanningInfo.PanningElementAncestor),
                    "Detaching keeps the controller's own PanningElementAncestor");
            });
            IdleSynchronizer.Wait();

            Log.Comment("A Decrement click on the detached controller raises Scrolling but no longer scrolls the ScrollPresenter.");
            RunOnUIThreadChecked(() => { scrollingCount = 0; });
            InvokeRepeatButtonAndWait(annotatedScrollBar, c_decrementButtonName);
            Verify.IsFalse(scrollCompletedEvent.WaitOne(c_noEventWaitDurationInMs), "No ScrollPresenter scroll for a detached controller");
            IdleSynchronizer.Wait();
            RunOnUIThreadChecked(() =>
            {
                Verify.AreEqual(1, scrollingCount, "Scrolling raised by the detached controller");
                Verify.AreEqual(offsetAfterFirstScroll, scrollPresenter.VerticalOffset, "ScrollPresenter offset unchanged after detaching");

                Log.Comment("Re-attaching the controller.");
                scrollPresenter.VerticalScrollController = scrollController;
            });
            IdleSynchronizer.Wait();

            double offsetAfterReattach = InvokeRepeatButtonAndWaitForScroll(annotatedScrollBar, scrollPresenter, c_decrementButtonName, scrollCompletedEvent);
            RunOnUIThreadChecked(() =>
            {
                Verify.IsNotNull(scrollPresenter.VerticalScrollController, "VerticalScrollController re-attached");
                double delta = offsetAfterReattach - offsetAfterFirstScroll;
                Verify.IsTrue(delta >= smallChange * 0.75 && delta <= smallChange * 1.25,
                    "Re-attached Decrement scrolls by about one SmallChange: " + delta.ToString(CultureInfo.InvariantCulture));
            });
        }

        [TestMethod]
        [TestProperty("Description", "Applies a template without PART_VerticalThumb and with its own PART_VerticalGrid/PART_LabelsGrid to an AnnotatedScrollBar that had the default template (swapped while out of the tree), and verifies IScrollControllerPanningInfo.Changed is raised once with the new PanningElementAncestor and that labels use the new labels grid.")]
        public void VerifyRetemplatingRaisesPanningInfoChanged()
        {
            using var cleanup = new UIThreadCleanup();
            AnnotatedScrollBar annotatedScrollBar = null;
            IScrollControllerPanningInfo panningInfo = null;
            UIElement defaultVerticalGrid = null;
            var changedAncestors = new List<UIElement>();
            bool changedSenderMatched = true;
            IScrollControllerPanningInfoObjectHandler onChanged = (sender, args) =>
            {
                changedSenderMatched &= sender != null && args == null;
                changedAncestors.Add(sender.PanningElementAncestor);
            };

            RunOnUIThreadChecked(() =>
            {
                annotatedScrollBar = new AnnotatedScrollBar() { Height = c_annotatedScrollBarHeight };
                panningInfo = annotatedScrollBar.ScrollController.PanningInfo;
            });

            LoadAsContent(annotatedScrollBar, cleanup);

            RunOnUIThreadChecked(() =>
            {
                defaultVerticalGrid = annotatedScrollBar.FindVisualChildByName(c_verticalGridName);
                Verify.IsNotNull(defaultVerticalGrid, "Default template's PART_VerticalGrid");
                Verify.IsTrue(ReferenceEquals(defaultVerticalGrid, panningInfo.PanningElementAncestor), "Default PanningElementAncestor");
                Verify.IsNotNull(annotatedScrollBar.FindVisualChildByName("PART_VerticalThumb"), "Default template has a thumb");

                panningInfo.Changed += onChanged;

                Log.Comment("Removing the control from the tree and replacing its template while it is not loaded.");
                Content = null;
                annotatedScrollBar.Template = (ControlTemplate)XamlReader.Load(
                    @"<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                                       xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                                       xmlns:controls='using:Microsoft.UI.Xaml.Controls'
                                       TargetType='controls:AnnotatedScrollBar'>
                        <Grid x:Name='PART_VerticalGrid' Background='Transparent'>
                            <Grid x:Name='PART_LabelsGrid' MinWidth='40'/>
                        </Grid>
                      </ControlTemplate>");
            });
            cleanup.Add(() => { panningInfo.Changed -= onChanged; });

            LoadAsContent(annotatedScrollBar, cleanup);

            RunOnUIThreadChecked(() =>
            {
                var newVerticalGrid = annotatedScrollBar.FindVisualChildByName(c_verticalGridName);
                Verify.IsNotNull(newVerticalGrid, "Custom template's PART_VerticalGrid");
                Verify.IsFalse(ReferenceEquals(defaultVerticalGrid, newVerticalGrid), "A new PART_VerticalGrid instance");
                Verify.IsNull(annotatedScrollBar.FindVisualChildByName("PART_VerticalThumb"), "Custom template has no thumb");
                Verify.IsTrue(ReferenceEquals(newVerticalGrid, panningInfo.PanningElementAncestor), "PanningElementAncestor follows the new template");
                Verify.AreEqual(1, changedAncestors.Count, "PanningInfo.Changed raised once for the new ancestor");
                if (changedAncestors.Count == 1)
                {
                    Verify.IsTrue(ReferenceEquals(newVerticalGrid, changedAncestors[0]), "Changed raised after the ancestor was updated");
                }
                Verify.IsTrue(changedSenderMatched, "Changed sender is the PanningInfo and args are null");

                Log.Comment("Labels added after re-templating are laid out in the new PART_LabelsGrid.");
                annotatedScrollBar.Labels.Add(new AnnotatedScrollBarLabel("Label", 0.0));
            });

            WaitForLabelContainers(annotatedScrollBar, 1);

            RunOnUIThreadChecked(() =>
            {
                var labelsGrid = annotatedScrollBar.FindVisualChildByName(c_labelsGridName) as Panel;
                if (labelsGrid == null || labelsGrid.Children.Count != 1)
                {
                    Verify.Fail("Expected one label container in the custom PART_LabelsGrid");
                    return;
                }
                var labelPresenter = labelsGrid.Children[0] as ContentPresenter;
                Verify.IsNotNull(labelPresenter, "Label container is a ContentPresenter");
                Verify.AreEqual("Label", (labelPresenter?.Content as AnnotatedScrollBarLabel)?.Content as string, "Label container content");
                Verify.AreEqual(1, changedAncestors.Count, "Labels do not raise PanningInfo.Changed");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a DataTemplateSelector LabelTemplate is applied to every label container, and that labels whose position falls outside the labels area (negative or beyond-range ScrollOffset) are collapsed while in-range labels stay visible.")]
        public void VerifyLabelTemplateSelectorAndOutOfBoundsLabels()
        {
            using var cleanup = new UIThreadCleanup();
            AnnotatedScrollBar annotatedScrollBar = null;
            CoverageLabelTemplateSelector selector = null;
            AnnotatedScrollBarLabel[] labels = null;

            RunOnUIThreadChecked(() =>
            {
                annotatedScrollBar = new AnnotatedScrollBar() { Height = c_annotatedScrollBarHeight };
                selector = new CoverageLabelTemplateSelector();
            });

            LoadAsContent(annotatedScrollBar, cleanup);

            RunOnUIThreadChecked(() =>
            {
                annotatedScrollBar.ScrollController.SetValues(0.0, 1000.0, 0.0, 100.0);
            });
            IdleSynchronizer.Wait();

            RunOnUIThreadChecked(() =>
            {
                annotatedScrollBar.LabelTemplate = selector;
                labels = new[]
                {
                    new AnnotatedScrollBarLabel("Top", 0.0),
                    new AnnotatedScrollBarLabel("Negative", -50.0),
                    new AnnotatedScrollBarLabel("Middle", 500.0),
                    new AnnotatedScrollBarLabel("BeyondEnd", 1000000.0),
                };
                foreach (var label in labels)
                {
                    annotatedScrollBar.Labels.Add(label);
                }
            });

            WaitForLabelContainers(annotatedScrollBar, labels.Length);

            RunOnUIThreadChecked(() =>
            {
                var labelsGrid = annotatedScrollBar.FindVisualChildByName(c_labelsGridName) as Panel;
                if (labelsGrid == null || labelsGrid.Children.Count != labels.Length)
                {
                    Verify.Fail("Expected one label container per label");
                    return;
                }

                var expectedVisibility = new[] { Visibility.Visible, Visibility.Collapsed, Visibility.Visible, Visibility.Collapsed };
                for (int i = 0; i < labels.Length; i++)
                {
                    var labelPresenter = labelsGrid.Children[i] as ContentPresenter;
                    if (labelPresenter == null)
                    {
                        Verify.Fail("Label container #" + i + " is not a ContentPresenter");
                        continue;
                    }
                    Verify.IsTrue(ReferenceEquals(labels[i], labelPresenter.Content), "Label container #" + i + " hosts its label in order");
                    Verify.IsTrue(ReferenceEquals(selector, labelPresenter.ContentTemplateSelector), "Label container #" + i + " uses the LabelTemplate selector");
                    Verify.IsNull(labelPresenter.ContentTemplate, "Label container #" + i + " has no DataTemplate");
                    Verify.AreEqual(expectedVisibility[i], labelPresenter.Visibility, "Visibility of label '" + labels[i].Content + "'");
                }

                var top = (FrameworkElement)labelsGrid.Children[0];
                var middle = (FrameworkElement)labelsGrid.Children[2];
                Verify.IsTrue(middle.Margin.Top > top.Margin.Top, "A larger ScrollOffset positions the label lower");
                Verify.IsTrue(middle.Margin.Top + middle.ActualHeight <= labelsGrid.ActualHeight, "The visible middle label is inside the labels area");

                Verify.IsTrue(selector.SelectedItems.Contains(labels[0]) && selector.SelectedItems.Contains(labels[2]),
                    "The selector chose the templates of the visible labels (" + selector.SelectedItems.Count + " calls)");
                foreach (var item in selector.SelectedItems)
                {
                    Verify.IsTrue(Array.IndexOf(labels, item) >= 0, "The selector is only asked about AnnotatedScrollBarLabel items");
                }
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that replacing the Labels collection of a templated AnnotatedScrollBar synchronously removes the old label containers and lays out containers for the new labels, including an empty replacement.")]
        public void VerifyReplacingLabelsRebuildsLabelContainers()
        {
            using var cleanup = new UIThreadCleanup();
            AnnotatedScrollBar annotatedScrollBar = null;
            List<AnnotatedScrollBarLabel> newLabels = null;

            RunOnUIThreadChecked(() =>
            {
                annotatedScrollBar = new AnnotatedScrollBar() { Height = c_annotatedScrollBarHeight };
            });

            LoadAsContent(annotatedScrollBar, cleanup);

            RunOnUIThreadChecked(() =>
            {
                annotatedScrollBar.ScrollController.SetValues(0.0, 1000.0, 0.0, 100.0);
                annotatedScrollBar.Labels.Add(new AnnotatedScrollBarLabel("Old0", 0.0));
                annotatedScrollBar.Labels.Add(new AnnotatedScrollBarLabel("Old1", 600.0));
            });

            WaitForLabelContainers(annotatedScrollBar, 2);

            RunOnUIThreadChecked(() =>
            {
                newLabels = new List<AnnotatedScrollBarLabel>()
                {
                    new AnnotatedScrollBarLabel("New0", 0.0),
                    new AnnotatedScrollBarLabel("New1", 300.0),
                    new AnnotatedScrollBarLabel("New2", 700.0),
                };

                Log.Comment("Replacing the Labels collection.");
                annotatedScrollBar.Labels = newLabels;

                var labelsGrid = annotatedScrollBar.FindVisualChildByName(c_labelsGridName) as Panel;
                Verify.IsNotNull(labelsGrid, "PART_LabelsGrid");
                Verify.AreEqual(0, labelsGrid?.Children.Count ?? -1, "Old label containers are removed as soon as Labels is replaced");
                Verify.AreEqual(3, annotatedScrollBar.Labels.Count, "Labels reports the new collection");
            });

            WaitForLabelContainers(annotatedScrollBar, 3);

            RunOnUIThreadChecked(() =>
            {
                var labelsGrid = annotatedScrollBar.FindVisualChildByName(c_labelsGridName) as Panel;
                if (labelsGrid == null || labelsGrid.Children.Count != 3)
                {
                    Verify.Fail("Expected three label containers for the new labels");
                    return;
                }
                var expectedContents = new[] { "New0", "New1", "New2" };
                for (int i = 0; i < 3; i++)
                {
                    var labelPresenter = labelsGrid.Children[i] as ContentPresenter;
                    Verify.AreEqual(expectedContents[i], (labelPresenter?.Content as AnnotatedScrollBarLabel)?.Content as string, "New label container #" + i);
                }

                Log.Comment("Replacing the Labels collection with an empty one.");
                annotatedScrollBar.Labels = new List<AnnotatedScrollBarLabel>();
                Verify.AreEqual(0, annotatedScrollBar.Labels.Count, "Labels reports the empty collection");
                Verify.AreEqual(0, labelsGrid.Children.Count, "Label containers removed for an empty replacement");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Opens the detail-label ToolTip of an AnnotatedScrollBar that has a DetailLabelRequested handler and verifies the Opened handling keeps it open.")]
        public void VerifyDetailLabelToolTipOpenedWithDetailLabelRequestedHandler()
        {
            using var cleanup = new UIThreadCleanup();
            AnnotatedScrollBar annotatedScrollBar = null;
            ToolTip detailLabelToolTip = null;
            var openedEvent = new AutoResetEvent(false);
            var closedEvent = new AutoResetEvent(false);
            int detailLabelRequestedCount = 0;
            AnnotatedScrollBarDetailLabelRequestedHandler onDetailLabelRequested = (sender, args) =>
            {
                detailLabelRequestedCount++;
                args.Content = "Detail";
            };
            RoutedEventHandler onOpened = (sender, args) => { openedEvent.Set(); };
            RoutedEventHandler onClosed = (sender, args) => { closedEvent.Set(); };

            RunOnUIThreadChecked(() =>
            {
                annotatedScrollBar = new AnnotatedScrollBar() { Height = c_annotatedScrollBarHeight };
                annotatedScrollBar.DetailLabelRequested += onDetailLabelRequested;
            });
            cleanup.Add(() => { annotatedScrollBar.DetailLabelRequested -= onDetailLabelRequested; });

            LoadAsContent(annotatedScrollBar, cleanup);

            RunOnUIThreadChecked(() =>
            {
                var toolTipRail = annotatedScrollBar.FindVisualChildByName(c_toolTipRailName);
                Verify.IsNotNull(toolTipRail, "PART_ToolTipRail");
                detailLabelToolTip = toolTipRail == null ? null : ToolTipService.GetToolTip(toolTipRail) as ToolTip;
                if (detailLabelToolTip == null)
                {
                    Verify.Fail("PART_ToolTipRail has the detail label ToolTip");
                    return;
                }
                Verify.IsFalse(detailLabelToolTip.IsOpen, "Detail label ToolTip initially closed");
                detailLabelToolTip.Opened += onOpened;
                detailLabelToolTip.Closed += onClosed;

                Log.Comment("Opening the detail label ToolTip.");
                detailLabelToolTip.IsOpen = true;
            });
            cleanup.Add(() =>
            {
                if (detailLabelToolTip != null)
                {
                    detailLabelToolTip.Opened -= onOpened;
                    detailLabelToolTip.Closed -= onClosed;
                    detailLabelToolTip.IsOpen = false;
                }
            });

            Verify.IsTrue(openedEvent.WaitOne(c_maxWaitDurationInMs), "ToolTip.Opened raised");
            IdleSynchronizer.Wait();

            RunOnUIThreadChecked(() =>
            {
                Verify.IsTrue(detailLabelToolTip.IsOpen, "The ToolTip stays open when a DetailLabelRequested handler is attached");
                Verify.AreEqual(0, detailLabelRequestedCount, "Opening the ToolTip without pointer input does not request a detail label");
                Verify.IsFalse(closedEvent.WaitOne(0), "ToolTip not closed by the Opened handling");

                detailLabelToolTip.IsOpen = false;
            });

            Verify.IsTrue(closedEvent.WaitOne(c_maxWaitDurationInMs), "ToolTip.Closed raised after IsOpen = false");
        }

        // Selects a TextBlock template for AnnotatedScrollBarLabel items and records the items it was asked about.
        private sealed partial class CoverageLabelTemplateSelector : DataTemplateSelector
        {
            private readonly DataTemplate m_template = (DataTemplate)XamlReader.Load(
                @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                    <TextBlock Text='{Binding Content}' Foreground='Red'/>
                  </DataTemplate>");

            public List<object> SelectedItems { get; } = new List<object>();

            protected override DataTemplate SelectTemplateCore(object item)
            {
                SelectedItems.Add(item);
                return m_template;
            }

            protected override DataTemplate SelectTemplateCore(object item, DependencyObject container)
            {
                SelectedItems.Add(item);
                return m_template;
            }
        }

        private void LoadAsContent(FrameworkElement element, UIThreadCleanup cleanup)
        {
            var loadedEvent = new ManualResetEvent(false);
            RoutedEventHandler onLoaded = (sender, args) => { loadedEvent.Set(); };

            RunOnUIThreadChecked(() =>
            {
                element.Loaded += onLoaded;
                Content = element;
            });
            cleanup.Add(() =>
            {
                element.Loaded -= onLoaded;
                Content = null;
            });

            Verify.IsTrue(loadedEvent.WaitOne(c_maxWaitDurationInMs), "Element loaded");
            RunOnUIThreadChecked(() => { element.Loaded -= onLoaded; });
            IdleSynchronizer.Wait();
        }

        private static void InvokeRepeatButtonAndWait(AnnotatedScrollBar annotatedScrollBar, string repeatButtonName)
        {
            RunOnUIThreadChecked(() =>
            {
                var repeatButton = annotatedScrollBar.FindVisualChildByName(repeatButtonName) as RepeatButton;
                if (repeatButton == null)
                {
                    Verify.Fail(repeatButtonName + " not found");
                    return;
                }
                var invokeProvider = FrameworkElementAutomationPeer.CreatePeerForElement(repeatButton)?.GetPattern(PatternInterface.Invoke) as IInvokeProvider;
                if (invokeProvider == null)
                {
                    Verify.Fail(repeatButtonName + " has no Invoke pattern");
                    return;
                }
                Log.Comment("Invoking " + repeatButtonName);
                invokeProvider.Invoke();
            });
            IdleSynchronizer.Wait();
        }

        private static double InvokeRepeatButtonAndWaitForScroll(AnnotatedScrollBar annotatedScrollBar, ScrollPresenter scrollPresenter, string repeatButtonName, AutoResetEvent scrollCompletedEvent)
        {
            scrollCompletedEvent.Reset();
            InvokeRepeatButtonAndWait(annotatedScrollBar, repeatButtonName);
            Verify.IsTrue(scrollCompletedEvent.WaitOne(c_maxScrollWaitDurationInMs), "ScrollPresenter.ScrollCompleted raised for the controller request");
            IdleSynchronizer.Wait();

            double offset = 0.0;
            RunOnUIThreadChecked(() => { offset = scrollPresenter.VerticalOffset; });
            Log.Comment("ScrollPresenter.VerticalOffset=" + offset.ToString(CultureInfo.InvariantCulture));
            return offset;
        }

        // Waits (bounded) until PART_LabelsGrid hosts the expected number of label containers. Label containers are created
        // by a debounced action after Labels/template changes; LayoutUpdated is raised after that action modifies the grid.
        private static void WaitForLabelContainers(AnnotatedScrollBar annotatedScrollBar, int expectedCount)
        {
            var conditionMetEvent = new ManualResetEvent(false);
            Panel labelsGrid = null;
            EventHandler<object> onLayoutUpdated = (sender, args) =>
            {
                if (labelsGrid.Children.Count == expectedCount)
                {
                    conditionMetEvent.Set();
                }
            };

            RunOnUIThreadChecked(() =>
            {
                labelsGrid = annotatedScrollBar.FindVisualChildByName(c_labelsGridName) as Panel;
                if (labelsGrid == null)
                {
                    Verify.Fail("PART_LabelsGrid not found");
                    conditionMetEvent.Set();
                    return;
                }
                labelsGrid.LayoutUpdated += onLayoutUpdated;
                if (labelsGrid.Children.Count == expectedCount)
                {
                    conditionMetEvent.Set();
                }
            });

            bool conditionMet = conditionMetEvent.WaitOne(c_maxWaitDurationInMs);
            RunOnUIThreadChecked(() =>
            {
                if (labelsGrid != null)
                {
                    labelsGrid.LayoutUpdated -= onLayoutUpdated;
                }
            });
            Verify.IsTrue(conditionMet, "PART_LabelsGrid hosts " + expectedCount + " label container(s)");
            IdleSynchronizer.Wait();
        }

        private static void VerifyThrowsArgumentException(Action action, string description)
        {
            try
            {
                action();
                Verify.Fail("Expected ArgumentException for " + description);
            }
            catch (ArgumentException e)
            {
                Log.Comment("Expected ArgumentException for " + description + ": " + e.Message);
            }
            catch (Exception e)
            {
                Verify.Fail("Expected ArgumentException for " + description + ", got " + e.GetType().Name + ": " + e.Message);
            }
        }

        // Runs the action with OS client-area animations (UISettings.AnimationsEnabled) forced to the requested value and
        // restores the original setting afterwards.
        private static void RunWithClientAreaAnimation(bool enabled, Action action)
        {
            bool original = AnnotatedScrollBarCoverageAnimationSettings.GetClientAreaAnimation();
            Log.Comment($"Original SPI_GETCLIENTAREAANIMATION: {original}; required: {enabled}");

            try
            {
                if (original != enabled)
                {
                    AnnotatedScrollBarCoverageAnimationSettings.SetClientAreaAnimation(enabled, original);
                }
                Verify.AreEqual(enabled, AnnotatedScrollBarCoverageAnimationSettings.GetClientAreaAnimation(), "SPI_GETCLIENTAREAANIMATION reports the required value");

                bool uiSettingsAnimationsEnabled = !enabled;
                RunOnUIThreadChecked(() => { uiSettingsAnimationsEnabled = new UISettings().AnimationsEnabled; });
                if (uiSettingsAnimationsEnabled != enabled)
                {
                    Verify.Fail($"UISettings.AnimationsEnabled is {uiSettingsAnimationsEnabled} although {enabled} is required; the AnnotatedScrollBar route under test cannot be selected.");
                    return;
                }

                action();
            }
            finally
            {
                AnnotatedScrollBarCoverageAnimationSettings.RestoreClientAreaAnimationIfNeeded();
                Verify.AreEqual(original, AnnotatedScrollBarCoverageAnimationSettings.GetClientAreaAnimation(), "OS animations setting restored");
            }
        }

        // Runs a test step on the UI thread. An unexpected exception (for example dereferencing a missing element after a
        // non-throwing Verify failure) is reported as a test failure instead of escaping the UI thread and terminating
        // the test host.
        private static void RunOnUIThreadChecked(Action action)
        {
            RunOnUIThread.Execute(() =>
            {
                try
                {
                    action();
                }
                catch (Exception e)
                {
                    // Also log the exception as a comment: a Verify.Fail message is not always shown in the TAEF console log.
                    Log.Comment("Unexpected exception on the UI thread: " + e);
                    Verify.Fail("Unexpected exception on the UI thread: " + e);
                }
            });
        }

        // Runs the registered UI-thread cleanup actions (event handler removals, Content reset) in reverse order when
        // disposed, including when a verification failed and the test method is unwinding.
        private sealed class UIThreadCleanup : IDisposable
        {
            private readonly List<Action> m_actions = new List<Action>();

            public void Add(Action action)
            {
                m_actions.Add(action);
            }

            public void Dispose()
            {
                RunOnUIThread.Execute(() =>
                {
                    for (int i = m_actions.Count - 1; i >= 0; i--)
                    {
                        try
                        {
                            m_actions[i]();
                        }
                        catch (Exception e)
                        {
                            Log.Warning("UI-thread cleanup action failed: " + e.Message);
                        }
                    }
                    m_actions.Clear();
                });
                IdleSynchronizer.Wait();
            }
        }
    }

    // Turns the per-session "Show animations in Windows" setting (SPI_SETCLIENTAREAANIMATION) on or off and restores it.
    // AnnotatedScrollBar reads it through SharedHelpers::IsAnimationsEnabled (UISettings.AnimationsEnabled,
    // controls\dev\DllHost\SharedHelpers.cpp), which has no test hook: the RepeatButtons raise AddScrollVelocityRequested
    // when animations are on and ScrollByRequested when they are off. Before changing the setting, the original value is
    // persisted in a recovery marker; ClassInitialize restores it after an interrupted run. The saved value and the marker
    // are cleared only after a successful restore.
    internal static class AnnotatedScrollBarCoverageAnimationSettings
    {
        private const uint SPI_GETCLIENTAREAANIMATION = 0x1042;
        private const uint SPI_SETCLIENTAREAANIMATION = 0x1043;
        private const uint SPIF_SENDCHANGE = 0x0002;

        private static readonly string s_recoveryMarkerPath =
            global::System.IO.Path.Combine(global::System.IO.Path.GetTempPath(), "MUXControls.AnnotatedScrollBarCoverage.ClientAreaAnimation.original.txt");

        private static bool? s_clientAreaAnimationToRestore = null;

        public static bool GetClientAreaAnimation()
        {
            int value = 0;
            if (!SystemParametersInfoGet(SPI_GETCLIENTAREAANIMATION, 0, ref value, 0))
            {
                Verify.Fail($"SystemParametersInfo(SPI_GETCLIENTAREAANIMATION) failed: {Marshal.GetLastWin32Error()}");
            }
            return value != 0;
        }

        public static void SetClientAreaAnimation(bool enabled, bool originalClientAreaAnimation)
        {
            if (!s_clientAreaAnimationToRestore.HasValue)
            {
                Log.Comment($"Writing recovery marker {s_recoveryMarkerPath} before changing OS animations.");
                global::System.IO.File.WriteAllText(s_recoveryMarkerPath, originalClientAreaAnimation ? "1" : "0");
                s_clientAreaAnimationToRestore = originalClientAreaAnimation;
            }

            Log.Comment($"SystemParametersInfo(SPI_SETCLIENTAREAANIMATION, {enabled})");
            if (!SystemParametersInfoSet(SPI_SETCLIENTAREAANIMATION, 0, new IntPtr(enabled ? 1 : 0), SPIF_SENDCHANGE))
            {
                Verify.Fail($"SystemParametersInfo(SPI_SETCLIENTAREAANIMATION) failed: {Marshal.GetLastWin32Error()}");
            }
        }

        public static void RestoreClientAreaAnimationIfNeeded()
        {
            if (s_clientAreaAnimationToRestore.HasValue)
            {
                bool original = s_clientAreaAnimationToRestore.Value;
                Log.Comment($"Restoring SPI_SETCLIENTAREAANIMATION to {original}");
                if (TryRestoreClientAreaAnimation(original))
                {
                    s_clientAreaAnimationToRestore = null;
                    DeleteRecoveryMarker();
                }
            }
            else
            {
                RestoreClientAreaAnimationFromRecoveryMarker();
            }
        }

        public static void RestoreClientAreaAnimationFromRecoveryMarker()
        {
            try
            {
                if (global::System.IO.File.Exists(s_recoveryMarkerPath))
                {
                    bool original = global::System.IO.File.ReadAllText(s_recoveryMarkerPath).Trim() != "0";
                    Log.Warning($"Found OS animations recovery marker from an interrupted run; restoring SPI_SETCLIENTAREAANIMATION to {original}.");
                    if (TryRestoreClientAreaAnimation(original))
                    {
                        DeleteRecoveryMarker();
                    }
                }
            }
            catch (Exception e)
            {
                Log.Warning("Could not process the OS animations recovery marker: " + e.Message);
            }
        }

        private static bool TryRestoreClientAreaAnimation(bool original)
        {
            if (SystemParametersInfoSet(SPI_SETCLIENTAREAANIMATION, 0, new IntPtr(original ? 1 : 0), SPIF_SENDCHANGE))
            {
                return true;
            }

            Log.Warning($"SystemParametersInfo(SPI_SETCLIENTAREAANIMATION, {original}) failed with {Marshal.GetLastWin32Error()}; keeping the recovery marker for a later retry.");
            return false;
        }

        private static void DeleteRecoveryMarker()
        {
            try
            {
                global::System.IO.File.Delete(s_recoveryMarkerPath);
            }
            catch (Exception e)
            {
                Log.Warning("Could not delete the OS animations recovery marker: " + e.Message);
            }
        }

        [DllImport("user32.dll", EntryPoint = "SystemParametersInfoW", SetLastError = true)]
        private static extern bool SystemParametersInfoGet(uint uiAction, uint uiParam, ref int pvParam, uint fWinIni);

        [DllImport("user32.dll", EntryPoint = "SystemParametersInfoW", SetLastError = true)]
        private static extern bool SystemParametersInfoSet(uint uiAction, uint uiParam, IntPtr pvParam, uint fWinIni);
    }
}
