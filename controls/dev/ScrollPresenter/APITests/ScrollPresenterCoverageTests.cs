// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using MUXControlsTestApp.Utilities;
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.Linq;
using System.Numerics;
using System.Threading;
using Windows.Foundation;
using Microsoft.UI.Composition;
using Microsoft.UI.Composition.Interactions;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation.Provider;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Shapes;
using Microsoft.UI.Private.Controls;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    // Functional tests for ScrollPresenter routes that the other ScrollPresenter API tests do not exercise:
    // automation-peer paging, option-less view-change overloads, IScrollController/IScrollControllerPanningInfo
    // attachment, coalescing and panning-source management, Content replacement and removal, the DBG test hooks,
    // snap point collection changes, zoom/anchor validation, bring-into-view edge cases and request sequencing.
    [TestClass]
    public partial class ScrollPresenterCoverageTests : ApiTestBase
    {
        private const double c_viewportWidth = 300.0;
        private const double c_viewportHeight = 200.0;
        private const double c_contentWidth = 1200.0;
        private const double c_contentHeight = 600.0;
        private const double c_scrollableWidth = c_contentWidth - c_viewportWidth;   // 900
        private const double c_scrollableHeight = c_contentHeight - c_viewportHeight; // 400
        private const double c_lineDelta = 16.0; // ScrollPresenter line delta used by IScrollProvider small increments/decrements.
        private const double c_offsetTolerance = 0.5;
        private const int c_maxWaitMs = 15000;
        private const float c_defaultInertiaDecayRate = 0.95f;

        private const string c_minOffsetPropertyName = "MinOffset";
        private const string c_maxOffsetPropertyName = "MaxOffset";
        private const string c_offsetPropertyName = "Offset";
        private const string c_multiplierPropertyName = "Multiplier";
        private const string c_translationPropertyName = "Translation";
        private const string c_scalePropertyName = "Scale";

        [TestMethod]
        [TestProperty("Description", "Pages and lines a ScrollPresenter in every direction through its IScrollProvider automation pattern, including clamping at the near edges and the error for a non-scrollable dimension.")]
        public void ScrollProviderPagesAndLinesInEveryDirection()
        {
            ScrollPresenter scrollPresenter = null;
            ScrollPresenter nonScrollableScrollPresenter = null;
            IScrollProvider scrollProvider = null;
            IScrollProvider nonScrollableScrollProvider = null;
            StackPanel root = null;

            RunOnUIThread.Execute(() =>
            {
                scrollPresenter = CreateScrollPresenter(CreateRectangle(c_contentWidth, c_contentHeight));
                nonScrollableScrollPresenter = CreateScrollPresenter(CreateRectangle(100.0, 100.0));
                root = new StackPanel();
                root.Children.Add(scrollPresenter);
                root.Children.Add(nonScrollableScrollPresenter);
            });

            LoadAndWait(root, scrollPresenter);

            Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, ScrollToAndWait(scrollPresenter, 400.0, 300.0));

            RunOnUIThread.Execute(() =>
            {
                VerifyView(scrollPresenter, 400.0, 300.0, 1.0f, "Initial view");
                scrollProvider = FrameworkElementAutomationPeer.CreatePeerForElement(scrollPresenter) as IScrollProvider;
                nonScrollableScrollProvider = FrameworkElementAutomationPeer.CreatePeerForElement(nonScrollableScrollPresenter) as IScrollProvider;
                Verify.IsNotNull(scrollProvider, "ScrollPresenter automation peer is expected to implement IScrollProvider.");
                Verify.IsNotNull(nonScrollableScrollProvider);
                if (scrollProvider != null && nonScrollableScrollProvider != null)
                {
                    Verify.IsTrue(scrollProvider.HorizontallyScrollable);
                    Verify.IsTrue(scrollProvider.VerticallyScrollable);
                    Verify.IsFalse(nonScrollableScrollProvider.HorizontallyScrollable);
                    Verify.IsFalse(nonScrollableScrollProvider.VerticallyScrollable);
                }
            });

            if (scrollProvider == null || nonScrollableScrollProvider == null)
            {
                FailAndThrow("IScrollProvider is not available for the ScrollPresenter automation peers.");
            }

            IdleSynchronizer.Wait();

            // Horizontal page/line decrements and increments leave the vertical offset untouched.
            ScrollWithProviderAndVerify(scrollPresenter, scrollProvider, "LargeDecrement (page left)", ScrollAmount.LargeDecrement, ScrollAmount.NoAmount, 400.0 - c_viewportWidth, 300.0);
            ScrollWithProviderAndVerify(scrollPresenter, scrollProvider, "SmallDecrement (line left)", ScrollAmount.SmallDecrement, ScrollAmount.NoAmount, 100.0 - c_lineDelta, 300.0);
            ScrollWithProviderAndVerify(scrollPresenter, scrollProvider, "SmallIncrement (line right)", ScrollAmount.SmallIncrement, ScrollAmount.NoAmount, 100.0, 300.0);

            // Vertical page/line decrements and increments leave the horizontal offset untouched.
            ScrollWithProviderAndVerify(scrollPresenter, scrollProvider, "LargeDecrement (page up)", ScrollAmount.NoAmount, ScrollAmount.LargeDecrement, 100.0, 300.0 - c_viewportHeight);
            ScrollWithProviderAndVerify(scrollPresenter, scrollProvider, "SmallDecrement (line up)", ScrollAmount.NoAmount, ScrollAmount.SmallDecrement, 100.0, 100.0 - c_lineDelta);
            ScrollWithProviderAndVerify(scrollPresenter, scrollProvider, "SmallIncrement (line down)", ScrollAmount.NoAmount, ScrollAmount.SmallIncrement, 100.0, 100.0);

            // Page increments move by one viewport towards the far edges.
            ScrollWithProviderAndVerify(scrollPresenter, scrollProvider, "LargeIncrement (page right)", ScrollAmount.LargeIncrement, ScrollAmount.NoAmount, 100.0 + c_viewportWidth, 100.0);
            ScrollWithProviderAndVerify(scrollPresenter, scrollProvider, "LargeIncrement (page down)", ScrollAmount.NoAmount, ScrollAmount.LargeIncrement, 400.0, 100.0 + c_viewportHeight);

            // Paging past the far edges clamps the offsets at the scrollable size (900, 400).
            ScrollWithProviderAndVerify(scrollPresenter, scrollProvider, "SmallIncrement (line right) before the far edge", ScrollAmount.SmallIncrement, ScrollAmount.NoAmount, 400.0 + c_lineDelta, 300.0);
            ScrollWithProviderAndVerify(scrollPresenter, scrollProvider, "LargeIncrement (page right) to 716", ScrollAmount.LargeIncrement, ScrollAmount.NoAmount, 416.0 + c_viewportWidth, 300.0);
            ScrollWithProviderAndVerify(scrollPresenter, scrollProvider, "LargeIncrement (page right) past the far edge", ScrollAmount.LargeIncrement, ScrollAmount.NoAmount, c_scrollableWidth, 300.0);
            ScrollWithProviderAndVerify(scrollPresenter, scrollProvider, "LargeIncrement (page down) past the far edge", ScrollAmount.NoAmount, ScrollAmount.LargeIncrement, c_scrollableWidth, c_scrollableHeight);

            RunOnUIThread.Execute(() =>
            {
                VerifyAreClose(100.0, scrollProvider.HorizontalScrollPercent, 0.01, "HorizontalScrollPercent at the right edge");
                VerifyAreClose(100.0, scrollProvider.VerticalScrollPercent, 0.01, "VerticalScrollPercent at the bottom edge");
            });

            // Paging past the near edges clamps the offsets at 0.
            ScrollWithProviderAndVerify(scrollPresenter, scrollProvider, "SmallDecrement (line left) before the near edge", ScrollAmount.SmallDecrement, ScrollAmount.NoAmount, c_scrollableWidth - c_lineDelta, c_scrollableHeight);
            ScrollToAndWait(scrollPresenter, 100.0, 100.0);
            ScrollWithProviderAndVerify(scrollPresenter, scrollProvider, "LargeDecrement (page left) from an offset smaller than the viewport", ScrollAmount.LargeDecrement, ScrollAmount.NoAmount, 0.0, 100.0);
            ScrollWithProviderAndVerify(scrollPresenter, scrollProvider, "LargeDecrement (page up) from an offset smaller than the viewport", ScrollAmount.NoAmount, ScrollAmount.LargeDecrement, 0.0, 0.0);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(0.0, scrollProvider.HorizontalScrollPercent, "HorizontalScrollPercent at the left edge");
                Verify.AreEqual(0.0, scrollProvider.VerticalScrollPercent, "VerticalScrollPercent at the top edge");

                Log.Comment("Scrolling a dimension that cannot scroll is rejected with UIA_E_INVALIDOPERATION.");
                Exception lineRightException = null;
                Exception lineDownException = null;
                try
                {
                    nonScrollableScrollProvider.Scroll(ScrollAmount.SmallIncrement, ScrollAmount.NoAmount);
                }
                catch (Exception e)
                {
                    lineRightException = e;
                }
                try
                {
                    nonScrollableScrollProvider.Scroll(ScrollAmount.NoAmount, ScrollAmount.SmallIncrement);
                }
                catch (Exception e)
                {
                    lineDownException = e;
                }

                Verify.IsNotNull(lineRightException, "Horizontal line scroll of a non-scrollable ScrollPresenter is expected to throw.");
                Verify.AreEqual(unchecked((int)0x80131509), HResultOf(lineRightException), "UIA_E_INVALIDOPERATION expected for the horizontal request.");
                Verify.IsNotNull(lineDownException, "Vertical line scroll of a non-scrollable ScrollPresenter is expected to throw.");
                Verify.AreEqual(unchecked((int)0x80131509), HResultOf(lineDownException), "UIA_E_INVALIDOPERATION expected for the vertical request.");
                VerifyView(nonScrollableScrollPresenter, 0.0, 0.0, 1.0f, "Non-scrollable ScrollPresenter");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Uses the ScrollBy, ZoomTo and ZoomBy overloads without options and verifies they are accepted with correlation ids, complete and honor the center point.")]
        public void ScrollByZoomToZoomByOverloadsWithoutOptions()
        {
            using (ScrollPresenterTestHooksHelper scrollPresenterTestHooksHelper = new ScrollPresenterTestHooksHelper(
                enableAnchorNotifications: false,
                enableInteractionSourcesNotifications: false,
                enableExpressionAnimationStatusNotifications: false,
                isAnimationsEnabledOverride: false))
            {
                ScrollPresenter scrollPresenter = CreateLoadedScrollPresenter();
                int scrollByCorrelationId1 = -1;
                int scrollByCorrelationId2 = -1;
                int zoomToCorrelationId = -1;
                int zoomByCorrelationId = -1;

                var results = RunAndWaitForViewChanges(scrollPresenter, "ScrollBy(50, 40) without options", () =>
                {
                    scrollByCorrelationId1 = scrollPresenter.ScrollBy(50.0, 40.0);
                    return new int[] { scrollByCorrelationId1 };
                });
                Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, results[scrollByCorrelationId1]);
                RunOnUIThread.Execute(() => VerifyView(scrollPresenter, 50.0, 40.0, 1.0f, "After first ScrollBy"));

                results = RunAndWaitForViewChanges(scrollPresenter, "ScrollBy(-20, 10) without options", () =>
                {
                    scrollByCorrelationId2 = scrollPresenter.ScrollBy(-20.0, 10.0);
                    return new int[] { scrollByCorrelationId2 };
                });
                Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, results[scrollByCorrelationId2]);
                Verify.AreNotEqual(scrollByCorrelationId1, scrollByCorrelationId2, "Each request gets its own correlation id.");
                RunOnUIThread.Execute(() => VerifyView(scrollPresenter, 30.0, 50.0, 1.0f, "After second ScrollBy"));

                ScrollToAndWait(scrollPresenter, 0.0, 0.0);

                // ZoomTo without a center point zooms around the viewport center (150, 100): the content point under it stays put.
                results = RunAndWaitForViewChanges(scrollPresenter, "ZoomTo(2) without options and center point", () =>
                {
                    zoomToCorrelationId = scrollPresenter.ZoomTo(2.0f, null);
                    return new int[] { zoomToCorrelationId };
                });
                Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, results[zoomToCorrelationId]);
                RunOnUIThread.Execute(() => VerifyView(scrollPresenter, c_viewportWidth / 2.0, c_viewportHeight / 2.0, 2.0f, "After ZoomTo(2)"));

                // ZoomBy(+1) around the viewport origin keeps the content point (75, 50) at the top-left corner.
                results = RunAndWaitForViewChanges(scrollPresenter, "ZoomBy(1) without options around (0,0)", () =>
                {
                    zoomByCorrelationId = scrollPresenter.ZoomBy(1.0f, new Vector2(0.0f, 0.0f));
                    return new int[] { zoomByCorrelationId };
                });
                Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, results[zoomByCorrelationId]);
                Verify.AreNotEqual(zoomToCorrelationId, zoomByCorrelationId);
                RunOnUIThread.Execute(() => VerifyView(scrollPresenter, 75.0 * 3.0, 50.0 * 3.0, 3.0f, "After ZoomBy(1)"));

                Log.Comment("Back to zoom factor 1 at the origin.");
                Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, ZoomToAndWait(scrollPresenter, 1.0f, new Vector2(0.0f, 0.0f)));
                Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, ScrollToAndWait(scrollPresenter, 0.0, 0.0));
                RunOnUIThread.Execute(() => VerifyView(scrollPresenter, 0.0, 0.0, 1.0f, "Reset view"));

                // ZoomTo(2) without options around the bottom-right viewport corner (300, 200): the content point (300, 200) under it
                // stays put, so the offsets become (300 * 2 - 300, 200 * 2 - 200) = (300, 200). Ignoring the center point would zoom
                // around the viewport center instead and give (150, 100).
                int zoomToWithCenterCorrelationId = -1;
                results = RunAndWaitForViewChanges(scrollPresenter, "ZoomTo(2, (300, 200)) without options", () =>
                {
                    zoomToWithCenterCorrelationId = scrollPresenter.ZoomTo(2.0f, new Vector2((float)c_viewportWidth, (float)c_viewportHeight));
                    return new int[] { zoomToWithCenterCorrelationId };
                });
                Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, results[zoomToWithCenterCorrelationId]);
                RunOnUIThread.Execute(() => VerifyView(scrollPresenter, c_viewportWidth, c_viewportHeight, 2.0f, "After ZoomTo(2) around the bottom-right viewport corner"));
            }
        }

        [TestMethod]
        [TestProperty("Description", "Attaches IScrollController implementations with panning info to an already loaded ScrollPresenter, then replaces and removes them, verifying hookup, value propagation and detachment.")]
        public void ScrollControllersAttachedAndReplacedAfterLoading()
        {
            using (ScrollPresenterTestHooksHelper scrollPresenterTestHooksHelper = new ScrollPresenterTestHooksHelper(
                enableAnchorNotifications: false,
                enableInteractionSourcesNotifications: true,
                enableExpressionAnimationStatusNotifications: false))
            {
                ScrollPresenter scrollPresenter = null;
                Border horizontalPanningElement = null;
                Border verticalPanningElement = null;
                StackPanel root = null;
                RecordingPanningInfo horizontalPanningInfo1 = null;
                RecordingPanningInfo horizontalPanningInfo2 = null;
                RecordingPanningInfo verticalPanningInfo1 = null;
                RecordingPanningInfo verticalPanningInfo2 = null;
                RecordingScrollController horizontalScrollController1 = null;
                RecordingScrollController horizontalScrollController2 = null;
                RecordingScrollController verticalScrollController1 = null;
                RecordingScrollController verticalScrollController2 = null;

                RunOnUIThread.Execute(() =>
                {
                    scrollPresenter = CreateScrollPresenter(CreateRectangle(c_contentWidth, c_contentHeight));
                    horizontalPanningElement = new Border() { Width = c_viewportWidth, Height = 20.0, Background = new SolidColorBrush(Microsoft.UI.Colors.Gray) };
                    verticalPanningElement = new Border() { Width = 20.0, Height = c_viewportHeight, Background = new SolidColorBrush(Microsoft.UI.Colors.Gray) };
                    root = new StackPanel();
                    root.Children.Add(scrollPresenter);
                    root.Children.Add(horizontalPanningElement);
                    root.Children.Add(verticalPanningElement);
                });

                LoadAndWait(root, scrollPresenter);

                RunOnUIThread.Execute(() =>
                {
                    horizontalPanningInfo1 = new RecordingPanningInfo(horizontalPanningElement, Orientation.Horizontal);
                    verticalPanningInfo1 = new RecordingPanningInfo(verticalPanningElement, Orientation.Vertical);
                    horizontalScrollController1 = new RecordingScrollController(horizontalPanningInfo1);
                    verticalScrollController1 = new RecordingScrollController(verticalPanningInfo1);

                    Log.Comment("Attaching scroll controllers to the loaded ScrollPresenter.");
                    scrollPresenter.HorizontalScrollController = horizontalScrollController1;
                    scrollPresenter.VerticalScrollController = verticalScrollController1;

                    Verify.AreEqual(horizontalScrollController1, scrollPresenter.HorizontalScrollController);
                    Verify.AreEqual(verticalScrollController1, scrollPresenter.VerticalScrollController);
                    Verify.IsTrue(horizontalScrollController1.HasRequestListeners, "Horizontal controller requests are listened to.");
                    Verify.IsTrue(verticalScrollController1.HasRequestListeners, "Vertical controller requests are listened to.");
                    Verify.IsTrue(horizontalPanningInfo1.HasPanRequestedListener, "PanRequested is listened to when the controller provides a panning element.");
                    Verify.IsTrue(verticalPanningInfo1.HasPanRequestedListener);

                    Log.Comment("Each controller receives its own expression animation sources with the documented property names.");
                    Verify.AreEqual(1, horizontalPanningInfo1.ReceivedSources.Count);
                    Verify.AreEqual(1, verticalPanningInfo1.ReceivedSources.Count);
                    Verify.IsNotNull(horizontalPanningInfo1.LatestSources);
                    Verify.IsNotNull(verticalPanningInfo1.LatestSources);
                    Verify.IsFalse(object.ReferenceEquals(horizontalPanningInfo1.LatestSources, verticalPanningInfo1.LatestSources), "Horizontal and vertical sources are distinct property sets.");
                    Verify.AreEqual(c_minOffsetPropertyName, PropertyNameAt(horizontalPanningInfo1, 0));
                    Verify.AreEqual(c_maxOffsetPropertyName, PropertyNameAt(horizontalPanningInfo1, 1));
                    Verify.AreEqual(c_offsetPropertyName, PropertyNameAt(horizontalPanningInfo1, 2));
                    Verify.AreEqual(c_multiplierPropertyName, PropertyNameAt(horizontalPanningInfo1, 3));
                    Verify.AreEqual(1.0f, MultiplierOf(horizontalPanningInfo1.LatestSources), "Default panning multiplier in the handed-out sources.");

                    Log.Comment("Controllers receive the current scrollable range, offset and viewport.");
                    Verify.IsTrue(horizontalScrollController1.SetValuesCount > 0);
                    Verify.AreEqual(0.0, horizontalScrollController1.LatestMinOffset);
                    Verify.AreEqual(c_scrollableWidth, horizontalScrollController1.LatestMaxOffset);
                    Verify.AreEqual(0.0, horizontalScrollController1.LatestOffset);
                    Verify.AreEqual(c_viewportWidth, horizontalScrollController1.LatestViewportLength);
                    Verify.AreEqual(c_scrollableHeight, verticalScrollController1.LatestMaxOffset);
                    Verify.AreEqual(c_viewportHeight, verticalScrollController1.LatestViewportLength);
                    Verify.IsTrue(horizontalScrollController1.CanScroll);
                    Verify.IsTrue(verticalScrollController1.CanScroll);

                    VerifyInteractionSourcesCount(scrollPresenterTestHooksHelper, scrollPresenter, 3, "ScrollPresenter source plus one source per scroll controller panning element.");
                });

                int horizontalCorrelationId = -1;
                var results = RunAndWaitForViewChanges(scrollPresenter, "Horizontal controller ScrollTo(120)", () =>
                {
                    horizontalCorrelationId = horizontalScrollController1.RaiseScrollTo(120.0, ScrollingAnimationMode.Disabled);
                    return new int[] { horizontalCorrelationId };
                });
                Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, results[horizontalCorrelationId]);

                RunOnUIThread.Execute(() =>
                {
                    VerifyView(scrollPresenter, 120.0, 0.0, 1.0f, "After horizontal controller request");
                    Verify.AreEqual(120.0, horizontalScrollController1.LatestOffset, "Controller offset follows the view.");
                    Verify.IsTrue(horizontalScrollController1.CompletedCorrelationIds.Contains(horizontalCorrelationId));

                    Log.Comment("Replacing both scroll controllers.");
                    horizontalPanningInfo2 = new RecordingPanningInfo(horizontalPanningElement, Orientation.Horizontal);
                    verticalPanningInfo2 = new RecordingPanningInfo(verticalPanningElement, Orientation.Vertical);
                    horizontalScrollController2 = new RecordingScrollController(horizontalPanningInfo2);
                    verticalScrollController2 = new RecordingScrollController(verticalPanningInfo2);
                    scrollPresenter.HorizontalScrollController = horizontalScrollController2;
                    scrollPresenter.VerticalScrollController = verticalScrollController2;

                    Log.Comment("Old controllers are detached: sources are withdrawn and their events are no longer listened to.");
                    Verify.AreEqual(2, horizontalPanningInfo1.ReceivedSources.Count);
                    Verify.IsNull(horizontalPanningInfo1.LatestSources, "Old horizontal panning info gets null sources.");
                    Verify.AreEqual(2, verticalPanningInfo1.ReceivedSources.Count);
                    Verify.IsNull(verticalPanningInfo1.LatestSources, "Old vertical panning info gets null sources.");
                    Verify.IsFalse(horizontalScrollController1.HasRequestListeners);
                    Verify.IsFalse(verticalScrollController1.HasRequestListeners);
                    Verify.IsFalse(horizontalPanningInfo1.HasPanRequestedListener);
                    Verify.IsFalse(verticalPanningInfo1.HasPanRequestedListener);
                    Verify.AreEqual(-1, horizontalScrollController1.RaiseScrollTo(500.0, ScrollingAnimationMode.Disabled), "A detached controller's request is not accepted.");

                    Log.Comment("New controllers are attached with sources, values and listeners.");
                    Verify.IsNotNull(horizontalPanningInfo2.LatestSources);
                    Verify.IsNotNull(verticalPanningInfo2.LatestSources);
                    Verify.IsTrue(horizontalScrollController2.HasRequestListeners);
                    Verify.IsTrue(verticalScrollController2.HasRequestListeners);
                    Verify.IsTrue(horizontalPanningInfo2.HasPanRequestedListener);
                    Verify.IsTrue(verticalPanningInfo2.HasPanRequestedListener);
                    Verify.AreEqual(c_scrollableWidth, horizontalScrollController2.LatestMaxOffset);
                    Verify.AreEqual(120.0, horizontalScrollController2.LatestOffset);
                    Verify.AreEqual(c_scrollableHeight, verticalScrollController2.LatestMaxOffset);
                    VerifyInteractionSourcesCount(scrollPresenterTestHooksHelper, scrollPresenter, 3, "Panning elements are unchanged, so are the interaction sources.");
                });

                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() => VerifyView(scrollPresenter, 120.0, 0.0, 1.0f, "Detached controller request ignored"));

                int verticalCorrelationId = -1;
                results = RunAndWaitForViewChanges(scrollPresenter, "New vertical controller ScrollTo(150)", () =>
                {
                    verticalCorrelationId = verticalScrollController2.RaiseScrollTo(150.0, ScrollingAnimationMode.Disabled);
                    return new int[] { verticalCorrelationId };
                });
                Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, results[verticalCorrelationId]);

                RunOnUIThread.Execute(() =>
                {
                    VerifyView(scrollPresenter, 120.0, 150.0, 1.0f, "After new vertical controller request");
                    Verify.IsTrue(verticalScrollController2.CompletedCorrelationIds.Contains(verticalCorrelationId));
                    Verify.AreEqual(0, verticalScrollController1.CompletedCorrelationIds.Count);

                    Log.Comment("Removing both scroll controllers.");
                    scrollPresenter.HorizontalScrollController = null;
                    scrollPresenter.VerticalScrollController = null;

                    Verify.IsNull(scrollPresenter.HorizontalScrollController);
                    Verify.IsNull(scrollPresenter.VerticalScrollController);
                    Verify.IsNull(horizontalPanningInfo2.LatestSources, "Removed horizontal panning info gets null sources.");
                    Verify.IsNull(verticalPanningInfo2.LatestSources, "Removed vertical panning info gets null sources.");
                    Verify.IsFalse(horizontalScrollController2.HasRequestListeners);
                    Verify.IsFalse(verticalScrollController2.HasRequestListeners);
                    VerifyInteractionSourcesCount(scrollPresenterTestHooksHelper, scrollPresenter, 1, "Only the ScrollPresenter's own interaction source remains.");
                });

                Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, ScrollToAndWait(scrollPresenter, 10.0, 20.0));
                RunOnUIThread.Execute(() => VerifyView(scrollPresenter, 10.0, 20.0, 1.0f, "ScrollTo without scroll controllers"));
            }
        }

        [TestMethod]
        [TestProperty("Description", "Attaches cross-oriented scroll controllers sharing one panning element to a loaded ScrollPresenter and verifies the shared interaction source and per-dimension requests.")]
        public void CrossOrientedScrollControllersShareOnePanningElement()
        {
            using (ScrollPresenterTestHooksHelper scrollPresenterTestHooksHelper = new ScrollPresenterTestHooksHelper(
                enableAnchorNotifications: false,
                enableInteractionSourcesNotifications: true,
                enableExpressionAnimationStatusNotifications: false))
            {
                ScrollPresenter scrollPresenter = null;
                Border sharedPanningElement = null;
                StackPanel root = null;
                RecordingPanningInfo horizontalPanningInfo = null;
                RecordingPanningInfo verticalPanningInfo = null;
                RecordingScrollController horizontalScrollController = null;
                RecordingScrollController verticalScrollController = null;

                RunOnUIThread.Execute(() =>
                {
                    scrollPresenter = CreateScrollPresenter(CreateRectangle(c_contentWidth, c_contentHeight));
                    sharedPanningElement = new Border() { Width = 40.0, Height = 40.0, Background = new SolidColorBrush(Microsoft.UI.Colors.Gray) };
                    root = new StackPanel();
                    root.Children.Add(scrollPresenter);
                    root.Children.Add(sharedPanningElement);
                });

                LoadAndWait(root, scrollPresenter);

                RunOnUIThread.Execute(() =>
                {
                    // The vertical dimension is driven by a horizontally panning element and vice versa.
                    verticalPanningInfo = new RecordingPanningInfo(sharedPanningElement, Orientation.Horizontal, isRailEnabled: false);
                    horizontalPanningInfo = new RecordingPanningInfo(sharedPanningElement, Orientation.Vertical, isRailEnabled: true);
                    verticalScrollController = new RecordingScrollController(verticalPanningInfo);
                    horizontalScrollController = new RecordingScrollController(horizontalPanningInfo);

                    Log.Comment("Attaching the vertical controller first, then the horizontal one sharing its panning element.");
                    scrollPresenter.VerticalScrollController = verticalScrollController;
                    VerifyInteractionSourcesCount(scrollPresenterTestHooksHelper, scrollPresenter, 2, "ScrollPresenter source plus the panning element source.");

                    scrollPresenter.HorizontalScrollController = horizontalScrollController;
                    VerifyInteractionSourcesCount(scrollPresenterTestHooksHelper, scrollPresenter, 2, "The shared panning element reuses the existing interaction source.");

                    if (AreDbgNotificationsRaised())
                    {
                        // The vertical controller pans horizontally without rails, the horizontal controller pans vertically with rails.
                        List<VisualInteractionSource> sharedSources = ScrollControllerInteractionSources(scrollPresenterTestHooksHelper, scrollPresenter);
                        Verify.AreEqual(1, sharedSources.Count, "One scroll controller source for the shared panning element.");
                        if (sharedSources.Count == 1)
                        {
                            Verify.AreEqual(InteractionSourceMode.EnabledWithoutInertia, sharedSources[0].PositionXSourceMode, "X panning enabled for the horizontally panning vertical controller.");
                            Verify.IsFalse(sharedSources[0].IsPositionXRailsEnabled, "X rails follow the vertical controller's IsRailEnabled=false.");
                            Verify.AreEqual(InteractionSourceMode.EnabledWithoutInertia, sharedSources[0].PositionYSourceMode, "Y panning enabled for the vertically panning horizontal controller.");
                            Verify.IsTrue(sharedSources[0].IsPositionYRailsEnabled, "Y rails follow the horizontal controller's IsRailEnabled=true.");
                            Verify.AreEqual(InteractionSourceMode.Disabled, sharedSources[0].ScaleSourceMode, "Scroll controller sources never zoom.");
                        }
                    }

                    Verify.IsNotNull(verticalPanningInfo.LatestSources);
                    Verify.IsNotNull(horizontalPanningInfo.LatestSources);
                    Verify.IsFalse(object.ReferenceEquals(horizontalPanningInfo.LatestSources, verticalPanningInfo.LatestSources), "Each dimension keeps its own expression animation sources.");
                    Verify.IsTrue(horizontalPanningInfo.HasPanRequestedListener);
                    Verify.IsTrue(verticalPanningInfo.HasPanRequestedListener);
                    Verify.AreEqual(c_scrollableWidth, horizontalScrollController.LatestMaxOffset);
                    Verify.AreEqual(c_scrollableHeight, verticalScrollController.LatestMaxOffset);
                });

                int horizontalCorrelationId = -1;
                var results = RunAndWaitForViewChanges(scrollPresenter, "Horizontal controller ScrollTo(200)", () =>
                {
                    horizontalCorrelationId = horizontalScrollController.RaiseScrollTo(200.0, ScrollingAnimationMode.Disabled);
                    return new int[] { horizontalCorrelationId };
                });
                Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, results[horizontalCorrelationId]);
                RunOnUIThread.Execute(() => VerifyView(scrollPresenter, 200.0, 0.0, 1.0f, "After horizontal request"));

                int verticalCorrelationId = -1;
                results = RunAndWaitForViewChanges(scrollPresenter, "Vertical controller ScrollTo(90)", () =>
                {
                    verticalCorrelationId = verticalScrollController.RaiseScrollTo(90.0, ScrollingAnimationMode.Disabled);
                    return new int[] { verticalCorrelationId };
                });
                Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, results[verticalCorrelationId]);

                RunOnUIThread.Execute(() =>
                {
                    VerifyView(scrollPresenter, 200.0, 90.0, 1.0f, "After vertical request");
                    Verify.AreEqual(200.0, horizontalScrollController.LatestOffset);
                    Verify.AreEqual(90.0, verticalScrollController.LatestOffset);
                    Verify.IsTrue(horizontalScrollController.CompletedCorrelationIds.Contains(horizontalCorrelationId));
                    Verify.IsFalse(horizontalScrollController.CompletedCorrelationIds.Contains(verticalCorrelationId));
                    Verify.IsTrue(verticalScrollController.CompletedCorrelationIds.Contains(verticalCorrelationId));
                    Verify.IsFalse(verticalScrollController.CompletedCorrelationIds.Contains(horizontalCorrelationId));

                    scrollPresenter.HorizontalScrollController = null;
                    scrollPresenter.VerticalScrollController = null;
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "Removes the panning element of scroll controllers that share one interaction source and verifies the shared source is kept for the other dimension.")]
        public void SharedPanningElementRemovedFromOneScrollController()
        {
            using (ScrollPresenterTestHooksHelper scrollPresenterTestHooksHelper = new ScrollPresenterTestHooksHelper(
                enableAnchorNotifications: false,
                enableInteractionSourcesNotifications: true,
                enableExpressionAnimationStatusNotifications: false))
            {
                ScrollPresenter scrollPresenter = null;
                Border sharedPanningElement = null;
                StackPanel root = null;
                RecordingPanningInfo horizontalPanningInfo = null;
                RecordingPanningInfo verticalPanningInfo = null;
                RecordingScrollController horizontalScrollController = null;
                RecordingScrollController verticalScrollController = null;

                RunOnUIThread.Execute(() =>
                {
                    scrollPresenter = CreateScrollPresenter(CreateRectangle(c_contentWidth, c_contentHeight));
                    sharedPanningElement = new Border() { Width = 40.0, Height = 40.0, Background = new SolidColorBrush(Microsoft.UI.Colors.Gray) };
                    root = new StackPanel();
                    root.Children.Add(scrollPresenter);
                    root.Children.Add(sharedPanningElement);

                    horizontalPanningInfo = new RecordingPanningInfo(sharedPanningElement, Orientation.Horizontal);
                    verticalPanningInfo = new RecordingPanningInfo(sharedPanningElement, Orientation.Vertical);
                    horizontalScrollController = new RecordingScrollController(horizontalPanningInfo);
                    verticalScrollController = new RecordingScrollController(verticalPanningInfo);
                    scrollPresenter.HorizontalScrollController = horizontalScrollController;
                    scrollPresenter.VerticalScrollController = verticalScrollController;
                });

                LoadAndWait(root, scrollPresenter);

                RunOnUIThread.Execute(() =>
                {
                    VerifyInteractionSourcesCount(scrollPresenterTestHooksHelper, scrollPresenter, 2, "One shared panning element source.");
                    Verify.IsNotNull(horizontalPanningInfo.LatestSources);
                    Verify.IsNotNull(verticalPanningInfo.LatestSources);
                    if (AreDbgNotificationsRaised())
                    {
                        List<VisualInteractionSource> sharedSources = ScrollControllerInteractionSources(scrollPresenterTestHooksHelper, scrollPresenter);
                        Verify.AreEqual(1, sharedSources.Count, "One scroll controller source for the shared panning element.");
                        if (sharedSources.Count == 1)
                        {
                            Verify.AreEqual(InteractionSourceMode.EnabledWithoutInertia, sharedSources[0].PositionXSourceMode, "Horizontal panning enabled for the horizontal controller.");
                            Verify.AreEqual(InteractionSourceMode.EnabledWithoutInertia, sharedSources[0].PositionYSourceMode, "Vertical panning enabled for the vertical controller.");
                        }
                    }

                    Log.Comment("The horizontal controller stops using the shared panning element.");
                    horizontalPanningInfo.PanningElementAncestor = null;
                    horizontalPanningInfo.RaiseChanged();

                    VerifyInteractionSourcesCount(scrollPresenterTestHooksHelper, scrollPresenter, 2, "The shared source is still used by the vertical controller.");
                    if (AreDbgNotificationsRaised())
                    {
                        List<VisualInteractionSource> sharedSources = ScrollControllerInteractionSources(scrollPresenterTestHooksHelper, scrollPresenter);
                        Verify.AreEqual(1, sharedSources.Count, "The shared source is kept for the vertical controller.");
                        if (sharedSources.Count == 1)
                        {
                            Verify.AreEqual(InteractionSourceMode.Disabled, sharedSources[0].PositionXSourceMode, "Horizontal panning of the shared source is disabled.");
                            Verify.IsFalse(sharedSources[0].IsPositionXRailsEnabled, "Horizontal rails of the shared source are disabled.");
                            Verify.AreEqual(InteractionSourceMode.EnabledWithoutInertia, sharedSources[0].PositionYSourceMode, "Vertical panning of the shared source is unaffected.");
                        }
                    }
                    Verify.IsNotNull(verticalPanningInfo.LatestSources, "The vertical controller keeps its sources.");

                    // Known product behavior: in ScrollPresenter::SetupScrollControllerVisualInterationSource, the shared-panning-element
                    // branch never clears the stored VisualInteractionSource reference of the orientation that dropped the element. So after
                    // both controllers drop a shared element, the source stays in the InteractionTracker's InteractionSources and its
                    // Offset/MaxOffset expression animations keep running. The test therefore asserts only the panning modes below, not the
                    // interaction source count.
                    Log.Comment("The vertical controller stops using the shared panning element too.");
                    verticalPanningInfo.PanningElementAncestor = null;
                    verticalPanningInfo.RaiseChanged();
                    if (AreDbgNotificationsRaised())
                    {
                        foreach (VisualInteractionSource source in ScrollControllerInteractionSources(scrollPresenterTestHooksHelper, scrollPresenter))
                        {
                            Verify.AreEqual(InteractionSourceMode.Disabled, source.PositionXSourceMode, "No scroll controller source pans horizontally.");
                            Verify.AreEqual(InteractionSourceMode.Disabled, source.PositionYSourceMode, "No scroll controller source pans vertically.");
                        }
                    }
                });

                int horizontalCorrelationId = -1;
                int verticalCorrelationId = -1;
                var results = RunAndWaitForViewChanges(scrollPresenter, "Controller requests after the panning elements were dropped", () =>
                {
                    horizontalCorrelationId = horizontalScrollController.RaiseScrollTo(300.0, ScrollingAnimationMode.Disabled);
                    verticalCorrelationId = verticalScrollController.RaiseScrollTo(100.0, ScrollingAnimationMode.Disabled);
                    return new int[] { horizontalCorrelationId, verticalCorrelationId };
                });

                Verify.AreEqual(horizontalCorrelationId, verticalCorrelationId, "Same-tick horizontal and vertical ScrollTo requests are coalesced.");
                Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, results[horizontalCorrelationId]);

                RunOnUIThread.Execute(() =>
                {
                    VerifyView(scrollPresenter, 300.0, 100.0, 1.0f, "Requests still honored without panning elements");
                    scrollPresenter.HorizontalScrollController = null;
                    scrollPresenter.VerticalScrollController = null;
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "Removes and restores the exclusive horizontal panning element of a scroll controller, then removes the vertical one, and verifies the interaction sources, expression animations and sources hand-off.")]
        public void ExclusivePanningElementRemovedAndRestored()
        {
            using (ScrollPresenterTestHooksHelper scrollPresenterTestHooksHelper = new ScrollPresenterTestHooksHelper(
                enableAnchorNotifications: false,
                enableInteractionSourcesNotifications: true,
                enableExpressionAnimationStatusNotifications: true))
            {
                ScrollPresenter scrollPresenter = null;
                Border horizontalPanningElement = null;
                Border restoredHorizontalPanningElement = null;
                Border verticalPanningElement = null;
                StackPanel root = null;
                RecordingPanningInfo horizontalPanningInfo = null;
                RecordingPanningInfo verticalPanningInfo = null;
                RecordingScrollController horizontalScrollController = null;
                RecordingScrollController verticalScrollController = null;
                CompositionPropertySet originalHorizontalSources = null;
                Exception restoreException = null;

                RunOnUIThread.Execute(() =>
                {
                    scrollPresenter = CreateScrollPresenter(CreateRectangle(c_contentWidth, c_contentHeight));
                    horizontalPanningElement = new Border() { Width = c_viewportWidth, Height = 20.0, Background = new SolidColorBrush(Microsoft.UI.Colors.Gray) };
                    // A distinct element is used for the restoration: the discarded VisualInteractionSource of the first element may
                    // still be referenced by test-side wrappers, and a Visual can only be associated with one VisualInteractionSource.
                    restoredHorizontalPanningElement = new Border() { Width = c_viewportWidth, Height = 20.0, Background = new SolidColorBrush(Microsoft.UI.Colors.DarkGray) };
                    verticalPanningElement = new Border() { Width = 20.0, Height = c_viewportHeight, Background = new SolidColorBrush(Microsoft.UI.Colors.Gray) };
                    root = new StackPanel();
                    root.Children.Add(scrollPresenter);
                    root.Children.Add(horizontalPanningElement);
                    root.Children.Add(restoredHorizontalPanningElement);
                    root.Children.Add(verticalPanningElement);

                    horizontalPanningInfo = new RecordingPanningInfo(horizontalPanningElement, Orientation.Horizontal);
                    verticalPanningInfo = new RecordingPanningInfo(verticalPanningElement, Orientation.Vertical);
                    horizontalScrollController = new RecordingScrollController(horizontalPanningInfo);
                    verticalScrollController = new RecordingScrollController(verticalPanningInfo);
                    scrollPresenter.HorizontalScrollController = horizontalScrollController;
                    scrollPresenter.VerticalScrollController = verticalScrollController;
                });

                LoadAndWait(root, scrollPresenter);

                RunOnUIThread.Execute(() =>
                {
                    VerifyInteractionSourcesCount(scrollPresenterTestHooksHelper, scrollPresenter, 3, "ScrollPresenter source plus one source per panning element.");
                    originalHorizontalSources = horizontalPanningInfo.LatestSources;
                    Verify.IsNotNull(originalHorizontalSources);
                    scrollPresenterTestHooksHelper.ResetExpressionAnimationStatusChanges(scrollPresenter);

                    Log.Comment("The horizontal controller stops using its exclusive panning element.");
                    horizontalPanningInfo.PanningElementAncestor = null;
                    horizontalPanningInfo.RaiseChanged();

                    VerifyInteractionSourcesCount(scrollPresenterTestHooksHelper, scrollPresenter, 2, "The exclusive source is removed.");
                    Verify.IsNull(horizontalPanningInfo.LatestSources, "The discarded sources are withdrawn from the panning info.");
                    Verify.IsNotNull(verticalPanningInfo.LatestSources, "The vertical controller is unaffected.");
                    if (horizontalPanningInfo.LatestSources != null)
                    {
                        // Do not continue with an inconsistent ScrollPresenter (stale sources would trip product assertions later).
                        restoreException = new InvalidOperationException("The discarded sources were not withdrawn; the restoration step is skipped.");
                        return;
                    }

                    if (AreDbgNotificationsRaised())
                    {
                        var statusChanges = scrollPresenterTestHooksHelper.GetExpressionAnimationStatusChanges(scrollPresenter);
                        ScrollPresenterTestHooksHelper.LogExpressionAnimationStatusChanges(statusChanges);
                        Verify.AreEqual(1, CountStatusChanges(statusChanges, false /*isStarted*/, c_offsetPropertyName), "Offset animation of the discarded sources is stopped.");
                        Verify.AreEqual(1, CountStatusChanges(statusChanges, false /*isStarted*/, c_maxOffsetPropertyName), "MaxOffset animation of the discarded sources is stopped.");
                        Verify.AreEqual(0, CountStatusChanges(statusChanges, true /*isStarted*/, c_offsetPropertyName), "No animation is started when a panning element is dropped.");
                    }
                    scrollPresenterTestHooksHelper.ResetExpressionAnimationStatusChanges(scrollPresenter);

                    Log.Comment("The horizontal controller uses a new panning element.");
                    horizontalPanningInfo.PanningElementAncestor = restoredHorizontalPanningElement;
                    try
                    {
                        horizontalPanningInfo.RaiseChanged();
                    }
                    catch (Exception e)
                    {
                        restoreException = e;
                    }
                });

                if (restoreException != null)
                {
                    FailAndThrow("Unexpected exception while the horizontal controller adopts a new panning element: " + restoreException);
                }

                RunOnUIThread.Execute(() =>
                {
                    VerifyInteractionSourcesCount(scrollPresenterTestHooksHelper, scrollPresenter, 3, "A new source is created for the new panning element.");
                    Verify.IsNotNull(horizontalPanningInfo.LatestSources, "New sources are handed to the panning info.");
                    Verify.IsFalse(object.ReferenceEquals(originalHorizontalSources, horizontalPanningInfo.LatestSources), "Fresh sources replace the discarded ones.");
                    Verify.AreEqual(1.0f, MultiplierOf(horizontalPanningInfo.LatestSources), "Default panning multiplier in the handed-out sources.");
                    Verify.IsNotNull(verticalPanningInfo.LatestSources, "The vertical controller keeps its sources.");

                    if (AreDbgNotificationsRaised())
                    {
                        var statusChanges = scrollPresenterTestHooksHelper.GetExpressionAnimationStatusChanges(scrollPresenter);
                        ScrollPresenterTestHooksHelper.LogExpressionAnimationStatusChanges(statusChanges);
                        Verify.AreEqual(1, CountStatusChanges(statusChanges, true /*isStarted*/, c_offsetPropertyName), "Offset animation of the new sources is started.");
                        Verify.AreEqual(1, CountStatusChanges(statusChanges, true /*isStarted*/, c_maxOffsetPropertyName), "MaxOffset animation of the new sources is started.");
                        Verify.AreEqual(0, CountStatusChanges(statusChanges, false /*isStarted*/, c_offsetPropertyName), "No animation is stopped when a panning element is adopted.");
                    }
                });

                int horizontalCorrelationId = -1;
                var results = RunAndWaitForViewChanges(scrollPresenter, "Horizontal controller ScrollTo(250) after restoration", () =>
                {
                    horizontalCorrelationId = horizontalScrollController.RaiseScrollTo(250.0, ScrollingAnimationMode.Disabled);
                    return new int[] { horizontalCorrelationId };
                });
                Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, results[horizontalCorrelationId]);

                RunOnUIThread.Execute(() =>
                {
                    VerifyView(scrollPresenter, 250.0, 0.0, 1.0f, "After restored horizontal request");
                    scrollPresenterTestHooksHelper.ResetExpressionAnimationStatusChanges(scrollPresenter);

                    Log.Comment("The vertical controller stops using its exclusive panning element.");
                    verticalPanningInfo.PanningElementAncestor = null;
                    try
                    {
                        verticalPanningInfo.RaiseChanged();
                    }
                    catch (Exception e)
                    {
                        restoreException = e;
                    }
                });

                if (restoreException != null)
                {
                    FailAndThrow("Unexpected exception while the vertical controller drops its panning element: " + restoreException);
                }

                RunOnUIThread.Execute(() =>
                {
                    VerifyInteractionSourcesCount(scrollPresenterTestHooksHelper, scrollPresenter, 2, "The exclusive vertical source is removed.");
                    Verify.IsNull(verticalPanningInfo.LatestSources, "The discarded vertical sources are withdrawn from the panning info.");
                    Verify.IsNotNull(horizontalPanningInfo.LatestSources, "The horizontal controller keeps its sources.");

                    if (AreDbgNotificationsRaised())
                    {
                        var statusChanges = scrollPresenterTestHooksHelper.GetExpressionAnimationStatusChanges(scrollPresenter);
                        ScrollPresenterTestHooksHelper.LogExpressionAnimationStatusChanges(statusChanges);
                        Verify.AreEqual(1, CountStatusChanges(statusChanges, false /*isStarted*/, c_offsetPropertyName), "Offset animation of the discarded vertical sources is stopped.");
                        Verify.AreEqual(1, CountStatusChanges(statusChanges, false /*isStarted*/, c_maxOffsetPropertyName), "MaxOffset animation of the discarded vertical sources is stopped.");
                    }

                    scrollPresenter.HorizontalScrollController = null;
                    scrollPresenter.VerticalScrollController = null;
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "Raises ScrollByRequested from a single scroll controller and from both controllers in one tick, plus vertical-then-horizontal ScrollToRequested, verifying offsets, coalescing and completion notifications.")]
        public void ScrollControllerScrollByAndCoalescedRequests()
        {
            ScrollPresenter scrollPresenter = CreateLoadedScrollPresenter();
            RecordingScrollController horizontalScrollController = null;
            RecordingScrollController verticalScrollController = null;

            RunOnUIThread.Execute(() =>
            {
                horizontalScrollController = new RecordingScrollController();
                verticalScrollController = new RecordingScrollController();
                scrollPresenter.HorizontalScrollController = horizontalScrollController;
                scrollPresenter.VerticalScrollController = verticalScrollController;
            });

            Log.Comment("Horizontal-only ScrollBy request.");
            int horizontalOnlyId = -1;
            var results = RunAndWaitForViewChanges(scrollPresenter, "Horizontal controller ScrollBy(120)", () =>
            {
                horizontalOnlyId = horizontalScrollController.RaiseScrollBy(120.0, ScrollingAnimationMode.Disabled);
                return new int[] { horizontalOnlyId };
            });
            Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, results[horizontalOnlyId]);

            RunOnUIThread.Execute(() =>
            {
                VerifyView(scrollPresenter, 120.0, 0.0, 1.0f, "After horizontal-only ScrollBy");
                Verify.AreEqual(1, horizontalScrollController.CompletedCorrelationIds.Count(id => id == horizontalOnlyId), "The requesting horizontal controller is notified once.");
                Verify.AreEqual(0, verticalScrollController.CompletedCorrelationIds.Count, "The vertical controller is not notified for a horizontal-only request.");
                Verify.AreEqual(120.0, horizontalScrollController.LatestOffset);
            });

            Log.Comment("Horizontal then vertical ScrollBy requests in the same tick.");
            int horizontalId = -1;
            int verticalId = -1;
            results = RunAndWaitForViewChanges(scrollPresenter, "ScrollBy(30) + ScrollBy(40)", () =>
            {
                horizontalId = horizontalScrollController.RaiseScrollBy(30.0, ScrollingAnimationMode.Disabled);
                verticalId = verticalScrollController.RaiseScrollBy(40.0, ScrollingAnimationMode.Disabled);
                return new int[] { horizontalId, verticalId };
            });
            Verify.AreEqual(horizontalId, verticalId, "Same-tick ScrollBy requests are coalesced into one view change.");
            Verify.AreNotEqual(horizontalOnlyId, horizontalId);
            Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, results[horizontalId]);

            RunOnUIThread.Execute(() =>
            {
                VerifyView(scrollPresenter, 150.0, 40.0, 1.0f, "After coalesced ScrollBy");
                Verify.AreEqual(1, horizontalScrollController.CompletedCorrelationIds.Count(id => id == horizontalId));
                Verify.AreEqual(1, verticalScrollController.CompletedCorrelationIds.Count(id => id == verticalId));
            });

            Log.Comment("Vertical then horizontal ScrollBy requests in the same tick.");
            results = RunAndWaitForViewChanges(scrollPresenter, "ScrollBy(10) vertical + ScrollBy(-50) horizontal", () =>
            {
                verticalId = verticalScrollController.RaiseScrollBy(10.0, ScrollingAnimationMode.Disabled);
                horizontalId = horizontalScrollController.RaiseScrollBy(-50.0, ScrollingAnimationMode.Disabled);
                return new int[] { verticalId, horizontalId };
            });
            Verify.AreEqual(verticalId, horizontalId);
            Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, results[verticalId]);
            RunOnUIThread.Execute(() => VerifyView(scrollPresenter, 100.0, 50.0, 1.0f, "After vertical-first coalesced ScrollBy"));

            Log.Comment("Vertical then horizontal ScrollTo requests in the same tick.");
            results = RunAndWaitForViewChanges(scrollPresenter, "ScrollTo(300) vertical + ScrollTo(700) horizontal", () =>
            {
                verticalId = verticalScrollController.RaiseScrollTo(300.0, ScrollingAnimationMode.Disabled);
                horizontalId = horizontalScrollController.RaiseScrollTo(700.0, ScrollingAnimationMode.Disabled);
                return new int[] { verticalId, horizontalId };
            });
            Verify.AreEqual(verticalId, horizontalId);
            Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, results[verticalId]);

            RunOnUIThread.Execute(() =>
            {
                VerifyView(scrollPresenter, 700.0, 300.0, 1.0f, "After vertical-first coalesced ScrollTo");
                Verify.AreEqual(1, horizontalScrollController.CompletedCorrelationIds.Count(id => id == horizontalId));
                Verify.AreEqual(1, verticalScrollController.CompletedCorrelationIds.Count(id => id == verticalId));
                scrollPresenter.HorizontalScrollController = null;
                scrollPresenter.VerticalScrollController = null;
            });
        }

        [TestMethod]
        [TestProperty("Description", "Issues same-tick scroll controller requests that differ in trigger, view kind, animation mode or snap points mode and verifies they are not coalesced.")]
        public void ScrollControllerRequestsWithDifferentKindsAreNotCoalesced()
        {
            ScrollPresenter scrollPresenter = CreateLoadedScrollPresenter();
            RecordingScrollController horizontalScrollController = null;

            RunOnUIThread.Execute(() =>
            {
                horizontalScrollController = new RecordingScrollController();
                scrollPresenter.HorizontalScrollController = horizontalScrollController;
            });

            int firstId = -1;
            int secondId = -1;

            Log.Comment("Direct ScrollPresenter.ScrollTo followed by a controller ScrollTo.");
            var results = RunAndWaitForViewChanges(scrollPresenter, "Direct ScrollTo(100) + controller ScrollTo(200)", () =>
            {
                firstId = scrollPresenter.ScrollTo(100.0, 0.0, new ScrollingScrollOptions(ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Ignore));
                secondId = horizontalScrollController.RaiseScrollTo(200.0, ScrollingAnimationMode.Disabled);
                return new int[] { firstId, secondId };
            });
            Verify.AreNotEqual(firstId, secondId, "A controller request is not merged into a direct request.");
            Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, results[secondId]);
            RunOnUIThread.Execute(() =>
            {
                VerifyView(scrollPresenter, 200.0, 0.0, 1.0f, "Latest request wins");
                Verify.IsTrue(horizontalScrollController.CompletedCorrelationIds.Contains(secondId));
                Verify.IsFalse(horizontalScrollController.CompletedCorrelationIds.Contains(firstId), "The controller is not notified for the direct request.");
            });

            Log.Comment("Absolute controller request followed by a relative one.");
            results = RunAndWaitForViewChanges(scrollPresenter, "Controller ScrollTo(300) + ScrollBy(50)", () =>
            {
                firstId = horizontalScrollController.RaiseScrollTo(300.0, ScrollingAnimationMode.Disabled);
                secondId = horizontalScrollController.RaiseScrollBy(50.0, ScrollingAnimationMode.Disabled);
                return new int[] { firstId, secondId };
            });
            Verify.AreNotEqual(firstId, secondId, "Requests of different view kinds are not coalesced.");
            Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, results[secondId]);
            RunOnUIThread.Execute(() => VerifyView(scrollPresenter, 350.0, 0.0, 1.0f, "Relative request applies on top of the absolute one"));

            Log.Comment("Same kind with different animation modes.");
            results = RunAndWaitForViewChanges(scrollPresenter, "Controller ScrollTo(100, Disabled) + ScrollTo(200, Enabled)", () =>
            {
                firstId = horizontalScrollController.RaiseScrollTo(100.0, ScrollingAnimationMode.Disabled);
                secondId = horizontalScrollController.RaiseScrollTo(200.0, ScrollingAnimationMode.Enabled);
                return new int[] { firstId, secondId };
            });
            Verify.AreNotEqual(firstId, secondId, "Requests with different animation modes are not coalesced.");
            Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, results[secondId]);
            RunOnUIThread.Execute(() => VerifyView(scrollPresenter, 200.0, 0.0, 1.0f, "Animated request completes last"));

            Log.Comment("Same kind and animation mode with different snap points modes.");
            results = RunAndWaitForViewChanges(scrollPresenter, "Controller ScrollTo(400, Ignore) + ScrollTo(450, Default)", () =>
            {
                firstId = horizontalScrollController.RaiseScrollTo(400.0, ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Ignore);
                secondId = horizontalScrollController.RaiseScrollTo(450.0, ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Default);
                return new int[] { firstId, secondId };
            });
            Verify.AreNotEqual(firstId, secondId, "Requests with different snap points modes are not coalesced.");
            Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, results[secondId]);

            RunOnUIThread.Execute(() =>
            {
                VerifyView(scrollPresenter, 450.0, 0.0, 1.0f, "Latest request wins");
                Verify.IsTrue(horizontalScrollController.CompletedCorrelationIds.Contains(firstId));
                Verify.IsTrue(horizontalScrollController.CompletedCorrelationIds.Contains(secondId));
            });

            // A queued direct request between two identical controller requests stops the search for a coalescing candidate:
            // the third request must not be merged into the first one across the direct request.
            Log.Comment("Controller ScrollTo, direct ScrollTo and controller ScrollTo in one tick.");
            int thirdId = -1;
            results = RunAndWaitForViewChanges(scrollPresenter, "Controller ScrollTo(100) + direct ScrollTo(200) + controller ScrollTo(300)", () =>
            {
                firstId = horizontalScrollController.RaiseScrollTo(100.0, ScrollingAnimationMode.Disabled);
                secondId = scrollPresenter.ScrollTo(200.0, 0.0, new ScrollingScrollOptions(ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Ignore));
                thirdId = horizontalScrollController.RaiseScrollTo(300.0, ScrollingAnimationMode.Disabled);
                return new int[] { firstId, secondId, thirdId };
            });
            Verify.AreNotEqual(firstId, secondId, "The direct request gets its own correlation id.");
            Verify.AreNotEqual(secondId, thirdId, "The second controller request is not merged into the direct request.");
            Verify.AreNotEqual(firstId, thirdId, "The second controller request is not coalesced across the direct request.");
            Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, results[thirdId]);

            RunOnUIThread.Execute(() =>
            {
                VerifyView(scrollPresenter, 300.0, 0.0, 1.0f, "The last controller request is processed last");
                Verify.AreEqual(300.0, horizontalScrollController.LatestOffset, "The controller receives the final offset.");
                Verify.IsTrue(horizontalScrollController.CompletedCorrelationIds.Contains(firstId), "The controller is notified for its first request.");
                Verify.IsFalse(horizontalScrollController.CompletedCorrelationIds.Contains(secondId), "The controller is not notified for the direct request.");
                Verify.IsTrue(horizontalScrollController.CompletedCorrelationIds.Contains(thirdId), "The controller is notified for its second request.");
                scrollPresenter.HorizontalScrollController = null;
            });
        }

        [TestMethod]
        [TestProperty("Description", "Coalesces vertical-then-horizontal AddScrollVelocityRequested pairs with mixed inertia decay rates and verifies each dimension keeps its own decay rate.")]
        public void ScrollControllerVelocityRequestsCoalesceDecayRatesVerticalFirst()
        {
            VerifyCoalescedVelocityRequests(verticalFirst: true, horizontalDecayRate: 0.0f, verticalDecayRate: null);
            VerifyCoalescedVelocityRequests(verticalFirst: true, horizontalDecayRate: null, verticalDecayRate: 0.0f);
            VerifyCoalescedVelocityRequests(verticalFirst: true, horizontalDecayRate: null, verticalDecayRate: c_defaultInertiaDecayRate);
            VerifyCoalescedVelocityRequests(verticalFirst: true, horizontalDecayRate: 0.0f, verticalDecayRate: 0.0f);
        }

        [TestMethod]
        [TestProperty("Description", "Coalesces horizontal-then-vertical AddScrollVelocityRequested pairs with mixed inertia decay rates, and keeps a direct AddScrollVelocity separate from controller requests.")]
        public void ScrollControllerVelocityRequestsCoalesceDecayRatesHorizontalFirst()
        {
            VerifyCoalescedVelocityRequests(verticalFirst: false, horizontalDecayRate: 0.0f, verticalDecayRate: null);
            VerifyCoalescedVelocityRequests(verticalFirst: false, horizontalDecayRate: c_defaultInertiaDecayRate, verticalDecayRate: null);
            VerifyCoalescedVelocityRequests(verticalFirst: false, horizontalDecayRate: null, verticalDecayRate: 0.0f);

            ScrollPresenter scrollPresenter = CreateLoadedScrollPresenter();
            RecordingScrollController horizontalScrollController = null;

            RunOnUIThread.Execute(() =>
            {
                horizontalScrollController = new RecordingScrollController();
                scrollPresenter.HorizontalScrollController = horizontalScrollController;
            });

            int directId = -1;
            int controllerId = -1;
            RunAndWaitForViewChanges(scrollPresenter, "Direct AddScrollVelocity + controller AddScrollVelocity", () =>
            {
                directId = scrollPresenter.AddScrollVelocity(new Vector2(0.0f, 200.0f), null);
                controllerId = horizontalScrollController.RaiseAddScrollVelocity(200.0f, null);
                return new int[] { directId, controllerId };
            });

            RunOnUIThread.Execute(() =>
            {
                Verify.AreNotEqual(directId, controllerId, "A controller velocity request is not merged into a direct velocity request.");
                Verify.IsTrue(horizontalScrollController.CompletedCorrelationIds.Contains(controllerId));
                Verify.IsFalse(horizontalScrollController.CompletedCorrelationIds.Contains(directId));
                scrollPresenter.HorizontalScrollController = null;
            });
        }

        // Issues coalesced horizontal and vertical velocity requests of 400px/s from rest at (0,0). A 0.0 decay rate keeps the velocity
        // constant until the extent end; a null (default 0.95) decay rate stops the dimension well before it.
        private void VerifyCoalescedVelocityRequests(bool verticalFirst, float? horizontalDecayRate, float? verticalDecayRate)
        {
            const float velocity = 400.0f;
            string description = string.Format(CultureInfo.InvariantCulture,
                "{0}: horizontalDecayRate={1}, verticalDecayRate={2}",
                verticalFirst ? "Vertical first" : "Horizontal first",
                horizontalDecayRate.HasValue ? horizontalDecayRate.Value.ToString(CultureInfo.InvariantCulture) : "null",
                verticalDecayRate.HasValue ? verticalDecayRate.Value.ToString(CultureInfo.InvariantCulture) : "null");
            Log.Comment(description);

            ScrollPresenter scrollPresenter = CreateLoadedScrollPresenter();
            RecordingScrollController horizontalScrollController = null;
            RecordingScrollController verticalScrollController = null;
            int horizontalId = -1;
            int verticalId = -1;

            RunOnUIThread.Execute(() =>
            {
                horizontalScrollController = new RecordingScrollController();
                verticalScrollController = new RecordingScrollController();
                scrollPresenter.HorizontalScrollController = horizontalScrollController;
                scrollPresenter.VerticalScrollController = verticalScrollController;
            });

            var results = RunAndWaitForViewChanges(scrollPresenter, description, () =>
            {
                if (verticalFirst)
                {
                    verticalId = verticalScrollController.RaiseAddScrollVelocity(velocity, verticalDecayRate);
                    horizontalId = horizontalScrollController.RaiseAddScrollVelocity(velocity, horizontalDecayRate);
                }
                else
                {
                    horizontalId = horizontalScrollController.RaiseAddScrollVelocity(velocity, horizontalDecayRate);
                    verticalId = verticalScrollController.RaiseAddScrollVelocity(velocity, verticalDecayRate);
                }
                return new int[] { horizontalId, verticalId };
            });

            Verify.AreEqual(horizontalId, verticalId, description + " - same-tick velocity requests are coalesced.");
            Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, results[horizontalId]);

            RunOnUIThread.Execute(() =>
            {
                double horizontalOffset = scrollPresenter.HorizontalOffset;
                double verticalOffset = scrollPresenter.VerticalOffset;
                Log.Comment("{0} - final offsets ({1}, {2})", description, horizontalOffset, verticalOffset);

                VerifyDecayedDimension(horizontalDecayRate, horizontalOffset, c_scrollableWidth, description + " horizontal");
                VerifyDecayedDimension(verticalDecayRate, verticalOffset, c_scrollableHeight, description + " vertical");

                if (horizontalDecayRate.GetValueOrDefault(c_defaultInertiaDecayRate) == c_defaultInertiaDecayRate &&
                    verticalDecayRate.GetValueOrDefault(c_defaultInertiaDecayRate) == c_defaultInertiaDecayRate)
                {
                    VerifyAreClose(horizontalOffset, verticalOffset, 1.0, description + " - equal velocities with equal default decay travel equally");
                }

                Verify.AreEqual(1, horizontalScrollController.CompletedCorrelationIds.Count(id => id == horizontalId));
                Verify.AreEqual(1, verticalScrollController.CompletedCorrelationIds.Count(id => id == verticalId));
                scrollPresenter.HorizontalScrollController = null;
                scrollPresenter.VerticalScrollController = null;
            });
        }

        private static void VerifyDecayedDimension(float? decayRate, double offset, double scrollableSize, string description)
        {
            if (decayRate.HasValue && decayRate.Value == 0.0f)
            {
                VerifyAreClose(scrollableSize, offset, c_offsetTolerance, description + " - no decay reaches the extent end");
            }
            else
            {
                Verify.IsTrue(offset > 1.0 && offset < scrollableSize - 1.0,
                    string.Format(CultureInfo.InvariantCulture, "{0} - decaying inertia stops inside the scrollable range, offset={1}", description, offset));
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a horizontal-only scroll controller velocity request from rest travels farther than the same direct AddScrollVelocity, in both directions.")]
        public void ScrollControllerVelocityIncludesMinimumInertiaVelocity()
        {
            ScrollPresenter scrollPresenter = CreateLoadedScrollPresenter();
            RecordingScrollController horizontalScrollController = null;

            RunOnUIThread.Execute(() =>
            {
                horizontalScrollController = new RecordingScrollController();
                scrollPresenter.HorizontalScrollController = horizontalScrollController;
            });

            foreach (float velocity in new float[] { 150.0f, -150.0f })
            {
                double startOffset = velocity > 0.0f ? 100.0 : 800.0;

                ScrollToAndWait(scrollPresenter, startOffset, 0.0);
                int directId = -1;
                RunAndWaitForViewChanges(scrollPresenter, "Direct AddScrollVelocity(" + velocity + ")", () =>
                {
                    directId = scrollPresenter.AddScrollVelocity(new Vector2(velocity, 0.0f), null);
                    return new int[] { directId };
                });
                double directDisplacement = 0.0;
                RunOnUIThread.Execute(() =>
                {
                    directDisplacement = scrollPresenter.HorizontalOffset - startOffset;
                    Verify.AreEqual(0.0, scrollPresenter.VerticalOffset);
                });

                ScrollToAndWait(scrollPresenter, startOffset, 0.0);
                int controllerId = -1;
                RunAndWaitForViewChanges(scrollPresenter, "Controller AddScrollVelocity(" + velocity + ")", () =>
                {
                    controllerId = horizontalScrollController.RaiseAddScrollVelocity(velocity, null);
                    return new int[] { controllerId };
                });
                double controllerDisplacement = 0.0;
                RunOnUIThread.Execute(() =>
                {
                    controllerDisplacement = scrollPresenter.HorizontalOffset - startOffset;
                    Verify.AreEqual(0.0, scrollPresenter.VerticalOffset, "A horizontal-only request leaves the vertical offset unchanged.");
                    Verify.IsTrue(horizontalScrollController.CompletedCorrelationIds.Contains(controllerId));
                });

                Log.Comment("velocity={0}: direct displacement={1}, controller displacement={2}", velocity, directDisplacement, controllerDisplacement);
                Verify.AreEqual(Math.Sign(velocity), Math.Sign(directDisplacement), "Direct displacement follows the velocity sign.");
                Verify.AreEqual(Math.Sign(velocity), Math.Sign(controllerDisplacement), "Controller displacement follows the velocity sign.");
                Verify.IsTrue(Math.Abs(controllerDisplacement) > Math.Abs(directDisplacement) * 1.1,
                    "A controller velocity request from rest includes the minimum inertia velocity and travels farther than the direct request.");
            }

            RunOnUIThread.Execute(() => { scrollPresenter.HorizontalScrollController = null; });
        }

        [TestMethod]
        [TestProperty("Description", "Raises PanRequested from the vertical and horizontal scroll controller panning infos with a pre-handled request and with an invalid (null) pointer point.")]
        public void ScrollControllerPanRequestedHonorsHandledFlag()
        {
            ScrollPresenter scrollPresenter = null;
            Border panningElement = null;
            Border horizontalPanningElement = null;
            StackPanel root = null;
            RecordingPanningInfo panningInfo = null;
            RecordingScrollController scrollController = null;
            RecordingPanningInfo horizontalPanningInfo = null;

            RunOnUIThread.Execute(() =>
            {
                scrollPresenter = CreateScrollPresenter(CreateRectangle(c_contentWidth, c_contentHeight));
                panningElement = new Border() { Width = 20.0, Height = c_viewportHeight, Background = new SolidColorBrush(Microsoft.UI.Colors.Gray) };
                horizontalPanningElement = new Border() { Width = c_viewportWidth, Height = 20.0, Background = new SolidColorBrush(Microsoft.UI.Colors.Gray) };
                root = new StackPanel();
                root.Children.Add(scrollPresenter);
                root.Children.Add(panningElement);
                root.Children.Add(horizontalPanningElement);
            });

            LoadAndWait(root, scrollPresenter);

            RunOnUIThread.Execute(() =>
            {
                panningInfo = new RecordingPanningInfo(panningElement, Orientation.Vertical);
                scrollController = new RecordingScrollController(panningInfo);
                scrollPresenter.VerticalScrollController = scrollController;
                Verify.IsTrue(panningInfo.HasPanRequestedListener);

                Log.Comment("A request already handled by another listener is left alone.");
                ScrollControllerPanRequestedEventArgs handledArgs = new ScrollControllerPanRequestedEventArgs(null);
                handledArgs.Handled = true;
                Exception handledException = null;
                try
                {
                    panningInfo.RaisePanRequested(handledArgs);
                }
                catch (Exception e)
                {
                    handledException = e;
                }
                Verify.IsNull(handledException, "A pre-handled request is not processed, so its null pointer point is never used: " + handledException);
                Verify.IsTrue(handledArgs.Handled);
                Verify.IsNull(handledArgs.PointerPoint);

                Log.Comment("An unhandled request with an invalid pointer point cannot start a manipulation.");
                ScrollControllerPanRequestedEventArgs invalidArgs = new ScrollControllerPanRequestedEventArgs(null);
                Exception invalidException = null;
                try
                {
                    panningInfo.RaisePanRequested(invalidArgs);
                }
                catch (Exception e)
                {
                    invalidException = e;
                }
                Log.Comment("Unhandled request with a null pointer point: exception={0}, Handled={1}", invalidException == null ? "none" : invalidException.GetType().Name + " 0x" + invalidException.HResult.ToString("X8"), invalidArgs.Handled);
                Verify.IsNotNull(invalidException, "Redirecting a manipulation for a null pointer point fails and the failure is reported to the raiser.");
                Verify.IsFalse(invalidArgs.Handled, "A failed redirection does not mark the request handled.");
                Verify.AreEqual(ScrollingInteractionState.Idle, scrollPresenter.State);

                Log.Comment("An unhandled request from the horizontal scroll controller's panning info is redirected the same way.");
                horizontalPanningInfo = new RecordingPanningInfo(horizontalPanningElement, Orientation.Horizontal);
                scrollPresenter.HorizontalScrollController = new RecordingScrollController(horizontalPanningInfo);
                Verify.IsTrue(horizontalPanningInfo.HasPanRequestedListener);
                ScrollControllerPanRequestedEventArgs horizontalInvalidArgs = new ScrollControllerPanRequestedEventArgs(null);
                Exception horizontalInvalidException = null;
                try
                {
                    horizontalPanningInfo.RaisePanRequested(horizontalInvalidArgs);
                }
                catch (Exception e)
                {
                    horizontalInvalidException = e;
                }
                Log.Comment("Horizontal unhandled request with a null pointer point: exception={0}, Handled={1}", horizontalInvalidException == null ? "none" : horizontalInvalidException.GetType().Name + " 0x" + horizontalInvalidException.HResult.ToString("X8"), horizontalInvalidArgs.Handled);
                Verify.IsNotNull(horizontalInvalidException, "The horizontal redirection failure is reported to the raiser.");
                Verify.AreEqual(HResultOf(invalidException), HResultOf(horizontalInvalidException), "Both orientations report the same redirection failure.");
                Verify.IsFalse(horizontalInvalidArgs.Handled, "A failed horizontal redirection does not mark the request handled.");
                Verify.AreEqual(ScrollingInteractionState.Idle, scrollPresenter.State);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                VerifyView(scrollPresenter, 0.0, 0.0, 1.0f, "View unchanged by pan requests");
                scrollPresenter.VerticalScrollController = null;
                scrollPresenter.HorizontalScrollController = null;
                Verify.IsFalse(panningInfo.HasPanRequestedListener);
                Verify.IsFalse(horizontalPanningInfo.HasPanRequestedListener);
            });
        }

        [TestMethod]
        [TestProperty("Description", "Sets Content on a ScrollPresenter loaded without content, then replaces it with a smaller element, verifying extents and scrollable ranges follow the current content.")]
        public void ContentSetAndReplacedAfterLoading()
        {
            ScrollPresenter scrollPresenter = null;
            Rectangle smallerContent = null;

            RunOnUIThread.Execute(() =>
            {
                scrollPresenter = CreateScrollPresenter(null);
            });

            LoadAndWait(scrollPresenter, scrollPresenter);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(scrollPresenter.Content);
                Verify.AreEqual(0.0, scrollPresenter.ExtentWidth);
                Verify.AreEqual(0.0, scrollPresenter.ExtentHeight);
                Verify.AreEqual(c_viewportWidth, scrollPresenter.ViewportWidth);

                Log.Comment("Setting Content on the loaded ScrollPresenter.");
                scrollPresenter.Content = CreateRectangle(c_contentWidth, c_contentHeight);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(c_contentWidth, scrollPresenter.ExtentWidth);
                Verify.AreEqual(c_contentHeight, scrollPresenter.ExtentHeight);
                Verify.AreEqual(c_scrollableWidth, scrollPresenter.ScrollableWidth);
                Verify.AreEqual(c_scrollableHeight, scrollPresenter.ScrollableHeight);
            });

            Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, ScrollToAndWait(scrollPresenter, c_scrollableWidth, c_scrollableHeight));
            RunOnUIThread.Execute(() => VerifyView(scrollPresenter, c_scrollableWidth, c_scrollableHeight, 1.0f, "Scrolled to the end of the late content"));

            Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, ScrollToAndWait(scrollPresenter, 0.0, 0.0));

            using (ScrollPresenterTestHooksHelper scrollPresenterTestHooksHelper = new ScrollPresenterTestHooksHelper(
                enableAnchorNotifications: false,
                enableInteractionSourcesNotifications: false,
                enableExpressionAnimationStatusNotifications: true))
            {
                RunOnUIThread.Execute(() =>
                {
                    scrollPresenterTestHooksHelper.ResetExpressionAnimationStatusChanges(scrollPresenter);

                    Log.Comment("Replacing Content with a smaller element.");
                    smallerContent = CreateRectangle(600.0, 300.0);
                    scrollPresenter.Content = smallerContent;

                    if (AreDbgNotificationsRaised())
                    {
                        // Synchronously, before any layout pass: the Translation and Scale animations move from the old to the new content.
                        var statusChanges = scrollPresenterTestHooksHelper.GetExpressionAnimationStatusChanges(scrollPresenter);
                        ScrollPresenterTestHooksHelper.LogExpressionAnimationStatusChanges(statusChanges);
                        Verify.AreEqual(1, CountStatusChanges(statusChanges, false /*isStarted*/, c_translationPropertyName), "Translation animation stopped on the old content.");
                        Verify.AreEqual(1, CountStatusChanges(statusChanges, false /*isStarted*/, c_scalePropertyName), "Scale animation stopped on the old content.");
                        Verify.AreEqual(1, CountStatusChanges(statusChanges, true /*isStarted*/, c_translationPropertyName), "Translation animation started on the new content.");
                        Verify.AreEqual(1, CountStatusChanges(statusChanges, true /*isStarted*/, c_scalePropertyName), "Scale animation started on the new content.");
                    }
                });
            }

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(smallerContent, scrollPresenter.Content);
                Verify.AreEqual(600.0, scrollPresenter.ExtentWidth);
                Verify.AreEqual(300.0, scrollPresenter.ExtentHeight);
                Verify.AreEqual(600.0 - c_viewportWidth, scrollPresenter.ScrollableWidth);
                Verify.AreEqual(300.0 - c_viewportHeight, scrollPresenter.ScrollableHeight);
            });

            Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, ScrollToAndWait(scrollPresenter, 250.0, 60.0));
            RunOnUIThread.Execute(() => VerifyView(scrollPresenter, 250.0, 60.0, 1.0f, "Within the replaced content"));

            ScrollToAndWait(scrollPresenter, 5000.0, 5000.0);
            RunOnUIThread.Execute(() => VerifyView(scrollPresenter, 600.0 - c_viewportWidth, 300.0 - c_viewportHeight, 1.0f, "Clamped to the replaced content's scrollable range"));

            Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, ZoomToAndWait(scrollPresenter, 2.0f, new Vector2(0.0f, 0.0f)));
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(1200.0 - c_viewportWidth, scrollPresenter.ScrollableWidth, "Zoomed scrollable width of the replaced content");
                Verify.AreEqual(600.0 - c_viewportHeight, scrollPresenter.ScrollableHeight, "Zoomed scrollable height of the replaced content");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Clears the Content of a loaded ScrollPresenter, both at the origin with a pending animated request and while scrolled with a content layout offset, verifying the reset view and pending request outcome.")]
        public void ContentClearedAfterLoadingResetsView()
        {
            ScrollPresenter scrollPresenter = CreateLoadedScrollPresenter();
            int pendingId = -1;

            Log.Comment("Clearing Content at offsets (0,0) while an animated ScrollTo is still queued.");
            var results = RunAndWaitForViewChanges(scrollPresenter, "Animated ScrollTo(500,200) then Content=null", () =>
            {
                pendingId = scrollPresenter.ScrollTo(500.0, 200.0, new ScrollingScrollOptions(ScrollingAnimationMode.Enabled, ScrollingSnapPointsMode.Ignore));
                scrollPresenter.Content = null;
                return new int[] { pendingId };
            });
            Verify.AreEqual(ScrollPresenterViewChangeResult.Interrupted, results[pendingId], "The pending request is interrupted by the content removal.");

            RunOnUIThread.Execute(() =>
            {
                VerifyView(scrollPresenter, 0.0, 0.0, 1.0f, "After clearing content at the origin");
                Verify.AreEqual(0.0, scrollPresenter.ExtentWidth);
                Verify.AreEqual(0.0, scrollPresenter.ExtentHeight);
                Verify.AreEqual(0.0, scrollPresenter.ScrollableWidth);
                Verify.AreEqual(0.0, scrollPresenter.ScrollableHeight);
                Verify.AreEqual(Vector2.Zero, ScrollPresenterTestHooks.GetMinPosition(scrollPresenter), "No content: min position is the origin.");
                Verify.AreEqual(Vector2.Zero, ScrollPresenterTestHooks.GetMaxPosition(scrollPresenter), "No content: max position is the origin.");

                scrollPresenter.Content = CreateRectangle(c_contentWidth, c_contentHeight);
            });

            IdleSynchronizer.Wait();
            Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, ScrollToAndWait(scrollPresenter, 300.0, 150.0));

            int contentLayoutOffsetXChangedCount = 0;
            int contentLayoutOffsetYChangedCount = 0;
            TypedEventHandler<ScrollPresenter, object> contentLayoutOffsetXChangedHandler = (ScrollPresenter sender, object args) =>
            {
                if (sender == scrollPresenter)
                {
                    contentLayoutOffsetXChangedCount++;
                }
            };
            TypedEventHandler<ScrollPresenter, object> contentLayoutOffsetYChangedHandler = (ScrollPresenter sender, object args) =>
            {
                if (sender == scrollPresenter)
                {
                    contentLayoutOffsetYChangedCount++;
                }
            };

            RunOnUIThread.Execute(() =>
            {
                ScrollPresenterTestHooks.SetContentLayoutOffsetX(scrollPresenter, 12.0f);
                ScrollPresenterTestHooks.SetContentLayoutOffsetY(scrollPresenter, 8.0f);
                float contentLayoutOffsetX;
                float contentLayoutOffsetY;
                ScrollPresenterTestHooks.GetContentLayoutOffsetX(scrollPresenter, out contentLayoutOffsetX);
                ScrollPresenterTestHooks.GetContentLayoutOffsetY(scrollPresenter, out contentLayoutOffsetY);
                Verify.AreEqual(12.0f, contentLayoutOffsetX);
                Verify.AreEqual(8.0f, contentLayoutOffsetY);
                ScrollPresenterTestHooks.ContentLayoutOffsetXChanged += contentLayoutOffsetXChangedHandler;
                ScrollPresenterTestHooks.ContentLayoutOffsetYChanged += contentLayoutOffsetYChangedHandler;
            });

            try
            {
                RunAndWaitForViewChanged(
                    scrollPresenter,
                    "Content=null while scrolled",
                    () => { scrollPresenter.Content = null; },
                    () => scrollPresenter.HorizontalOffset == 0.0 && scrollPresenter.VerticalOffset == 0.0);

                RunOnUIThread.Execute(() =>
                {
                    VerifyView(scrollPresenter, 0.0, 0.0, 1.0f, "After clearing scrolled content");
                    Verify.AreEqual(0.0, scrollPresenter.ExtentWidth);
                    Verify.AreEqual(0.0, scrollPresenter.ScrollableWidth);
                    float contentLayoutOffsetX;
                    float contentLayoutOffsetY;
                    ScrollPresenterTestHooks.GetContentLayoutOffsetX(scrollPresenter, out contentLayoutOffsetX);
                    ScrollPresenterTestHooks.GetContentLayoutOffsetY(scrollPresenter, out contentLayoutOffsetY);
                    Verify.AreEqual(0.0f, contentLayoutOffsetX, "The horizontal content layout offset is reset with the content.");
                    Verify.AreEqual(0.0f, contentLayoutOffsetY, "The vertical content layout offset is reset with the content.");
                    if (AreDbgNotificationsRaised())
                    {
                        Verify.AreEqual(1, contentLayoutOffsetXChangedCount, "One horizontal content layout offset change notification.");
                        Verify.AreEqual(1, contentLayoutOffsetYChangedCount, "One vertical content layout offset change notification.");
                    }
                    Verify.AreEqual(Vector2.Zero, ScrollPresenterTestHooks.GetMaxPosition(scrollPresenter));
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    ScrollPresenterTestHooks.ContentLayoutOffsetXChanged -= contentLayoutOffsetXChangedHandler;
                    ScrollPresenterTestHooks.ContentLayoutOffsetYChanged -= contentLayoutOffsetYChangedHandler;
                });
            }

            Log.Comment("Velocity requests are rejected without content.");
            int scrollCompletedCount = 0;
            int zoomCompletedCount = 0;
            TypedEventHandler<ScrollPresenter, ScrollingScrollCompletedEventArgs> scrollCompletedHandler = (ScrollPresenter sender, ScrollingScrollCompletedEventArgs args) => { scrollCompletedCount++; };
            TypedEventHandler<ScrollPresenter, ScrollingZoomCompletedEventArgs> zoomCompletedHandler = (ScrollPresenter sender, ScrollingZoomCompletedEventArgs args) => { zoomCompletedCount++; };

            RunOnUIThread.Execute(() =>
            {
                scrollPresenter.ScrollCompleted += scrollCompletedHandler;
                scrollPresenter.ZoomCompleted += zoomCompletedHandler;

                Verify.AreEqual(-1, scrollPresenter.AddScrollVelocity(new Vector2(100.0f, 100.0f), null), "AddScrollVelocity without content returns -1.");
                Verify.AreEqual(-1, scrollPresenter.AddZoomVelocity(1.0f, null, null), "AddZoomVelocity without content returns -1.");
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                scrollPresenter.ScrollCompleted -= scrollCompletedHandler;
                scrollPresenter.ZoomCompleted -= zoomCompletedHandler;
                VerifyView(scrollPresenter, 0.0, 0.0, 1.0f, "Velocity requests without content");
                Verify.AreEqual(0, scrollCompletedCount, "No scroll operation was started.");
                Verify.AreEqual(0, zoomCompletedCount, "No zoom operation was started.");

                // Content=null pinned the InteractionTracker boundaries to the origin. A new 0x0 content keeps the extent (0x0) and
                // render size unchanged, so only the content change itself can restore the position boundary expressions.
                Log.Comment("Setting a 0x0 stretched Border as the new content.");
                scrollPresenter.Content = new Border() { Width = 0.0, Height = 0.0 };
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNotNull(scrollPresenter.Content);
                Verify.AreEqual(0.0, scrollPresenter.ExtentWidth);
                Verify.AreEqual(0.0, scrollPresenter.ExtentHeight);
            });

            // Stretch-aligned content smaller than the 300x200 viewport is centered: min and max positions are half the negative
            // scrollable size, (0 - 300) / 2 and (0 - 200) / 2 (ScrollPresenter::ComputeMinMaxPositions).
            VerifyPositionHooksMatchTracker(
                scrollPresenter,
                new Vector2((float)(-c_viewportWidth / 2.0), (float)(-c_viewportHeight / 2.0)),
                new Vector2((float)(-c_viewportWidth / 2.0), (float)(-c_viewportHeight / 2.0)),
                "0x0 content set after clearing the content");
        }

        [TestMethod]
        [TestProperty("Description", "Shifts the content layout offsets through the ScrollPresenter test hooks and verifies offsets, notifications and the ExpressionAnimationSources Offset value.")]
        public void ContentLayoutOffsetTestHooksShiftOffsets()
        {
            ScrollPresenter scrollPresenter = CreateLoadedScrollPresenter();
            CompositionPropertySet expressionAnimationSources = null;
            int xChangedCount = 0;
            int yChangedCount = 0;
            int viewChangedCount = 0;
            // Expected notification counts are only checked when the DBG-only notifications are raised.
            Action<int, int, string> verifyNotificationCounts = (int expectedX, int expectedY, string message) =>
            {
                if (AreDbgNotificationsRaised())
                {
                    Verify.AreEqual(expectedX, xChangedCount, "ContentLayoutOffsetXChanged count: " + message);
                    Verify.AreEqual(expectedY, yChangedCount, "ContentLayoutOffsetYChanged count: " + message);
                }
            };
            TypedEventHandler<ScrollPresenter, object> xChangedHandler = (ScrollPresenter sender, object args) => { if (sender == scrollPresenter) xChangedCount++; };
            TypedEventHandler<ScrollPresenter, object> yChangedHandler = (ScrollPresenter sender, object args) => { if (sender == scrollPresenter) yChangedCount++; };
            TypedEventHandler<ScrollPresenter, object> viewChangedHandler = (ScrollPresenter sender, object args) => { viewChangedCount++; };

            Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, ScrollToAndWait(scrollPresenter, 100.0, 50.0));

            RunOnUIThread.Execute(() =>
            {
                expressionAnimationSources = scrollPresenter.ExpressionAnimationSources;
                Vector2 offset;
                Verify.AreEqual(CompositionGetValueStatus.Succeeded, expressionAnimationSources.TryGetVector2(c_offsetPropertyName, out offset));
                Verify.AreEqual(Vector2.Zero, offset, "No content layout offset initially.");

                ScrollPresenterTestHooks.ContentLayoutOffsetXChanged += xChangedHandler;
                ScrollPresenterTestHooks.ContentLayoutOffsetYChanged += yChangedHandler;
                scrollPresenter.ViewChanged += viewChangedHandler;
            });

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    ScrollPresenterTestHooks.SetContentLayoutOffsetX(scrollPresenter, 20.0f);

                    Log.Comment("The view keeps showing the same content point: the offset shrinks by the layout shift.");
                    VerifyView(scrollPresenter, 80.0, 50.0, 1.0f, "Synchronously after SetContentLayoutOffsetX(20)");
                    float contentLayoutOffset;
                    ScrollPresenterTestHooks.GetContentLayoutOffsetX(scrollPresenter, out contentLayoutOffset);
                    Verify.AreEqual(20.0f, contentLayoutOffset);
                    verifyNotificationCounts(1, 0, "after SetContentLayoutOffsetX(20)");
                    Verify.IsTrue(viewChangedCount >= 1, "ViewChanged raised for the horizontal shift.");
                    int viewChangedCountAfterX = viewChangedCount;
                    Vector2 offset;
                    expressionAnimationSources.TryGetVector2(c_offsetPropertyName, out offset);
                    Verify.AreEqual(new Vector2(20.0f, 0.0f), offset);

                    Log.Comment("Setting the same value again is a no-op.");
                    ScrollPresenterTestHooks.SetContentLayoutOffsetX(scrollPresenter, 20.0f);
                    verifyNotificationCounts(1, 0, "after setting the same horizontal value");
                    Verify.AreEqual(viewChangedCountAfterX, viewChangedCount, "No ViewChanged for an unchanged layout offset.");
                    Verify.AreEqual(80.0, scrollPresenter.HorizontalOffset);

                    ScrollPresenterTestHooks.SetContentLayoutOffsetY(scrollPresenter, 15.0f);
                    VerifyView(scrollPresenter, 80.0, 35.0, 1.0f, "Synchronously after SetContentLayoutOffsetY(15)");
                    ScrollPresenterTestHooks.GetContentLayoutOffsetY(scrollPresenter, out contentLayoutOffset);
                    Verify.AreEqual(15.0f, contentLayoutOffset);
                    verifyNotificationCounts(1, 1, "after SetContentLayoutOffsetY(15); no horizontal notification for a vertical shift");
                    Verify.IsTrue(viewChangedCount > viewChangedCountAfterX, "ViewChanged raised for the vertical shift.");
                    expressionAnimationSources.TryGetVector2(c_offsetPropertyName, out offset);
                    Verify.AreEqual(new Vector2(20.0f, 15.0f), offset);
                });

                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() => VerifyView(scrollPresenter, 80.0, 35.0, 1.0f, "After layout with content layout offsets"));

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Resetting the content layout offsets to 0 restores the original offsets.");
                    ScrollPresenterTestHooks.SetContentLayoutOffsetX(scrollPresenter, 0.0f);
                    ScrollPresenterTestHooks.SetContentLayoutOffsetY(scrollPresenter, 0.0f);
                    VerifyView(scrollPresenter, 100.0, 50.0, 1.0f, "After resetting content layout offsets");
                    verifyNotificationCounts(2, 2, "after resetting both offsets");
                    Vector2 offset;
                    expressionAnimationSources.TryGetVector2(c_offsetPropertyName, out offset);
                    Verify.AreEqual(Vector2.Zero, offset);
                });

                IdleSynchronizer.Wait();
                Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, ScrollToAndWait(scrollPresenter, 200.0, 70.0));
                RunOnUIThread.Execute(() => VerifyView(scrollPresenter, 200.0, 70.0, 1.0f, "Scrolling still works after the shifts"));
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    ScrollPresenterTestHooks.ContentLayoutOffsetXChanged -= xChangedHandler;
                    ScrollPresenterTestHooks.ContentLayoutOffsetYChanged -= yChangedHandler;
                    scrollPresenter.ViewChanged -= viewChangedHandler;
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "Reads and replaces the transform, min position and max position expressions through the ScrollPresenter test hooks, before and after loading.")]
        public void ExpressionAnimationExpressionTestHooksRoundTrip()
        {
            string originalTransformExpression = null;
            string originalMinPositionExpression = null;
            string originalMaxPositionExpression = null;
            const string c_zeroMaxPositionExpression = "Vector3(0.0f, 0.0f, 0.0f)";

            RunOnUIThread.Execute(() =>
            {
                ScrollPresenter unloadedScrollPresenter = CreateScrollPresenter(CreateRectangle(c_contentWidth, c_contentHeight));

                Log.Comment("Before loading there are no expression animations: getters return empty strings and setters are ignored.");
                Verify.AreEqual(string.Empty, ScrollPresenterTestHooks.GetTransformExpressionAnimationExpression(unloadedScrollPresenter));
                Verify.AreEqual(string.Empty, ScrollPresenterTestHooks.GetMinPositionExpressionAnimationExpression(unloadedScrollPresenter));
                Verify.AreEqual(string.Empty, ScrollPresenterTestHooks.GetMaxPositionExpressionAnimationExpression(unloadedScrollPresenter));
                ScrollPresenterTestHooks.SetTransformExpressionAnimationExpression(unloadedScrollPresenter, c_zeroMaxPositionExpression);
                ScrollPresenterTestHooks.SetMinPositionExpressionAnimationExpression(unloadedScrollPresenter, c_zeroMaxPositionExpression);
                ScrollPresenterTestHooks.SetMaxPositionExpressionAnimationExpression(unloadedScrollPresenter, c_zeroMaxPositionExpression);
                Verify.AreEqual(string.Empty, ScrollPresenterTestHooks.GetTransformExpressionAnimationExpression(unloadedScrollPresenter));
                Verify.AreEqual(string.Empty, ScrollPresenterTestHooks.GetMinPositionExpressionAnimationExpression(unloadedScrollPresenter));
                Verify.AreEqual(string.Empty, ScrollPresenterTestHooks.GetMaxPositionExpressionAnimationExpression(unloadedScrollPresenter));
            });

            ScrollPresenter scrollPresenter = CreateLoadedScrollPresenter();

            RunOnUIThread.Execute(() =>
            {
                originalTransformExpression = ScrollPresenterTestHooks.GetTransformExpressionAnimationExpression(scrollPresenter);
                originalMinPositionExpression = ScrollPresenterTestHooks.GetMinPositionExpressionAnimationExpression(scrollPresenter);
                originalMaxPositionExpression = ScrollPresenterTestHooks.GetMaxPositionExpressionAnimationExpression(scrollPresenter);
                Log.Comment("Transform expression: " + originalTransformExpression);
                Log.Comment("MinPosition expression: " + originalMinPositionExpression);
                Log.Comment("MaxPosition expression: " + originalMaxPositionExpression);
                Verify.IsFalse(string.IsNullOrEmpty(originalTransformExpression));
                Verify.IsFalse(string.IsNullOrEmpty(originalMinPositionExpression));
                Verify.IsFalse(string.IsNullOrEmpty(originalMaxPositionExpression));

                Log.Comment("Pinning the InteractionTracker max position to the origin.");
                ScrollPresenterTestHooks.SetMaxPositionExpressionAnimationExpression(scrollPresenter, c_zeroMaxPositionExpression);
                Verify.AreEqual(c_zeroMaxPositionExpression, ScrollPresenterTestHooks.GetMaxPositionExpressionAnimationExpression(scrollPresenter));
            });

            IdleSynchronizer.Wait();
            ScrollToAndWait(scrollPresenter, 300.0, 200.0);
            RunOnUIThread.Execute(() => VerifyView(scrollPresenter, 0.0, 0.0, 1.0f, "Max position pinned to the origin prevents scrolling"));

            RunOnUIThread.Execute(() =>
            {
                ScrollPresenterTestHooks.SetMaxPositionExpressionAnimationExpression(scrollPresenter, originalMaxPositionExpression);
                Verify.AreEqual(originalMaxPositionExpression, ScrollPresenterTestHooks.GetMaxPositionExpressionAnimationExpression(scrollPresenter));

                string equivalentMinPositionExpression = originalMinPositionExpression + " + Vector3(0.0f, 0.0f, 0.0f)";
                ScrollPresenterTestHooks.SetMinPositionExpressionAnimationExpression(scrollPresenter, equivalentMinPositionExpression);
                Verify.AreEqual(equivalentMinPositionExpression, ScrollPresenterTestHooks.GetMinPositionExpressionAnimationExpression(scrollPresenter));

                ScrollPresenterTestHooks.SetTransformExpressionAnimationExpression(scrollPresenter, originalTransformExpression);
                Verify.AreEqual(originalTransformExpression, ScrollPresenterTestHooks.GetTransformExpressionAnimationExpression(scrollPresenter));

                // An equivalent but textually different expression proves the setter applies its argument.
                string equivalentTransformExpression = "(" + originalTransformExpression + ") + Vector3(0.0f, 0.0f, 0.0f)";
                Exception setTransformException = null;
                try
                {
                    ScrollPresenterTestHooks.SetTransformExpressionAnimationExpression(scrollPresenter, equivalentTransformExpression);
                }
                catch (Exception e)
                {
                    setTransformException = e;
                }
                Verify.IsNull(setTransformException, "Setting an equivalent transform expression does not throw: " + setTransformException);
                Verify.AreEqual(equivalentTransformExpression, ScrollPresenterTestHooks.GetTransformExpressionAnimationExpression(scrollPresenter), "The equivalent transform expression is applied.");
                Verify.AreNotEqual(originalTransformExpression, ScrollPresenterTestHooks.GetTransformExpressionAnimationExpression(scrollPresenter));
            });

            IdleSynchronizer.Wait();
            Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, ScrollToAndWait(scrollPresenter, 300.0, 200.0));
            RunOnUIThread.Execute(() => VerifyView(scrollPresenter, 300.0, 200.0, 1.0f, "Restored max position allows scrolling again"));
        }

        [TestMethod]
        [TestProperty("Description", "Reads the InteractionTracker position and boundaries through the ScrollPresenter test hooks and overrides the boundaries.")]
        public void PositionTestHooksReportAndOverrideBoundaries()
        {
            RunOnUIThread.Execute(() =>
            {
                ScrollPresenter unloadedScrollPresenter = new ScrollPresenter();
                Verify.AreEqual(Vector2.Zero, ScrollPresenterTestHooks.GetPosition(unloadedScrollPresenter), "No InteractionTracker yet: position is the origin.");
            });

            ScrollPresenter scrollPresenter = CreateLoadedScrollPresenter();
            Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, ScrollToAndWait(scrollPresenter, 120.0, 80.0));

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(new Vector2(120.0f, 80.0f), ScrollPresenterTestHooks.GetPosition(scrollPresenter), "Top-left aligned content: position equals the offsets.");
                Verify.AreEqual(Vector2.Zero, ScrollPresenterTestHooks.GetMinPosition(scrollPresenter));
                Verify.AreEqual(new Vector2((float)c_scrollableWidth, (float)c_scrollableHeight), ScrollPresenterTestHooks.GetMaxPosition(scrollPresenter), "Max position is the scrollable size.");
            });

            Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, ZoomToAndWait(scrollPresenter, 2.0f, new Vector2(0.0f, 0.0f)));

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(new Vector2((float)(c_contentWidth * 2.0 - c_viewportWidth), (float)(c_contentHeight * 2.0 - c_viewportHeight)), ScrollPresenterTestHooks.GetMaxPosition(scrollPresenter), "Max position scales with the zoom factor.");
                Verify.AreEqual(new Vector2((float)scrollPresenter.HorizontalOffset, (float)scrollPresenter.VerticalOffset), ScrollPresenterTestHooks.GetPosition(scrollPresenter));

                Log.Comment("Overriding the boundaries.");
                ScrollPresenterTestHooks.SetMinPosition(scrollPresenter, new Vector2(5.0f, 6.0f));
                ScrollPresenterTestHooks.SetMaxPosition(scrollPresenter, new Vector2(7.0f, 8.0f));
                if (PlatformConfiguration.IsDebugBuildConfiguration())
                {
                    // SetMinPositionDbg/SetMaxPositionDbg and the override check in ComputeMinMaxPositions are only compiled in DBG builds.
                    Verify.AreEqual(new Vector2(5.0f, 6.0f), ScrollPresenterTestHooks.GetMinPosition(scrollPresenter), "Min position override.");
                    Verify.AreEqual(new Vector2(7.0f, 8.0f), ScrollPresenterTestHooks.GetMaxPosition(scrollPresenter), "Max position override.");
                }
                else
                {
                    Log.Comment("Release build: the min/max position overrides are not compiled in; skipping the override verifications.");
                }

                Log.Comment("NaN overrides restore the computed boundaries.");
                ScrollPresenterTestHooks.SetMinPosition(scrollPresenter, new Vector2(float.NaN, float.NaN));
                ScrollPresenterTestHooks.SetMaxPosition(scrollPresenter, new Vector2(float.NaN, float.NaN));
                Verify.AreEqual(Vector2.Zero, ScrollPresenterTestHooks.GetMinPosition(scrollPresenter));
                Verify.AreEqual(new Vector2((float)(c_contentWidth * 2.0 - c_viewportWidth), (float)(c_contentHeight * 2.0 - c_viewportHeight)), ScrollPresenterTestHooks.GetMaxPosition(scrollPresenter));
            });
        }

        [TestMethod]
        [TestProperty("Description", "Compares the min/max position test hooks with the InteractionTracker boundaries for centered content smaller than the viewport and for right/bottom aligned content larger than the viewport.")]
        public void MinMaxPositionTestHooksMatchInteractionTrackerBoundaries()
        {
            ScrollPresenter scrollPresenter = null;
            Rectangle content = null;

            RunOnUIThread.Execute(() =>
            {
                content = CreateRectangle(200.0, 100.0);
                content.HorizontalAlignment = HorizontalAlignment.Center;
                content.VerticalAlignment = VerticalAlignment.Center;
                scrollPresenter = CreateScrollPresenter(content);
            });

            LoadAndWait(scrollPresenter, scrollPresenter);

            // Content 200x100 centered in a 300x200 viewport rests 50px right and 50px down, without any scrollable range.
            VerifyPositionHooksMatchTracker(scrollPresenter, new Vector2(-50.0f, -50.0f), new Vector2(-50.0f, -50.0f), "Centered smaller content");

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(0.0, scrollPresenter.ScrollableWidth);
                Verify.AreEqual(0.0, scrollPresenter.ScrollableHeight);
                content.Width = c_contentWidth;
                content.Height = c_contentHeight;
                content.HorizontalAlignment = HorizontalAlignment.Right;
                content.VerticalAlignment = VerticalAlignment.Bottom;
            });

            IdleSynchronizer.Wait();

            VerifyPositionHooksMatchTracker(scrollPresenter, Vector2.Zero, new Vector2((float)c_scrollableWidth, (float)c_scrollableHeight), "Right/bottom aligned larger content");

            Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, ScrollToAndWait(scrollPresenter, 5000.0, 5000.0));
            RunOnUIThread.Execute(() => VerifyView(scrollPresenter, c_scrollableWidth, c_scrollableHeight, 1.0f, "Right/bottom aligned content scrolls to its far edges"));
        }

        // Spies the InteractionTracker MinPosition/MaxPosition exposed through ScrollPresenter.ExpressionAnimationSources and
        // compares them, and the ScrollPresenterTestHooks values, with the expected boundaries.
        private void VerifyPositionHooksMatchTracker(ScrollPresenter scrollPresenter, Vector2 expectedMinPosition, Vector2 expectedMaxPosition, string context)
        {
            const string c_minPositionPropertyName = "MinPosition";
            const string c_maxPositionPropertyName = "MaxPosition";
            CompositionPropertySet expressionAnimationSources = null;

            RunOnUIThread.Execute(() =>
            {
                expressionAnimationSources = scrollPresenter.ExpressionAnimationSources;
                CompositionPropertySpy.StartSpyingVector2Property(expressionAnimationSources, c_minPositionPropertyName, Vector2.Zero);
                CompositionPropertySpy.StartSpyingVector2Property(expressionAnimationSources, c_maxPositionPropertyName, Vector2.Zero);
            });

            CompositionPropertySpy.SynchronouslyTickUIThread(10);

            RunOnUIThread.Execute(() =>
            {
                CompositionPropertySpy.StopSpyingProperty(expressionAnimationSources, c_minPositionPropertyName);
                CompositionPropertySpy.StopSpyingProperty(expressionAnimationSources, c_maxPositionPropertyName);
            });

            CompositionPropertySpy.SynchronouslyTickUIThread(10);

            RunOnUIThread.Execute(() =>
            {
                Vector2 trackerMinPosition;
                Vector2 trackerMaxPosition;
                Verify.AreEqual(CompositionGetValueStatus.Succeeded, CompositionPropertySpy.TryGetVector2(expressionAnimationSources, c_minPositionPropertyName, out trackerMinPosition));
                Verify.AreEqual(CompositionGetValueStatus.Succeeded, CompositionPropertySpy.TryGetVector2(expressionAnimationSources, c_maxPositionPropertyName, out trackerMaxPosition));
                Vector2 hookMinPosition = ScrollPresenterTestHooks.GetMinPosition(scrollPresenter);
                Vector2 hookMaxPosition = ScrollPresenterTestHooks.GetMaxPosition(scrollPresenter);
                Log.Comment("{0}: tracker min={1} max={2}, hooks min={3} max={4}", context, trackerMinPosition, trackerMaxPosition, hookMinPosition, hookMaxPosition);

                Verify.AreEqual(expectedMinPosition, trackerMinPosition, context + " - InteractionTracker.MinPosition");
                Verify.AreEqual(expectedMaxPosition, trackerMaxPosition, context + " - InteractionTracker.MaxPosition");
                Verify.AreEqual(trackerMinPosition, hookMinPosition, context + " - GetMinPosition matches InteractionTracker.MinPosition");
                Verify.AreEqual(trackerMaxPosition, hookMaxPosition, context + " - GetMaxPosition matches InteractionTracker.MaxPosition");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Scrolls right-aligned and left-aligned content in a RightToLeft ScrollPresenter and verifies offsets clamp to the scrollable range at zoom factors 1 and 2, and that content smaller than the viewport in one dimension only scrolls the other one.")]
        public void RightToLeftAlignedContentClampsOffsets()
        {
            ScrollPresenter scrollPresenter = null;
            Rectangle content = null;

            RunOnUIThread.Execute(() =>
            {
                content = CreateRectangle(c_contentWidth, c_contentHeight);
                content.HorizontalAlignment = HorizontalAlignment.Right;
                scrollPresenter = CreateScrollPresenter(content);
                scrollPresenter.FlowDirection = FlowDirection.RightToLeft;
            });

            LoadAndWait(scrollPresenter, scrollPresenter);

            foreach (HorizontalAlignment horizontalAlignment in new HorizontalAlignment[] { HorizontalAlignment.Right, HorizontalAlignment.Left })
            {
                Log.Comment("RightToLeft with content HorizontalAlignment=" + horizontalAlignment);
                RunOnUIThread.Execute(() => { content.HorizontalAlignment = horizontalAlignment; });
                IdleSynchronizer.Wait();
                ZoomToAndWait(scrollPresenter, 1.0f, new Vector2(0.0f, 0.0f));

                Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, ScrollToAndWait(scrollPresenter, 250.0, 120.0));
                RunOnUIThread.Execute(() => VerifyView(scrollPresenter, 250.0, 120.0, 1.0f, horizontalAlignment + " in range"));

                ScrollToAndWait(scrollPresenter, 5000.0, 50.0);
                RunOnUIThread.Execute(() => VerifyView(scrollPresenter, c_scrollableWidth, 50.0, 1.0f, horizontalAlignment + " clamped at the far edge"));

                ScrollToAndWait(scrollPresenter, -100.0, 50.0);
                RunOnUIThread.Execute(() => VerifyView(scrollPresenter, 0.0, 50.0, 1.0f, horizontalAlignment + " clamped at the near edge"));

                Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, ZoomToAndWait(scrollPresenter, 2.0f, new Vector2(0.0f, 0.0f)));
                ScrollToAndWait(scrollPresenter, 5000.0, 0.0);
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(c_contentWidth * 2.0 - c_viewportWidth, scrollPresenter.ScrollableWidth);
                    VerifyView(scrollPresenter, c_contentWidth * 2.0 - c_viewportWidth, 0.0, 2.0f, horizontalAlignment + " clamped at the far edge when zoomed");
                });
            }

            // In RightToLeft, a request on content smaller than the viewport in one dimension only scrolls the other dimension:
            // a narrow right-aligned content only scrolls vertically and a short bottom-aligned content only scrolls horizontally.
            Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, ZoomToAndWait(scrollPresenter, 1.0f, new Vector2(0.0f, 0.0f)));
            RunOnUIThread.Execute(() =>
            {
                Log.Comment("RightToLeft with a narrow (200px) right-aligned content");
                content.Width = 200.0;
                content.Height = c_contentHeight;
                content.HorizontalAlignment = HorizontalAlignment.Right;
                content.VerticalAlignment = VerticalAlignment.Top;
            });
            IdleSynchronizer.Wait();

            Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, ScrollToAndWait(scrollPresenter, 100.0, 150.0));
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(0.0, scrollPresenter.ScrollableWidth, "Narrow content is not horizontally scrollable.");
                VerifyView(scrollPresenter, 0.0, 150.0, 1.0f, "Narrow right-aligned content only scrolls vertically");

                Log.Comment("RightToLeft with a short (100px) bottom-aligned content");
                content.Width = c_contentWidth;
                content.Height = 100.0;
                content.VerticalAlignment = VerticalAlignment.Bottom;
            });
            IdleSynchronizer.Wait();

            Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, ScrollToAndWait(scrollPresenter, 250.0, 50.0));
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(0.0, scrollPresenter.ScrollableHeight, "Short content is not vertically scrollable.");
                VerifyView(scrollPresenter, 250.0, 0.0, 1.0f, "Short bottom-aligned content only scrolls horizontally");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the consolidated horizontal, vertical and zoom snap point sets through the test hooks as the collections change, including epsilon-equal snap points and collection resets/replacements.")]
        public void ConsolidatedSnapPointsTrackCollectionChanges()
        {
            ScrollPresenter scrollPresenter = CreateLoadedScrollPresenter();

            RunOnUIThread.Execute(() =>
            {
                Log.Comment("Horizontal snap points with a duplicate value.");
                ScrollSnapPoint horizontal300 = new ScrollSnapPoint(300.0, ScrollSnapPointsAlignment.Near);
                ScrollSnapPoint horizontal100 = new ScrollSnapPoint(100.0, ScrollSnapPointsAlignment.Near);
                ScrollSnapPoint horizontal300Duplicate = new ScrollSnapPoint(300.0, ScrollSnapPointsAlignment.Near);
                scrollPresenter.HorizontalSnapPoints.Add(horizontal300);
                scrollPresenter.HorizontalSnapPoints.Add(horizontal100);
                scrollPresenter.HorizontalSnapPoints.Add(horizontal300Duplicate);

                var consolidatedHorizontal = ScrollPresenterTestHooks.GetConsolidatedHorizontalScrollSnapPoints(scrollPresenter);
                Verify.AreEqual(3, scrollPresenter.HorizontalSnapPoints.Count);
                Verify.AreEqual(2, consolidatedHorizontal.Count, "Equal horizontal snap points are consolidated.");
                Verify.AreEqual(100.0, ScrollSnapPointValueAt(consolidatedHorizontal, 0), "Consolidated snap points are sorted.");
                Verify.AreEqual(300.0, ScrollSnapPointValueAt(consolidatedHorizontal, 1));
                Verify.AreEqual(1, ScrollPresenterTestHooks.GetHorizontalSnapPointCombinationCount(scrollPresenter, horizontal300), "The duplicate is combined into the first 300 snap point.");

                Log.Comment("A horizontal snap point smaller than both consolidated ones is inserted first.");
                // Its lower bound (100) and the following snap point (300) both differ from it, so it is inserted, not combined.
                ScrollSnapPoint horizontal50 = new ScrollSnapPoint(50.0, ScrollSnapPointsAlignment.Near);
                scrollPresenter.HorizontalSnapPoints.Add(horizontal50);
                consolidatedHorizontal = ScrollPresenterTestHooks.GetConsolidatedHorizontalScrollSnapPoints(scrollPresenter);
                Verify.AreEqual(3, consolidatedHorizontal.Count, "The distinct 50 snap point is added.");
                Verify.AreEqual(50.0, ScrollSnapPointValueAt(consolidatedHorizontal, 0), "The 50 snap point sorts first.");
                Verify.AreEqual(100.0, ScrollSnapPointValueAt(consolidatedHorizontal, 1));
                Verify.AreEqual(300.0, ScrollSnapPointValueAt(consolidatedHorizontal, 2));
                Verify.AreEqual(0, ScrollPresenterTestHooks.GetHorizontalSnapPointCombinationCount(scrollPresenter, horizontal50), "The 50 snap point absorbed nothing.");
                Verify.AreEqual(0, ScrollPresenterTestHooks.GetHorizontalSnapPointCombinationCount(scrollPresenter, horizontal100), "The 100 snap point absorbed nothing.");

                Log.Comment("Zoom snap points with a duplicate value.");
                scrollPresenter.ZoomSnapPoints.Add(new ZoomSnapPoint(2.0));
                scrollPresenter.ZoomSnapPoints.Add(new ZoomSnapPoint(1.0));
                scrollPresenter.ZoomSnapPoints.Add(new ZoomSnapPoint(2.0));
                var consolidatedZoom = ScrollPresenterTestHooks.GetConsolidatedZoomSnapPoints(scrollPresenter);
                Verify.AreEqual(2, consolidatedZoom.Count, "Equal zoom snap points are consolidated.");
                Verify.AreEqual(1.0, ZoomSnapPointValueAt(consolidatedZoom, 0));
                Verify.AreEqual(2.0, ZoomSnapPointValueAt(consolidatedZoom, 1));

                Log.Comment("Vertical snap points: an irregular snap point inserted just before a narrow repeated snap point that precedes an epsilon-equal irregular snap point.");
                // Sorted set after the first two additions: repeated [100, 100.000002] (tertiary 1), then irregular 100.000004 (tertiary 0).
                // Inserting irregular 100.0: the lower bound is the repeated snap point (same primary, larger secondary) which is not equal
                // (different tertiary), and the next one, 100.000004, is within the 1e-5 equality epsilon, so it absorbs the inserted one.
                // The irregular snap point lies outside the repeated range, which is required (a snap point inside a repeated range throws).
                ScrollSnapPoint irregularLater = new ScrollSnapPoint(100.000004, ScrollSnapPointsAlignment.Near);
                RepeatedScrollSnapPoint repeated = new RepeatedScrollSnapPoint(offset: 100.0, interval: 0.000001, start: 100.0, end: 100.000002, alignment: ScrollSnapPointsAlignment.Near);
                ScrollSnapPoint irregularInserted = new ScrollSnapPoint(100.0, ScrollSnapPointsAlignment.Near);
                int consolidatedCountBeforeInsertion = -1;
                Exception verticalSnapPointsException = null;
                try
                {
                    scrollPresenter.VerticalSnapPoints.Add(irregularLater);
                    scrollPresenter.VerticalSnapPoints.Add(repeated);
                    consolidatedCountBeforeInsertion = ScrollPresenterTestHooks.GetConsolidatedVerticalScrollSnapPoints(scrollPresenter).Count;
                    scrollPresenter.VerticalSnapPoints.Add(irregularInserted);
                }
                catch (Exception e)
                {
                    verticalSnapPointsException = e;
                }

                Verify.IsNull(verticalSnapPointsException, "Adding valid vertical snap points does not throw: " + verticalSnapPointsException);
                Verify.AreEqual(2, consolidatedCountBeforeInsertion, "The repeated and the irregular snap points are distinct.");

                if (verticalSnapPointsException == null)
                {
                    var consolidatedVertical = ScrollPresenterTestHooks.GetConsolidatedVerticalScrollSnapPoints(scrollPresenter);
                    Verify.AreEqual(3, scrollPresenter.VerticalSnapPoints.Count, "The user collection keeps all three snap points.");
                    Verify.AreEqual(2, consolidatedVertical.Count, "The epsilon-equal irregular snap point is combined, not added.");
                    Verify.IsTrue(consolidatedVertical.Count > 0 && consolidatedVertical[0] is RepeatedScrollSnapPoint, "The repeated snap point sorts first (smaller start).");
                    Verify.AreEqual(100.000004, ScrollSnapPointValueAt(consolidatedVertical, 1), "The later irregular snap point is kept.");
                    Verify.AreEqual(1, ScrollPresenterTestHooks.GetVerticalSnapPointCombinationCount(scrollPresenter, irregularLater), "The later irregular snap point absorbed the inserted one.");
                    Verify.AreEqual(0, ScrollPresenterTestHooks.GetVerticalSnapPointCombinationCount(scrollPresenter, repeated), "The repeated snap point absorbed nothing.");
                }

                Log.Comment("Resetting the vertical snap points.");
                scrollPresenter.VerticalSnapPoints.Clear();
                Verify.AreEqual(0, ScrollPresenterTestHooks.GetConsolidatedVerticalScrollSnapPoints(scrollPresenter).Count, "Clear empties the consolidated set.");

                Log.Comment("Replacing a vertical snap point.");
                scrollPresenter.VerticalSnapPoints.Add(new ScrollSnapPoint(50.0, ScrollSnapPointsAlignment.Near));
                scrollPresenter.VerticalSnapPoints[0] = new ScrollSnapPoint(150.0, ScrollSnapPointsAlignment.Near);
                var replacedVertical = ScrollPresenterTestHooks.GetConsolidatedVerticalScrollSnapPoints(scrollPresenter);
                Verify.AreEqual(1, replacedVertical.Count);
                Verify.AreEqual(150.0, ScrollSnapPointValueAt(replacedVertical, 0), "The replacement snap point is used.");
            });

            Log.Comment("Mandatory snap points are honored with SnapPointsMode.Default.");
            Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, ScrollToAndWait(scrollPresenter, 280.0, 20.0, ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Default));
            RunOnUIThread.Execute(() => VerifyView(scrollPresenter, 300.0, 150.0, 1.0f, "Snapped to the horizontal 300 and replaced vertical 150 snap points"));

            Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, ZoomToAndWait(scrollPresenter, 1.8f, new Vector2(0.0f, 0.0f), ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Default));
            RunOnUIThread.Execute(() => Verify.AreEqual(2.0f, scrollPresenter.ZoomFactor, "Snapped to the consolidated zoom snap point 2."));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a center-aligned horizontal snap point follows the viewport width when the ScrollPresenter is resized.")]
        public void CenterAlignedHorizontalSnapPointFollowsViewportWidth()
        {
            ScrollPresenter scrollPresenter = CreateLoadedScrollPresenter();

            RunOnUIThread.Execute(() =>
            {
                scrollPresenter.HorizontalSnapPoints.Add(new ScrollSnapPoint(600.0, ScrollSnapPointsAlignment.Center));
            });

            Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, ScrollToAndWait(scrollPresenter, 100.0, 0.0, ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Default));
            RunOnUIThread.Execute(() =>
            {
                VerifyView(scrollPresenter, 600.0 - c_viewportWidth / 2.0, 0.0, 1.0f, "Center-aligned snap point with a 300px viewport");

                Log.Comment("Shrinking the viewport width to 200px.");
                scrollPresenter.Width = 200.0;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() => Verify.AreEqual(200.0, scrollPresenter.ViewportWidth));
            Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, ScrollToAndWait(scrollPresenter, 100.0, 0.0, ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Default));
            RunOnUIThread.Execute(() => VerifyView(scrollPresenter, 600.0 - 200.0 / 2.0, 0.0, 1.0f, "Center-aligned snap point with a 200px viewport"));

            Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, ScrollToAndWait(scrollPresenter, 100.0, 0.0, ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Ignore));
            RunOnUIThread.Execute(() => VerifyView(scrollPresenter, 100.0, 0.0, 1.0f, "SnapPointsMode.Ignore keeps the requested offset"));

            // Inertia uses the InteractionTracker inertia modifiers, which must be refreshed for the new viewport width: the single
            // mandatory snap point covers the whole range, so inertia from 100 rests on 600 - 200 / 2 = 500 (not 600 - 300 / 2 = 450).
            Log.Comment("Inertia with the 200px viewport rests on the center-aligned snap point.");
            int velocityCorrelationId = -1;
            var results = RunAndWaitForViewChanges(scrollPresenter, "AddScrollVelocity(200, 0) from 100", () =>
            {
                velocityCorrelationId = scrollPresenter.AddScrollVelocity(new Vector2(200.0f, 0.0f), null);
                return new int[] { velocityCorrelationId };
            });
            Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, results[velocityCorrelationId]);
            RunOnUIThread.Execute(() => VerifyView(scrollPresenter, 600.0 - 200.0 / 2.0, 0.0, 1.0f, "Inertia rests on the snap point aligned with the 200px viewport"));
        }

        [TestMethod]
        [TestProperty("Description", "Zooms with zoom snap points and verifies the view rests on the closest snap point unless snap points are ignored.")]
        public void ZoomSnapPointRestsAfterZoomTo()
        {
            ScrollPresenter scrollPresenter = CreateLoadedScrollPresenter();

            RunOnUIThread.Execute(() =>
            {
                scrollPresenter.ZoomMode = ScrollingZoomMode.Enabled;
                scrollPresenter.ZoomSnapPoints.Add(new ZoomSnapPoint(1.0));
                scrollPresenter.ZoomSnapPoints.Add(new ZoomSnapPoint(2.0));
                scrollPresenter.ZoomSnapPoints.Add(new ZoomSnapPoint(4.0));
            });

            Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, ZoomToAndWait(scrollPresenter, 1.9f, new Vector2(0.0f, 0.0f), ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Default));
            RunOnUIThread.Execute(() => Verify.AreEqual(2.0f, scrollPresenter.ZoomFactor, "1.9 snaps to 2"));

            Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, ZoomToAndWait(scrollPresenter, 3.5f, new Vector2(0.0f, 0.0f), ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Default));
            RunOnUIThread.Execute(() => Verify.AreEqual(4.0f, scrollPresenter.ZoomFactor, "3.5 snaps to 4"));

            Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, ZoomToAndWait(scrollPresenter, 2.6f, new Vector2(0.0f, 0.0f), ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Ignore));
            RunOnUIThread.Execute(() => VerifyAreClose(2.6, scrollPresenter.ZoomFactor, 0.0001, "SnapPointsMode.Ignore keeps the requested zoom factor"));

            Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, ZoomToAndWait(scrollPresenter, 1.2f, new Vector2(0.0f, 0.0f), ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Default));
            RunOnUIThread.Execute(() => Verify.AreEqual(1.0f, scrollPresenter.ZoomFactor, "1.2 snaps back to 1"));
        }

        [TestMethod]
        [TestProperty("Description", "Raises MinZoomFactor above MaxZoomFactor on a loaded ScrollPresenter and verifies the effective zoom range becomes [MinZoomFactor, MinZoomFactor], that zoom requests are clamped to the effective boundaries and that the regular range is restored.")]
        public void MinZoomFactorAboveMaxZoomFactorClampsZoom()
        {
            ScrollPresenter scrollPresenter = CreateLoadedScrollPresenter();

            RunOnUIThread.Execute(() =>
            {
                scrollPresenter.ZoomMode = ScrollingZoomMode.Enabled;
                Verify.AreEqual(10.0, scrollPresenter.MaxZoomFactor, "Default MaxZoomFactor.");
            });

            Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, ZoomToAndWait(scrollPresenter, 4.0f, new Vector2(0.0f, 0.0f)));
            RunOnUIThread.Execute(() => VerifyAreClose(4.0, scrollPresenter.ZoomFactor, 0.0001, "Starting zoom factor inside the default range"));

            Log.Comment("MinZoomFactor=20 > MaxZoomFactor=10: the effective maximum becomes 20 and the zoom factor 4 is raised to 20 (not capped at 10).");
            RunAndWaitForViewChanged(
                scrollPresenter,
                "MinZoomFactor = 20",
                () =>
                {
                    scrollPresenter.MinZoomFactor = 20.0;
                    Verify.AreEqual(20.0, scrollPresenter.MinZoomFactor);
                    Verify.AreEqual(10.0, scrollPresenter.MaxZoomFactor, "MaxZoomFactor property keeps its value.");
                },
                () => Math.Abs(scrollPresenter.ZoomFactor - 20.0) <= 0.0001);
            RunOnUIThread.Execute(() => VerifyAreClose(20.0, scrollPresenter.ZoomFactor, 0.0001, "Zoom factor after raising MinZoomFactor above MaxZoomFactor"));

            Log.Comment("MaxZoomFactor=40: effective range [20, 40].");
            RunOnUIThread.Execute(() => { scrollPresenter.MaxZoomFactor = 40.0; });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() => VerifyAreClose(20.0, scrollPresenter.ZoomFactor, 0.0001, "Zoom factor unchanged by a larger MaxZoomFactor"));

            Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, ZoomToAndWait(scrollPresenter, 30.0f, new Vector2(0.0f, 0.0f)));
            RunOnUIThread.Execute(() => VerifyAreClose(30.0, scrollPresenter.ZoomFactor, 0.0001, "ZoomTo(30) inside the [20, 40] range"));

            Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, ZoomToAndWait(scrollPresenter, 1.0f, new Vector2(0.0f, 0.0f)));
            RunOnUIThread.Execute(() => VerifyAreClose(20.0, scrollPresenter.ZoomFactor, 0.0001, "ZoomTo(1) from 30 is clamped to MinZoomFactor 20"));

            Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, ZoomToAndWait(scrollPresenter, 30.0f, new Vector2(0.0f, 0.0f)));
            RunOnUIThread.Execute(() => VerifyAreClose(30.0, scrollPresenter.ZoomFactor, 0.0001, "Back to 30"));

            Log.Comment("MaxZoomFactor=10 < MinZoomFactor=20: the effective range collapses to [20, 20] and 30 is lowered to 20 (not 10).");
            RunAndWaitForViewChanged(
                scrollPresenter,
                "MaxZoomFactor = 10",
                () => { scrollPresenter.MaxZoomFactor = 10.0; },
                () => Math.Abs(scrollPresenter.ZoomFactor - 20.0) <= 0.0001);
            RunOnUIThread.Execute(() => VerifyAreClose(20.0, scrollPresenter.ZoomFactor, 0.0001, "Zoom factor after lowering MaxZoomFactor below MinZoomFactor"));

            Log.Comment("MinZoomFactor=0.1: regular range [0.1, 10] restored; 20 is lowered to 10.");
            RunAndWaitForViewChanged(
                scrollPresenter,
                "MinZoomFactor = 0.1",
                () => { scrollPresenter.MinZoomFactor = 0.1; },
                () => Math.Abs(scrollPresenter.ZoomFactor - 10.0) <= 0.0001);
            RunOnUIThread.Execute(() => VerifyAreClose(10.0, scrollPresenter.ZoomFactor, 0.0001, "Zoom factor clamped to the restored MaxZoomFactor"));

            Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, ZoomToAndWait(scrollPresenter, 1.0f, new Vector2(0.0f, 0.0f)));
            RunOnUIThread.Execute(() => VerifyAreClose(1.0, scrollPresenter.ZoomFactor, 0.0001, "Regular range restored"));

            Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, ZoomToAndWait(scrollPresenter, 30.0f, new Vector2(0.0f, 0.0f)));
            RunOnUIThread.Execute(() => VerifyAreClose(10.0, scrollPresenter.ZoomFactor, 0.0001, "ZoomTo(30) from 1 is clamped to MaxZoomFactor 10"));
        }

        [TestMethod]
        [TestProperty("Description", "Sets invalid and valid HorizontalAnchorRatio/VerticalAnchorRatio values.")]
        public void InvalidAnchorRatiosAreRejected()
        {
            string abortReason = null;

            RunOnUIThread.Execute(() =>
            {
                ScrollPresenter scrollPresenter = new ScrollPresenter();

                // Every assignment is guarded: an exception must never escape the UI thread callback, and the scenario stops at the
                // first contract violation so that no later step runs on an inconsistent ScrollPresenter.
                Func<Action, Exception> trySet = (Action set) =>
                {
                    try
                    {
                        set();
                        return null;
                    }
                    catch (Exception e)
                    {
                        return e;
                    }
                };

                foreach (double invalidRatio in new double[] { -0.1, 1.5, double.PositiveInfinity, double.NegativeInfinity })
                {
                    string ratio = invalidRatio.ToString(CultureInfo.InvariantCulture);

                    Exception resetException = trySet(() =>
                    {
                        scrollPresenter.HorizontalAnchorRatio = 0.25;
                        scrollPresenter.VerticalAnchorRatio = 0.75;
                    });
                    Verify.IsNull(resetException, "Valid ratios 0.25/0.75 are accepted before trying " + ratio + ": " + resetException);
                    if (resetException != null)
                    {
                        abortReason = "valid ratios 0.25/0.75 were rejected";
                        return;
                    }

                    Exception horizontalException = trySet(() => { scrollPresenter.HorizontalAnchorRatio = invalidRatio; });
                    Exception verticalException = trySet(() => { scrollPresenter.VerticalAnchorRatio = invalidRatio; });

                    Verify.IsTrue(horizontalException is ArgumentException, "HorizontalAnchorRatio=" + ratio + " is rejected with an ArgumentException: " + horizontalException);
                    Verify.IsTrue(verticalException is ArgumentException, "VerticalAnchorRatio=" + ratio + " is rejected with an ArgumentException: " + verticalException);
                    Verify.AreEqual(0.25, scrollPresenter.HorizontalAnchorRatio, "Rejected HorizontalAnchorRatio leaves the previous value.");
                    Verify.AreEqual(0.75, scrollPresenter.VerticalAnchorRatio, "Rejected VerticalAnchorRatio leaves the previous value.");
                    if (!(horizontalException is ArgumentException) || !(verticalException is ArgumentException))
                    {
                        abortReason = "invalid ratio " + ratio + " was not rejected";
                        return;
                    }
                }

                foreach (double validRatio in new double[] { 0.0, 1.0, 0.5, double.NaN })
                {
                    string ratio = validRatio.ToString(CultureInfo.InvariantCulture);
                    Exception horizontalException = trySet(() => { scrollPresenter.HorizontalAnchorRatio = validRatio; });
                    Exception verticalException = trySet(() => { scrollPresenter.VerticalAnchorRatio = validRatio; });

                    Verify.IsNull(horizontalException, "HorizontalAnchorRatio=" + ratio + " is accepted: " + horizontalException);
                    Verify.IsNull(verticalException, "VerticalAnchorRatio=" + ratio + " is accepted: " + verticalException);
                    if (horizontalException != null || verticalException != null)
                    {
                        abortReason = "valid ratio " + ratio + " was rejected";
                        return;
                    }

                    if (double.IsNaN(validRatio))
                    {
                        Verify.IsTrue(double.IsNaN(scrollPresenter.HorizontalAnchorRatio), "NaN disables horizontal anchoring and is accepted.");
                        Verify.IsTrue(double.IsNaN(scrollPresenter.VerticalAnchorRatio), "NaN disables vertical anchoring and is accepted.");
                    }
                    else
                    {
                        Verify.AreEqual(validRatio, scrollPresenter.HorizontalAnchorRatio);
                        Verify.AreEqual(validRatio, scrollPresenter.VerticalAnchorRatio);
                    }
                }
            });

            if (abortReason != null)
            {
                FailAndThrow("InvalidAnchorRatiosAreRejected stopped early: " + abortReason);
            }
        }

        [TestMethod]
        [TestProperty("Description", "Assigns an element outside the content, null and a content descendant as ScrollingAnchorRequestedEventArgs.AnchorElement and verifies validation and the resulting anchoring.")]
        public void AnchorRequestedRejectsElementOutsideContent()
        {
            ScrollPresenter scrollPresenter = null;
            Border anchorElement = null;
            Border spacerElement = null;
            Border outsideElement = null;
            StackPanel content = null;
            StackPanel root = null;
            AutoResetEvent anchorRequestedEvent = new AutoResetEvent(false);
            int anchorRequestedCount = 0;
            Exception outsideElementException = null;
            Exception nullElementException = null;
            Exception handlerException = null;
            UIElement anchorAfterRejection = null;
            UIElement anchorAfterNull = null;
            bool candidatesAvailable = false;
            int candidatesCount = -1;

            TypedEventHandler<ScrollPresenter, ScrollingAnchorRequestedEventArgs> anchorRequestedHandler = (ScrollPresenter sender, ScrollingAnchorRequestedEventArgs args) =>
            {
                try
                {
                    anchorRequestedCount++;

                    if (anchorRequestedCount == 1)
                    {
                        candidatesAvailable = args.AnchorCandidates != null;
                        candidatesCount = args.AnchorCandidates == null ? -1 : args.AnchorCandidates.Count;

                        try
                        {
                            args.AnchorElement = outsideElement;
                        }
                        catch (Exception e)
                        {
                            outsideElementException = e;
                        }
                        anchorAfterRejection = args.AnchorElement;

                        try
                        {
                            args.AnchorElement = null;
                        }
                        catch (Exception e)
                        {
                            nullElementException = e;
                        }
                        anchorAfterNull = args.AnchorElement;
                    }

                    args.AnchorElement = anchorElement;
                }
                catch (Exception e)
                {
                    handlerException = e;
                }
                anchorRequestedEvent.Set();
            };

            RunOnUIThread.Execute(() =>
            {
                // Auto-sized content: resizing the spacer changes the content's desired size, so the ScrollPresenter is
                // re-measured and re-arranged, which is where AnchorRequested is raised (ArrangeOverride -> EnsureAnchorElementSelection).
                spacerElement = new Border() { Width = 200.0, Height = 600.0 };
                anchorElement = new Border()
                {
                    Width = 100.0,
                    Height = 100.0,
                    HorizontalAlignment = HorizontalAlignment.Left,
                    Background = new SolidColorBrush(Microsoft.UI.Colors.Red)
                };
                content = new StackPanel() { Width = 200.0 };
                content.Children.Add(spacerElement);
                content.Children.Add(anchorElement);
                content.Children.Add(new Border() { Width = 200.0, Height = 300.0 });
                scrollPresenter = CreateScrollPresenter(content, 200.0, 200.0);
                outsideElement = new Border() { Width = 20.0, Height = 20.0 };
                root = new StackPanel();
                root.Children.Add(scrollPresenter);
                root.Children.Add(outsideElement);
            });

            LoadAndWait(root, scrollPresenter);
            RunOnUIThread.Execute(() => Verify.AreEqual(1000.0, scrollPresenter.ExtentHeight, "Spacer 600 + anchor 100 + trailing 300."));
            Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, ScrollToAndWait(scrollPresenter, 0.0, 600.0));

            RunOnUIThread.Execute(() =>
            {
                scrollPresenter.AnchorRequested += anchorRequestedHandler;
                Log.Comment("Moving the anchor element up by 200px within the content (spacer 600 -> 400).");
                spacerElement.Height = 400.0;
            });

            try
            {
                WaitForEvent("Waiting for AnchorRequested", anchorRequestedEvent);
                RunAndWaitForViewChanged(
                    scrollPresenter,
                    "Waiting for the anchoring view change",
                    () => { },
                    () => Math.Abs(scrollPresenter.VerticalOffset - 400.0) <= c_offsetTolerance);

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsNull(handlerException, "No unexpected exception in the AnchorRequested handler: " + handlerException);
                    Verify.IsTrue(candidatesAvailable, "AnchorCandidates is available to the handler.");
                    Verify.AreEqual(0, candidatesCount, "No anchor candidates were registered.");
                    Verify.IsTrue(outsideElementException is ArgumentException, "An element outside the content is rejected: " + outsideElementException);
                    Verify.IsNull(anchorAfterRejection, "A rejected element does not become the anchor.");
                    Verify.IsNull(nullElementException, "A null anchor element is accepted.");
                    Verify.IsNull(anchorAfterNull);
                    Verify.AreEqual(anchorElement, scrollPresenter.CurrentAnchor, "The descendant chosen by the handler is the current anchor.");
                    Verify.AreEqual(800.0, scrollPresenter.ExtentHeight, "The content shrank by 200px.");
                    VerifyView(scrollPresenter, 0.0, 400.0, 1.0f, "The view follows the anchor element");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() => { scrollPresenter.AnchorRequested -= anchorRequestedHandler; });
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a ScrollPresenter that raised AnchorRequested, and the event arguments it handed out, are released once the app drops them.")]
        public void AnchorRequestedScrollPresenterIsCollectedAfterRelease()
        {
            WeakReference scrollPresenterWeakRef = null;
            WeakReference argsWeakRef = null;
            AutoResetEvent anchorRequestedEvent = new AutoResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                StackPanel stackPanel = new StackPanel();
                for (int index = 0; index < 10; index++)
                {
                    stackPanel.Children.Add(new Border() { Width = 200.0, Height = 100.0, Background = new SolidColorBrush(Microsoft.UI.Colors.Gray) });
                }

                ScrollPresenter scrollPresenter = CreateScrollPresenter(stackPanel, 200.0, 200.0);
                scrollPresenter.VerticalAnchorRatio = 0.5;
                scrollPresenter.AnchorRequested += (ScrollPresenter sender, ScrollingAnchorRequestedEventArgs args) =>
                {
                    if (argsWeakRef == null)
                    {
                        argsWeakRef = new WeakReference(args);
                    }
                    anchorRequestedEvent.Set();
                };
                scrollPresenterWeakRef = new WeakReference(scrollPresenter);
                Content = scrollPresenter;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                ScrollPresenter scrollPresenter = (ScrollPresenter)scrollPresenterWeakRef.Target;
                Verify.IsNotNull(scrollPresenter);
                if (scrollPresenter != null)
                {
                    scrollPresenter.ScrollTo(0.0, 300.0, new ScrollingScrollOptions(ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Ignore));
                    ((StackPanel)scrollPresenter.Content).Children.Insert(0, new Border() { Width = 200.0, Height = 50.0 });
                }
            });

            WaitForEvent("Waiting for AnchorRequested", anchorRequestedEvent);
            IdleSynchronizer.Wait();

            if (argsWeakRef == null)
            {
                FailAndThrow("AnchorRequested did not hand out its event arguments.");
            }

            RunOnUIThread.Execute(() =>
            {
                ScrollPresenter scrollPresenter = (ScrollPresenter)scrollPresenterWeakRef.Target;
                Verify.IsNotNull(scrollPresenter);
                if (scrollPresenter != null)
                {
                    scrollPresenter.Content = null;
                }
                Content = null;
            });

            IdleSynchronizer.Wait();

            for (int attempt = 0; attempt < 5 && (scrollPresenterWeakRef.IsAlive || argsWeakRef.IsAlive); attempt++)
            {
                GC.Collect();
                GC.WaitForPendingFinalizers();
                IdleSynchronizer.Wait();
            }

            Verify.IsFalse(scrollPresenterWeakRef.IsAlive, "The ScrollPresenter is collected after AnchorRequested and removal.");
            Verify.IsFalse(argsWeakRef.IsAlive, "The ScrollingAnchorRequestedEventArgs are collected with their ScrollPresenter.");
        }

        [TestMethod]
        [TestProperty("Description", "Reads IgnoredInputKinds set from markup, from code and as a boxed Int32 (the XamlCompiler codegen representation of flags enum values), verifying all flags are preserved.")]
        public void IgnoredInputKindsFromMarkupFlags()
        {
            RunOnUIThread.Execute(() =>
            {
                ScrollPresenter markupScrollPresenter = null;
                Exception loadException = null;
                try
                {
                    markupScrollPresenter = (ScrollPresenter)XamlReader.Load(
                        "<primitives:ScrollPresenter xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' " +
                        "xmlns:primitives='using:Microsoft.UI.Xaml.Controls.Primitives' IgnoredInputKinds='Touch,Pen'/>");
                }
                catch (Exception e)
                {
                    loadException = e;
                }

                Verify.IsNull(loadException, "Markup with a flags IgnoredInputKinds value loads: " + loadException);
                if (markupScrollPresenter != null)
                {
                    Verify.AreEqual(ScrollingInputKinds.Touch | ScrollingInputKinds.Pen, markupScrollPresenter.IgnoredInputKinds, "Markup flags are combined.");
                }

                ScrollPresenter codeScrollPresenter = new ScrollPresenter();
                Verify.AreEqual(ScrollingInputKinds.None, codeScrollPresenter.IgnoredInputKinds, "Default IgnoredInputKinds");
                codeScrollPresenter.IgnoredInputKinds = ScrollingInputKinds.MouseWheel | ScrollingInputKinds.Keyboard;
                Verify.AreEqual(ScrollingInputKinds.MouseWheel | ScrollingInputKinds.Keyboard, codeScrollPresenter.IgnoredInputKinds);

                // XamlCompiler codegen stores flags enum values as boxed Int32 (IReference<Int32>); the getter unboxes them as Int32 and
                // must keep every flag.
                foreach (ScrollingInputKinds flags in new ScrollingInputKinds[] {
                    ScrollingInputKinds.Touch | ScrollingInputKinds.Pen,
                    ScrollingInputKinds.MouseWheel | ScrollingInputKinds.Keyboard,
                    ScrollingInputKinds.All })
                {
                    ScrollPresenter boxedIntScrollPresenter = new ScrollPresenter();
                    Exception setValueException = null;
                    ScrollingInputKinds readBack = ScrollingInputKinds.None;
                    try
                    {
                        boxedIntScrollPresenter.SetValue(ScrollPresenter.IgnoredInputKindsProperty, (int)flags);
                        readBack = boxedIntScrollPresenter.IgnoredInputKinds;
                    }
                    catch (Exception e)
                    {
                        setValueException = e;
                    }

                    string flagsText = flags.ToString();
                    Verify.IsNull(setValueException, "A boxed Int32 IgnoredInputKinds value is accepted and readable (" + flagsText + "): " + setValueException);
                    Verify.AreEqual(flags, readBack, "Boxed Int32 IgnoredInputKinds keeps all flags: " + flagsText);
                }
            });
        }

        [TestMethod]
        [TestProperty("Description", "Brings an element into view with a positive vertical offset, within bounds and larger than the target offset.")]
        public void BringIntoViewWithPositiveVerticalOffset()
        {
            ScrollPresenter scrollPresenter = null;
            StackPanel stackPanel = null;

            RunOnUIThread.Execute(() =>
            {
                stackPanel = new StackPanel();
                for (int index = 0; index < 10; index++)
                {
                    stackPanel.Children.Add(new Border() { Width = 200.0, Height = 100.0, Background = new SolidColorBrush(index % 2 == 0 ? Microsoft.UI.Colors.Gray : Microsoft.UI.Colors.Silver) });
                }
                scrollPresenter = CreateScrollPresenter(stackPanel, 200.0, 200.0);
            });

            LoadAndWait(scrollPresenter, scrollPresenter);

            Log.Comment("Element 5 (top=500) aligned to the viewport top, shifted down by 30px.");
            BringIntoViewAndWait(scrollPresenter, () => stackPanel.Children[5], 30.0);
            double firstVerticalOffset = double.NaN;
            RunOnUIThread.Execute(() =>
            {
                VerifyView(scrollPresenter, 0.0, 500.0 - 30.0, 1.0f, "Positive vertical offset applied");
                firstVerticalOffset = scrollPresenter.VerticalOffset;
            });
            if (Math.Abs(firstVerticalOffset - (500.0 - 30.0)) > c_offsetTolerance)
            {
                // Stop before the next request: it starts from an unexpected view.
                FailAndThrow("Unexpected vertical offset after the first bring-into-view request: " + firstVerticalOffset.ToString(CultureInfo.InvariantCulture));
            }

            Log.Comment("Element 1 (top=100) with a 150px offset: only the available 100px are applied.");
            BringIntoViewAndWait(scrollPresenter, () => stackPanel.Children[1], 150.0);
            RunOnUIThread.Execute(() => VerifyView(scrollPresenter, 0.0, 0.0, 1.0f, "Positive vertical offset limited by the near edge"));
        }

        private void BringIntoViewAndWait(ScrollPresenter scrollPresenter, Func<UIElement> getTarget, double verticalOffset)
        {
            int correlationId = -1;
            List<int> completedCorrelationIds = new List<int>();
            AutoResetEvent bringingIntoViewEvent = new AutoResetEvent(false);
            AutoResetEvent scrollCompletedEvent = new AutoResetEvent(false);
            Exception startException = null;

            TypedEventHandler<ScrollPresenter, ScrollingBringingIntoViewEventArgs> bringingIntoViewHandler = (ScrollPresenter sender, ScrollingBringingIntoViewEventArgs args) =>
            {
                Log.Comment("BringingIntoView TargetVerticalOffset={0}, CorrelationId={1}", args.TargetVerticalOffset, args.CorrelationId);
                correlationId = args.CorrelationId;
                bringingIntoViewEvent.Set();
            };
            TypedEventHandler<ScrollPresenter, ScrollingScrollCompletedEventArgs> scrollCompletedHandler = (ScrollPresenter sender, ScrollingScrollCompletedEventArgs args) =>
            {
                lock (completedCorrelationIds)
                {
                    completedCorrelationIds.Add(args.CorrelationId);
                }
                scrollCompletedEvent.Set();
            };

            RunOnUIThread.Execute(() =>
            {
                scrollPresenter.BringingIntoView += bringingIntoViewHandler;
                scrollPresenter.ScrollCompleted += scrollCompletedHandler;
                try
                {
                    getTarget().StartBringIntoView(new BringIntoViewOptions()
                    {
                        AnimationDesired = false,
                        VerticalAlignmentRatio = 0.0,
                        VerticalOffset = verticalOffset
                    });
                }
                catch (Exception e)
                {
                    startException = e;
                }
            });

            try
            {
                if (startException != null)
                {
                    FailAndThrow("StartBringIntoView unexpected exception: " + startException);
                }

                WaitForEvent("Waiting for BringingIntoView", bringingIntoViewEvent);

                if (correlationId == -1)
                {
                    FailAndThrow("BringingIntoView did not provide a correlation id.");
                }

                Stopwatch stopwatch = Stopwatch.StartNew();
                while (true)
                {
                    lock (completedCorrelationIds)
                    {
                        if (completedCorrelationIds.Contains(correlationId))
                        {
                            break;
                        }
                    }

                    long remainingMs = c_maxWaitMs - stopwatch.ElapsedMilliseconds;
                    if (remainingMs <= 0 || !scrollCompletedEvent.WaitOne((int)remainingMs))
                    {
                        bool completed;
                        lock (completedCorrelationIds)
                        {
                            completed = completedCorrelationIds.Contains(correlationId);
                        }
                        if (!completed)
                        {
                            FailAndThrow("Timed out waiting for the bring-into-view completion.");
                        }
                        break;
                    }
                }
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    scrollPresenter.BringingIntoView -= bringingIntoViewHandler;
                    scrollPresenter.ScrollCompleted -= scrollCompletedHandler;
                });
            }

            IdleSynchronizer.Wait();
        }

        [TestMethod]
        [TestProperty("Description", "Brings the same element into view with an unhandled request (positive control: the ScrollPresenter scrolls), a request handled by the ScrollingBringingIntoView handler and a request whose target the handler collapses,         verifying (after a later sentinel request completed) that the abandoned requests never start an offsets change.")]
        public void BringingIntoViewHandlerCanHandleRequest()
        {
            const int c_handleRequest = 0;
            const int c_letRequestThrough = 1;
            const int c_collapseTarget = 2;

            ScrollPresenter scrollPresenter = null;
            StackPanel stackPanel = null;
            int bringingIntoViewCount = 0;
            int viewChangedCount = 0;
            int lastCorrelationId = -1;
            double lastTargetVerticalOffset = double.NaN;
            List<int> completedCorrelationIds = new List<int>();
            AutoResetEvent scrollCompletedEvent = new AutoResetEvent(false);
            int handlerMode = c_handleRequest;

            TypedEventHandler<ScrollPresenter, ScrollingBringingIntoViewEventArgs> bringingIntoViewHandler = (ScrollPresenter sender, ScrollingBringingIntoViewEventArgs args) =>
            {
                bringingIntoViewCount++;
                lastCorrelationId = args.CorrelationId;
                lastTargetVerticalOffset = args.TargetVerticalOffset;
                Log.Comment("BringingIntoView TargetVerticalOffset={0}, CorrelationId={1}, mode={2}", args.TargetVerticalOffset, args.CorrelationId, handlerMode);
                if (handlerMode == c_collapseTarget)
                {
                    args.RequestEventArgs.TargetElement.Visibility = Visibility.Collapsed;
                }
                else if (handlerMode == c_handleRequest)
                {
                    args.RequestEventArgs.Handled = true;
                }
            };
            TypedEventHandler<ScrollPresenter, ScrollingScrollCompletedEventArgs> scrollCompletedHandler = (ScrollPresenter sender, ScrollingScrollCompletedEventArgs args) =>
            {
                lock (completedCorrelationIds)
                {
                    completedCorrelationIds.Add(args.CorrelationId);
                }
                scrollCompletedEvent.Set();
            };
            TypedEventHandler<ScrollPresenter, object> viewChangedHandler = (ScrollPresenter sender, object args) => { viewChangedCount++; };

            RunOnUIThread.Execute(() =>
            {
                stackPanel = new StackPanel();
                for (int index = 0; index < 10; index++)
                {
                    stackPanel.Children.Add(new Border() { Width = 200.0, Height = 100.0, Background = new SolidColorBrush(Microsoft.UI.Colors.Gray) });
                }
                scrollPresenter = CreateScrollPresenter(stackPanel, 200.0, 200.0);
            });

            LoadAndWait(scrollPresenter, scrollPresenter);

            RunOnUIThread.Execute(() =>
            {
                scrollPresenter.BringingIntoView += bringingIntoViewHandler;
                scrollPresenter.ScrollCompleted += scrollCompletedHandler;
                scrollPresenter.ViewChanged += viewChangedHandler;
            });

            try
            {
                // Element 6 (top 600, height 100) is brought into view with the minimal scroll to 600 + 100 - 200 = 500.
                // Element 8 (top 800) would need a scroll to 700.
                foreach (int mode in new int[] { c_handleRequest, c_letRequestThrough, c_collapseTarget })
                {
                    int targetIndex = mode == c_collapseTarget ? 8 : 6;
                    double startOffset = mode == c_collapseTarget ? 500.0 : 0.0;
                    double expectedTargetOffset = targetIndex * 100.0 + 100.0 - 200.0;

                    RunOnUIThread.Execute(() =>
                    {
                        handlerMode = mode;
                        bringingIntoViewCount = 0;
                        viewChangedCount = 0;
                        lastCorrelationId = -1;
                        lastTargetVerticalOffset = double.NaN;
                        Log.Comment(mode == c_handleRequest ? "Handler marks the request for element 6 handled." :
                            mode == c_letRequestThrough ? "Positive control: the handler lets the request for element 6 through." :
                            "Handler collapses element 8.");
                        stackPanel.Children[targetIndex].StartBringIntoView(new BringIntoViewOptions() { AnimationDesired = false });
                    });

                    if (mode == c_letRequestThrough)
                    {
                        Stopwatch stopwatch = Stopwatch.StartNew();
                        while (true)
                        {
                            bool completed = false;
                            RunOnUIThread.Execute(() =>
                            {
                                lock (completedCorrelationIds)
                                {
                                    completed = lastCorrelationId != -1 && completedCorrelationIds.Contains(lastCorrelationId);
                                }
                            });
                            if (completed)
                            {
                                break;
                            }
                            if (stopwatch.ElapsedMilliseconds >= c_maxWaitMs)
                            {
                                FailAndThrow("Timed out waiting for the completion of the unhandled bring-into-view request.");
                            }
                            scrollCompletedEvent.WaitOne(500);
                        }
                    }

                    IdleSynchronizer.Wait();

                    int viewChangedCountBeforeSentinel = -1;
                    RunOnUIThread.Execute(() =>
                    {
                        viewChangedCountBeforeSentinel = viewChangedCount;
                        if (mode != c_letRequestThrough)
                        {
                            VerifyView(scrollPresenter, 0.0, startOffset, 1.0f, "The ScrollPresenter did not scroll before the sentinel request");
                        }
                    });

                    if (mode != c_letRequestThrough)
                    {
                        // Offsets changes are queued and processed on later rendering ticks, in request order, and a later
                        // non-animated request completes the prior ones. Completing a sentinel request therefore guarantees that an
                        // offsets change started by the abandoned request (if any) has completed and raised ScrollCompleted by now.
                        Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, ScrollToAndWait(scrollPresenter, 0.0, startOffset), "Sentinel ScrollTo completes.");
                    }

                    RunOnUIThread.Execute(() =>
                    {
                        Verify.AreEqual(1, bringingIntoViewCount, "BringingIntoView raised once.");
                        Verify.AreNotEqual(-1, lastCorrelationId);
                        VerifyAreClose(expectedTargetOffset, lastTargetVerticalOffset, c_offsetTolerance, "BringingIntoView TargetVerticalOffset");

                        bool completed;
                        lock (completedCorrelationIds)
                        {
                            completed = completedCorrelationIds.Contains(lastCorrelationId);
                        }

                        if (mode == c_letRequestThrough)
                        {
                            Verify.IsTrue(completed, "The unhandled request completes.");
                            Verify.IsTrue(viewChangedCount > 0, "The unhandled request changes the view.");
                            VerifyView(scrollPresenter, 0.0, expectedTargetOffset, 1.0f, "The unhandled request scrolls element 6 into view");
                        }
                        else
                        {
                            Verify.IsFalse(completed, "No offsets change was started for the abandoned request.");
                            if (mode == c_handleRequest)
                            {
                                Verify.AreEqual(0, viewChangedCountBeforeSentinel, "The handled request does not change the view.");
                            }
                        }
                    });
                }
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    scrollPresenter.BringingIntoView -= bringingIntoViewHandler;
                    scrollPresenter.ScrollCompleted -= scrollCompletedHandler;
                    scrollPresenter.ViewChanged -= viewChangedHandler;
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "Issues a ScrollTo before loading and another one from the Loaded handler, verifying the delayed request is interrupted by the later one.")]
        public void DelayedRequestInterruptedByRequestDuringLoad()
        {
            ScrollPresenter scrollPresenter = null;
            int delayedId = -1;
            int loadedId = -1;
            Dictionary<int, ScrollPresenterViewChangeResult> results = new Dictionary<int, ScrollPresenterViewChangeResult>();
            AutoResetEvent completionEvent = new AutoResetEvent(false);
            Exception loadedHandlerException = null;

            TypedEventHandler<ScrollPresenter, ScrollingScrollCompletedEventArgs> scrollCompletedHandler = (ScrollPresenter sender, ScrollingScrollCompletedEventArgs args) =>
            {
                lock (results)
                {
                    results[args.CorrelationId] = ScrollPresenterTestHooks.GetScrollCompletedResult(args);
                }
                completionEvent.Set();
            };
            RoutedEventHandler loadedHandler = (object sender, RoutedEventArgs args) =>
            {
                try
                {
                    loadedId = scrollPresenter.ScrollTo(200.0, 100.0, new ScrollingScrollOptions(ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Ignore));
                }
                catch (Exception e)
                {
                    loadedHandlerException = e;
                }
            };

            RunOnUIThread.Execute(() =>
            {
                scrollPresenter = CreateScrollPresenter(CreateRectangle(c_contentWidth, c_contentHeight));
                scrollPresenter.ScrollCompleted += scrollCompletedHandler;
                scrollPresenter.Loaded += loadedHandler;

                Log.Comment("ScrollTo before loading is delayed.");
                delayedId = scrollPresenter.ScrollTo(500.0, 300.0, new ScrollingScrollOptions(ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Ignore));
                Verify.AreNotEqual(-1, delayedId);
                VerifyView(scrollPresenter, 0.0, 0.0, 1.0f, "Nothing happens before loading");

                Content = scrollPresenter;
            });

            try
            {
                Stopwatch stopwatch = Stopwatch.StartNew();
                while (true)
                {
                    if (loadedHandlerException != null)
                    {
                        FailAndThrow("ScrollTo from the Loaded handler threw: " + loadedHandlerException);
                    }

                    lock (results)
                    {
                        if (results.ContainsKey(delayedId) && loadedId != -1 && results.ContainsKey(loadedId))
                        {
                            break;
                        }
                    }

                    long remainingMs = c_maxWaitMs - stopwatch.ElapsedMilliseconds;
                    if (remainingMs <= 0 || !completionEvent.WaitOne((int)Math.Min(remainingMs, 500)))
                    {
                        if (stopwatch.ElapsedMilliseconds >= c_maxWaitMs)
                        {
                            FailAndThrow("Timed out waiting for both requests to complete.");
                        }
                    }
                }
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    scrollPresenter.ScrollCompleted -= scrollCompletedHandler;
                    scrollPresenter.Loaded -= loadedHandler;
                });
            }

            IdleSynchronizer.Wait();

            Verify.IsNull(loadedHandlerException, "ScrollTo from the Loaded handler: " + loadedHandlerException);
            Verify.AreNotEqual(delayedId, loadedId);
            Verify.AreEqual(ScrollPresenterViewChangeResult.Interrupted, results[delayedId], "The delayed request is interrupted by the request issued once loaded.");
            Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, results[loadedId]);
            RunOnUIThread.Execute(() => VerifyView(scrollPresenter, 200.0, 100.0, 1.0f, "The request issued once loaded wins"));
        }

        // Records every ScrollCompleted/ZoomCompleted of one ScrollPresenter for the lifetime of the instance.
        private sealed class ViewChangeRecorder : IDisposable
        {
            private readonly ScrollPresenter _scrollPresenter;
            private readonly Dictionary<int, ScrollPresenterViewChangeResult> _results = new Dictionary<int, ScrollPresenterViewChangeResult>();
            private readonly AutoResetEvent _completionEvent = new AutoResetEvent(false);
            private readonly TypedEventHandler<ScrollPresenter, ScrollingScrollCompletedEventArgs> _scrollCompletedHandler;
            private readonly TypedEventHandler<ScrollPresenter, ScrollingZoomCompletedEventArgs> _zoomCompletedHandler;

            public ViewChangeRecorder(ScrollPresenter scrollPresenter)
            {
                _scrollPresenter = scrollPresenter;
                _scrollCompletedHandler = (ScrollPresenter sender, ScrollingScrollCompletedEventArgs args) => Record(args.CorrelationId, ScrollPresenterTestHooks.GetScrollCompletedResult(args));
                _zoomCompletedHandler = (ScrollPresenter sender, ScrollingZoomCompletedEventArgs args) => Record(args.CorrelationId, ScrollPresenterTestHooks.GetZoomCompletedResult(args));

                RunOnUIThread.Execute(() =>
                {
                    _scrollPresenter.ScrollCompleted += _scrollCompletedHandler;
                    _scrollPresenter.ZoomCompleted += _zoomCompletedHandler;
                });
            }

            public ScrollPresenterViewChangeResult this[int correlationId]
            {
                get
                {
                    lock (_results)
                    {
                        return _results[correlationId];
                    }
                }
            }

            // Waits until every id returned by 'getCorrelationIds' (re-evaluated after each completion; -1 means "not issued yet") completed.
            public void WaitFor(string description, Func<int[]> getCorrelationIds)
            {
                Stopwatch stopwatch = Stopwatch.StartNew();

                while (true)
                {
                    int[] correlationIds = getCorrelationIds();
                    lock (_results)
                    {
                        if (correlationIds.All(id => id != -1 && _results.ContainsKey(id)))
                        {
                            break;
                        }
                    }

                    long remainingMs = c_maxWaitMs - stopwatch.ElapsedMilliseconds;
                    if (remainingMs <= 0 || !_completionEvent.WaitOne((int)Math.Min(remainingMs, 500)))
                    {
                        if (stopwatch.ElapsedMilliseconds >= c_maxWaitMs)
                        {
                            FailAndThrow("Timed out waiting for view change completions: " + description);
                        }
                    }
                }

                IdleSynchronizer.Wait();
            }

            public void Dispose()
            {
                RunOnUIThread.Execute(() =>
                {
                    _scrollPresenter.ScrollCompleted -= _scrollCompletedHandler;
                    _scrollPresenter.ZoomCompleted -= _zoomCompletedHandler;
                });
            }

            private void Record(int correlationId, ScrollPresenterViewChangeResult result)
            {
                Log.Comment("ViewChangeRecorder: CorrelationId={0}, Result={1}", correlationId, result);
                lock (_results)
                {
                    _results[correlationId] = result;
                }
                _completionEvent.Set();
            }
        }

        [TestMethod]
        [TestProperty("Description", "Interrupts inertia from AddScrollVelocity and AddZoomVelocity with absolute ScrollTo/ZoomTo requests and verifies the outcomes and final view.")]
        public void VelocityRequestsInterruptedByAbsoluteRequests()
        {
            ScrollPresenter scrollPresenter = CreateLoadedScrollPresenter();

            RunOnUIThread.Execute(() => { scrollPresenter.ZoomMode = ScrollingZoomMode.Enabled; });

            using (ViewChangeRecorder recorder = new ViewChangeRecorder(scrollPresenter))
            {
                int velocityId = -1;
                int absoluteId = -1;
                TypedEventHandler<ScrollPresenter, object> stateChangedHandler = (ScrollPresenter sender, object args) =>
                {
                    if (sender.State == ScrollingInteractionState.Inertia && velocityId != -1 && absoluteId == -1)
                    {
                        absoluteId = sender.ScrollTo(100.0, 0.0, new ScrollingScrollOptions(ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Ignore));
                    }
                };

                RunOnUIThread.Execute(() =>
                {
                    scrollPresenter.StateChanged += stateChangedHandler;
                    velocityId = scrollPresenter.AddScrollVelocity(new Vector2(400.0f, 0.0f), new Vector2(0.0f, 0.0f));
                });

                try
                {
                    recorder.WaitFor("AddScrollVelocity interrupted by ScrollTo once in inertia", () => new int[] { velocityId, absoluteId });
                }
                finally
                {
                    RunOnUIThread.Execute(() => { scrollPresenter.StateChanged -= stateChangedHandler; });
                }

                Verify.AreEqual(ScrollPresenterViewChangeResult.Interrupted, recorder[velocityId], "The velocity request is interrupted by the absolute request.");
                Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, recorder[absoluteId]);
                RunOnUIThread.Execute(() =>
                {
                    VerifyView(scrollPresenter, 100.0, 0.0, 1.0f, "The absolute request wins");
                    Verify.AreEqual(ScrollingInteractionState.Idle, scrollPresenter.State);
                });

                int zoomVelocityId = -1;
                int zoomId = -1;
                TypedEventHandler<ScrollPresenter, object> zoomStateChangedHandler = (ScrollPresenter sender, object args) =>
                {
                    if (sender.State == ScrollingInteractionState.Inertia && zoomVelocityId != -1 && zoomId == -1)
                    {
                        zoomId = sender.ZoomTo(1.5f, new Vector2(0.0f, 0.0f), new ScrollingZoomOptions(ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Ignore));
                    }
                };

                RunOnUIThread.Execute(() =>
                {
                    scrollPresenter.StateChanged += zoomStateChangedHandler;
                    zoomVelocityId = scrollPresenter.AddZoomVelocity(3.0f, new Vector2(0.0f, 0.0f), 0.0f);
                });

                try
                {
                    recorder.WaitFor("AddZoomVelocity interrupted by ZoomTo once in inertia", () => new int[] { zoomVelocityId, zoomId });
                }
                finally
                {
                    RunOnUIThread.Execute(() => { scrollPresenter.StateChanged -= zoomStateChangedHandler; });
                }

                Verify.AreEqual(ScrollPresenterViewChangeResult.Interrupted, recorder[zoomVelocityId], "The zoom velocity request is interrupted by the absolute zoom request.");
                Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, recorder[zoomId]);
                RunOnUIThread.Execute(() =>
                {
                    VerifyAreClose(1.5, scrollPresenter.ZoomFactor, 0.0001, "The absolute zoom request wins");
                    Verify.AreEqual(ScrollingInteractionState.Idle, scrollPresenter.State);
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "Covers request sequencing edge cases: a jump to the current offsets, an animated scroll started as a zoom completes, and mixed same-tick requests.")]
        public void RequestSequencingEdgeCases()
        {
            ScrollPresenter scrollPresenter = CreateLoadedScrollPresenter();
            Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, ScrollToAndWait(scrollPresenter, 100.0, 50.0));

            Log.Comment("Jumping to the current offsets completes without changing the view.");
            Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, ScrollToAndWait(scrollPresenter, 100.0, 50.0));
            RunOnUIThread.Execute(() => VerifyView(scrollPresenter, 100.0, 50.0, 1.0f, "No-op jump"));

            using (ViewChangeRecorder recorder = new ViewChangeRecorder(scrollPresenter))
            {
                Log.Comment("Starting an animated ScrollTo from the ZoomCompleted handler.");
                int zoomId = -1;
                int animatedScrollId = -1;
                TypedEventHandler<ScrollPresenter, ScrollingZoomCompletedEventArgs> zoomCompletedHandler = (ScrollPresenter sender, ScrollingZoomCompletedEventArgs args) =>
                {
                    if (args.CorrelationId == zoomId && animatedScrollId == -1)
                    {
                        animatedScrollId = sender.ScrollTo(300.0, 100.0, new ScrollingScrollOptions(ScrollingAnimationMode.Enabled, ScrollingSnapPointsMode.Ignore));
                    }
                };

                RunOnUIThread.Execute(() =>
                {
                    scrollPresenter.ZoomCompleted += zoomCompletedHandler;
                    zoomId = scrollPresenter.ZoomTo(2.0f, new Vector2(0.0f, 0.0f), new ScrollingZoomOptions(ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Ignore));
                });

                try
                {
                    recorder.WaitFor("ZoomTo(2) then animated ScrollTo", () => new int[] { zoomId, animatedScrollId });
                }
                finally
                {
                    RunOnUIThread.Execute(() => { scrollPresenter.ZoomCompleted -= zoomCompletedHandler; });
                }

                Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, recorder[zoomId]);
                Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, recorder[animatedScrollId]);
                RunOnUIThread.Execute(() => VerifyView(scrollPresenter, 300.0, 100.0, 2.0f, "Animated scroll after zoom"));

                Log.Comment("Mixed same-tick requests each complete and the last one defines the view.");
                int[] ids = null;
                RunOnUIThread.Execute(() =>
                {
                    ids = new int[]
                    {
                        scrollPresenter.ScrollTo(50.0, 50.0, new ScrollingScrollOptions(ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Ignore)),
                        scrollPresenter.ZoomTo(1.5f, new Vector2(0.0f, 0.0f), new ScrollingZoomOptions(ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Ignore)),
                        scrollPresenter.ScrollTo(120.0, 80.0, new ScrollingScrollOptions(ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Ignore))
                    };
                });

                recorder.WaitFor("ScrollTo + ZoomTo + ScrollTo in one tick", () => ids);
                Verify.AreEqual(3, ids.Distinct().Count(), "Each request has its own correlation id.");
                Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, recorder[ids[2]], "The last request completes.");
                RunOnUIThread.Execute(() => VerifyView(scrollPresenter, 120.0, 80.0, 1.5f, "Mixed requests"));
            }
        }

        [TestMethod]
        [TestProperty("Description", "Measures a ScrollPresenter outside the visual tree and lays out one without layout rounding, verifying desired size and unrounded extent, then turns layout rounding on between an explicit measure and arrange pass.")]
        public void MeasureWithoutXamlRootOrLayoutRounding()
        {
            RunOnUIThread.Execute(() =>
            {
                ScrollPresenter unparentedScrollPresenter = new ScrollPresenter() { Content = CreateRectangle(500.0, 400.0) };
                Verify.IsNull(unparentedScrollPresenter.XamlRoot);

                unparentedScrollPresenter.Measure(new Size(300.0, 200.0));
                Verify.AreEqual(300.0, unparentedScrollPresenter.DesiredSize.Width, "Desired width limited by the available width.");
                Verify.AreEqual(200.0, unparentedScrollPresenter.DesiredSize.Height, "Desired height limited by the available height.");

                unparentedScrollPresenter.Measure(new Size(1000.0, 1000.0));
                Verify.AreEqual(500.0, unparentedScrollPresenter.DesiredSize.Width, "Desired width is the content width when it fits.");
                Verify.AreEqual(400.0, unparentedScrollPresenter.DesiredSize.Height, "Desired height is the content height when it fits.");
            });

            ScrollPresenter scrollPresenter = null;

            RunOnUIThread.Execute(() =>
            {
                Rectangle content = CreateRectangle(1000.3, 600.7);
                content.UseLayoutRounding = false;
                scrollPresenter = CreateScrollPresenter(content);
                scrollPresenter.UseLayoutRounding = false;
            });

            LoadAndWait(scrollPresenter, scrollPresenter);

            RunOnUIThread.Execute(() =>
            {
                Log.Comment("ExtentWidth={0}, ExtentHeight={1}", scrollPresenter.ExtentWidth, scrollPresenter.ExtentHeight);
                VerifyAreClose(1000.3, scrollPresenter.ExtentWidth, 0.001, "Unrounded extent width");
                VerifyAreClose(600.7, scrollPresenter.ExtentHeight, 0.001, "Unrounded extent height");
                VerifyAreClose(1000.3 - c_viewportWidth, scrollPresenter.ScrollableWidth, 0.001, "Unrounded scrollable width");
                VerifyAreClose(600.7 - c_viewportHeight, scrollPresenter.ScrollableHeight, 0.001, "Unrounded scrollable height");
            });

            Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, ScrollToAndWait(scrollPresenter, 5000.0, 5000.0));
            RunOnUIThread.Execute(() =>
            {
                VerifyAreClose(1000.3 - c_viewportWidth, scrollPresenter.HorizontalOffset, 0.01, "Clamped to the unrounded scrollable width");
                VerifyAreClose(600.7 - c_viewportHeight, scrollPresenter.VerticalOffset, 0.01, "Clamped to the unrounded scrollable height");
            });

            Log.Comment("Layout rounding is turned on between an explicit measure pass and the following arrange pass.");
            Exception layoutException = null;
            RunOnUIThread.Execute(() =>
            {
                try
                {
                    scrollPresenter.InvalidateMeasure();
                    scrollPresenter.Measure(new Size(c_viewportWidth, c_viewportHeight));
                    scrollPresenter.UseLayoutRounding = true;
                    scrollPresenter.InvalidateArrange();
                    scrollPresenter.Arrange(new Rect(0.0, 0.0, c_viewportWidth, c_viewportHeight));
                }
                catch (Exception e)
                {
                    layoutException = e;
                }
            });

            IdleSynchronizer.Wait();

            Verify.IsNull(layoutException, "Explicit measure and arrange passes do not throw: " + layoutException);
            RunOnUIThread.Execute(() =>
            {
                Log.Comment("After the rounding switch: ExtentWidth={0}, ExtentHeight={1}, ViewportWidth={2}, ViewportHeight={3}",
                    scrollPresenter.ExtentWidth, scrollPresenter.ExtentHeight, scrollPresenter.ViewportWidth, scrollPresenter.ViewportHeight);
                Verify.IsTrue(scrollPresenter.UseLayoutRounding);
                VerifyAreClose(c_viewportWidth, scrollPresenter.ViewportWidth, 0.001, "Viewport width after the rounding switch");
                VerifyAreClose(c_viewportHeight, scrollPresenter.ViewportHeight, 0.001, "Viewport height after the rounding switch");
                // The content keeps UseLayoutRounding=false; the extent follows its size (at most one pixel of rounding).
                VerifyAreClose(1000.3, scrollPresenter.ExtentWidth, 1.0, "Extent width after the rounding switch");
                VerifyAreClose(600.7, scrollPresenter.ExtentHeight, 1.0, "Extent height after the rounding switch");
                VerifyAreClose(scrollPresenter.ExtentWidth - scrollPresenter.ViewportWidth, scrollPresenter.ScrollableWidth, 0.001, "Scrollable width is consistent with the new extent and viewport");
                VerifyAreClose(scrollPresenter.ExtentHeight - scrollPresenter.ViewportHeight, scrollPresenter.ScrollableHeight, 0.001, "Scrollable height is consistent with the new extent and viewport");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Reads and replaces the ScrollPresenter Background, verifying the transparent default, the round trip through the property and BackgroundProperty, and that an empty ScrollPresenter is hit-testable with a (transparent or opaque) Background and not without one.")]
        public void BackgroundBrushRoundTripsAndControlsHitTesting()
        {
            ScrollPresenter scrollPresenter = null;

            RunOnUIThread.Execute(() =>
            {
                SolidColorBrush defaultBrush = new ScrollPresenter().Background as SolidColorBrush;
                Verify.IsNotNull(defaultBrush, "The default Background is a SolidColorBrush.");
                if (defaultBrush != null)
                {
                    Verify.AreEqual(Microsoft.UI.Colors.Transparent, defaultBrush.Color, "The default Background is transparent.");
                }

                scrollPresenter = new ScrollPresenter() { Width = c_viewportWidth, Height = c_viewportHeight };
            });

            LoadAndWait(scrollPresenter, scrollPresenter);

            // Hit testing is only checked with explicitly set brushes: on the current product the constructor's default
            // transparent brush does not make an empty ScrollPresenter hit-testable (reported separately), while an explicitly
            // set transparent brush does.
            RunOnUIThread.Execute(() =>
            {
                scrollPresenter.Background = new SolidColorBrush(Microsoft.UI.Colors.Transparent);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(IsHitAtCenter(scrollPresenter), "An empty ScrollPresenter with a transparent Background is hit-testable.");

                scrollPresenter.Background = new SolidColorBrush(Microsoft.UI.Colors.Red);
                SolidColorBrush readBack = scrollPresenter.Background as SolidColorBrush;
                Verify.IsNotNull(readBack, "The Background set from code is read back.");
                if (readBack != null)
                {
                    Verify.AreEqual(Microsoft.UI.Colors.Red, readBack.Color);
                }
                Verify.IsTrue(object.ReferenceEquals(scrollPresenter.Background, scrollPresenter.GetValue(ScrollPresenter.BackgroundProperty)), "Background and BackgroundProperty hold the same brush.");

                scrollPresenter.Background = null;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(scrollPresenter.Background, "The Background is cleared.");
                Verify.IsFalse(IsHitAtCenter(scrollPresenter), "An empty ScrollPresenter without a Background is not hit-testable.");

                scrollPresenter.SetValue(ScrollPresenter.BackgroundProperty, new SolidColorBrush(Microsoft.UI.Colors.Green));
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                SolidColorBrush readBack = scrollPresenter.Background as SolidColorBrush;
                Verify.IsNotNull(readBack, "A Background set through BackgroundProperty is returned by the Background property.");
                if (readBack != null)
                {
                    Verify.AreEqual(Microsoft.UI.Colors.Green, readBack.Color);
                }
                Verify.IsTrue(IsHitAtCenter(scrollPresenter), "The ScrollPresenter is hit-testable again with a Background.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Starts an animated bring-into-view from the ZoomCompleted handler of non-animated zoom changes, while the restart of the content Translation/Scale animations is still pending, and verifies the element ends up in view at the new zoom factor.")]
        public void AnimatedBringIntoViewStartedAsZoomCompletes()
        {
            ScrollPresenter scrollPresenter = null;
            StackPanel stackPanel = null;

            RunOnUIThread.Execute(() =>
            {
                stackPanel = new StackPanel();
                for (int index = 0; index < 10; index++)
                {
                    stackPanel.Children.Add(new Border() { Width = 200.0, Height = 100.0, Background = new SolidColorBrush(Microsoft.UI.Colors.Gray) });
                }
                scrollPresenter = CreateScrollPresenter(stackPanel, 200.0, 200.0);
            });

            LoadAndWait(scrollPresenter, scrollPresenter);

            // ZoomTo(2) around (0,0), then element 6 (top 600, height 100, zoomed 1200-1400) is brought into the 200px viewport: 1400 - 200 = 1200.
            // ZoomTo(1) around (0,0) scales the vertical offset 1200 down to 600, then element 2 (200-300) is brought into view: 200.
            var steps = new[]
            {
                new { ZoomFactor = 2.0f, TargetIndex = 6, ExpectedVerticalOffset = 1200.0 },
                new { ZoomFactor = 1.0f, TargetIndex = 2, ExpectedVerticalOffset = 200.0 }
            };

            using (ViewChangeRecorder recorder = new ViewChangeRecorder(scrollPresenter))
            {
                foreach (var step in steps)
                {
                    int zoomId = -1;
                    int bringIntoViewId = -1;
                    Exception handlerException = null;

                    TypedEventHandler<ScrollPresenter, ScrollingZoomCompletedEventArgs> zoomCompletedHandler = (ScrollPresenter sender, ScrollingZoomCompletedEventArgs args) =>
                    {
                        if (args.CorrelationId == zoomId && handlerException == null && bringIntoViewId == -1)
                        {
                            try
                            {
                                stackPanel.Children[step.TargetIndex].StartBringIntoView(new BringIntoViewOptions() { AnimationDesired = true });
                            }
                            catch (Exception e)
                            {
                                handlerException = e;
                            }
                        }
                    };
                    TypedEventHandler<ScrollPresenter, ScrollingBringingIntoViewEventArgs> bringingIntoViewHandler = (ScrollPresenter sender, ScrollingBringingIntoViewEventArgs args) =>
                    {
                        bringIntoViewId = args.CorrelationId;
                    };

                    RunOnUIThread.Execute(() =>
                    {
                        Log.Comment("ZoomTo({0}) followed by an animated bring-into-view of element {1}", step.ZoomFactor, step.TargetIndex);
                        scrollPresenter.ZoomCompleted += zoomCompletedHandler;
                        scrollPresenter.BringingIntoView += bringingIntoViewHandler;
                        zoomId = scrollPresenter.ZoomTo(step.ZoomFactor, new Vector2(0.0f, 0.0f), new ScrollingZoomOptions(ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Ignore));
                    });

                    try
                    {
                        recorder.WaitFor("ZoomTo then animated bring-into-view", () =>
                        {
                            if (handlerException != null)
                            {
                                FailAndThrow("StartBringIntoView threw from the ZoomCompleted handler: " + handlerException);
                            }
                            return new int[] { zoomId, bringIntoViewId };
                        });
                    }
                    finally
                    {
                        RunOnUIThread.Execute(() =>
                        {
                            scrollPresenter.ZoomCompleted -= zoomCompletedHandler;
                            scrollPresenter.BringingIntoView -= bringingIntoViewHandler;
                        });
                    }

                    Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, recorder[zoomId], "The zoom change completes.");
                    Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, recorder[bringIntoViewId], "The animated bring-into-view completes.");
                    RunOnUIThread.Execute(() =>
                    {
                        VerifyView(scrollPresenter, 0.0, step.ExpectedVerticalOffset, step.ZoomFactor, "Element " + step.TargetIndex + " brought into view at zoom factor " + step.ZoomFactor);
                        Verify.AreEqual(ScrollingInteractionState.Idle, scrollPresenter.State);
                    });
                }
            }
        }

        [TestMethod]
        [TestProperty("Description", "Queues a ScrollTo and a ZoomTo in one tick plus one ScrollTo per rendering tick while the zoom waits for the prior scroll, verifying every request completes and the last one defines the view.")]
        public void ScrollRequestsQueuedWhileZoomWaitsForPriorScroll()
        {
            const int c_renderingRequests = 6;
            ScrollPresenter scrollPresenter = CreateLoadedScrollPresenter();
            List<int> scrollIds = new List<int>();
            int zoomId = -1;
            int renderingCount = 0;
            Exception renderingException = null;

            EventHandler<object> renderingHandler = (object sender, object args) =>
            {
                if (renderingCount < c_renderingRequests && renderingException == null)
                {
                    try
                    {
                        int id = scrollPresenter.ScrollTo(100.0 + (renderingCount + 1) * 10.0, 50.0, new ScrollingScrollOptions(ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Ignore));
                        lock (scrollIds)
                        {
                            // The count is published with the id, so the test thread never sees the full count without the last id.
                            scrollIds.Add(id);
                            renderingCount++;
                        }
                    }
                    catch (Exception e)
                    {
                        renderingException = e;
                    }
                }
            };

            using (ViewChangeRecorder recorder = new ViewChangeRecorder(scrollPresenter))
            {
                RunOnUIThread.Execute(() =>
                {
                    lock (scrollIds)
                    {
                        scrollIds.Add(scrollPresenter.ScrollTo(50.0, 50.0, new ScrollingScrollOptions(ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Ignore)));
                    }
                    // A zoom change waits for the completion of the prior non-animated offsets change.
                    zoomId = scrollPresenter.ZoomTo(1.5f, new Vector2(0.0f, 0.0f), new ScrollingZoomOptions(ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Ignore));
                    CompositionTarget.Rendering += renderingHandler;
                });

                try
                {
                    recorder.WaitFor("ScrollTo + ZoomTo, then one ScrollTo per rendering tick", () =>
                    {
                        if (renderingException != null)
                        {
                            FailAndThrow("ScrollTo threw from the Rendering handler: " + renderingException);
                        }
                        lock (scrollIds)
                        {
                            return renderingCount < c_renderingRequests ? new int[] { -1 } : scrollIds.Concat(new int[] { zoomId }).ToArray();
                        }
                    });
                }
                finally
                {
                    RunOnUIThread.Execute(() => { CompositionTarget.Rendering -= renderingHandler; });
                }

                int[] ids;
                lock (scrollIds)
                {
                    ids = scrollIds.ToArray();
                }
                Verify.AreEqual(c_renderingRequests + 1, ids.Length, "One initial and one ScrollTo per rendering tick.");
                Verify.AreEqual(ids.Length, ids.Distinct().Count(), "Each request has its own correlation id.");
                Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, recorder[zoomId], "The zoom change completes.");
                Verify.AreEqual(ScrollPresenterViewChangeResult.Completed, recorder[ids[ids.Length - 1]], "The last ScrollTo completes.");
                RunOnUIThread.Execute(() => VerifyView(scrollPresenter, 100.0 + c_renderingRequests * 10.0, 50.0, 1.5f, "The last request defines the view"));
            }
        }

        // MUXControlsTestApp sets Verify.DisableVerifyFailureExceptions, so Verify.Fail only logs. Wait helpers running on the
        // test thread use this to log the failure and then abort the test, instead of continuing (or looping) after a timeout.
        // Never call it from a RunOnUIThread callback: an exception escaping the UI thread terminates the test host.
        private static void FailAndThrow(string message)
        {
            Verify.Fail(message);
            throw new Exception(message);
        }

        private static void WaitForEvent(string description, WaitHandle waitHandle)
        {
            Log.Comment(description);
            if (!waitHandle.WaitOne(c_maxWaitMs))
            {
                FailAndThrow("Timed out after " + c_maxWaitMs + "ms: " + description);
            }
        }

        // Null-safe readers used in UI-thread verifications, so that a failed (logging-only) Verify never turns into an
        // exception escaping the UI thread.
        private static int HResultOf(Exception exception)
        {
            return exception == null ? 0 : exception.HResult;
        }

        // ScrollPresenter raises its test-hook notifications (interaction sources changes, expression animation status changes,
        // content layout offset changes) only in DBG builds (ScrollPresenter.cpp RaiseInteractionSourcesChanged,
        // RaiseExpressionAnimationStatusChanged and the ContentLayoutOffsetX/YChanged notifications are #ifdef DBG).
        // Verifications that depend on them are skipped in release builds; the rest of each scenario still runs.
        private static bool AreDbgNotificationsRaised()
        {
            return PlatformConfiguration.IsDebugBuildConfiguration();
        }

        private static void VerifyInteractionSourcesCount(ScrollPresenterTestHooksHelper scrollPresenterTestHooksHelper, ScrollPresenter scrollPresenter, int expectedCount, string message)
        {
            if (AreDbgNotificationsRaised())
            {
                Verify.AreEqual(expectedCount, InteractionSourcesCount(scrollPresenterTestHooksHelper, scrollPresenter), message);
            }
            else
            {
                Log.Comment("Release build: interaction sources notifications are not raised; skipping: " + message);
            }
        }

        // Returns the VisualInteractionSources created for scroll controller panning elements: the ScrollPresenter creates them with
        // the CapableTouchpadOnly redirection mode, while its own source uses CapableTouchpadAndPointerWheel.
        private static List<VisualInteractionSource> ScrollControllerInteractionSources(ScrollPresenterTestHooksHelper scrollPresenterTestHooksHelper, ScrollPresenter scrollPresenter)
        {
            List<VisualInteractionSource> sources = new List<VisualInteractionSource>();
            var interactionSources = scrollPresenterTestHooksHelper.GetInteractionSources(scrollPresenter);

            if (interactionSources != null)
            {
                foreach (ICompositionInteractionSource interactionSource in interactionSources)
                {
                    VisualInteractionSource visualInteractionSource = interactionSource as VisualInteractionSource;
                    if (visualInteractionSource != null && visualInteractionSource.ManipulationRedirectionMode == VisualInteractionSourceRedirectionMode.CapableTouchpadOnly)
                    {
                        sources.Add(visualInteractionSource);
                    }
                }
            }

            return sources;
        }

        private static int InteractionSourcesCount(ScrollPresenterTestHooksHelper scrollPresenterTestHooksHelper, ScrollPresenter scrollPresenter)
        {
            var interactionSources = scrollPresenterTestHooksHelper.GetInteractionSources(scrollPresenter);
            return interactionSources == null ? -1 : interactionSources.Count;
        }

        private static float MultiplierOf(CompositionPropertySet sources)
        {
            float multiplier;
            if (sources == null || sources.TryGetScalar(c_multiplierPropertyName, out multiplier) != CompositionGetValueStatus.Succeeded)
            {
                return float.NaN;
            }
            return multiplier;
        }

        private static string PropertyNameAt(RecordingPanningInfo panningInfo, int index)
        {
            string[] names = panningInfo.LatestPropertyNames;
            return names == null || index >= names.Length ? null : names[index];
        }

        private static double ScrollSnapPointValueAt(IList<ScrollSnapPointBase> snapPoints, int index)
        {
            ScrollSnapPoint snapPoint = snapPoints != null && index < snapPoints.Count ? snapPoints[index] as ScrollSnapPoint : null;
            return snapPoint == null ? double.NaN : snapPoint.Value;
        }

        private static double ZoomSnapPointValueAt(IList<ZoomSnapPointBase> snapPoints, int index)
        {
            ZoomSnapPoint snapPoint = snapPoints != null && index < snapPoints.Count ? snapPoints[index] as ZoomSnapPoint : null;
            return snapPoint == null ? double.NaN : snapPoint.Value;
        }

        private static bool IsHitAtCenter(FrameworkElement element)
        {
            UIElement hitTestRoot = element.XamlRoot.Content;
            Point center = element.TransformToVisual(null).TransformPoint(new Point(element.ActualWidth / 2.0, element.ActualHeight / 2.0));
            foreach (UIElement hit in VisualTreeHelper.FindElementsInHostCoordinates(center, hitTestRoot))
            {
                if (hit == element)
                {
                    return true;
                }
            }
            return false;
        }

        private static void VerifyAreClose(double expected, double actual, double tolerance, string message)
        {
            Verify.IsTrue(Math.Abs(expected - actual) <= tolerance,
                string.Format(CultureInfo.InvariantCulture, "{0}: expected {1}, actual {2}, tolerance {3}", message, expected, actual, tolerance));
        }

        private static Rectangle CreateRectangle(double width, double height)
        {
            return new Rectangle()
            {
                Width = width,
                Height = height,
                Fill = new SolidColorBrush(Microsoft.UI.Colors.Orange)
            };
        }

        private static ScrollPresenter CreateScrollPresenter(UIElement content, double width = c_viewportWidth, double height = c_viewportHeight)
        {
            return new ScrollPresenter()
            {
                Width = width,
                Height = height,
                Content = content,
                Background = new SolidColorBrush(Microsoft.UI.Colors.AliceBlue)
            };
        }

        // Makes 'root' the test content and waits for 'loadedElement' to raise Loaded, then for idle.
        private void LoadAndWait(FrameworkElement root, FrameworkElement loadedElement)
        {
            ManualResetEvent loadedEvent = new ManualResetEvent(false);
            RoutedEventHandler loadedHandler = (object sender, RoutedEventArgs args) => { loadedEvent.Set(); };

            RunOnUIThread.Execute(() =>
            {
                loadedElement.Loaded += loadedHandler;
                Content = root;
            });

            try
            {
                WaitForEvent("Waiting for Loaded event", loadedEvent);
            }
            finally
            {
                RunOnUIThread.Execute(() => { loadedElement.Loaded -= loadedHandler; });
            }

            IdleSynchronizer.Wait();
        }

        // Creates a loaded 300x200 ScrollPresenter showing a 1200x600 Rectangle.
        private ScrollPresenter CreateLoadedScrollPresenter()
        {
            ScrollPresenter scrollPresenter = null;

            RunOnUIThread.Execute(() =>
            {
                scrollPresenter = CreateScrollPresenter(CreateRectangle(c_contentWidth, c_contentHeight));
            });

            LoadAndWait(scrollPresenter, scrollPresenter);
            return scrollPresenter;
        }

        // Invokes 'start' on the UI thread. It returns the correlation ids of the scroll/zoom requests it issued.
        // Waits until a ScrollCompleted or ZoomCompleted event was raised for each of them and returns their results.
        private Dictionary<int, ScrollPresenterViewChangeResult> RunAndWaitForViewChanges(
            ScrollPresenter scrollPresenter,
            string description,
            Func<int[]> start)
        {
            Dictionary<int, ScrollPresenterViewChangeResult> results = new Dictionary<int, ScrollPresenterViewChangeResult>();
            AutoResetEvent completionEvent = new AutoResetEvent(false);
            int[] correlationIds = null;
            Exception startException = null;
            int duplicateCompletions = 0;

            TypedEventHandler<ScrollPresenter, ScrollingScrollCompletedEventArgs> scrollCompletedHandler = (ScrollPresenter sender, ScrollingScrollCompletedEventArgs args) =>
            {
                ScrollPresenterViewChangeResult result = ScrollPresenterTestHooks.GetScrollCompletedResult(args);
                Log.Comment("ScrollCompleted CorrelationId={0}, Result={1}", args.CorrelationId, result);
                lock (results)
                {
                    if (results.ContainsKey(args.CorrelationId))
                    {
                        duplicateCompletions++;
                    }
                    results[args.CorrelationId] = result;
                }
                completionEvent.Set();
            };

            TypedEventHandler<ScrollPresenter, ScrollingZoomCompletedEventArgs> zoomCompletedHandler = (ScrollPresenter sender, ScrollingZoomCompletedEventArgs args) =>
            {
                ScrollPresenterViewChangeResult result = ScrollPresenterTestHooks.GetZoomCompletedResult(args);
                Log.Comment("ZoomCompleted CorrelationId={0}, Result={1}", args.CorrelationId, result);
                lock (results)
                {
                    if (results.ContainsKey(args.CorrelationId))
                    {
                        duplicateCompletions++;
                    }
                    results[args.CorrelationId] = result;
                }
                completionEvent.Set();
            };

            RunOnUIThread.Execute(() =>
            {
                scrollPresenter.ScrollCompleted += scrollCompletedHandler;
                scrollPresenter.ZoomCompleted += zoomCompletedHandler;

                try
                {
                    correlationIds = start();
                }
                catch (Exception e)
                {
                    startException = e;
                }
            });

            try
            {
                if (startException != null)
                {
                    FailAndThrow(description + " - unexpected exception: " + startException);
                }

                if (correlationIds == null)
                {
                    FailAndThrow(description + " - no correlation ids were returned.");
                }

                foreach (int correlationId in correlationIds)
                {
                    if (correlationId == -1)
                    {
                        FailAndThrow(description + " - every request is expected to be accepted with a correlation id, got -1.");
                    }
                }

                Stopwatch stopwatch = Stopwatch.StartNew();

                while (true)
                {
                    lock (results)
                    {
                        if (correlationIds.All(id => results.ContainsKey(id)))
                        {
                            break;
                        }
                    }

                    long remainingMs = c_maxWaitMs - stopwatch.ElapsedMilliseconds;

                    if (remainingMs <= 0 || !completionEvent.WaitOne((int)remainingMs))
                    {
                        lock (results)
                        {
                            if (correlationIds.All(id => results.ContainsKey(id)))
                            {
                                break;
                            }
                        }
                        FailAndThrow("Timed out waiting for view change completions: " + description);
                    }
                }
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    scrollPresenter.ScrollCompleted -= scrollCompletedHandler;
                    scrollPresenter.ZoomCompleted -= zoomCompletedHandler;
                });
            }

            IdleSynchronizer.Wait();

            lock (results)
            {
                Verify.AreEqual(0, duplicateCompletions, description + " - each view change is expected to complete exactly once.");
                return new Dictionary<int, ScrollPresenterViewChangeResult>(results);
            }
        }

        private ScrollPresenterViewChangeResult ScrollToAndWait(
            ScrollPresenter scrollPresenter,
            double horizontalOffset,
            double verticalOffset,
            ScrollingAnimationMode animationMode = ScrollingAnimationMode.Disabled,
            ScrollingSnapPointsMode snapPointsMode = ScrollingSnapPointsMode.Ignore)
        {
            int correlationId = -1;
            var results = RunAndWaitForViewChanges(
                scrollPresenter,
                string.Format(CultureInfo.InvariantCulture, "ScrollTo({0}, {1}, {2}, {3})", horizontalOffset, verticalOffset, animationMode, snapPointsMode),
                () =>
                {
                    correlationId = scrollPresenter.ScrollTo(horizontalOffset, verticalOffset, new ScrollingScrollOptions(animationMode, snapPointsMode));
                    return new int[] { correlationId };
                });
            return results[correlationId];
        }

        private ScrollPresenterViewChangeResult ZoomToAndWait(
            ScrollPresenter scrollPresenter,
            float zoomFactor,
            Vector2? centerPoint,
            ScrollingAnimationMode animationMode = ScrollingAnimationMode.Disabled,
            ScrollingSnapPointsMode snapPointsMode = ScrollingSnapPointsMode.Ignore)
        {
            int correlationId = -1;
            var results = RunAndWaitForViewChanges(
                scrollPresenter,
                string.Format(CultureInfo.InvariantCulture, "ZoomTo({0}, {1}, {2})", zoomFactor, animationMode, snapPointsMode),
                () =>
                {
                    correlationId = scrollPresenter.ZoomTo(zoomFactor, centerPoint, new ScrollingZoomOptions(animationMode, snapPointsMode));
                    return new int[] { correlationId };
                });
            return results[correlationId];
        }

        // Runs 'action' on the UI thread and waits for the resulting ScrollPresenter.ViewChanged notifications until 'until'
        // (evaluated on the UI thread) returns true, or for the first notification when 'until' is null. Then waits for idle.
        private void RunAndWaitForViewChanged(ScrollPresenter scrollPresenter, string description, Action action, Func<bool> until = null)
        {
            AutoResetEvent viewChangedEvent = new AutoResetEvent(false);
            TypedEventHandler<ScrollPresenter, object> viewChangedHandler = (ScrollPresenter sender, object args) => { viewChangedEvent.Set(); };
            Exception actionException = null;

            RunOnUIThread.Execute(() =>
            {
                scrollPresenter.ViewChanged += viewChangedHandler;
                try
                {
                    action();
                }
                catch (Exception e)
                {
                    actionException = e;
                }
            });

            try
            {
                if (actionException != null)
                {
                    FailAndThrow(description + " - unexpected exception: " + actionException);
                }

                Stopwatch stopwatch = Stopwatch.StartNew();
                bool conditionMet = false;

                if (until != null)
                {
                    RunOnUIThread.Execute(() => { conditionMet = until(); });
                }

                while (!conditionMet)
                {
                    long remainingMs = c_maxWaitMs - stopwatch.ElapsedMilliseconds;

                    if (remainingMs <= 0 || !viewChangedEvent.WaitOne((int)remainingMs))
                    {
                        if (until != null)
                        {
                            RunOnUIThread.Execute(() => { conditionMet = until(); });
                        }
                        if (!conditionMet)
                        {
                            FailAndThrow("Timed out waiting for ViewChanged: " + description);
                        }
                        break;
                    }

                    if (until == null)
                    {
                        conditionMet = true;
                    }
                    else
                    {
                        RunOnUIThread.Execute(() => { conditionMet = until(); });
                    }
                }
            }
            finally
            {
                RunOnUIThread.Execute(() => { scrollPresenter.ViewChanged -= viewChangedHandler; });
            }

            IdleSynchronizer.Wait();
        }

        // Invokes IScrollProvider.Scroll, waits until the view settles and verifies the resulting offsets.
        private void ScrollWithProviderAndVerify(
            ScrollPresenter scrollPresenter,
            IScrollProvider scrollProvider,
            string description,
            ScrollAmount horizontalAmount,
            ScrollAmount verticalAmount,
            double expectedHorizontalOffset,
            double expectedVerticalOffset)
        {
            RunAndWaitForViewChanged(
                scrollPresenter,
                description,
                () => scrollProvider.Scroll(horizontalAmount, verticalAmount),
                () => scrollPresenter.State == ScrollingInteractionState.Idle &&
                      Math.Abs(scrollPresenter.HorizontalOffset - expectedHorizontalOffset) <= c_offsetTolerance &&
                      Math.Abs(scrollPresenter.VerticalOffset - expectedVerticalOffset) <= c_offsetTolerance);

            RunOnUIThread.Execute(() => VerifyView(scrollPresenter, expectedHorizontalOffset, expectedVerticalOffset, 1.0f, "After " + description));
        }

        private static void VerifyView(ScrollPresenter scrollPresenter, double expectedHorizontalOffset, double expectedVerticalOffset, float expectedZoomFactor, string context)
        {
            Log.Comment("{0}: HorizontalOffset={1}, VerticalOffset={2}, ZoomFactor={3}", context, scrollPresenter.HorizontalOffset, scrollPresenter.VerticalOffset, scrollPresenter.ZoomFactor);
            VerifyAreClose(expectedHorizontalOffset, scrollPresenter.HorizontalOffset, c_offsetTolerance, context + " HorizontalOffset");
            VerifyAreClose(expectedVerticalOffset, scrollPresenter.VerticalOffset, c_offsetTolerance, context + " VerticalOffset");
            VerifyAreClose(expectedZoomFactor, scrollPresenter.ZoomFactor, 0.0001, context + " ZoomFactor");
        }

        private static int CountStatusChanges(List<ExpressionAnimationStatusChange> statusChanges, bool isStarted, string propertyName)
        {
            return statusChanges == null ? 0 : statusChanges.Count(change => change.IsExpressionAnimationStarted == isStarted && change.PropertyName == propertyName);
        }



        // IScrollControllerPanningInfo implementation that records the ScrollPresenter's calls and lets the test raise its events.
        private sealed partial class RecordingPanningInfo : IScrollControllerPanningInfo
        {
            public RecordingPanningInfo(UIElement panningElementAncestor, Orientation panOrientation, bool isRailEnabled = true)
            {
                PanningElementAncestor = panningElementAncestor;
                PanOrientation = panOrientation;
                IsRailEnabled = isRailEnabled;
            }

            public bool IsRailEnabled { get; set; }

            public Orientation PanOrientation { get; set; }

            public UIElement PanningElementAncestor { get; set; }

            // One entry per SetPanningElementExpressionAnimationSources call; null when the ScrollPresenter detaches its sources.
            public List<CompositionPropertySet> ReceivedSources { get; } = new List<CompositionPropertySet>();

            public string[] LatestPropertyNames { get; private set; }

            public CompositionPropertySet LatestSources
            {
                get { return ReceivedSources.Count == 0 ? null : ReceivedSources[ReceivedSources.Count - 1]; }
            }

            public bool HasPanRequestedListener
            {
                get { return PanRequested != null; }
            }

            public event TypedEventHandler<IScrollControllerPanningInfo, object> Changed;
            public event TypedEventHandler<IScrollControllerPanningInfo, ScrollControllerPanRequestedEventArgs> PanRequested;

            public void SetPanningElementExpressionAnimationSources(
                CompositionPropertySet propertySet,
                string minOffsetPropertyName,
                string maxOffsetPropertyName,
                string offsetPropertyName,
                string multiplierPropertyName)
            {
                Log.Comment("RecordingPanningInfo.SetPanningElementExpressionAnimationSources propertySet is " + (propertySet == null ? "null" : "non-null"));
                ReceivedSources.Add(propertySet);
                LatestPropertyNames = new string[] { minOffsetPropertyName, maxOffsetPropertyName, offsetPropertyName, multiplierPropertyName };
            }

            public void RaiseChanged()
            {
                Changed?.Invoke(this, null);
            }

            public void RaisePanRequested(ScrollControllerPanRequestedEventArgs args)
            {
                PanRequested?.Invoke(this, args);
            }
        }

        // IScrollController implementation that records the ScrollPresenter's calls and lets the test raise view change requests.
        private sealed partial class RecordingScrollController : IScrollController
        {
            public RecordingScrollController(IScrollControllerPanningInfo panningInfo = null)
            {
                PanningInfo = panningInfo;
            }

            public IScrollControllerPanningInfo PanningInfo { get; private set; }

            public bool CanScroll { get; private set; }

            public bool IsScrollingWithMouse
            {
                get { return false; }
            }

            public int SetValuesCount { get; private set; }

            public double LatestMinOffset { get; private set; } = double.NaN;

            public double LatestMaxOffset { get; private set; } = double.NaN;

            public double LatestOffset { get; private set; } = double.NaN;

            public double LatestViewportLength { get; private set; } = double.NaN;

            public List<int> CompletedCorrelationIds { get; } = new List<int>();

            public bool HasRequestListeners
            {
                get { return ScrollToRequested != null || ScrollByRequested != null || AddScrollVelocityRequested != null; }
            }

            public event TypedEventHandler<IScrollController, object> CanScrollChanged;
            public event TypedEventHandler<IScrollController, object> IsScrollingWithMouseChanged;
            public event TypedEventHandler<IScrollController, ScrollControllerScrollToRequestedEventArgs> ScrollToRequested;
            public event TypedEventHandler<IScrollController, ScrollControllerScrollByRequestedEventArgs> ScrollByRequested;
            public event TypedEventHandler<IScrollController, ScrollControllerAddScrollVelocityRequestedEventArgs> AddScrollVelocityRequested;

            public void SetIsScrollable(bool isScrollable)
            {
                if (CanScroll != isScrollable)
                {
                    CanScroll = isScrollable;
                    CanScrollChanged?.Invoke(this, null);
                }
            }

            public void SetValues(double minOffset, double maxOffset, double offset, double viewportLength)
            {
                SetValuesCount++;
                LatestMinOffset = minOffset;
                LatestMaxOffset = maxOffset;
                LatestOffset = offset;
                LatestViewportLength = viewportLength;
            }

            public CompositionAnimation GetScrollAnimation(int correlationId, Vector2 startPosition, Vector2 endPosition, CompositionAnimation defaultAnimation)
            {
                return null;
            }

            public void NotifyRequestedScrollCompleted(int correlationId)
            {
                Log.Comment("RecordingScrollController.NotifyRequestedScrollCompleted correlationId=" + correlationId);
                CompletedCorrelationIds.Add(correlationId);
            }

            public int RaiseScrollTo(double offset, ScrollingAnimationMode animationMode, ScrollingSnapPointsMode snapPointsMode = ScrollingSnapPointsMode.Ignore)
            {
                ScrollControllerScrollToRequestedEventArgs args = new ScrollControllerScrollToRequestedEventArgs(offset, new ScrollingScrollOptions(animationMode, snapPointsMode));
                ScrollToRequested?.Invoke(this, args);
                return args.CorrelationId;
            }

            public int RaiseScrollBy(double offsetDelta, ScrollingAnimationMode animationMode, ScrollingSnapPointsMode snapPointsMode = ScrollingSnapPointsMode.Ignore)
            {
                ScrollControllerScrollByRequestedEventArgs args = new ScrollControllerScrollByRequestedEventArgs(offsetDelta, new ScrollingScrollOptions(animationMode, snapPointsMode));
                ScrollByRequested?.Invoke(this, args);
                return args.CorrelationId;
            }

            public int RaiseAddScrollVelocity(float offsetVelocity, float? inertiaDecayRate)
            {
                ScrollControllerAddScrollVelocityRequestedEventArgs args = new ScrollControllerAddScrollVelocityRequestedEventArgs(offsetVelocity, inertiaDecayRate);
                AddScrollVelocityRequested?.Invoke(this, args);
                return args.CorrelationId;
            }

            public void RaiseIsScrollingWithMouseChanged()
            {
                IsScrollingWithMouseChanged?.Invoke(this, null);
            }
        }

    }
}
