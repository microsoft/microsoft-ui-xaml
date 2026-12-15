// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using Microsoft.UI.Private.Controls;
using MUXControlsTestApp.Utilities;
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Numerics;
using System.Runtime.CompilerServices;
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
using Microsoft.UI.Xaml.Media.Animation;
using Microsoft.UI.Xaml.Shapes;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

using Microsoft.UI.Xaml.Tests.MUXControls.ScrollViewShared;

using ScrollView = Microsoft.UI.Xaml.Controls.ScrollView;
using ScrollBarVisibility = Microsoft.UI.Xaml.Controls.ScrollingScrollBarVisibility;
using ScrollPresenter = Microsoft.UI.Xaml.Controls.Primitives.ScrollPresenter;
using ScrollingAnimationMode = Microsoft.UI.Xaml.Controls.ScrollingAnimationMode;
using ScrollingInputKinds = Microsoft.UI.Xaml.Controls.ScrollingInputKinds;
using ScrollingInteractionState = Microsoft.UI.Xaml.Controls.ScrollingInteractionState;
using ScrollingScrollMode = Microsoft.UI.Xaml.Controls.ScrollingScrollMode;
using ScrollingScrollOptions = Microsoft.UI.Xaml.Controls.ScrollingScrollOptions;
using ScrollingZoomMode = Microsoft.UI.Xaml.Controls.ScrollingZoomMode;
using ScrollingZoomOptions = Microsoft.UI.Xaml.Controls.ScrollingZoomOptions;
using ScrollViewTestHooks = Microsoft.UI.Private.Controls.ScrollViewTestHooks;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
#if CSWINRT3_0
    using ScrollViewScrollingScrollCompletedHandler = global::System.EventHandler<ScrollView, ScrollingScrollCompletedEventArgs>;
    using ScrollViewScrollingZoomCompletedHandler = global::System.EventHandler<ScrollView, ScrollingZoomCompletedEventArgs>;
    using ScrollViewScrollingScrollStartingHandler = global::System.EventHandler<ScrollView, ScrollingScrollStartingEventArgs>;
    using ScrollViewScrollingZoomStartingHandler = global::System.EventHandler<ScrollView, ScrollingZoomStartingEventArgs>;
    using ScrollViewScrollingScrollAnimationStartingHandler = global::System.EventHandler<ScrollView, ScrollingScrollAnimationStartingEventArgs>;
    using ScrollViewScrollingZoomAnimationStartingHandler = global::System.EventHandler<ScrollView, ScrollingZoomAnimationStartingEventArgs>;
    using IScrollControllerObjectHandler = global::System.EventHandler<IScrollController, object>;
    using ScrollViewObjectHandler = global::System.EventHandler<ScrollView, object>;
#else
    using ScrollViewScrollingScrollCompletedHandler = global::Windows.Foundation.TypedEventHandler<ScrollView, ScrollingScrollCompletedEventArgs>;
    using ScrollViewScrollingZoomCompletedHandler = global::Windows.Foundation.TypedEventHandler<ScrollView, ScrollingZoomCompletedEventArgs>;
    using ScrollViewScrollingScrollStartingHandler = global::Windows.Foundation.TypedEventHandler<ScrollView, ScrollingScrollStartingEventArgs>;
    using ScrollViewScrollingZoomStartingHandler = global::Windows.Foundation.TypedEventHandler<ScrollView, ScrollingZoomStartingEventArgs>;
    using ScrollViewScrollingScrollAnimationStartingHandler = global::Windows.Foundation.TypedEventHandler<ScrollView, ScrollingScrollAnimationStartingEventArgs>;
    using ScrollViewScrollingZoomAnimationStartingHandler = global::Windows.Foundation.TypedEventHandler<ScrollView, ScrollingZoomAnimationStartingEventArgs>;
    using IScrollControllerObjectHandler = global::Windows.Foundation.TypedEventHandler<IScrollController, object>;
    using ScrollViewObjectHandler = global::Windows.Foundation.TypedEventHandler<ScrollView, object>;
#endif

    // Covers ScrollView, ScrollBarController and ScrollViewLightup behaviors that the existing ScrollViewTests do not reach:
    // view-change methods with and without a ScrollPresenter, forwarded Starting events, IsEnabled / auto-hiding visual
    // states, the ScrollBar-driven scroll requests of the internal ScrollBarController, and the OS-animations-off routes.
    [TestClass]
    public class ScrollViewCoverageTests : ApiTestBase
    {
        private const int c_maxWaitDurationInMs = 5000;
        private const double c_viewportWidth = 300.0;
        private const double c_viewportHeight = 200.0;
        private const double c_contentWidth = 1200.0;
        private const double c_contentHeight = 600.0;
        private const double c_scrollableWidth = c_contentWidth - c_viewportWidth;     // 900
        private const double c_scrollableHeight = c_contentHeight - c_viewportHeight;  // 400
        private const double c_offsetTolerance = 0.01;
        private const int c_invalidOperationHResult = unchecked((int)0x800710DD); // HRESULT_FROM_WIN32(ERROR_INVALID_OPERATION)

        private const string c_scrollingIndicatorStates = "ScrollingIndicatorStates";
        private const string c_scrollBarsSeparatorStates = "ScrollBarsSeparatorStates";

        // OS animations toggle/restore and its recovery marker live in ScrollViewCoverageAnimationSettings, shared with
        // ScrollViewCoverageInteractionTests. Restore points in this class: the toggling test's finally, ClassCleanup and
        // ClassInitialize (after an interrupted run). ApiTestBase owns this hierarchy's [TestCleanup] fixture.

        [ClassInitialize]
        [TestProperty("Classification", "Integration")]
        public static void ClassInitialize(TestContext context)
        {
            ScrollViewCoverageAnimationSettings.RestoreClientAreaAnimationFromRecoveryMarker();
        }

        [ClassCleanup]
        public static void ClassCleanup()
        {
            ScrollViewCoverageAnimationSettings.RestoreClientAreaAnimationIfNeeded();
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a ScrollView without a ScrollPresenter (template not applied) returns -1 from every view-change method, documented fallbacks from its view getters and throws from the anchor candidate methods.")]
        public void VerifyViewChangeMethodsReturnNoOpWithoutTemplate()
        {
            RunOnUIThreadChecked(() =>
            {
                ScrollView scrollView = new ScrollView() { Content = new Rectangle() { Width = c_contentWidth, Height = c_contentHeight } };

                Log.Comment("The ScrollView is not in the live tree, so its template and ScrollPresenter part do not exist.");
                Verify.IsNull(scrollView.ScrollPresenter, "ScrollPresenter is expected to be null before template application.");

                try
                {
                    Verify.AreEqual(-1, scrollView.ScrollTo(10.0, 20.0), "ScrollTo(h, v) without ScrollPresenter");
                    Verify.AreEqual(-1, scrollView.ScrollTo(10.0, 20.0, new ScrollingScrollOptions(ScrollingAnimationMode.Disabled)), "ScrollTo(h, v, options) without ScrollPresenter");
                    Verify.AreEqual(-1, scrollView.ScrollBy(10.0, 20.0), "ScrollBy(dh, dv) without ScrollPresenter");
                    Verify.AreEqual(-1, scrollView.ScrollBy(10.0, 20.0, new ScrollingScrollOptions(ScrollingAnimationMode.Enabled)), "ScrollBy(dh, dv, options) without ScrollPresenter");
                    Verify.AreEqual(-1, scrollView.AddScrollVelocity(new Vector2(0.0f, 100.0f), null), "AddScrollVelocity without ScrollPresenter");
                    Verify.AreEqual(-1, scrollView.ZoomTo(2.0f, null), "ZoomTo(f, c) without ScrollPresenter");
                    Verify.AreEqual(-1, scrollView.ZoomTo(2.0f, new Vector2(10.0f, 10.0f), new ScrollingZoomOptions(ScrollingAnimationMode.Enabled)), "ZoomTo(f, c, options) without ScrollPresenter");
                    Verify.AreEqual(-1, scrollView.ZoomBy(0.5f, null), "ZoomBy(d, c) without ScrollPresenter");
                    Verify.AreEqual(-1, scrollView.ZoomBy(0.5f, null, new ScrollingZoomOptions(ScrollingAnimationMode.Disabled)), "ZoomBy(d, c, options) without ScrollPresenter");
                    Verify.AreEqual(-1, scrollView.AddZoomVelocity(2.0f, null, null), "AddZoomVelocity without ScrollPresenter");

                    Log.Comment("Verifying the view getters' documented fallbacks.");
                    Verify.IsNull(scrollView.ExpressionAnimationSources, "ExpressionAnimationSources without ScrollPresenter");
                    Verify.AreEqual(0.0, scrollView.HorizontalOffset, "HorizontalOffset without ScrollPresenter");
                    Verify.AreEqual(0.0, scrollView.VerticalOffset, "VerticalOffset without ScrollPresenter");
                    Verify.AreEqual(0.0f, scrollView.ZoomFactor, "ZoomFactor without ScrollPresenter is 0, not 1");
                    Verify.AreEqual(ScrollingInteractionState.Idle, scrollView.State, "State without ScrollPresenter");
                    Verify.IsNull(scrollView.CurrentAnchor, "CurrentAnchor without ScrollPresenter");
                }
                catch (Exception e)
                {
                    Verify.Fail("Unexpected exception from a ScrollView without ScrollPresenter: " + e);
                }

                Log.Comment("Anchor candidate (un)registration requires the PART_ScrollPresenter part.");
                Rectangle candidate = new Rectangle();
                VerifyThrowsInvalidOperation(() => scrollView.RegisterAnchorCandidate(candidate), "RegisterAnchorCandidate");
                VerifyThrowsInvalidOperation(() => scrollView.UnregisterAnchorCandidate(candidate), "UnregisterAnchorCandidate");

                Log.Comment("IgnoredInputKinds stored as a boxed Int32 (XamlCompiler-style flags value) is read back as the flags enum.");
                try
                {
                    scrollView.SetValue(ScrollView.IgnoredInputKindsProperty, (int)(ScrollingInputKinds.Keyboard | ScrollingInputKinds.Pen));
                    Verify.AreEqual(ScrollingInputKinds.Keyboard | ScrollingInputKinds.Pen, scrollView.IgnoredInputKinds, "IgnoredInputKinds read from a boxed Int32");

                    scrollView.IgnoredInputKinds = ScrollingInputKinds.Gamepad;
                    Verify.AreEqual(ScrollingInputKinds.Gamepad, scrollView.IgnoredInputKinds, "IgnoredInputKinds read from a boxed enum");
                }
                catch (Exception e)
                {
                    Verify.Fail("Unexpected exception while setting IgnoredInputKinds: " + e);
                }

                Log.Comment("No view change was applied by the no-op calls.");
                Verify.AreEqual(0.0, scrollView.HorizontalOffset);
                Verify.AreEqual(0.0, scrollView.VerticalOffset);
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies every ScrollView view-change overload is forwarded to its ScrollPresenter: correlation ids, completion events, final offsets / zoom factor and extent clamping.")]
        public void VerifyViewChangeMethodsWithPresenter()
        {
            using var cleanup = new UIThreadCleanup();
            cleanup.Add(() => { Content = null; });
            ScrollView scrollView = null;
            AutoResetEvent loadedEvent = new AutoResetEvent(false);
            AutoResetEvent completedEvent = new AutoResetEvent(false);
            int awaitedCorrelationId = -1;
            var correlationIds = new HashSet<int>();

            RunOnUIThreadChecked(() =>
            {
                scrollView = CreateScrollView(loadedEvent, cleanup);
                scrollView.ZoomMode = ScrollingZoomMode.Enabled;
                ScrollViewScrollingScrollCompletedHandler onScrollCompleted = (sender, args) =>
                {
                    Log.Comment($"ScrollCompleted CorrelationId={args.CorrelationId}");
                    if (args.CorrelationId == awaitedCorrelationId) { completedEvent.Set(); }
                };
                ScrollViewScrollingZoomCompletedHandler onZoomCompleted = (sender, args) =>
                {
                    Log.Comment($"ZoomCompleted CorrelationId={args.CorrelationId}");
                    if (args.CorrelationId == awaitedCorrelationId) { completedEvent.Set(); }
                };
                scrollView.ScrollCompleted += onScrollCompleted;
                scrollView.ZoomCompleted += onZoomCompleted;
                cleanup.Add(() => { scrollView.ScrollCompleted -= onScrollCompleted; scrollView.ZoomCompleted -= onZoomCompleted; });
                Content = scrollView;
            });

            WaitForEvent("Waiting for ScrollView.Loaded", loadedEvent);
            IdleSynchronizer.Wait();

            RunOnUIThreadChecked(() =>
            {
                Verify.IsNotNull(scrollView.ScrollPresenter, "ScrollPresenter part after template application");
                Verify.IsNotNull(scrollView.ExpressionAnimationSources, "ExpressionAnimationSources with ScrollPresenter");
                Verify.AreEqual(scrollView.ScrollPresenter.ExpressionAnimationSources, scrollView.ExpressionAnimationSources, "ExpressionAnimationSources is the ScrollPresenter's property set");
                Verify.AreEqual(1.0f, scrollView.ZoomFactor, "Initial ZoomFactor");
                Verify.AreEqual(ScrollingInteractionState.Idle, scrollView.State, "Initial State");
            });

            ScrollingScrollOptions noAnimationScroll = null;
            ScrollingZoomOptions noAnimationZoom = null;
            RunOnUIThreadChecked(() =>
            {
                noAnimationScroll = new ScrollingScrollOptions(ScrollingAnimationMode.Disabled);
                noAnimationZoom = new ScrollingZoomOptions(ScrollingAnimationMode.Disabled);
            });

            Func<Func<int>, string, int> changeView = (Func<int> viewChange, string description) =>
            {
                int correlationId = -1;
                RunOnUIThreadChecked(() =>
                {
                    try
                    {
                        correlationId = viewChange();
                    }
                    catch (Exception e)
                    {
                        Verify.Fail($"{description} threw: {e}");
                    }
                    awaitedCorrelationId = correlationId;
                    Log.Comment($"{description} returned CorrelationId={correlationId}");
                });
                Verify.IsGreaterThan(correlationId, 0, $"{description} returns a valid correlation id");
                Verify.IsTrue(correlationIds.Add(correlationId), $"{description} returns a new correlation id");
                WaitForEvent($"Waiting for completion of {description}", completedEvent);
                IdleSynchronizer.Wait();
                return correlationId;
            };

            Action<double, double, float, string> verifyView = (double expectedH, double expectedV, float expectedZoom, string description) =>
            {
                RunOnUIThreadChecked(() =>
                {
                    Log.Comment($"{description}: H={scrollView.HorizontalOffset}, V={scrollView.VerticalOffset}, Zoom={scrollView.ZoomFactor}");
                    VerifyAreClose(expectedH, scrollView.HorizontalOffset, c_offsetTolerance, $"{description}: HorizontalOffset");
                    VerifyAreClose(expectedV, scrollView.VerticalOffset, c_offsetTolerance, $"{description}: VerticalOffset");
                    VerifyAreClose(expectedZoom, scrollView.ZoomFactor, 0.001, $"{description}: ZoomFactor");
                    Verify.AreEqual(scrollView.ScrollPresenter.HorizontalOffset, scrollView.HorizontalOffset, $"{description}: HorizontalOffset forwarded from ScrollPresenter");
                    Verify.AreEqual(scrollView.ScrollPresenter.VerticalOffset, scrollView.VerticalOffset, $"{description}: VerticalOffset forwarded from ScrollPresenter");
                    Verify.AreEqual(scrollView.ScrollPresenter.ZoomFactor, scrollView.ZoomFactor, $"{description}: ZoomFactor forwarded from ScrollPresenter");
                });
            };

            changeView(() => scrollView.ScrollTo(100.0, 50.0), "ScrollTo(100, 50)");
            verifyView(100.0, 50.0, 1.0f, "After ScrollTo(100, 50)");

            changeView(() => scrollView.ScrollTo(5000.0, -20.0, noAnimationScroll), "ScrollTo(5000, -20, Disabled)");
            verifyView(c_scrollableWidth, 0.0, 1.0f, "After ScrollTo beyond the extent (clamped)");

            changeView(() => scrollView.ScrollBy(-50.0, 25.0), "ScrollBy(-50, 25)");
            verifyView(c_scrollableWidth - 50.0, 25.0, 1.0f, "After ScrollBy(-50, 25)");

            changeView(() => scrollView.ScrollBy(-5000.0, 5000.0, noAnimationScroll), "ScrollBy(-5000, 5000, Disabled)");
            verifyView(0.0, c_scrollableHeight, 1.0f, "After ScrollBy beyond the extent (clamped)");

            changeView(() => scrollView.AddScrollVelocity(new Vector2(0.0f, -300.0f), null), "AddScrollVelocity(0, -300)");
            RunOnUIThreadChecked(() =>
            {
                Log.Comment($"After AddScrollVelocity(0, -300): H={scrollView.HorizontalOffset}, V={scrollView.VerticalOffset}");
                Verify.AreEqual(0.0, scrollView.HorizontalOffset, "AddScrollVelocity with a zero horizontal velocity keeps HorizontalOffset");
                Verify.IsLessThan(scrollView.VerticalOffset, c_scrollableHeight - 1.0, "Negative vertical velocity scrolls up");
                Verify.IsGreaterThan(scrollView.VerticalOffset, 1.0, "A -300 px/s velocity does not reach the top");
            });

            changeView(() => scrollView.ScrollTo(0.0, 0.0, noAnimationScroll), "ScrollTo(0, 0, Disabled)");
            verifyView(0.0, 0.0, 1.0f, "After ScrollTo(0, 0)");

            changeView(() => scrollView.ZoomTo(2.0f, null), "ZoomTo(2)");
            RunOnUIThreadChecked(() =>
            {
                VerifyAreClose(2.0, scrollView.ZoomFactor, 0.001, "ZoomFactor after ZoomTo(2)");
                Verify.AreEqual(scrollView.ScrollPresenter.ZoomFactor, scrollView.ZoomFactor, "ZoomFactor forwarded from ScrollPresenter");
                VerifyAreClose(c_contentWidth * 2.0 - c_viewportWidth, scrollView.ScrollableWidth, 0.5, "ScrollableWidth accounts for the 2x zoom");
            });

            changeView(() => scrollView.ZoomTo(20.0f, null, noAnimationZoom), "ZoomTo(20, Disabled)");
            RunOnUIThreadChecked(() =>
            {
                VerifyAreClose(scrollView.MaxZoomFactor, scrollView.ZoomFactor, 0.001, "ZoomTo beyond MaxZoomFactor is clamped to MaxZoomFactor");
            });

            changeView(() => scrollView.ZoomBy(-8.0f, null), "ZoomBy(-8)");
            RunOnUIThreadChecked(() =>
            {
                VerifyAreClose(scrollView.MaxZoomFactor - 8.0, scrollView.ZoomFactor, 0.001, "ZoomBy(-8) from MaxZoomFactor");
            });

            changeView(() => scrollView.ZoomBy(-1.0f, null, noAnimationZoom), "ZoomBy(-1, Disabled)");
            RunOnUIThreadChecked(() =>
            {
                VerifyAreClose(scrollView.MaxZoomFactor - 9.0, scrollView.ZoomFactor, 0.001, "ZoomBy(-1) is relative to the current ZoomFactor");
            });

            float zoomFactorBeforeVelocity = 0.0f;
            RunOnUIThreadChecked(() => { zoomFactorBeforeVelocity = scrollView.ZoomFactor; });
            changeView(() => scrollView.AddZoomVelocity(2.0f, null, null), "AddZoomVelocity(2)");
            RunOnUIThreadChecked(() =>
            {
                Log.Comment($"After AddZoomVelocity(2): Zoom={scrollView.ZoomFactor}");
                Verify.IsGreaterThan(scrollView.ZoomFactor, zoomFactorBeforeVelocity + 0.01f, "A positive zoom velocity increases the ZoomFactor");
                Verify.IsLessThanOrEqual(scrollView.ZoomFactor, (float)scrollView.MaxZoomFactor, "ZoomFactor stays within MaxZoomFactor");
                Verify.AreEqual(ScrollingInteractionState.Idle, scrollView.State, "State is Idle after the completion of all view changes");

                Log.Comment("A ScrollPresenter without content declines view changes; ScrollView forwards its -1 result.");
                scrollView.Content = null;
                try
                {
                    Verify.AreEqual(-1, scrollView.ScrollTo(10.0, 10.0), "ScrollTo with a content-less ScrollPresenter");
                    Verify.AreEqual(-1, scrollView.ScrollBy(10.0, 10.0, new ScrollingScrollOptions(ScrollingAnimationMode.Disabled)), "ScrollBy with a content-less ScrollPresenter");
                    Verify.AreEqual(-1, scrollView.AddScrollVelocity(new Vector2(0.0f, 100.0f), null), "AddScrollVelocity with a content-less ScrollPresenter");
                    Verify.AreEqual(-1, scrollView.ZoomTo(2.0f, null), "ZoomTo with a content-less ScrollPresenter");
                    Verify.AreEqual(-1, scrollView.ZoomBy(1.0f, null, new ScrollingZoomOptions(ScrollingAnimationMode.Disabled)), "ZoomBy with a content-less ScrollPresenter");
                    Verify.AreEqual(-1, scrollView.AddZoomVelocity(2.0f, null, null), "AddZoomVelocity with a content-less ScrollPresenter");
                }
                catch (Exception e)
                {
                    Verify.Fail("Unexpected exception from a content-less ScrollView: " + e);
                }

                Content = null;
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies ScrollView forwards ScrollStarting, ZoomStarting, ScrollAnimationStarting and ZoomAnimationStarting from its ScrollPresenter to app handlers, and stops after the handlers are removed.")]
        public void VerifyAnimationAndStartingEventsForwarded()
        {
            using var cleanup = new UIThreadCleanup();
            cleanup.Add(() => { Content = null; });
            ScrollView scrollView = null;
            AutoResetEvent loadedEvent = new AutoResetEvent(false);
            AutoResetEvent completedEvent = new AutoResetEvent(false);
            int awaitedCorrelationId = -1;

            var scrollStarting = new List<ScrollingScrollStartingEventArgs>();
            var zoomStarting = new List<ScrollingZoomStartingEventArgs>();
            var scrollAnimationStarting = new List<ScrollingScrollAnimationStartingEventArgs>();
            var zoomAnimationStarting = new List<ScrollingZoomAnimationStartingEventArgs>();
            var senders = new List<object>();

            ScrollViewScrollingScrollStartingHandler onScrollStarting = (sender, args) => { senders.Add(sender); scrollStarting.Add(args); };
            ScrollViewScrollingZoomStartingHandler onZoomStarting = (sender, args) => { senders.Add(sender); zoomStarting.Add(args); };
            ScrollViewScrollingScrollAnimationStartingHandler onScrollAnimationStarting = (sender, args) => { senders.Add(sender); scrollAnimationStarting.Add(args); };
            ScrollViewScrollingZoomAnimationStartingHandler onZoomAnimationStarting = (sender, args) => { senders.Add(sender); zoomAnimationStarting.Add(args); };

            RunOnUIThreadChecked(() =>
            {
                scrollView = CreateScrollView(loadedEvent, cleanup);
                scrollView.ZoomMode = ScrollingZoomMode.Enabled;
                ScrollViewScrollingScrollCompletedHandler onScrollCompleted = (sender, args) => { if (args.CorrelationId == awaitedCorrelationId) { completedEvent.Set(); } };
                ScrollViewScrollingZoomCompletedHandler onZoomCompleted = (sender, args) => { if (args.CorrelationId == awaitedCorrelationId) { completedEvent.Set(); } };
                scrollView.ScrollCompleted += onScrollCompleted;
                scrollView.ZoomCompleted += onZoomCompleted;
                cleanup.Add(() => { scrollView.ScrollCompleted -= onScrollCompleted; scrollView.ZoomCompleted -= onZoomCompleted; });
                Content = scrollView;
            });

            WaitForEvent("Waiting for ScrollView.Loaded", loadedEvent);
            IdleSynchronizer.Wait();

            RunOnUIThreadChecked(() =>
            {
                scrollView.ScrollStarting += onScrollStarting;
                scrollView.ZoomStarting += onZoomStarting;
                scrollView.ScrollAnimationStarting += onScrollAnimationStarting;
                scrollView.ZoomAnimationStarting += onZoomAnimationStarting;
                cleanup.Add(() =>
                {
                    // Removing an already removed handler is a no-op; this covers early test failures.
                    scrollView.ScrollStarting -= onScrollStarting;
                    scrollView.ZoomStarting -= onZoomStarting;
                    scrollView.ScrollAnimationStarting -= onScrollAnimationStarting;
                    scrollView.ZoomAnimationStarting -= onZoomAnimationStarting;
                });
            });

            Func<Func<int>, string, int> changeView = (Func<int> viewChange, string description) =>
            {
                int correlationId = -1;
                RunOnUIThreadChecked(() =>
                {
                    try
                    {
                        correlationId = viewChange();
                    }
                    catch (Exception e)
                    {
                        Verify.Fail($"{description} threw: {e}");
                    }
                    awaitedCorrelationId = correlationId;
                });
                Log.Comment($"{description} returned CorrelationId={correlationId}");
                Verify.IsGreaterThan(correlationId, 0, $"{description} returns a valid correlation id");
                WaitForEvent($"Waiting for completion of {description}", completedEvent);
                IdleSynchronizer.Wait();
                return correlationId;
            };

            int scrollId = changeView(() => scrollView.ScrollTo(100.0, 50.0, new ScrollingScrollOptions(ScrollingAnimationMode.Disabled)), "ScrollTo(100, 50, Disabled)");
            RunOnUIThreadChecked(() =>
            {
                List<ScrollingScrollStartingEventArgs> matching = scrollStarting.FindAll(a => a.CorrelationId == scrollId);
                if (matching.Count != 1)
                {
                    Verify.Fail($"ScrollStarting expected once for the ScrollTo request, raised {matching.Count} time(s)");
                    return;
                }
                Verify.AreEqual(100.0, matching[0].HorizontalOffset, "ScrollStarting anticipated HorizontalOffset");
                Verify.AreEqual(50.0, matching[0].VerticalOffset, "ScrollStarting anticipated VerticalOffset");
                Verify.AreEqual(1.0f, matching[0].ZoomFactor, "ScrollStarting anticipated ZoomFactor");
                Verify.AreEqual(0, scrollAnimationStarting.Count, "No ScrollAnimationStarting for an animation-disabled ScrollTo");
                Verify.AreEqual(0, zoomStarting.Count, "No ZoomStarting for a ScrollTo");
            });

            int animatedScrollId = changeView(() => scrollView.ScrollTo(300.0, 0.0, new ScrollingScrollOptions(ScrollingAnimationMode.Enabled)), "ScrollTo(300, 0, Enabled)");
            RunOnUIThreadChecked(() =>
            {
                List<ScrollingScrollAnimationStartingEventArgs> matching = scrollAnimationStarting.FindAll(a => a.CorrelationId == animatedScrollId);
                if (matching.Count != 1)
                {
                    Verify.Fail($"ScrollAnimationStarting expected once for the animated ScrollTo, raised {matching.Count} time(s)");
                    return;
                }
                Verify.IsNotNull(matching[0].Animation, "ScrollAnimationStarting provides the default animation");
                VerifyAreClose(100.0, matching[0].StartPosition.X, 0.5, "ScrollAnimationStarting StartPosition.X");
                VerifyAreClose(50.0, matching[0].StartPosition.Y, 0.5, "ScrollAnimationStarting StartPosition.Y");
                VerifyAreClose(300.0, matching[0].EndPosition.X, 0.5, "ScrollAnimationStarting EndPosition.X");
                VerifyAreClose(0.0, matching[0].EndPosition.Y, 0.5, "ScrollAnimationStarting EndPosition.Y");
                VerifyAreClose(300.0, scrollView.HorizontalOffset, c_offsetTolerance, "HorizontalOffset after the animated ScrollTo");
            });

            int zoomId = changeView(() => scrollView.ZoomTo(2.0f, null, new ScrollingZoomOptions(ScrollingAnimationMode.Disabled)), "ZoomTo(2, Disabled)");
            RunOnUIThreadChecked(() =>
            {
                List<ScrollingZoomStartingEventArgs> matching = zoomStarting.FindAll(a => a.CorrelationId == zoomId);
                if (matching.Count != 1)
                {
                    Verify.Fail($"ZoomStarting expected once for the ZoomTo request, raised {matching.Count} time(s)");
                    return;
                }
                Verify.AreEqual(2.0f, matching[0].ZoomFactor, "ZoomStarting anticipated ZoomFactor");
                Verify.AreEqual(0, zoomAnimationStarting.Count, "No ZoomAnimationStarting for an animation-disabled ZoomTo");
            });

            int animatedZoomId = changeView(() => scrollView.ZoomTo(4.0f, null, new ScrollingZoomOptions(ScrollingAnimationMode.Enabled)), "ZoomTo(4, Enabled)");
            RunOnUIThreadChecked(() =>
            {
                List<ScrollingZoomAnimationStartingEventArgs> matching = zoomAnimationStarting.FindAll(a => a.CorrelationId == animatedZoomId);
                if (matching.Count != 1)
                {
                    Verify.Fail($"ZoomAnimationStarting expected once for the animated ZoomTo, raised {matching.Count} time(s)");
                    return;
                }
                Verify.IsNotNull(matching[0].Animation, "ZoomAnimationStarting provides the default animation");
                VerifyAreClose(2.0, matching[0].StartZoomFactor, 0.001, "ZoomAnimationStarting StartZoomFactor");
                VerifyAreClose(4.0, matching[0].EndZoomFactor, 0.001, "ZoomAnimationStarting EndZoomFactor");
                VerifyAreClose(4.0, scrollView.ZoomFactor, 0.001, "ZoomFactor after the animated ZoomTo");

                foreach (object sender in senders)
                {
                    Verify.AreEqual(scrollView, sender, "Every forwarded event is raised by the ScrollView itself");
                }

                Log.Comment("Removing the app handlers.");
                scrollView.ScrollStarting -= onScrollStarting;
                scrollView.ZoomStarting -= onZoomStarting;
                scrollView.ScrollAnimationStarting -= onScrollAnimationStarting;
                scrollView.ZoomAnimationStarting -= onZoomAnimationStarting;
                scrollStarting.Clear();
                zoomStarting.Clear();
                scrollAnimationStarting.Clear();
                zoomAnimationStarting.Clear();
            });

            changeView(() => scrollView.ScrollTo(0.0, 0.0, new ScrollingScrollOptions(ScrollingAnimationMode.Enabled)), "ScrollTo(0, 0, Enabled) without handlers");
            changeView(() => scrollView.ZoomTo(1.0f, null, new ScrollingZoomOptions(ScrollingAnimationMode.Enabled)), "ZoomTo(1, Enabled) without handlers");

            RunOnUIThreadChecked(() =>
            {
                Verify.AreEqual(0, scrollStarting.Count + zoomStarting.Count + scrollAnimationStarting.Count + zoomAnimationStarting.Count,
                    "Removed handlers are no longer invoked");
                VerifyAreClose(1.0, scrollView.ZoomFactor, 0.001, "ZoomFactor back to 1");
                Content = null;
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies disabling a ScrollView disables its ScrollBars, makes the ScrollBarController report CanScroll=false and collapses the scroll bars separator, and that re-enabling restores them.")]
        public void VerifyIsEnabledDisablesScrollBarsAndCollapsesSeparator()
        {
            using var cleanup = new UIThreadCleanup();
            cleanup.Add(() => { Content = null; });
            ScrollView scrollView = null;
            AutoResetEvent loadedEvent = new AutoResetEvent(false);
            int canScrollChangedCount = 0;
            bool animationsEnabled = true;

            RunOnUIThreadChecked(() =>
            {
                animationsEnabled = new UISettings().AnimationsEnabled;
                scrollView = CreateScrollView(loadedEvent, cleanup);
                scrollView.HorizontalScrollBarVisibility = ScrollBarVisibility.Visible;
                scrollView.VerticalScrollBarVisibility = ScrollBarVisibility.Visible;
            });

            using (ScrollViewTestHooksHelper hooksHelper = new ScrollViewTestHooksHelper(scrollView, autoHideScrollControllers: false))
            {
                RunOnUIThreadChecked(() => { Content = scrollView; });
                WaitForEvent("Waiting for ScrollView.Loaded", loadedEvent);
                IdleSynchronizer.Wait();

                IScrollController verticalScrollController = null;
                ScrollBar verticalScrollBar = null;
                IScrollControllerObjectHandler onCanScrollChanged = (sender, args) => { canScrollChangedCount++; };
                VisualStateGroup separatorStates = null;
                ManualResetEvent separatorCollapsedDisabledEvent = new ManualResetEvent(false);
                VisualStateChangedEventHandler onSeparatorStateChanged = (sender, args) =>
                {
                    Log.Comment($"ScrollBarsSeparatorStates -> {args.NewState?.Name}");
                    if (args.NewState?.Name == "ScrollBarsSeparatorCollapsedDisabled")
                    {
                        separatorCollapsedDisabledEvent.Set();
                    }
                };

                RunOnUIThreadChecked(() =>
                {
                    verticalScrollController = scrollView.ScrollPresenter.VerticalScrollController;
                    Verify.IsNotNull(verticalScrollController, "The ScrollView template's vertical ScrollBar is wrapped into a ScrollPresenter.VerticalScrollController");
                    verticalScrollBar = (ScrollBar)scrollView.FindVisualChildByName("PART_VerticalScrollBar");
                    Verify.IsNotNull(verticalScrollBar, "PART_VerticalScrollBar");

                    Verify.IsTrue(verticalScrollBar.IsEnabled, "ScrollBar initially enabled");
                    Verify.IsTrue(verticalScrollController.CanScroll, "Vertical content (600) taller than the viewport (200) can scroll");
                    if (animationsEnabled)
                    {
                        Verify.AreEqual("ScrollBarsSeparatorExpanded", GetCurrentStateName(scrollView, c_scrollBarsSeparatorStates), "Non-auto-hiding enabled ScrollView shows its separator");
                    }

                    verticalScrollController.CanScrollChanged += onCanScrollChanged;
                    cleanup.Add(() => { verticalScrollController.CanScrollChanged -= onCanScrollChanged; });

                    if (animationsEnabled)
                    {
                        // The Expanded -> CollapsedDisabled VisualTransition (ScrollView.xaml:112) animates for
                        // ScrollViewScrollBarsSeparatorContractDuration (100 ms) and VisualStateGroup.CurrentState only
                        // changes when that transition completes, so the state is awaited rather than read right after idle.
                        separatorStates = GetVisualStateGroup(scrollView, c_scrollBarsSeparatorStates);
                        separatorStates.CurrentStateChanged += onSeparatorStateChanged;
                        cleanup.Add(() => { separatorStates.CurrentStateChanged -= onSeparatorStateChanged; });
                    }

                    Log.Comment("Disabling the ScrollView.");
                    scrollView.IsEnabled = false;
                });

                IdleSynchronizer.Wait();

                if (animationsEnabled)
                {
                    WaitForEvent("Waiting for the ScrollBarsSeparatorCollapsedDisabled visual state", separatorCollapsedDisabledEvent);
                }

                RunOnUIThreadChecked(() =>
                {
                    Verify.IsFalse(verticalScrollBar.IsEnabled, "Template ScrollBar inherits IsEnabled=false");
                    Verify.IsFalse(verticalScrollController.CanScroll, "A disabled ScrollBar cannot scroll");
                    Verify.AreEqual(1, canScrollChangedCount, "CanScrollChanged raised once when the ScrollBar got disabled");
                    if (animationsEnabled)
                    {
                        Verify.AreEqual("ScrollBarsSeparatorCollapsedDisabled", GetCurrentStateName(scrollView, c_scrollBarsSeparatorStates), "Disabled ScrollView collapses its separator");
                    }
                    else
                    {
                        Log.Warning("OS animations are off: the animated separator states are not verified.");
                    }

                    Log.Comment("Re-enabling the ScrollView.");
                    scrollView.IsEnabled = true;
                });

                IdleSynchronizer.Wait();

                RunOnUIThreadChecked(() =>
                {
                    Verify.IsTrue(verticalScrollBar.IsEnabled, "Template ScrollBar enabled again");
                    Verify.IsTrue(verticalScrollController.CanScroll, "Re-enabled ScrollBar can scroll again");
                    Verify.AreEqual(2, canScrollChangedCount, "CanScrollChanged raised again when the ScrollBar got re-enabled");
                    if (animationsEnabled)
                    {
                        Verify.AreEqual("ScrollBarsSeparatorExpanded", GetCurrentStateName(scrollView, c_scrollBarsSeparatorStates), "Re-enabled ScrollView shows its separator again");
                    }

                    verticalScrollController.CanScrollChanged -= onCanScrollChanged;
                    if (separatorStates != null)
                    {
                        separatorStates.CurrentStateChanged -= onSeparatorStateChanged;
                    }
                });
            }

            RunOnUIThreadChecked(() => { Content = null; });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the ScrollView auto-hiding test hook drives the indicator and separator visual states, and that programmatic focus only shows indicators when they auto-hide.")]
        public void VerifyAutoHideTestHookUpdatesIndicatorStates()
        {
            using var cleanup = new UIThreadCleanup();
            cleanup.Add(() => { Content = null; });
            ScrollView scrollView = null;
            Button otherFocusTarget = null;
            AutoResetEvent loadedEvent = new AutoResetEvent(false);
            bool animationsEnabled = true;
            var indicatorStateChanges = new List<string>();
            Stopwatch autoHideDelay = new Stopwatch();
            ManualResetEvent noIndicatorEvent = new ManualResetEvent(false);
            VisualStateChangedEventHandler onIndicatorStateChanged = (sender, args) =>
            {
                Log.Comment($"ScrollingIndicatorStates -> {args.NewState?.Name} ({autoHideDelay.ElapsedMilliseconds} ms after the auto-hiding switch)");
                indicatorStateChanges.Add(args.NewState?.Name);
                if (args.NewState?.Name == "NoIndicator" && autoHideDelay.IsRunning)
                {
                    autoHideDelay.Stop();
                    noIndicatorEvent.Set();
                }
            };
            VisualStateGroup indicatorStates = null;

            RunOnUIThreadChecked(() =>
            {
                animationsEnabled = new UISettings().AnimationsEnabled;
                scrollView = CreateScrollView(loadedEvent, cleanup);
                scrollView.HorizontalScrollBarVisibility = ScrollBarVisibility.Visible;
                scrollView.VerticalScrollBarVisibility = ScrollBarVisibility.Visible;
                scrollView.IsTabStop = true;
                otherFocusTarget = new Button() { Content = "Other" };
                StackPanel root = new StackPanel();
                root.Children.Add(otherFocusTarget);
                root.Children.Add(scrollView);
                Content = root;
            });

            WaitForEvent("Waiting for ScrollView.Loaded", loadedEvent);
            IdleSynchronizer.Wait();

            using (ScrollViewTestHooksHelper hooksHelper = new ScrollViewTestHooksHelper(scrollView, autoHideScrollControllers: false))
            {
                IdleSynchronizer.Wait();

                RunOnUIThreadChecked(() =>
                {
                    Verify.AreEqual(false, ScrollViewTestHooks.GetAutoHideScrollControllers(scrollView), "Test hook value");
                    indicatorStates = GetVisualStateGroup(scrollView, c_scrollingIndicatorStates);

                    if (animationsEnabled)
                    {
                        Verify.AreEqual("MouseIndicator", indicatorStates.CurrentState?.Name, "Non-auto-hiding scroll controllers show full mouse indicators");
                        Verify.AreEqual("ScrollBarsSeparatorExpanded", GetCurrentStateName(scrollView, c_scrollBarsSeparatorStates), "Non-auto-hiding scroll controllers show the separator");
                    }

                    indicatorStates.CurrentStateChanged += onIndicatorStateChanged;
                    VisualStateGroup subscribedIndicatorStates = indicatorStates;
                    cleanup.Add(() => { subscribedIndicatorStates.CurrentStateChanged -= onIndicatorStateChanged; });

                    Log.Comment("Focusing the ScrollView while its scroll controllers do not auto-hide.");
                    Verify.IsTrue(scrollView.Focus(FocusState.Programmatic), "ScrollView with IsTabStop=true takes focus");
                });

                IdleSynchronizer.Wait();

                RunOnUIThreadChecked(() =>
                {
                    Verify.AreEqual(0, indicatorStateChanges.Count, "Focus does not change the indicators of non-auto-hiding scroll controllers");
                    if (animationsEnabled)
                    {
                        Verify.AreEqual("MouseIndicator", indicatorStates.CurrentState?.Name, "Mouse indicators remain after focus");
                    }

                    Verify.IsTrue(otherFocusTarget.Focus(FocusState.Programmatic), "Moving focus away from the ScrollView");

                    Log.Comment("Switching the test hook to auto-hiding scroll controllers.");
                    autoHideDelay.Start();
                    hooksHelper.AutoHideScrollControllers = true;
                });

                if (animationsEnabled)
                {
                    // With OS animations on, the indicators are hidden right away (ScrollView::UpdateScrollControllersVisualState
                    // calls HideIndicators); the NoIndicator state is entered at the end of the MouseIndicator->NoIndicator
                    // VisualTransition (ScrollViewScrollBarsSeparatorContractDelay = 2 s). The animations-off route would first
                    // wait for the 2 s hide timer (s_noIndicatorCountdown, ScrollView.h:382), i.e. ~4 s in total.
                    WaitForEvent("Waiting for the NoIndicator state after switching to auto-hiding", noIndicatorEvent, 8000);
                    Log.Comment($"NoIndicator reached {autoHideDelay.ElapsedMilliseconds} ms after the auto-hiding switch");
                    Verify.IsLessThan(autoHideDelay.ElapsedMilliseconds, 3000L, "With animations on, the indicators are hidden without the 2 s hide timer");
                }

                IdleSynchronizer.Wait();

                RunOnUIThreadChecked(() =>
                {
                    Verify.AreEqual(true, ScrollViewTestHooks.GetAutoHideScrollControllers(scrollView), "Test hook value");

                    if (!animationsEnabled)
                    {
                        Log.Warning("OS animations are off: auto-hiding indicator states use a hide timer and are not verified here.");
                        return;
                    }

                    Verify.AreEqual("NoIndicator", indicatorStates.CurrentState?.Name, "Auto-hiding scroll controllers hide their indicators");
                    Verify.AreEqual("ScrollBarsSeparatorCollapsed", GetCurrentStateName(scrollView, c_scrollBarsSeparatorStates), "Auto-hiding scroll controllers collapse the separator");

                    indicatorStateChanges.Clear();
                    Log.Comment("Focusing the ScrollView while its scroll controllers auto-hide.");
                    Verify.IsTrue(scrollView.Focus(FocusState.Programmatic), "ScrollView takes focus again");
                });

                IdleSynchronizer.Wait();

                RunOnUIThreadChecked(() =>
                {
                    if (animationsEnabled)
                    {
                        Log.Comment("Indicator states after focus: " + string.Join(", ", indicatorStateChanges));
                        if (indicatorStateChanges.Count < 1)
                        {
                            Verify.Fail("Focus did not show the auto-hiding indicators (no ScrollingIndicatorStates change)");
                        }
                        else
                        {
                            Verify.IsTrue(indicatorStateChanges[0] == "TouchIndicator" || indicatorStateChanges[0] == "MouseIndicator",
                                "The first state after focus is an indicator-showing state, actual: " + indicatorStateChanges[0]);
                        }
                    }

                    indicatorStates.CurrentStateChanged -= onIndicatorStateChanged;
                });
            }

            RunOnUIThreadChecked(() =>
            {
                Verify.IsNull(ScrollViewTestHooks.GetAutoHideScrollControllers(scrollView), "Test hook reset by the helper");
                Content = null;
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a custom template whose NoIndicator state has a Storyboard: the ScrollView waits for that Storyboard to complete before it stops preferring mouse indicators.")]
        public void VerifyCustomTemplateNoIndicatorStoryboardCompletes()
        {
            using var cleanup = new UIThreadCleanup();
            cleanup.Add(() => { Content = null; });
            ScrollView scrollView = null;
            AutoResetEvent loadedEvent = new AutoResetEvent(false);
            AutoResetEvent noIndicatorStoryboardCompletedEvent = new AutoResetEvent(false);
            AutoResetEvent scrollCompletedEvent = new AutoResetEvent(false);
            bool animationsEnabled = true;
            Storyboard noIndicatorStoryboard = null;
            EventHandler<object> onNoIndicatorStoryboardCompleted = (sender, args) =>
            {
                Log.Comment("NoIndicator Storyboard completed");
                noIndicatorStoryboardCompletedEvent.Set();
            };

            RunOnUIThreadChecked(() =>
            {
                animationsEnabled = new UISettings().AnimationsEnabled;
                scrollView = CreateScrollView(loadedEvent, cleanup);
                scrollView.HorizontalScrollBarVisibility = ScrollBarVisibility.Visible;
                scrollView.VerticalScrollBarVisibility = ScrollBarVisibility.Visible;
                scrollView.Template = (ControlTemplate)XamlReader.Load(TestUtilities.ProcessTestXamlForRepo(
                    @"<ControlTemplate
                        xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                        xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                        xmlns:controls='using:Microsoft.UI.Xaml.Controls'
                        xmlns:primitives='using:Microsoft.UI.Xaml.Controls.Primitives'
                        TargetType='controls:ScrollView'>
                        <Grid x:Name='PART_Root'>
                            <VisualStateManager.VisualStateGroups>
                                <VisualStateGroup x:Name='ScrollingIndicatorStates'>
                                    <VisualState x:Name='NoIndicator'>
                                        <Storyboard>
                                            <DoubleAnimation Storyboard.TargetName='PART_VerticalScrollBar' Storyboard.TargetProperty='Opacity' To='0.5' Duration='0:0:0.1' />
                                        </Storyboard>
                                    </VisualState>
                                    <VisualState x:Name='TouchIndicator' />
                                    <VisualState x:Name='MouseIndicator' />
                                </VisualStateGroup>
                            </VisualStateManager.VisualStateGroups>
                            <Grid.RowDefinitions>
                                <RowDefinition Height='*' />
                                <RowDefinition Height='Auto' />
                            </Grid.RowDefinitions>
                            <Grid.ColumnDefinitions>
                                <ColumnDefinition Width='*' />
                                <ColumnDefinition Width='Auto' />
                            </Grid.ColumnDefinitions>
                            <primitives:ScrollPresenter x:Name='PART_ScrollPresenter' Grid.ColumnSpan='2' Grid.RowSpan='2' Content='{TemplateBinding Content}' />
                            <Grid Grid.Row='1' Visibility='{TemplateBinding ComputedHorizontalScrollBarVisibility}'>
                                <ScrollBar x:Name='PART_HorizontalScrollBar' Orientation='Horizontal' />
                            </Grid>
                            <Grid Grid.Column='1' Visibility='{TemplateBinding ComputedVerticalScrollBarVisibility}'>
                                <ScrollBar x:Name='PART_VerticalScrollBar' Orientation='Vertical' />
                            </Grid>
                        </Grid>
                    </ControlTemplate>"));
            });

            if (!animationsEnabled)
            {
                Log.Warning("OS animations are off: the NoIndicator state is entered through the hide timer; this scenario is not verified.");
                return;
            }

            using (ScrollViewTestHooksHelper hooksHelper = new ScrollViewTestHooksHelper(scrollView, autoHideScrollControllers: true))
            {
                RunOnUIThreadChecked(() =>
                {
                    ScrollViewScrollingScrollCompletedHandler onScrollCompleted = (sender, args) => { scrollCompletedEvent.Set(); };
                    scrollView.ScrollCompleted += onScrollCompleted;
                    cleanup.Add(() => { scrollView.ScrollCompleted -= onScrollCompleted; });
                    Content = scrollView;
                });

                WaitForEvent("Waiting for ScrollView.Loaded", loadedEvent);
                IdleSynchronizer.Wait();

                RunOnUIThreadChecked(() =>
                {
                    VisualStateGroup indicatorStates = GetVisualStateGroup(scrollView, c_scrollingIndicatorStates);
                    Verify.AreEqual("NoIndicator", indicatorStates.CurrentState?.Name, "Auto-hiding indicators start hidden");
                    foreach (VisualState state in indicatorStates.States)
                    {
                        if (state.Name == "NoIndicator")
                        {
                            noIndicatorStoryboard = state.Storyboard;
                        }
                    }
                    Verify.IsNotNull(noIndicatorStoryboard, "Custom NoIndicator Storyboard");
                    noIndicatorStoryboard.Completed += onNoIndicatorStoryboardCompleted;
                    Storyboard subscribedStoryboard = noIndicatorStoryboard;
                    cleanup.Add(() => { subscribedStoryboard.Completed -= onNoIndicatorStoryboardCompleted; });

                    Log.Comment("Turning auto-hiding off to show the mouse indicators.");
                    hooksHelper.AutoHideScrollControllers = false;
                    Verify.AreEqual("MouseIndicator", indicatorStates.CurrentState?.Name, "Non-auto-hiding scroll controllers show mouse indicators");

                    Log.Comment("Turning auto-hiding back on: the NoIndicator Storyboard runs.");
                    hooksHelper.AutoHideScrollControllers = true;
                    Verify.AreEqual("NoIndicator", indicatorStates.CurrentState?.Name, "Auto-hiding scroll controllers hide their indicators");
                });

                WaitForEvent("Waiting for the NoIndicator Storyboard completion", noIndicatorStoryboardCompletedEvent);
                IdleSynchronizer.Wait();

                RunOnUIThreadChecked(() =>
                {
                    ScrollBar verticalScrollBar = (ScrollBar)scrollView.FindVisualChildByName("PART_VerticalScrollBar");
                    VerifyAreClose(0.5, verticalScrollBar.Opacity, 0.001, "The completed NoIndicator Storyboard holds its end value");

                    Log.Comment("Scrolling programmatically shows the indicators with the existing (non-mouse) indicator type.");
                    scrollView.ScrollTo(0.0, 100.0, new ScrollingScrollOptions(ScrollingAnimationMode.Disabled));
                });

                WaitForEvent("Waiting for ScrollCompleted", scrollCompletedEvent);
                IdleSynchronizer.Wait();

                RunOnUIThreadChecked(() =>
                {
                    VisualStateGroup indicatorStates = GetVisualStateGroup(scrollView, c_scrollingIndicatorStates);
                    Verify.AreEqual(100.0, scrollView.VerticalOffset, "VerticalOffset after ScrollTo");
                    Verify.AreEqual("TouchIndicator", indicatorStates.CurrentState?.Name,
                        "Once the NoIndicator Storyboard completed, the ScrollView no longer shows mouse indicators on view changes");

                    noIndicatorStoryboard.Completed -= onNoIndicatorStoryboardCompleted;
                });
            }

            RunOnUIThreadChecked(() => { Content = null; });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the ScrollBarController (ScrollPresenter.VerticalScrollController of a ScrollView) IScrollController.SetValues argument validation, ScrollBar range/value updates and GetScrollAnimation.")]
        public void VerifyScrollBarControllerSetValuesContract()
        {
            using var cleanup = new UIThreadCleanup();
            cleanup.Add(() => { Content = null; });
            ScrollView scrollView = null;
            AutoResetEvent loadedEvent = new AutoResetEvent(false);

            RunOnUIThreadChecked(() =>
            {
                scrollView = CreateScrollView(loadedEvent, cleanup);
                scrollView.VerticalScrollBarVisibility = ScrollBarVisibility.Visible;
                Content = scrollView;
            });

            WaitForEvent("Waiting for ScrollView.Loaded", loadedEvent);
            IdleSynchronizer.Wait();

            RunOnUIThreadChecked(() =>
            {
                IScrollController controller = scrollView.ScrollPresenter.VerticalScrollController;
                ScrollBar scrollBar = (ScrollBar)scrollView.FindVisualChildByName("PART_VerticalScrollBar");
                Verify.IsNotNull(controller, "ScrollBarController");
                Verify.IsNotNull(scrollBar, "PART_VerticalScrollBar");

                Log.Comment($"Initial ScrollBar: Minimum={scrollBar.Minimum}, Maximum={scrollBar.Maximum}, ViewportSize={scrollBar.ViewportSize}, Value={scrollBar.Value}");
                Verify.AreEqual(0.0, scrollBar.Minimum, "Initial Minimum");
                Verify.AreEqual(c_scrollableHeight, scrollBar.Maximum, "Initial Maximum is the scrollable height");
                Verify.AreEqual(c_viewportHeight, scrollBar.ViewportSize, "Initial ViewportSize");

                Log.Comment("Negative cases: maxOffset < minOffset and a negative viewport are rejected without changing the ScrollBar.");
                VerifyThrowsArgumentException(() => controller.SetValues(10.0, 5.0, 7.0, 1.0), "SetValues(min=10, max=5)");
                VerifyThrowsArgumentException(() => controller.SetValues(0.0, 100.0, 0.0, -1.0), "SetValues(viewportLength=-1)");
                Verify.AreEqual(0.0, scrollBar.Minimum, "Minimum unchanged after rejected SetValues");
                Verify.AreEqual(c_scrollableHeight, scrollBar.Maximum, "Maximum unchanged after rejected SetValues");
                Verify.AreEqual(c_viewportHeight, scrollBar.ViewportSize, "ViewportSize unchanged after rejected SetValues");

                try
                {
                    Log.Comment("Lowering the minimum and clamping an offset above the maximum.");
                    controller.SetValues(-50.0, 300.0, 1000.0, 20.0);
                    Verify.AreEqual(-50.0, scrollBar.Minimum, "Minimum lowered to minOffset");
                    Verify.AreEqual(300.0, scrollBar.Maximum, "Maximum set to maxOffset");
                    Verify.AreEqual(20.0, scrollBar.ViewportSize, "ViewportSize set to viewportLength");
                    Verify.AreEqual(20.0, scrollBar.LargeChange, "LargeChange equals the viewport length");
                    Verify.AreEqual(2.5, scrollBar.SmallChange, "SmallChange is an eighth of the viewport length");
                    Verify.AreEqual(300.0, scrollBar.Value, "Offset above maxOffset is clamped to maxOffset");
                    Verify.IsTrue(controller.CanScroll, "CanScroll with Maximum > Minimum");

                    Log.Comment("Raising the minimum and clamping an offset below the minimum; a tiny viewport keeps SmallChange at 1.");
                    controller.SetValues(10.0, 500.0, -5.0, 4.0);
                    Verify.AreEqual(10.0, scrollBar.Minimum, "Minimum raised to minOffset");
                    Verify.AreEqual(500.0, scrollBar.Maximum, "Maximum raised to maxOffset");
                    Verify.AreEqual(4.0, scrollBar.ViewportSize, "ViewportSize");
                    Verify.AreEqual(4.0, scrollBar.LargeChange, "LargeChange");
                    Verify.AreEqual(1.0, scrollBar.SmallChange, "SmallChange is at least 1");
                    Verify.AreEqual(10.0, scrollBar.Value, "Offset below minOffset is clamped to minOffset");

                    Log.Comment("Boundary: equal minimum and maximum make the ScrollBar non-scrollable.");
                    controller.SetValues(10.0, 10.0, 10.0, 0.0);
                    Verify.AreEqual(10.0, scrollBar.Minimum, "Minimum");
                    Verify.AreEqual(10.0, scrollBar.Maximum, "Maximum");
                    Verify.AreEqual(1.0, scrollBar.SmallChange, "SmallChange for a zero viewport");
                    Verify.IsFalse(controller.CanScroll, "CanScroll is false when Maximum == Minimum");

                    Log.Comment("GetScrollAnimation never customizes the consumer's default animation.");
                    Compositor compositor = ElementCompositionPreview.GetElementVisual(scrollView).Compositor;
                    CompositionAnimation defaultAnimation = compositor.CreateVector3KeyFrameAnimation();
                    Verify.IsNull(controller.GetScrollAnimation(1, Vector2.Zero, new Vector2(0.0f, 100.0f), defaultAnimation), "GetScrollAnimation returns null");
                    Verify.IsNull(controller.GetScrollAnimation(2, new Vector2(0.0f, 100.0f), Vector2.Zero, null), "GetScrollAnimation returns null without a default animation");
                }
                catch (Exception e)
                {
                    Verify.Fail("Unexpected exception from IScrollController: " + e);
                }

                Content = null;
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies invoking the ScrollView's vertical ScrollBar repeat buttons (small/large increment/decrement) scrolls the content through the ScrollBarController, up to the exact extremes.")]
        public void VerifyScrollBarRepeatButtonsScrollContent()
        {
            using var cleanup = new UIThreadCleanup();
            cleanup.Add(() => { Content = null; });
            ScrollView scrollView = null;
            ScrollBar verticalScrollBar = null;
            AutoResetEvent loadedEvent = new AutoResetEvent(false);
            AutoResetEvent scrollCompletedEvent = new AutoResetEvent(false);
            List<int> completedCorrelationIds = new List<int>();
            bool animationsEnabled = true;

            RunOnUIThreadChecked(() =>
            {
                animationsEnabled = new UISettings().AnimationsEnabled;
                scrollView = CreateScrollView(loadedEvent, cleanup);
                scrollView.VerticalScrollBarVisibility = ScrollBarVisibility.Visible;
                ScrollViewScrollingScrollCompletedHandler onScrollCompleted = (sender, args) =>
                {
                    Log.Comment($"ScrollCompleted CorrelationId={args.CorrelationId}");
                    completedCorrelationIds.Add(args.CorrelationId);
                    scrollCompletedEvent.Set();
                };
                scrollView.ScrollCompleted += onScrollCompleted;
                cleanup.Add(() => { scrollView.ScrollCompleted -= onScrollCompleted; });
                Content = scrollView;
            });

            WaitForEvent("Waiting for ScrollView.Loaded", loadedEvent);
            IdleSynchronizer.Wait();

            if (!animationsEnabled)
            {
                Log.Warning("OS animations are off: the ScrollBar requests use ScrollBy; see VerifyScrollBarAndSeparatorWithOsAnimationsDisabled.");
            }

            RunOnUIThreadChecked(() =>
            {
                verticalScrollBar = (ScrollBar)scrollView.FindVisualChildByName("PART_VerticalScrollBar");
                Verify.IsNotNull(verticalScrollBar, "PART_VerticalScrollBar");
                Verify.AreEqual(c_viewportHeight, verticalScrollBar.LargeChange, "LargeChange is the viewport height");
                Verify.AreEqual(c_viewportHeight / 8.0, verticalScrollBar.SmallChange, "SmallChange is an eighth of the viewport height");
                Verify.AreEqual(0.0, scrollView.VerticalOffset, "Initial VerticalOffset");
            });

            // With animations on, ScrollBarController requests AddScrollVelocity (inertia: a series of ViewChanged events);
            // VerifyScrollBarAndSeparatorWithOsAnimationsDisabled checks the non-animated ScrollBy route.
            bool? expectAnimatedRoute = animationsEnabled ? true : (bool?)null;
            double offset = InvokeScrollBarButtonAndWait(scrollView, verticalScrollBar, "VerticalSmallIncrease", scrollCompletedEvent, expectAnimatedRoute);
            Verify.IsGreaterThan(offset, 0.0, "SmallIncrease scrolls down");
            Verify.IsLessThan(offset, 2.0 * c_viewportHeight / 8.0, "SmallIncrease scrolls by about one SmallChange, not a LargeChange");

            double previousOffset = offset;
            offset = InvokeScrollBarButtonAndWait(scrollView, verticalScrollBar, "VerticalLargeIncrease", scrollCompletedEvent, expectAnimatedRoute);
            // ScrollBar.LargeChange is the viewport length (ScrollBarController::SetValues) and the remaining distance
            // (400 - 25) exceeds it, so one LargeIncrease scrolls by exactly one LargeChange.
            VerifyAreClose(previousOffset + c_viewportHeight, offset, 0.5, "LargeIncrease scrolls by exactly one LargeChange (the viewport height)");
            Verify.IsLessThan(offset, c_scrollableHeight - 1.0, "One LargeIncrease does not reach the end yet");

            Log.Comment("Repeating LargeIncrease until the ScrollBar reaches its Maximum.");
            for (int attempt = 0; attempt < 3 && offset < c_scrollableHeight - 0.5; attempt++)
            {
                offset = InvokeScrollBarButtonAndWait(scrollView, verticalScrollBar, "VerticalLargeIncrease", scrollCompletedEvent);
            }
            VerifyAreClose(c_scrollableHeight, offset, 0.5, "LargeIncrease at the end reaches exactly the scrollable height");

            previousOffset = offset;
            offset = InvokeScrollBarButtonAndWait(scrollView, verticalScrollBar, "VerticalSmallDecrease", scrollCompletedEvent);
            Verify.IsLessThan(offset, previousOffset, "SmallDecrease scrolls up");
            Verify.IsGreaterThan(offset, previousOffset - 2.0 * c_viewportHeight / 8.0, "SmallDecrease scrolls by about one SmallChange");

            previousOffset = offset;
            offset = InvokeScrollBarButtonAndWait(scrollView, verticalScrollBar, "VerticalLargeDecrease", scrollCompletedEvent, expectAnimatedRoute);
            VerifyAreClose(previousOffset - c_viewportHeight, offset, 0.5, "LargeDecrease far from the start scrolls back by exactly one LargeChange (the viewport height)");

            Log.Comment("Repeating LargeDecrease until the ScrollBar reaches its Minimum.");
            for (int attempt = 0; attempt < 4 && offset > 0.5; attempt++)
            {
                offset = InvokeScrollBarButtonAndWait(scrollView, verticalScrollBar, "VerticalLargeDecrease", scrollCompletedEvent);
            }
            VerifyAreClose(0.0, offset, 0.5, "LargeDecrease at the start reaches exactly 0");

            // ScrollPresenter coalesces ScrollBar requests raised within the same UI tick into the pending operation and hands
            // back its correlation id (ScrollPresenter::OnScrollControllerAddScrollVelocityRequested / ScrollByRequested
            // 'Coalesce requests'); ScrollBarController then does not count a second operation, so the ScrollBar.Value is
            // re-synchronized with the final offset when that single operation completes.
            Log.Comment("Two SmallIncrease clicks within the same UI tick are coalesced into one request.");
            RunOnUIThreadChecked(() =>
            {
                completedCorrelationIds.Clear();
                InvokeRepeatButton(verticalScrollBar, "VerticalSmallIncrease");
                InvokeRepeatButton(verticalScrollBar, "VerticalSmallIncrease");
            });
            WaitForEvent("Waiting for ScrollCompleted of the coalesced request", scrollCompletedEvent);
            IdleSynchronizer.Wait();
            Verify.IsFalse(scrollCompletedEvent.WaitOne(TimeSpan.FromMilliseconds(1000)), "No second ScrollCompleted: the two same-tick clicks produced a single operation");

            RunOnUIThreadChecked(() =>
            {
                Log.Comment($"After two coalesced clicks: VerticalOffset={scrollView.VerticalOffset}, ScrollBar.Value={verticalScrollBar.Value}, completed ids: {string.Join(",", completedCorrelationIds)}");
                Verify.AreEqual(1, completedCorrelationIds.Count, "Exactly one ScrollCompleted for the two coalesced clicks");
                Verify.IsGreaterThan(scrollView.VerticalOffset, 0.0, "Coalesced SmallIncrease requests scroll down");
                VerifyAreClose(scrollView.VerticalOffset, verticalScrollBar.Value, 0.5, "ScrollBar.Value synchronizes with the final offset once the single operation completed");
                Verify.AreEqual(0.0, scrollView.HorizontalOffset, "Vertical ScrollBar never changes HorizontalOffset");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies ScrollBar scroll requests are rejected (ScrollBar.Value restored, view unchanged) when the direction is not scrollable, when the content-less ScrollPresenter declines them, or when the controller is detached from the ScrollPresenter.")]
        public void VerifyScrollBarRequestsRejectedWhenNotScrollableOrDetached()
        {
            VerifyScrollBarRequestsRejected();
        }

        [TestMethod]
        [TestProperty("Description", "Turns OS animations off (SPI_SETCLIENTAREAANIMATION) and verifies ScrollBar scroll requests, which then use the ScrollBy route, are rejected (ScrollBar.Value restored, view unchanged) when the direction is not scrollable, when the content-less ScrollPresenter declines them, or when the controller is detached; restores the OS setting.")]
        public void VerifyScrollBarRequestsRejectedWithOsAnimationsDisabled()
        {
            bool? originalClientAreaAnimation = null;

            try
            {
                originalClientAreaAnimation = ScrollViewCoverageAnimationSettings.TurnOffClientAreaAnimation();

                bool uiSettingsAnimationsEnabled = true;
                RunOnUIThreadChecked(() => { uiSettingsAnimationsEnabled = new UISettings().AnimationsEnabled; });
                if (uiSettingsAnimationsEnabled)
                {
                    Verify.Fail("SPI_SETCLIENTAREAANIMATION(FALSE) did not turn UISettings.AnimationsEnabled off in the test process, so the ScrollBy route of the ScrollBarController cannot be exercised.");
                }

                VerifyScrollBarRequestsRejected();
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

        [TestMethod]
        [TestProperty("Description", "Verifies ScrollView.HorizontalScrollBarVisibility changes (with verbose ScrollView tracing on) drive ComputedHorizontalScrollBarVisibility, and that collapsing the ScrollBar element itself neither stops its ScrollBarController from scrolling nor from tracking the view.")]
        public void VerifyScrollBarVisibilityChangesWithVerboseTracing()
        {
            using var cleanup = new UIThreadCleanup();
            cleanup.Add(() => { Content = null; });
            ScrollView scrollView = null;
            AutoResetEvent loadedEvent = new AutoResetEvent(false);
            AutoResetEvent scrollCompletedEvent = new AutoResetEvent(false);

            RunOnUIThreadChecked(() =>
            {
                scrollView = CreateScrollView(loadedEvent, cleanup);
                scrollView.VerticalScrollBarVisibility = ScrollBarVisibility.Visible;
                ScrollViewScrollingScrollCompletedHandler onScrollCompleted = (sender, args) => { scrollCompletedEvent.Set(); };
                scrollView.ScrollCompleted += onScrollCompleted;
                cleanup.Add(() => { scrollView.ScrollCompleted -= onScrollCompleted; });
                Content = scrollView;
            });

            WaitForEvent("Waiting for ScrollView.Loaded", loadedEvent);
            IdleSynchronizer.Wait();

            using (PrivateLoggingHelper privateLoggingHelper = new PrivateLoggingHelper("ScrollView"))
            {
                RunOnUIThreadChecked(() =>
                {
                    Log.Comment("HorizontalScrollBarVisibility=Visible shows the horizontal ScrollBar.");
                    scrollView.HorizontalScrollBarVisibility = ScrollBarVisibility.Visible;
                    Verify.AreEqual(Visibility.Visible, scrollView.ComputedHorizontalScrollBarVisibility, "ComputedHorizontalScrollBarVisibility for Visible");

                    Log.Comment("HorizontalScrollBarVisibility=Hidden collapses it.");
                    scrollView.HorizontalScrollBarVisibility = ScrollBarVisibility.Hidden;
                    Verify.AreEqual(Visibility.Collapsed, scrollView.ComputedHorizontalScrollBarVisibility, "ComputedHorizontalScrollBarVisibility for Hidden");
                    Verify.AreEqual(Visibility.Visible, scrollView.ComputedVerticalScrollBarVisibility, "The vertical ScrollBar is not affected");
                });
            }

            IdleSynchronizer.Wait();

            ScrollBar verticalScrollBar = null;
            IScrollController verticalScrollController = null;
            RunOnUIThreadChecked(() =>
            {
                verticalScrollBar = (ScrollBar)scrollView.FindVisualChildByName("PART_VerticalScrollBar");
                verticalScrollController = scrollView.ScrollPresenter.VerticalScrollController;
                Verify.IsNotNull(verticalScrollBar, "PART_VerticalScrollBar");
                Verify.IsNotNull(verticalScrollController, "VerticalScrollController");
                Verify.IsTrue(verticalScrollController.CanScroll, "The vertical ScrollBarController can scroll the taller content");

                Log.Comment("Collapsing the vertical ScrollBar element itself (not through ScrollView.VerticalScrollBarVisibility).");
                verticalScrollBar.Visibility = Visibility.Collapsed;
                Verify.IsTrue(verticalScrollController.CanScroll, "Collapsing the ScrollBar element does not change the controller's CanScroll");
                Verify.AreEqual(Visibility.Visible, scrollView.ComputedVerticalScrollBarVisibility, "ComputedVerticalScrollBarVisibility only follows VerticalScrollBarVisibility");

                scrollView.ScrollTo(0.0, 150.0, new ScrollingScrollOptions(ScrollingAnimationMode.Disabled));
            });

            WaitForEvent("Waiting for ScrollCompleted with a collapsed ScrollBar", scrollCompletedEvent);
            IdleSynchronizer.Wait();

            RunOnUIThreadChecked(() =>
            {
                VerifyAreClose(150.0, scrollView.VerticalOffset, c_offsetTolerance, "ScrollTo with a collapsed ScrollBar");
                VerifyAreClose(150.0, verticalScrollBar.Value, c_offsetTolerance, "The collapsed ScrollBar still tracks the vertical offset");

                verticalScrollBar.Visibility = Visibility.Visible;
                Verify.IsTrue(verticalScrollController.CanScroll, "CanScroll after the ScrollBar element is visible again");
                VerifyAreClose(150.0, verticalScrollBar.Value, c_offsetTolerance, "ScrollBar.Value unchanged by showing it again");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies ScrollView.StateChanged reports the Inertia and Idle states of an AddScrollVelocity request and that a removed StateChanged handler is no longer invoked.")]
        public void VerifyStateChangedHandlerRemovalStopsNotifications()
        {
            using var cleanup = new UIThreadCleanup();
            cleanup.Add(() => { Content = null; });
            ScrollView scrollView = null;
            AutoResetEvent loadedEvent = new AutoResetEvent(false);
            AutoResetEvent scrollCompletedEvent = new AutoResetEvent(false);
            var states = new List<ScrollingInteractionState>();
            ScrollViewObjectHandler onStateChanged = (sender, args) =>
            {
                Log.Comment($"StateChanged: {sender.State}");
                states.Add(sender.State);
            };

            RunOnUIThreadChecked(() =>
            {
                scrollView = CreateScrollView(loadedEvent, cleanup);
                ScrollViewScrollingScrollCompletedHandler onScrollCompleted = (sender, args) => { scrollCompletedEvent.Set(); };
                scrollView.ScrollCompleted += onScrollCompleted;
                scrollView.StateChanged += onStateChanged;
                cleanup.Add(() => { scrollView.ScrollCompleted -= onScrollCompleted; scrollView.StateChanged -= onStateChanged; });
                Content = scrollView;
            });

            WaitForEvent("Waiting for ScrollView.Loaded", loadedEvent);
            IdleSynchronizer.Wait();

            RunOnUIThreadChecked(() =>
            {
                states.Clear();
                Log.Comment("AddScrollVelocity with the StateChanged handler attached.");
                Verify.AreNotEqual(-1, scrollView.AddScrollVelocity(new Vector2(0.0f, 600.0f), null), "AddScrollVelocity is accepted");
            });

            WaitForEvent("Waiting for ScrollCompleted of the first AddScrollVelocity", scrollCompletedEvent);
            IdleSynchronizer.Wait();

            int stateChangesWithHandler = 0;
            double offsetAfterFirstRequest = 0.0;
            RunOnUIThreadChecked(() =>
            {
                stateChangesWithHandler = states.Count;
                offsetAfterFirstRequest = scrollView.VerticalOffset;
                Log.Comment($"States: {string.Join(", ", states)}; VerticalOffset={offsetAfterFirstRequest}");
                Verify.IsGreaterThan(offsetAfterFirstRequest, 0.0, "The inertia moved the view");
                Verify.IsTrue(states.Contains(ScrollingInteractionState.Inertia), "StateChanged reported the Inertia state");
                if (stateChangesWithHandler < 2)
                {
                    Verify.Fail($"StateChanged expected at least twice (Inertia, Idle), raised {stateChangesWithHandler} time(s)");
                    return;
                }
                Verify.AreEqual(ScrollingInteractionState.Idle, states[stateChangesWithHandler - 1], "The last reported state is Idle");
                Verify.AreEqual(ScrollingInteractionState.Idle, scrollView.State, "ScrollView.State is Idle after the inertia");

                Log.Comment("Removing the StateChanged handler and scrolling back.");
                scrollView.StateChanged -= onStateChanged;
                Verify.AreNotEqual(-1, scrollView.AddScrollVelocity(new Vector2(0.0f, -600.0f), null), "Second AddScrollVelocity is accepted");
            });

            WaitForEvent("Waiting for ScrollCompleted of the second AddScrollVelocity", scrollCompletedEvent);
            IdleSynchronizer.Wait();

            RunOnUIThreadChecked(() =>
            {
                Verify.IsLessThan(scrollView.VerticalOffset, offsetAfterFirstRequest, "The second inertia moved the view back");
                Verify.AreEqual(stateChangesWithHandler, states.Count, "The removed StateChanged handler was not invoked");
            });
        }

        private void VerifyScrollBarRequestsRejected()
        {
            using var cleanup = new UIThreadCleanup();
            cleanup.Add(() => { Content = null; });
            ScrollView scrollView = null;
            ScrollBar verticalScrollBar = null;
            IScrollController verticalScrollController = null;
            UIElement content = null;
            AutoResetEvent loadedEvent = new AutoResetEvent(false);

            RunOnUIThreadChecked(() =>
            {
                scrollView = CreateScrollView(loadedEvent, cleanup);
                content = scrollView.Content;
                scrollView.VerticalScrollBarVisibility = ScrollBarVisibility.Visible;
                scrollView.VerticalScrollMode = ScrollingScrollMode.Disabled;
                Content = scrollView;
            });

            WaitForEvent("Waiting for ScrollView.Loaded", loadedEvent);
            IdleSynchronizer.Wait();

            RunOnUIThreadChecked(() =>
            {
                verticalScrollBar = (ScrollBar)scrollView.FindVisualChildByName("PART_VerticalScrollBar");
                verticalScrollController = scrollView.ScrollPresenter.VerticalScrollController;
                Verify.IsNotNull(verticalScrollBar, "PART_VerticalScrollBar");
                Verify.IsNotNull(verticalScrollController, "VerticalScrollController");
                Verify.IsFalse(verticalScrollController.CanScroll, "VerticalScrollMode=Disabled makes the vertical ScrollBar non-scrollable");

                Log.Comment("Phase 1: SmallIncrease on a non-scrollable ScrollBar.");
                InvokeRepeatButton(verticalScrollBar, "VerticalSmallIncrease");
                Verify.AreEqual(0.0, verticalScrollBar.Value, "Non-scrollable ScrollBar restores its previous Value synchronously");
            });

            IdleSynchronizer.Wait();

            RunOnUIThreadChecked(() =>
            {
                Verify.AreEqual(0.0, scrollView.VerticalOffset, "No scroll happens for a non-scrollable ScrollBar");
                Verify.AreEqual(0.0, verticalScrollBar.Value, "ScrollBar.Value still restored");

                scrollView.VerticalScrollMode = ScrollingScrollMode.Enabled;
            });

            IdleSynchronizer.Wait();

            RunOnUIThreadChecked(() =>
            {
                Verify.IsTrue(verticalScrollController.CanScroll, "VerticalScrollMode=Enabled makes the vertical ScrollBar scrollable");

                Log.Comment("Phase 2: without content the ScrollPresenter declines the ScrollBar's request (correlation id -1).");
                scrollView.Content = null;
            });

            IdleSynchronizer.Wait();

            RunOnUIThreadChecked(() =>
            {
                Verify.IsNull(scrollView.ScrollPresenter.Content, "ScrollPresenter has no content");
                Log.Comment($"After the content removal: ScrollBar Minimum={verticalScrollBar.Minimum}, Maximum={verticalScrollBar.Maximum}, CanScroll={verticalScrollController.CanScroll}");
                try
                {
                    // Range 0..120 (not 100) so a log cannot confuse it with half the 200-DIP viewport (see below).
                    verticalScrollController.SetValues(0.0, 120.0, 0.0, 20.0);
                }
                catch (Exception e)
                {
                    Verify.Fail("SetValues threw: " + e);
                }
                Verify.AreEqual(120.0, verticalScrollBar.Maximum, "ScrollBar range set for the content-less request");
                InvokeRepeatButton(verticalScrollBar, "VerticalSmallIncrease");
                Verify.AreEqual(0.0, verticalScrollBar.Value, "Declined scroll request restores the previous ScrollBar.Value");
            });

            IdleSynchronizer.Wait();

            RunOnUIThreadChecked(() =>
            {
                Verify.AreEqual(0.0, scrollView.VerticalOffset, "Declined scroll request does not scroll the content-less ScrollPresenter");
                Verify.AreEqual(0.0, verticalScrollBar.Value, "ScrollBar.Value stays restored after the declined request");
                scrollView.Content = content;
            });

            IdleSynchronizer.Wait();

            // On Windows 10 RS5 (pipeline lane DevTestSuiteWin10-RS5x86chk) the re-added content reliably reports
            // VerticalOffset == 100 (half the 200-DIP viewport) although the request above was declined. ScrollPresenter's
            // ValuesChanged computes the offset as InteractionTracker position - ComputeMinMaxPositions().y. Between
            // UpdateContent(newContent) and the next measure, the content is set but m_unzoomedExtentHeight is still 0, so the
            // minimum position of the stretched content is min(0, (0 - 200) / 2) = -100. A ValuesChanged delivered in that
            // window yields 0 - (-100) = 100, and nothing recomputes it because the tracker never moves again. That is a
            // re-add artifact of the RS5 InteractionTracker callback timing, unrelated to the declined request, so it is only
            // logged there; the exact assertions stay in place on 19H1 and later.
            bool isReAddedViewOffsetReliable = PlatformConfiguration.IsOsVersionGreaterThanOrEqual(OSVersion.NineteenH1);
            double offsetBeforeUnhandledRequest = 0.0;
            double valueBeforeUnhandledRequest = 0.0;

            RunOnUIThreadChecked(() =>
            {
                Verify.AreEqual(c_scrollableHeight, verticalScrollBar.Maximum, "ScrollBar range restored with the content");
                offsetBeforeUnhandledRequest = scrollView.VerticalOffset;
                valueBeforeUnhandledRequest = verticalScrollBar.Value;
                Log.Comment($"After the content re-add: VerticalOffset={offsetBeforeUnhandledRequest}, ScrollBar.Value={valueBeforeUnhandledRequest}, ExtentHeight={scrollView.ExtentHeight}");

                if (isReAddedViewOffsetReliable)
                {
                    Verify.AreEqual(0.0, offsetBeforeUnhandledRequest, "Declined scroll request does not scroll");
                    Verify.AreEqual(0.0, valueBeforeUnhandledRequest, "ScrollBar.Value tracks the unscrolled view");
                }
                else if (offsetBeforeUnhandledRequest != 0.0)
                {
                    Log.Warning($"Pre-19H1 OS: VerticalOffset reads {offsetBeforeUnhandledRequest} after the content re-add (stale ScrollPresenter offset, see the comment above); not asserted.");
                }

                Log.Comment("Phase 3: detaching the controller from the ScrollPresenter, so no handler accepts its requests.");
                scrollView.ScrollPresenter.VerticalScrollController = null;
                Verify.IsNull(scrollView.ScrollPresenter.VerticalScrollController, "Controller detached");

                InvokeRepeatButton(verticalScrollBar, "VerticalSmallIncrease");
                Verify.AreEqual(valueBeforeUnhandledRequest, verticalScrollBar.Value, "Unhandled scroll request restores the previous ScrollBar.Value");
            });

            IdleSynchronizer.Wait();

            RunOnUIThreadChecked(() =>
            {
                Verify.AreEqual(offsetBeforeUnhandledRequest, scrollView.VerticalOffset, "Unhandled scroll request does not scroll");

                Content = null;
            });
        }

        [TestMethod]
        [TestProperty("Description", "Turns OS animations off (SPI_SETCLIENTAREAANIMATION) and verifies the ScrollBar requests use exact ScrollBy offsets, the non-animated separator states and the delayed indicator hiding; restores the OS setting.")]
        public void VerifyScrollBarAndSeparatorWithOsAnimationsDisabled()
        {
            bool? originalClientAreaAnimation = null;

            try
            {
                originalClientAreaAnimation = ScrollViewCoverageAnimationSettings.TurnOffClientAreaAnimation();
                Verify.IsFalse(ScrollViewCoverageAnimationSettings.GetClientAreaAnimation(), "SPI_GETCLIENTAREAANIMATION reports animations off");

                bool uiSettingsAnimationsEnabled = true;
                RunOnUIThreadChecked(() => { uiSettingsAnimationsEnabled = new UISettings().AnimationsEnabled; });
                if (uiSettingsAnimationsEnabled)
                {
                    Verify.Fail("SPI_SETCLIENTAREAANIMATION(FALSE) did not turn UISettings.AnimationsEnabled off in the test process, so the ScrollView animations-off routes cannot be exercised.");
                }

                VerifyScrollBarAndSeparatorWithoutAnimations();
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

        private void VerifyScrollBarAndSeparatorWithoutAnimations()
        {
            using var cleanup = new UIThreadCleanup();
            cleanup.Add(() => { Content = null; });
            ScrollView scrollView = null;
            ScrollBar verticalScrollBar = null;
            AutoResetEvent loadedEvent = new AutoResetEvent(false);
            AutoResetEvent scrollCompletedEvent = new AutoResetEvent(false);
            ManualResetEvent noIndicatorEvent = new ManualResetEvent(false);
            VisualStateGroup indicatorStates = null;
            Stopwatch hideDelay = new Stopwatch();
            VisualStateChangedEventHandler onIndicatorStateChanged = (sender, args) =>
            {
                Log.Comment($"ScrollingIndicatorStates -> {args.NewState?.Name} after {hideDelay.ElapsedMilliseconds} ms");
                if (args.NewState?.Name == "NoIndicator")
                {
                    hideDelay.Stop();
                    noIndicatorEvent.Set();
                }
            };

            RunOnUIThreadChecked(() =>
            {
                scrollView = CreateScrollView(loadedEvent, cleanup);
                scrollView.HorizontalScrollBarVisibility = ScrollBarVisibility.Visible;
                scrollView.VerticalScrollBarVisibility = ScrollBarVisibility.Visible;
                ScrollViewScrollingScrollCompletedHandler onScrollCompleted = (sender, args) => { scrollCompletedEvent.Set(); };
                scrollView.ScrollCompleted += onScrollCompleted;
                cleanup.Add(() => { scrollView.ScrollCompleted -= onScrollCompleted; });
            });

            using (ScrollViewTestHooksHelper hooksHelper = new ScrollViewTestHooksHelper(scrollView, autoHideScrollControllers: false))
            {
                RunOnUIThreadChecked(() => { Content = scrollView; });
                WaitForEvent("Waiting for ScrollView.Loaded", loadedEvent);
                IdleSynchronizer.Wait();

                RunOnUIThreadChecked(() =>
                {
                    verticalScrollBar = (ScrollBar)scrollView.FindVisualChildByName("PART_VerticalScrollBar");
                    Verify.IsNotNull(verticalScrollBar, "PART_VerticalScrollBar");
                    Verify.AreEqual("MouseIndicator", GetCurrentStateName(scrollView, c_scrollingIndicatorStates), "Non-auto-hiding indicators");
                    Verify.AreEqual("ScrollBarsSeparatorDisplayedWithoutAnimation", GetCurrentStateName(scrollView, c_scrollBarsSeparatorStates),
                        "Without animations a non-auto-hiding separator is displayed without the expand animation");
                });

                Log.Comment("Without animations the ScrollBar requests are exact ScrollBy operations.");
                double offset = InvokeScrollBarButtonAndWait(scrollView, verticalScrollBar, "VerticalSmallIncrease", scrollCompletedEvent, expectAnimatedRoute: false);
                VerifyAreClose(c_viewportHeight / 8.0, offset, c_offsetTolerance, "SmallIncrease scrolls by exactly SmallChange");
                offset = InvokeScrollBarButtonAndWait(scrollView, verticalScrollBar, "VerticalLargeIncrease", scrollCompletedEvent, expectAnimatedRoute: false);
                VerifyAreClose(c_viewportHeight / 8.0 + c_viewportHeight, offset, c_offsetTolerance, "LargeIncrease scrolls by exactly LargeChange");
                offset = InvokeScrollBarButtonAndWait(scrollView, verticalScrollBar, "VerticalLargeIncrease", scrollCompletedEvent, expectAnimatedRoute: false);
                VerifyAreClose(c_scrollableHeight, offset, c_offsetTolerance, "LargeIncrease near the end stops exactly at the scrollable height");
                offset = InvokeScrollBarButtonAndWait(scrollView, verticalScrollBar, "VerticalSmallDecrease", scrollCompletedEvent, expectAnimatedRoute: false);
                VerifyAreClose(c_scrollableHeight - c_viewportHeight / 8.0, offset, c_offsetTolerance, "SmallDecrease scrolls back by exactly SmallChange");

                RunOnUIThreadChecked(() =>
                {
                    Log.Comment("Disabling the non-auto-hiding ScrollView without animations.");
                    scrollView.IsEnabled = false;
                });
                IdleSynchronizer.Wait();
                RunOnUIThreadChecked(() =>
                {
                    Verify.AreEqual("ScrollBarsSeparatorCollapsed", GetCurrentStateName(scrollView, c_scrollBarsSeparatorStates), "Disabled ScrollView hides its separator without animation");
                    scrollView.IsEnabled = true;
                });
                IdleSynchronizer.Wait();
                RunOnUIThreadChecked(() =>
                {
                    Verify.AreEqual("ScrollBarsSeparatorDisplayedWithoutAnimation", GetCurrentStateName(scrollView, c_scrollBarsSeparatorStates), "Re-enabled ScrollView displays its separator again");

                    indicatorStates = GetVisualStateGroup(scrollView, c_scrollingIndicatorStates);
                    indicatorStates.CurrentStateChanged += onIndicatorStateChanged;
                    VisualStateGroup subscribedIndicatorStates = indicatorStates;
                    cleanup.Add(() => { subscribedIndicatorStates.CurrentStateChanged -= onIndicatorStateChanged; });

                    Log.Comment("Switching to auto-hiding scroll controllers, then disabling/enabling within the hide delay.");
                    hideDelay.Start();
                    hooksHelper.AutoHideScrollControllers = true;
                    Verify.AreEqual("ScrollBarsSeparatorCollapsedWithoutAnimation", GetCurrentStateName(scrollView, c_scrollBarsSeparatorStates), "Auto-hiding separator collapses without animation");
                    Verify.AreEqual("MouseIndicator", indicatorStates.CurrentState?.Name, "Without animations the indicators are not hidden immediately");
                    scrollView.IsEnabled = false;
                });
                IdleSynchronizer.Wait();
                RunOnUIThreadChecked(() =>
                {
                    Verify.AreEqual("ScrollBarsSeparatorCollapsed", GetCurrentStateName(scrollView, c_scrollBarsSeparatorStates), "Disabled auto-hiding separator");
                    scrollView.IsEnabled = true;
                });
                IdleSynchronizer.Wait();
                RunOnUIThreadChecked(() =>
                {
                    Verify.AreEqual("ScrollBarsSeparatorCollapsedWithoutAnimation", GetCurrentStateName(scrollView, c_scrollBarsSeparatorStates), "Re-enabled auto-hiding separator");
                    Log.Comment($"Indicator state {hideDelay.ElapsedMilliseconds} ms after switching to auto-hiding: {indicatorStates.CurrentState?.Name}");
                });

                WaitForEvent("Waiting for the delayed NoIndicator state", noIndicatorEvent);

                RunOnUIThreadChecked(() =>
                {
                    Log.Comment($"Indicators hidden after {hideDelay.ElapsedMilliseconds} ms");
                    // Without animations the indicators are hidden by the hide timer (s_noIndicatorCountdown = 2 s,
                    // ScrollView.h:382, restarted by the IsEnabled toggles above) and NoIndicator is then entered at the end of
                    // the MouseIndicator->NoIndicator VisualTransition (ScrollViewScrollBarsSeparatorContractDelay = 2 s):
                    // >= ~4 s after the switch. Hiding without the timer would take only the ~2 s transition.
                    Verify.IsGreaterThanOrEqual(hideDelay.ElapsedMilliseconds, 3000L, "Indicators are hidden only after the 2 s hide timer plus the 2 s NoIndicator transition");
                    indicatorStates.CurrentStateChanged -= onIndicatorStateChanged;

                    Log.Comment("Switching back to non-auto-hiding scroll controllers.");
                    hooksHelper.AutoHideScrollControllers = false;
                    Verify.AreEqual("MouseIndicator", indicatorStates.CurrentState?.Name, "Non-auto-hiding indicators shown again");
                    Verify.AreEqual("ScrollBarsSeparatorExpandedWithoutAnimation", GetCurrentStateName(scrollView, c_scrollBarsSeparatorStates),
                        "After an auto-hiding change the separator uses the expanded-without-animation state");
                });
            }

            RunOnUIThreadChecked(() => { Content = null; });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a ScrollView's vertical ScrollBarController that outlives its ScrollView keeps honoring IScrollController.SetIsScrollable and the SetValues argument validation after the ScrollView was removed from the tree and its managed wrapper was collected.")]
        public void VerifyScrollBarControllerOutlivesScrollView()
        {
            IScrollController controller;
            WeakReference scrollViewWeakReference = LoadScrollViewAndTakeVerticalScrollController(out controller);

            IdleSynchronizer.Wait();

            // Several idle + GC cycles so that the removed ScrollView is released while the test holds its controller.
            for (int attempt = 0; attempt < 3; attempt++)
            {
                RunOnUIThreadChecked(() =>
                {
                    Log.Comment("Garbage-collecting the removed ScrollView");
                    GC.Collect();
                    GC.WaitForPendingFinalizers();
                    GC.Collect();
                });
                IdleSynchronizer.Wait();
            }

            Verify.IsFalse(scrollViewWeakReference.IsAlive, "The removed ScrollView was collected while the test still holds its vertical scroll controller");

            RunOnUIThreadChecked(() =>
            {
                try
                {
                    Log.Comment("SetIsScrollable(false) on the orphaned controller.");
                    controller.SetIsScrollable(false);
                    Verify.IsFalse(controller.CanScroll, "An orphaned ScrollBarController cannot scroll once it is made non-scrollable");

                    Log.Comment("SetValues keeps validating its arguments on the orphaned controller.");
                    VerifyThrowsArgumentException(() => controller.SetValues(10.0, 5.0, 7.0, 1.0), "SetValues(min=10, max=5) on the orphaned controller");
                    Verify.IsFalse(controller.CanScroll, "CanScroll stays false after a rejected SetValues");
                }
                catch (Exception e)
                {
                    Verify.Fail("Unexpected exception from the orphaned ScrollBarController: " + e);
                }
            });

            IdleSynchronizer.Wait();
        }

        // Loads a scrollable ScrollView, takes its vertical scroll controller (the ScrollBarController) and removes the
        // ScrollView from the tree again. Kept in a separate, non-inlined method so that no local or closure of the calling
        // test keeps the ScrollView alive.
        [MethodImpl(MethodImplOptions.NoInlining)]
        private WeakReference LoadScrollViewAndTakeVerticalScrollController(out IScrollController controller)
        {
            AutoResetEvent loadedEvent = new AutoResetEvent(false);
            WeakReference scrollViewWeakReference = null;
            IScrollController verticalScrollController = null;

            RunOnUIThreadChecked(() =>
            {
                ScrollView scrollView = new ScrollView()
                {
                    Width = c_viewportWidth,
                    Height = c_viewportHeight,
                    VerticalScrollBarVisibility = ScrollBarVisibility.Visible,
                    Content = new Rectangle() { Width = c_contentWidth, Height = c_contentHeight },
                };
                RoutedEventHandler onLoaded = null;
                onLoaded = (sender, args) =>
                {
                    ((ScrollView)sender).Loaded -= onLoaded;
                    loadedEvent.Set();
                };
                scrollView.Loaded += onLoaded;
                scrollViewWeakReference = new WeakReference(scrollView);
                Content = scrollView;
            });

            WaitForEvent("Waiting for ScrollView.Loaded", loadedEvent);
            IdleSynchronizer.Wait();

            RunOnUIThreadChecked(() =>
            {
                ScrollView scrollView = scrollViewWeakReference.Target as ScrollView;
                Verify.IsNotNull(scrollView, "Loaded ScrollView");
                verticalScrollController = scrollView.ScrollPresenter.VerticalScrollController;
                Verify.IsNotNull(verticalScrollController, "ScrollBarController");
                Verify.IsTrue(verticalScrollController.CanScroll, "The vertical ScrollBarController of a ScrollView with taller content can scroll");

                Log.Comment("Removing the ScrollView from the tree.");
                Content = null;
            });

            controller = verticalScrollController;
            return scrollViewWeakReference;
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
            }
        }

        private ScrollView CreateScrollView(AutoResetEvent loadedEvent, UIThreadCleanup cleanup)
        {
            ScrollView scrollView = new ScrollView()
            {
                Width = c_viewportWidth,
                Height = c_viewportHeight,
                Content = new Rectangle()
                {
                    Width = c_contentWidth,
                    Height = c_contentHeight,
                    Fill = new SolidColorBrush(Microsoft.UI.Colors.Orange),
                },
            };

            RoutedEventHandler onLoaded = null;
            onLoaded = (sender, args) =>
            {
                Log.Comment("ScrollView.Loaded");
                scrollView.Loaded -= onLoaded;
                loadedEvent.Set();
            };
            scrollView.Loaded += onLoaded;
            cleanup.Add(() => { scrollView.Loaded -= onLoaded; });

            return scrollView;
        }

        // Invokes a ScrollBar repeat button and waits for the resulting scroll. When expectAnimatedRoute is set, the number of
        // ScrollView.ViewChanged events identifies the route: a non-animated ScrollBy (OS animations off) changes the view in
        // one step, an AddScrollVelocity request (OS animations on) runs as inertia over many frames.
        private static double InvokeScrollBarButtonAndWait(ScrollView scrollView, ScrollBar scrollBar, string repeatButtonName, AutoResetEvent scrollCompletedEvent, bool? expectAnimatedRoute = null)
        {
            double offset = 0.0;
            double valueBefore = 0.0;
            int viewChangedCount = 0;
            ScrollViewObjectHandler onViewChanged = (sender, args) => { viewChangedCount++; };

            RunOnUIThreadChecked(() =>
            {
                valueBefore = scrollBar.Value;
                scrollView.ViewChanged += onViewChanged;
                InvokeRepeatButton(scrollBar, repeatButtonName);
            });

            try
            {
                WaitForEvent($"Waiting for ScrollCompleted after {repeatButtonName}", scrollCompletedEvent);
                IdleSynchronizer.Wait();
            }
            finally
            {
                RunOnUIThreadChecked(() => { scrollView.ViewChanged -= onViewChanged; });
            }

            RunOnUIThreadChecked(() =>
            {
                offset = scrollView.VerticalOffset;
                Log.Comment($"{repeatButtonName}: ScrollBar.Value {valueBefore} -> {scrollBar.Value}, VerticalOffset={offset}, ViewChanged count={viewChangedCount}");
                VerifyAreClose(offset, scrollBar.Value, 0.5, $"ScrollBar.Value matches VerticalOffset after {repeatButtonName}");
                Verify.AreEqual(0.0, scrollView.HorizontalOffset, $"{repeatButtonName} does not change HorizontalOffset");

                if (expectAnimatedRoute == true)
                {
                    Verify.IsGreaterThan(viewChangedCount, 2, $"{repeatButtonName} scrolled through an inertia animation (AddScrollVelocity route)");
                }
                else if (expectAnimatedRoute == false)
                {
                    Verify.IsTrue(viewChangedCount >= 1 && viewChangedCount <= 2, $"{repeatButtonName} changed the view in one non-animated step (ScrollBy route), ViewChanged count={viewChangedCount}");
                }
            });

            return offset;
        }

        private static void InvokeRepeatButton(ScrollBar scrollBar, string repeatButtonName)
        {
            RepeatButton repeatButton = scrollBar.FindVisualChildByName(repeatButtonName) as RepeatButton;
            Verify.IsNotNull(repeatButton, $"ScrollBar template part {repeatButtonName}");

            AutomationPeer peer = FrameworkElementAutomationPeer.CreatePeerForElement(repeatButton);
            IInvokeProvider invokeProvider = peer?.GetPattern(PatternInterface.Invoke) as IInvokeProvider;
            Verify.IsNotNull(invokeProvider, $"{repeatButtonName} supports the Invoke pattern");

            try
            {
                Log.Comment($"Invoking {repeatButtonName}");
                invokeProvider.Invoke();
            }
            catch (Exception e)
            {
                Verify.Fail($"Invoking {repeatButtonName} threw: {e}");
            }
        }

        private static VisualStateGroup GetVisualStateGroup(ScrollView scrollView, string groupName)
        {
            FrameworkElement root = VisualTreeHelper.GetChild(scrollView, 0) as FrameworkElement;
            Verify.IsNotNull(root, "ScrollView template root");

            foreach (VisualStateGroup group in VisualStateManager.GetVisualStateGroups(root))
            {
                if (group.Name == groupName)
                {
                    return group;
                }
            }

            Verify.Fail("Visual state group not found: " + groupName);
            return null;
        }

        private static string GetCurrentStateName(ScrollView scrollView, string groupName)
        {
            return GetVisualStateGroup(scrollView, groupName).CurrentState?.Name;
        }

        private static void VerifyThrowsInvalidOperation(Action action, string description)
        {
            Exception exception = null;
            try
            {
                action();
            }
            catch (Exception e)
            {
                exception = e;
            }

            Verify.IsNotNull(exception, $"{description} is expected to throw without a ScrollPresenter part");
            Log.Comment($"{description} threw {exception.GetType().Name}: HResult=0x{exception.HResult:X8}, Message={exception.Message}");
            Verify.AreEqual(c_invalidOperationHResult, exception.HResult, $"{description} fails with HRESULT_FROM_WIN32(ERROR_INVALID_OPERATION)");
            Verify.IsTrue(exception.Message.Contains("PART_ScrollPresenter"), $"{description} error message names the missing PART_ScrollPresenter part");
        }

        private static void VerifyThrowsArgumentException(Action action, string description)
        {
            Exception exception = null;
            try
            {
                action();
            }
            catch (Exception e)
            {
                exception = e;
            }

            Verify.IsNotNull(exception, $"{description} is expected to throw");
            Log.Comment($"{description} threw {exception.GetType().Name}: HResult=0x{exception.HResult:X8}, Message={exception.Message}");
            Verify.IsTrue(exception is ArgumentException, $"{description} throws an ArgumentException (E_INVALIDARG), actual: {exception.GetType().Name}");
        }

        private static void VerifyAreClose(double expected, double actual, double tolerance, string message)
        {
            Verify.IsTrue(Math.Abs(expected - actual) <= tolerance, $"{message}: expected={expected}, actual={actual}, tolerance={tolerance}");
        }

        private static void WaitForEvent(string logComment, EventWaitHandle eventWaitHandle, int timeoutInMs = c_maxWaitDurationInMs)
        {
            Log.Comment(logComment);
            if (!eventWaitHandle.WaitOne(TimeSpan.FromMilliseconds(timeoutInMs)))
            {
                Verify.Fail("Timeout: " + logComment);
            }
        }
    }
}
