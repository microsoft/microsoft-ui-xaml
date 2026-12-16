// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using MUXControlsTestApp.Utilities;
using System;
using System.Collections.Generic;
using System.Numerics;
using System.Threading;
using Windows.Foundation;
using Windows.UI;
using Microsoft.UI.Composition;
using Microsoft.UI.Composition.Interactions;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Hosting;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Shapes;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Input;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    [TestClass]
    public partial class ScrollPresenterTests : ApiTestBase
    {
        private const ScrollingInteractionState c_defaultState = ScrollingInteractionState.Idle;
        private const ScrollingChainMode c_defaultHorizontalScrollChainMode = ScrollingChainMode.Auto;
        private const ScrollingChainMode c_defaultVerticalScrollChainMode = ScrollingChainMode.Auto;
        private const ScrollingRailMode c_defaultHorizontalScrollRailMode = ScrollingRailMode.Enabled;
        private const ScrollingRailMode c_defaultVerticalScrollRailMode = ScrollingRailMode.Enabled;
        private const ScrollingScrollMode c_defaultHorizontalScrollMode = ScrollingScrollMode.Auto;
        private const ScrollingScrollMode c_defaultVerticalScrollMode = ScrollingScrollMode.Auto;
        private const ScrollingChainMode c_defaultZoomChainMode = ScrollingChainMode.Auto;
        private const ScrollingZoomMode c_defaultZoomMode = ScrollingZoomMode.Disabled;
        private const ScrollingInputKinds c_defaultIgnoredInputKinds = ScrollingInputKinds.None;
        private const ScrollingContentOrientation c_defaultContentOrientation = ScrollingContentOrientation.Both;
        private const bool c_defaultCanContentRenderOutsideBounds = false;
        private const double c_defaultMinZoomFactor = 0.1;
        private const double c_defaultZoomFactor = 1.0;
        private const double c_defaultMaxZoomFactor = 10.0;
        private const double c_defaultHorizontalOffset = 0.0;
        private const double c_defaultVerticalOffset = 0.0;
        private const double c_defaultAnchorRatio = 0.0;

        private const double c_defaultUIScrollPresenterContentWidth = 1200.0;
        private const double c_defaultUIScrollPresenterContentHeight = 600.0;
        private const double c_defaultUIScrollPresenterWidth = 300.0;
        private const double c_defaultUIScrollPresenterHeight = 200.0;
        private const double c_defaultUIScrollControllerThickness = 44.0;

        private const float c_defaultOffsetResultTolerance = 0.0001f;

        private const string c_visualHorizontalOffsetTargetedPropertyName = "Translation.X";
        private const string c_visualVerticalOffsetTargetedPropertyName = "Translation.Y";
        private const string c_visualScaleTargetedPropertyName = "Scale.X";

        private const string c_expressionAnimationSourcesExtentPropertyName = "Extent";
        private const string c_expressionAnimationSourcesViewportPropertyName = "Viewport";
        private const string c_expressionAnimationSourcesOffsetPropertyName = "Offset";
        private const string c_expressionAnimationSourcesPositionPropertyName = "Position";
        private const string c_expressionAnimationSourcesMinPositionPropertyName = "MinPosition";
        private const string c_expressionAnimationSourcesMaxPositionPropertyName = "MaxPosition";
        private const string c_expressionAnimationSourcesZoomFactorPropertyName = "ZoomFactor";
        
        [TestMethod]
        [TestProperty("Description", "Verifies the ScrollPresenter default properties.")]
        public void VerifyDefaultPropertyValues()
        {
            RunOnUIThread.Execute(() =>
            {
                ScrollPresenter scrollPresenter = new ScrollPresenter();
                Verify.IsNotNull(scrollPresenter);

                Log.Comment("Verifying ScrollPresenter default property values");
                Verify.IsNull(scrollPresenter.HorizontalScrollController);
                Verify.IsNull(scrollPresenter.VerticalScrollController);
                Verify.IsNull(scrollPresenter.Content);
                Verify.IsNotNull(scrollPresenter.ExpressionAnimationSources);
                Verify.AreEqual(c_defaultState, scrollPresenter.State);
                Verify.AreEqual(c_defaultHorizontalScrollChainMode, scrollPresenter.HorizontalScrollChainMode);
                Verify.AreEqual(c_defaultVerticalScrollChainMode, scrollPresenter.VerticalScrollChainMode);
                Verify.AreEqual(c_defaultHorizontalScrollRailMode, scrollPresenter.HorizontalScrollRailMode);
                Verify.AreEqual(c_defaultVerticalScrollRailMode, scrollPresenter.VerticalScrollRailMode);
                Verify.AreEqual(c_defaultHorizontalScrollMode, scrollPresenter.HorizontalScrollMode);
                Verify.AreEqual(c_defaultVerticalScrollMode, scrollPresenter.VerticalScrollMode);
                Verify.AreEqual(c_defaultZoomChainMode, scrollPresenter.ZoomChainMode);
                Verify.AreEqual(c_defaultContentOrientation, scrollPresenter.ContentOrientation);
                Verify.AreEqual(c_defaultZoomMode, scrollPresenter.ZoomMode);
                Verify.AreEqual(c_defaultIgnoredInputKinds, scrollPresenter.IgnoredInputKinds);
                Verify.AreEqual(c_defaultCanContentRenderOutsideBounds, scrollPresenter.CanContentRenderOutsideBounds);
                Verify.AreEqual(c_defaultMinZoomFactor, scrollPresenter.MinZoomFactor);
                Verify.AreEqual(c_defaultMaxZoomFactor, scrollPresenter.MaxZoomFactor);
                Verify.AreEqual(c_defaultZoomFactor, scrollPresenter.ZoomFactor);
                Verify.AreEqual(c_defaultHorizontalOffset, scrollPresenter.HorizontalOffset);
                Verify.AreEqual(c_defaultVerticalOffset, scrollPresenter.VerticalOffset);
                Verify.AreEqual(c_defaultAnchorRatio, scrollPresenter.HorizontalAnchorRatio);
                Verify.AreEqual(c_defaultAnchorRatio, scrollPresenter.VerticalAnchorRatio);
                Verify.AreEqual(0.0, scrollPresenter.ExtentWidth);
                Verify.AreEqual(0.0, scrollPresenter.ExtentHeight);
                Verify.AreEqual(0.0, scrollPresenter.ViewportWidth);
                Verify.AreEqual(0.0, scrollPresenter.ViewportHeight);
                Verify.AreEqual(0.0, scrollPresenter.ScrollableWidth);
                Verify.AreEqual(0.0, scrollPresenter.ScrollableHeight);
            });
        }

        [TestMethod]
        [TestProperty("Description", "Exercises the ScrollPresenter property setters and getters for non-default values.")]
        public void VerifyPropertyGettersAndSetters()
        {
            ScrollPresenter scrollPresenter = null;
            Rectangle rectangle = null;

            RunOnUIThread.Execute(() =>
            {
                scrollPresenter = new ScrollPresenter();
                Verify.IsNotNull(scrollPresenter);

                rectangle = new Rectangle();
                Verify.IsNotNull(rectangle);

                Log.Comment("Setting ScrollPresenter properties to non-default values");
                scrollPresenter.Content = rectangle;
                scrollPresenter.HorizontalScrollChainMode = ScrollingChainMode.Always;
                scrollPresenter.VerticalScrollChainMode = ScrollingChainMode.Never;
                scrollPresenter.HorizontalScrollRailMode = ScrollingRailMode.Disabled;
                scrollPresenter.VerticalScrollRailMode = ScrollingRailMode.Disabled;
                scrollPresenter.HorizontalScrollMode = ScrollingScrollMode.Disabled;
                scrollPresenter.VerticalScrollMode = ScrollingScrollMode.Disabled;
                scrollPresenter.ZoomChainMode = ScrollingChainMode.Never;
                scrollPresenter.ZoomMode = ScrollingZoomMode.Enabled;
                scrollPresenter.IgnoredInputKinds = ScrollingInputKinds.MouseWheel;
                scrollPresenter.CanContentRenderOutsideBounds = true;
                scrollPresenter.ContentOrientation = ScrollingContentOrientation.Horizontal;
                scrollPresenter.MinZoomFactor = 0.5f;
                scrollPresenter.MaxZoomFactor = 2.0f;
                scrollPresenter.HorizontalAnchorRatio = 0.25f;
                scrollPresenter.VerticalAnchorRatio = 0.75f;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Log.Comment("Verifying ScrollPresenter non-default property values");
                Verify.AreEqual(rectangle, scrollPresenter.Content);
                Verify.AreEqual(c_defaultState, scrollPresenter.State);
                Verify.AreEqual(ScrollingChainMode.Always, scrollPresenter.HorizontalScrollChainMode);
                Verify.AreEqual(ScrollingChainMode.Never, scrollPresenter.VerticalScrollChainMode);
                Verify.AreEqual(ScrollingRailMode.Disabled, scrollPresenter.HorizontalScrollRailMode);
                Verify.AreEqual(ScrollingRailMode.Disabled, scrollPresenter.VerticalScrollRailMode);
                Verify.AreEqual(ScrollingScrollMode.Disabled, scrollPresenter.HorizontalScrollMode);
                Verify.AreEqual(ScrollingScrollMode.Disabled, scrollPresenter.VerticalScrollMode);
                Verify.AreEqual(ScrollingChainMode.Never, scrollPresenter.ZoomChainMode);
                Verify.AreEqual(ScrollingZoomMode.Enabled, scrollPresenter.ZoomMode);
                Verify.AreEqual(ScrollingInputKinds.MouseWheel, scrollPresenter.IgnoredInputKinds);
                Verify.IsTrue(scrollPresenter.CanContentRenderOutsideBounds);
                Verify.AreEqual(ScrollingContentOrientation.Horizontal, scrollPresenter.ContentOrientation);
                Verify.AreEqual(0.5f, scrollPresenter.MinZoomFactor);
                Verify.AreEqual(2.0f, scrollPresenter.MaxZoomFactor);
                Verify.AreEqual(0.25f, scrollPresenter.HorizontalAnchorRatio);
                Verify.AreEqual(0.75f, scrollPresenter.VerticalAnchorRatio);
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies ScrollPresenter viewport clipping.")]
        public void VerifyContentClipping()
        {
            ScrollPresenter scrollPresenter = null;
            Rectangle rectangleScrollPresenterContent = null;
            RectangleGeometry originalViewportClip = null;
            AutoResetEvent scrollPresenterLoadedEvent = new AutoResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                rectangleScrollPresenterContent = new Rectangle();
                scrollPresenter = new ScrollPresenter();

                SetupDefaultUI(scrollPresenter, rectangleScrollPresenterContent, scrollPresenterLoadedEvent);
            });

            WaitForEvent("Waiting for Loaded event", scrollPresenterLoadedEvent);
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Log.Comment("Verifying the default viewport clip.");
                RectangleGeometry viewportClip = scrollPresenter.Clip as RectangleGeometry;
                Verify.IsNotNull(viewportClip);
                originalViewportClip = viewportClip;
                Verify.AreEqual(
                    new Rect(0, 0, c_defaultUIScrollPresenterWidth, c_defaultUIScrollPresenterHeight),
                    viewportClip.Rect);

                Log.Comment("Allowing content to render outside the viewport.");
                scrollPresenter.CanContentRenderOutsideBounds = true;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(scrollPresenter.Clip);

                Log.Comment("Restoring the viewport clip.");
                scrollPresenter.CanContentRenderOutsideBounds = false;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                RectangleGeometry viewportClip = scrollPresenter.Clip as RectangleGeometry;
                Verify.IsNotNull(viewportClip);
                Verify.AreEqual(
                    new Rect(0, 0, c_defaultUIScrollPresenterWidth, c_defaultUIScrollPresenterHeight),
                    viewportClip.Rect);

                Log.Comment("Resizing ScrollPresenter and verifying the viewport clip.");
                scrollPresenter.Width = 400;
                scrollPresenter.Height = 250;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                RectangleGeometry viewportClip = scrollPresenter.Clip as RectangleGeometry;
                Verify.IsNotNull(viewportClip);
                Verify.AreSame(originalViewportClip, viewportClip);
                Verify.AreEqual(
                    new Rect(0, 0, scrollPresenter.ViewportWidth, scrollPresenter.ViewportHeight),
                    viewportClip.Rect);

                Content = null;
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies ScrollPresenter respects a custom Clip in both clipping states.")]
        public void VerifyCustomClipPreservation()
        {
            ScrollPresenter scrollPresenter = null;
            Rectangle rectangleScrollPresenterContent = null;
            RectangleGeometry customClip = null;
            RectangleGeometry replacementClip = null;
            Rect customClipRect = new Rect(10, 20, 30, 40);
            Rect replacementClipRect = new Rect(15, 25, 35, 45);
            AutoResetEvent scrollPresenterLoadedEvent = new AutoResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                rectangleScrollPresenterContent = new Rectangle();
                scrollPresenter = new ScrollPresenter();
                customClip = new RectangleGeometry { Rect = customClipRect };
                replacementClip = new RectangleGeometry { Rect = replacementClipRect };
                scrollPresenter.Clip = customClip;

                SetupDefaultUI(scrollPresenter, rectangleScrollPresenterContent, scrollPresenterLoadedEvent);
            });

            WaitForEvent("Waiting for Loaded event", scrollPresenterLoadedEvent);
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Log.Comment("Verifying the custom Clip overrides viewport clipping.");
                Verify.AreSame(customClip, scrollPresenter.Clip);
                Verify.AreEqual(customClipRect, customClip.Rect);

                Log.Comment("Allowing content to render outside the viewport.");
                scrollPresenter.CanContentRenderOutsideBounds = true;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Log.Comment("Verifying the custom Clip remains unchanged.");
                Verify.AreSame(customClip, scrollPresenter.Clip);
                Verify.AreEqual(customClipRect, customClip.Rect);

                Log.Comment("Resizing ScrollPresenter while the custom Clip is active.");
                scrollPresenter.Width = 400;
                scrollPresenter.Height = 250;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreSame(customClip, scrollPresenter.Clip);
                Verify.AreEqual(customClipRect, customClip.Rect);

                Log.Comment("Restoring viewport clipping.");
                scrollPresenter.CanContentRenderOutsideBounds = false;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreSame(customClip, scrollPresenter.Clip);
                Verify.AreEqual(customClipRect, customClip.Rect);

                Log.Comment("Replacing the custom Clip while viewport clipping is enabled.");
                scrollPresenter.Clip = replacementClip;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreSame(replacementClip, scrollPresenter.Clip);
                Verify.AreEqual(replacementClipRect, replacementClip.Rect);
                Verify.AreEqual(customClipRect, customClip.Rect);

                Log.Comment("Allowing content to render outside the viewport again.");
                scrollPresenter.CanContentRenderOutsideBounds = true;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreSame(replacementClip, scrollPresenter.Clip);
                Verify.AreEqual(replacementClipRect, replacementClip.Rect);
                Verify.AreEqual(customClipRect, customClip.Rect);

                Content = null;
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the ScrollPresenter ExtentWidth/Height, ViewportWidth/Height and ScrollableWidth/Height properties.")]
        public void VerifyExtentAndViewportProperties()
        {
            ScrollPresenter scrollPresenter = null;
            Rectangle rectangleScrollPresenterContent = null;
            AutoResetEvent scrollPresenterLoadedEvent = new AutoResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                rectangleScrollPresenterContent = new Rectangle();
                scrollPresenter = new ScrollPresenter();

                SetupDefaultUI(scrollPresenter, rectangleScrollPresenterContent, scrollPresenterLoadedEvent, setAsContentRoot: true);
            });

            WaitForEvent("Waiting for Loaded event", scrollPresenterLoadedEvent);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(c_defaultUIScrollPresenterContentWidth, scrollPresenter.ExtentWidth);
                Verify.AreEqual(c_defaultUIScrollPresenterContentHeight, scrollPresenter.ExtentHeight);
                Verify.AreEqual(c_defaultUIScrollPresenterWidth, scrollPresenter.ViewportWidth);
                Verify.AreEqual(c_defaultUIScrollPresenterHeight, scrollPresenter.ViewportHeight);
                Verify.AreEqual(c_defaultUIScrollPresenterContentWidth - c_defaultUIScrollPresenterWidth, scrollPresenter.ScrollableWidth);
                Verify.AreEqual(c_defaultUIScrollPresenterContentHeight - c_defaultUIScrollPresenterHeight, scrollPresenter.ScrollableHeight);
            });
        }

        [TestMethod]
        [TestProperty("Description", "Attempts to set invalid ScrollPresenter.MinZoomFactor values.")]
        public void SetInvalidMinZoomFactorValues()
        {
            RunOnUIThread.Execute(() =>
            {
                ScrollPresenter scrollPresenter = new ScrollPresenter();

                Log.Comment("Attempting to set ScrollPresenter.MinZoomFactor to double.NaN");
                try
                {
                    scrollPresenter.MinZoomFactor = double.NaN;
                }
                catch (Exception e)
                {
                    Log.Comment("Exception thrown: {0}", e.ToString());
                }
                Verify.AreEqual(c_defaultMinZoomFactor, scrollPresenter.MinZoomFactor);

                Log.Comment("Attempting to set ScrollPresenter.MinZoomFactor to double.NegativeInfinity");
                try
                {
                    scrollPresenter.MinZoomFactor = double.NegativeInfinity;
                }
                catch (Exception e)
                {
                    Log.Comment("Exception thrown: {0}", e.ToString());
                }
                Verify.AreEqual(c_defaultMinZoomFactor, scrollPresenter.MinZoomFactor);

                Log.Comment("Attempting to set ScrollPresenter.MinZoomFactor to double.PositiveInfinity");
                try
                {
                    scrollPresenter.MinZoomFactor = double.PositiveInfinity;
                }
                catch (Exception e)
                {
                    Log.Comment("Exception thrown: {0}", e.ToString());
                }
                Verify.AreEqual(c_defaultMinZoomFactor, scrollPresenter.MinZoomFactor);
            });
        }

        [TestMethod]
        [TestProperty("Description", "Attempts to set invalid ScrollPresenter.MaxZoomFactor values.")]
        public void SetInvalidMaxZoomFactorValues()
        {
            RunOnUIThread.Execute(() =>
            {
                ScrollPresenter scrollPresenter = new ScrollPresenter();

                Log.Comment("Attempting to set ScrollPresenter.MaxZoomFactor to double.NaN");
                try
                {
                    scrollPresenter.MaxZoomFactor = double.NaN;
                }
                catch (Exception e)
                {
                    Log.Comment("Exception thrown: {0}", e.ToString());
                }
                Verify.AreEqual(c_defaultMaxZoomFactor, scrollPresenter.MaxZoomFactor);

                Log.Comment("Attempting to set ScrollPresenter.MaxZoomFactor to double.NegativeInfinity");
                try
                {
                    scrollPresenter.MaxZoomFactor = double.NegativeInfinity;
                }
                catch (Exception e)
                {
                    Log.Comment("Exception thrown: {0}", e.ToString());
                }
                Verify.AreEqual(c_defaultMaxZoomFactor, scrollPresenter.MaxZoomFactor);

                Log.Comment("Attempting to set ScrollPresenter.MaxZoomFactor to double.PositiveInfinity");
                try
                {
                    scrollPresenter.MaxZoomFactor = double.PositiveInfinity;
                }
                catch (Exception e)
                {
                    Log.Comment("Exception thrown: {0}", e.ToString());
                }
                Verify.AreEqual(c_defaultMaxZoomFactor, scrollPresenter.MaxZoomFactor);
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the InteractionTracker's VisualInteractionSource properties get set according to ScrollPresenter properties.")]
        public void VerifyInteractionSourceSettings()
        {
            using (ScrollPresenterTestHooksHelper scrollPresenterTestHooksHelper = new ScrollPresenterTestHooksHelper(
                enableAnchorNotifications: false,
                enableInteractionSourcesNotifications: true,
                enableExpressionAnimationStatusNotifications : false))
            {
                ScrollPresenter scrollPresenter = null;
                Rectangle rectangleScrollPresenterContent = null;
                AutoResetEvent scrollPresenterLoadedEvent = new AutoResetEvent(false);

                RunOnUIThread.Execute(() =>
                {
                    rectangleScrollPresenterContent = new Rectangle();
                    scrollPresenter = new ScrollPresenter();

                    SetupDefaultUI(scrollPresenter, rectangleScrollPresenterContent, scrollPresenterLoadedEvent);
                });

                WaitForEvent("Waiting for Loaded event", scrollPresenterLoadedEvent);

                RunOnUIThread.Execute(() =>
                {
                    CompositionInteractionSourceCollection interactionSources = scrollPresenterTestHooksHelper.GetInteractionSources(scrollPresenter);
                    Verify.IsNotNull(interactionSources);
                    ScrollPresenterTestHooksHelper.LogInteractionSources(interactionSources);
                    Verify.AreEqual(1, interactionSources.Count);
                    IEnumerator<ICompositionInteractionSource> sourcesEnumerator = (interactionSources as IEnumerable<ICompositionInteractionSource>).GetEnumerator();
                    sourcesEnumerator.MoveNext();
                    VisualInteractionSource visualInteractionSource = sourcesEnumerator.Current as VisualInteractionSource;
                    Verify.IsNotNull(visualInteractionSource);

                    Verify.AreEqual(VisualInteractionSourceRedirectionMode.CapableTouchpadAndPointerWheel, visualInteractionSource.ManipulationRedirectionMode);
                    Verify.IsTrue(visualInteractionSource.IsPositionXRailsEnabled);
                    Verify.IsTrue(visualInteractionSource.IsPositionYRailsEnabled);
                    Verify.AreEqual(InteractionChainingMode.Auto, visualInteractionSource.PositionXChainingMode);
                    Verify.AreEqual(InteractionChainingMode.Auto, visualInteractionSource.PositionYChainingMode);
                    Verify.AreEqual(InteractionChainingMode.Auto, visualInteractionSource.ScaleChainingMode);
                    Verify.AreEqual(InteractionSourceMode.EnabledWithInertia, visualInteractionSource.PositionXSourceMode);
                    Verify.AreEqual(InteractionSourceMode.EnabledWithInertia, visualInteractionSource.PositionYSourceMode);
                    Verify.AreEqual(InteractionSourceMode.Disabled, visualInteractionSource.ScaleSourceMode);
                    Verify.AreEqual(InteractionSourceRedirectionMode.Enabled, visualInteractionSource.PointerWheelConfig.PositionXSourceMode);
                    Verify.AreEqual(InteractionSourceRedirectionMode.Enabled, visualInteractionSource.PointerWheelConfig.PositionYSourceMode);
                    Verify.AreEqual(InteractionSourceRedirectionMode.Enabled, visualInteractionSource.PointerWheelConfig.ScaleSourceMode);

                    Log.Comment("Changing ScrollPresenter properties that affect the primary VisualInteractionSource");
                    scrollPresenter.HorizontalScrollChainMode = ScrollingChainMode.Always;
                    scrollPresenter.VerticalScrollChainMode = ScrollingChainMode.Never;
                    scrollPresenter.HorizontalScrollRailMode = ScrollingRailMode.Disabled;
                    scrollPresenter.VerticalScrollRailMode = ScrollingRailMode.Disabled;
                    scrollPresenter.HorizontalScrollMode = ScrollingScrollMode.Enabled;
                    scrollPresenter.VerticalScrollMode = ScrollingScrollMode.Disabled;
                    scrollPresenter.ZoomChainMode = ScrollingChainMode.Never;
                    scrollPresenter.ZoomMode = ScrollingZoomMode.Enabled;
                    scrollPresenter.IgnoredInputKinds = ScrollingInputKinds.All & ~ScrollingInputKinds.Touch;
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    CompositionInteractionSourceCollection interactionSources = scrollPresenterTestHooksHelper.GetInteractionSources(scrollPresenter);
                    Verify.IsNotNull(interactionSources);
                    ScrollPresenterTestHooksHelper.LogInteractionSources(interactionSources);
                    Verify.AreEqual(1, interactionSources.Count);
                    IEnumerator<ICompositionInteractionSource> sourcesEnumerator = (interactionSources as IEnumerable<ICompositionInteractionSource>).GetEnumerator();
                    sourcesEnumerator.MoveNext();
                    VisualInteractionSource visualInteractionSource = sourcesEnumerator.Current as VisualInteractionSource;
                    Verify.IsNotNull(visualInteractionSource);

                    Verify.AreEqual(VisualInteractionSourceRedirectionMode.CapableTouchpadOnly, visualInteractionSource.ManipulationRedirectionMode);
                    Verify.IsFalse(visualInteractionSource.IsPositionXRailsEnabled);
                    Verify.IsFalse(visualInteractionSource.IsPositionYRailsEnabled);
                    Verify.AreEqual(InteractionChainingMode.Always, visualInteractionSource.PositionXChainingMode);
                    Verify.AreEqual(InteractionChainingMode.Never, visualInteractionSource.PositionYChainingMode);
                    Verify.AreEqual(InteractionChainingMode.Never, visualInteractionSource.ScaleChainingMode);
                    Verify.AreEqual(InteractionSourceMode.EnabledWithInertia, visualInteractionSource.PositionXSourceMode);
                    Verify.AreEqual(InteractionSourceMode.Disabled, visualInteractionSource.PositionYSourceMode);
                    Verify.AreEqual(InteractionSourceMode.EnabledWithInertia, visualInteractionSource.ScaleSourceMode);
                    Verify.AreEqual(InteractionSourceRedirectionMode.Enabled, visualInteractionSource.PointerWheelConfig.PositionXSourceMode);
                    Verify.AreEqual(InteractionSourceRedirectionMode.Enabled, visualInteractionSource.PointerWheelConfig.PositionYSourceMode);
                    Verify.AreEqual(InteractionSourceRedirectionMode.Enabled, visualInteractionSource.PointerWheelConfig.ScaleSourceMode);
                });
            }
        }

        //[TestMethod] Bug 19277312: MUX Scroller tests fail on RS5_Release
        [TestProperty("Description", "Decreases the ScrollPresenter.MaxZoomFactor property and verifies the ScrollPresenter.ZoomFactor value decreases accordingly. Verifies the impact on the ScrollPresenter.Content Visual.")]
        public void PinchContentThroughMaxZoomFactor()
        {
            const double newMaxZoomFactor = 0.5;
            ScrollPresenter scrollPresenter = null;
            Rectangle rectangleScrollPresenterContent = null;
            AutoResetEvent scrollPresenterLoadedEvent = new AutoResetEvent(false);
            Compositor compositor = null;

            RunOnUIThread.Execute(() =>
            {
                rectangleScrollPresenterContent = new Rectangle();
                scrollPresenter = new ScrollPresenter();

                SetupDefaultUI(
                    scrollPresenter, rectangleScrollPresenterContent, scrollPresenterLoadedEvent);
                compositor = CompositionTarget.GetCompositorForCurrentThread();
            });

            WaitForEvent("Waiting for Loaded event", scrollPresenterLoadedEvent);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(newMaxZoomFactor < c_defaultZoomFactor);
                Verify.IsTrue(newMaxZoomFactor < c_defaultMaxZoomFactor);
                Verify.IsTrue(newMaxZoomFactor > c_defaultMinZoomFactor);
                scrollPresenter.MaxZoomFactor = newMaxZoomFactor;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Log.Comment("Setting up spy on translation and scale facades");

                CompositionPropertySpy.StartSpyingTranslationFacade(rectangleScrollPresenterContent, compositor, Vector3.Zero);
                CompositionPropertySpy.StartSpyingScaleFacade(rectangleScrollPresenterContent, compositor, Vector3.One);
            });

            Log.Comment("Waiting for spied properties to be captured");
            CompositionPropertySpy.SynchronouslyTickUIThread(10);

            RunOnUIThread.Execute(() =>
            {
                CompositionPropertySpy.StopSpyingTranslationFacade(rectangleScrollPresenterContent);
                CompositionPropertySpy.StopSpyingScaleFacade(rectangleScrollPresenterContent);
            });

            Log.Comment("Waiting for captured properties to be updated");
            CompositionPropertySpy.SynchronouslyTickUIThread(10);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(c_defaultMinZoomFactor, scrollPresenter.MinZoomFactor);
                Verify.AreEqual(newMaxZoomFactor, scrollPresenter.ZoomFactor);
                Verify.AreEqual(newMaxZoomFactor, scrollPresenter.MaxZoomFactor);
            });

            Log.Comment("Validating final transform of ScrollPresenter.Content's Visual after MaxZoomFactor change");
            CompositionGetValueStatus status;
            
            RunOnUIThread.Execute(() =>
            {
                Vector3 translation;
                status = CompositionPropertySpy.TryGetTranslationFacade(rectangleScrollPresenterContent, out translation);
                Log.Comment("status={0}, horizontal offset={1}", status, translation.X);
                Log.Comment("status={0}, vertical offset={1}", status, translation.Y);
                Verify.AreEqual(c_defaultHorizontalOffset, translation.X);
                Verify.AreEqual(c_defaultVerticalOffset, translation.Y);

                Vector3 scale;
                status = CompositionPropertySpy.TryGetScaleFacade(rectangleScrollPresenterContent, out scale);
                Log.Comment("status={0}, vertical offset={1}", status, scale.X);
                Verify.AreEqual(newMaxZoomFactor, scale.X);
            });
        }

        // [TestMethod] Bug 19277312: MUX Scroller tests fail on RS5_Release
        [TestProperty("Description", "Increases the ScrollPresenter.MinZoomFactor property and verifies the ScrollPresenter.ZoomFactor value increases accordingly. Verifies the impact on the ScrollPresenter.Content Visual.")]
        public void StretchContentThroughMinZoomFactor()
        {
            const double newMinZoomFactor = 2.0;
            ScrollPresenter scrollPresenter = null;
            Rectangle rectangleScrollPresenterContent = null;
            AutoResetEvent scrollPresenterLoadedEvent = new AutoResetEvent(false);
            Compositor compositor = null;

            RunOnUIThread.Execute(() =>
            {
                rectangleScrollPresenterContent = new Rectangle();
                scrollPresenter = new ScrollPresenter();

                SetupDefaultUI(
                    scrollPresenter, rectangleScrollPresenterContent, scrollPresenterLoadedEvent);
                compositor = CompositionTarget.GetCompositorForCurrentThread();
            });

            WaitForEvent("Waiting for Loaded event", scrollPresenterLoadedEvent);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(newMinZoomFactor > c_defaultZoomFactor);
                Verify.IsTrue(newMinZoomFactor > c_defaultMinZoomFactor);
                Verify.IsTrue(newMinZoomFactor < c_defaultMaxZoomFactor);
                scrollPresenter.MinZoomFactor = newMinZoomFactor;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Log.Comment("Setting up spy on translation and scale facades");

                CompositionPropertySpy.StartSpyingTranslationFacade(rectangleScrollPresenterContent, compositor, Vector3.Zero);
                CompositionPropertySpy.StartSpyingScaleFacade(rectangleScrollPresenterContent, compositor, Vector3.One);
            });

            Log.Comment("Waiting for spied properties to be captured");
            CompositionPropertySpy.SynchronouslyTickUIThread(10);
            Log.Comment("Cancelling spying");

            RunOnUIThread.Execute(() =>
            {
                CompositionPropertySpy.StopSpyingTranslationFacade(rectangleScrollPresenterContent);
                CompositionPropertySpy.StopSpyingScaleFacade(rectangleScrollPresenterContent);
            });

            Log.Comment("Waiting for captured properties to be updated");
            CompositionPropertySpy.SynchronouslyTickUIThread(10);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(newMinZoomFactor, scrollPresenter.MinZoomFactor);
                Verify.AreEqual(newMinZoomFactor, scrollPresenter.ZoomFactor);
                Verify.AreEqual(c_defaultMaxZoomFactor, scrollPresenter.MaxZoomFactor);
            });
            
            Log.Comment("Validating final transform of ScrollPresenter.Content's Visual after MinZoomFactor change");
            CompositionGetValueStatus status;

            RunOnUIThread.Execute(() =>
            {
                Vector3 translation;
                status = CompositionPropertySpy.TryGetTranslationFacade(rectangleScrollPresenterContent, out translation);
                Log.Comment("status={0}, horizontal offset={1}", status, translation.X);
                Log.Comment("status={0}, vertical offset={1}", status, translation.Y);
                Verify.AreEqual(c_defaultHorizontalOffset, translation.X);
                Verify.AreEqual(c_defaultVerticalOffset, translation.Y);

                Vector3 scale;
                status = CompositionPropertySpy.TryGetScaleFacade(rectangleScrollPresenterContent, out scale);
                Log.Comment("status={0}, vertical offset={1}", status, scale.X);
                Verify.AreEqual(newMinZoomFactor, scale.X);
            });
        }

        [TestMethod]
        [TestProperty("Description", "Reads the properties exposed by the ScrollPresenter.ExpressionAnimationSources CompositionPropertySet.")]
        public void ReadExpressionAnimationSources()
        {
            ScrollPresenter scrollPresenter = null;
            Rectangle rectangleScrollPresenterContent = null;
            AutoResetEvent scrollPresenterLoadedEvent = new AutoResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                rectangleScrollPresenterContent = new Rectangle();
                scrollPresenter = new ScrollPresenter();

                SetupDefaultUI(
                    scrollPresenter, rectangleScrollPresenterContent, scrollPresenterLoadedEvent);
            });

            WaitForEvent("Waiting for Loaded event", scrollPresenterLoadedEvent);

            RunOnUIThread.Execute(() =>
            {
                Log.Comment("Setting up spy property set");
                CompositionPropertySpy.StartSpyingVector2Property(scrollPresenter.ExpressionAnimationSources, c_expressionAnimationSourcesOffsetPropertyName, Vector2.Zero);
                CompositionPropertySpy.StartSpyingVector2Property(scrollPresenter.ExpressionAnimationSources, c_expressionAnimationSourcesPositionPropertyName, Vector2.Zero);
                CompositionPropertySpy.StartSpyingVector2Property(scrollPresenter.ExpressionAnimationSources, c_expressionAnimationSourcesMinPositionPropertyName, Vector2.Zero);
                CompositionPropertySpy.StartSpyingVector2Property(scrollPresenter.ExpressionAnimationSources, c_expressionAnimationSourcesMaxPositionPropertyName, Vector2.Zero);
                CompositionPropertySpy.StartSpyingScalarProperty(scrollPresenter.ExpressionAnimationSources, c_expressionAnimationSourcesZoomFactorPropertyName, 1.0f);
            });

            Log.Comment("Jumping to absolute zoomFactor");
            ZoomTo(scrollPresenter, 2.0f, 100.0f, 200.0f, ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Ignore);            

            Log.Comment("Waiting for spied properties to be captured");
            CompositionPropertySpy.SynchronouslyTickUIThread(10);

            RunOnUIThread.Execute(() =>
            {
                Log.Comment("Cancelling spying");
                CompositionPropertySpy.StopSpyingProperty(scrollPresenter.ExpressionAnimationSources, c_expressionAnimationSourcesOffsetPropertyName);
                CompositionPropertySpy.StopSpyingProperty(scrollPresenter.ExpressionAnimationSources, c_expressionAnimationSourcesPositionPropertyName);
                CompositionPropertySpy.StopSpyingProperty(scrollPresenter.ExpressionAnimationSources, c_expressionAnimationSourcesMinPositionPropertyName);
                CompositionPropertySpy.StopSpyingProperty(scrollPresenter.ExpressionAnimationSources, c_expressionAnimationSourcesMaxPositionPropertyName);
                CompositionPropertySpy.StopSpyingProperty(scrollPresenter.ExpressionAnimationSources, c_expressionAnimationSourcesZoomFactorPropertyName);
            });

            Log.Comment("Waiting for captured properties to be updated");
            CompositionPropertySpy.SynchronouslyTickUIThread(10);

            RunOnUIThread.Execute(() =>
            {
                Log.Comment("Validating final property values of ScrollPresenter.ExpressionAnimationSources");
                CompositionGetValueStatus status;
                float zoomFactor;
                Vector2 offset;
                Vector2 position;
                Vector2 minPosition;
                Vector2 maxPosition;
                Vector2 extent;
                Vector2 viewport;

                Log.Comment("Validating final zoomFactor");
                status = CompositionPropertySpy.TryGetScalar(scrollPresenter.ExpressionAnimationSources, c_expressionAnimationSourcesZoomFactorPropertyName, out zoomFactor);
                Log.Comment("status={0}, zoomFactor={1}", status, zoomFactor);
                Verify.AreEqual(2.0f, zoomFactor);

                Log.Comment("Validating final offset");
                status = CompositionPropertySpy.TryGetVector2(scrollPresenter.ExpressionAnimationSources, c_expressionAnimationSourcesOffsetPropertyName, out offset);
                Log.Comment("status={0}, offset={1}", status, offset);
                Verify.AreEqual(0.0f, offset.X);
                Verify.AreEqual(0.0f, offset.Y);

                Log.Comment("Validating final position");
                status = CompositionPropertySpy.TryGetVector2(scrollPresenter.ExpressionAnimationSources, c_expressionAnimationSourcesPositionPropertyName, out position);
                Log.Comment("status={0}, position={1}", status, position);
                Verify.AreEqual(100.0f, position.X);
                Verify.AreEqual(200.0f, position.Y);

                Log.Comment("Validating final minPosition");
                status = CompositionPropertySpy.TryGetVector2(scrollPresenter.ExpressionAnimationSources, c_expressionAnimationSourcesMinPositionPropertyName, out minPosition);
                Log.Comment("status={0}, minPosition={1}", status, minPosition);
                Verify.AreEqual(0.0f, minPosition.X);
                Verify.AreEqual(0.0f, minPosition.Y);

                Log.Comment("Validating final maxPosition");
                status = CompositionPropertySpy.TryGetVector2(scrollPresenter.ExpressionAnimationSources, c_expressionAnimationSourcesMaxPositionPropertyName, out maxPosition);
                Log.Comment("status={0}, maxPosition={1}", status, maxPosition);
                Verify.AreEqual(2100.0f, maxPosition.X);
                Verify.AreEqual(1000.0f, maxPosition.Y);

                Log.Comment("Validating final extent");
                status = scrollPresenter.ExpressionAnimationSources.TryGetVector2(c_expressionAnimationSourcesExtentPropertyName, out extent);
                Log.Comment("status={0}, extent={1}", status, extent);
                Verify.AreEqual(c_defaultUIScrollPresenterContentWidth, extent.X);
                Verify.AreEqual(c_defaultUIScrollPresenterContentHeight, extent.Y);

                Log.Comment("Validating final viewport");
                status = scrollPresenter.ExpressionAnimationSources.TryGetVector2(c_expressionAnimationSourcesViewportPropertyName, out viewport);
                Log.Comment("status={0}, viewport={1}", status, viewport);
                Verify.AreEqual(c_defaultUIScrollPresenterWidth, viewport.X);
                Verify.AreEqual(c_defaultUIScrollPresenterHeight, viewport.Y);
            });
        }

        // See \dxaml\xcp\dxaml\lib\FocusManager.cpp, line 433. FocusManagerFactory::FindNextFocusableElementImpl returns error E_UNEXPECTED, 'This API is not yet supported in WinUI desktop.'
        [TestMethod]
        [TestProperty("Ignore", "True")] // Disabled until FocusManager supports FindNextFocusableElement in WinUI3.
        public void ValidateXYFocusNavigation()
        {
            RunOnUIThread.Execute(() =>
            {
                var rootPanel = (Grid)XamlReader.Load(TestUtilities.ProcessTestXamlForRepo(
                    @"<Grid Width='600' Height='600' 
                        xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                        xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                        xmlns:controlsPrimitives='using:Microsoft.UI.Xaml.Controls.Primitives'>
                        <Button Content='Outer Left Button' HorizontalAlignment='Left' VerticalAlignment='Center' />
                        <Button Content='Outer Top Button' HorizontalAlignment='Center' VerticalAlignment='Top' />
                        <Button Content='Outer Right Button' HorizontalAlignment='Right' VerticalAlignment='Center' />
                        <Button Content='Outer Bottom Button' HorizontalAlignment='Center' VerticalAlignment='Bottom' />

                        <controlsPrimitives:ScrollPresenter x:Name='scrollPresenter' Width='200' Height='200' HorizontalAlignment='Center' VerticalAlignment='Center'>
                            <Grid Width='600' Height='600' Background='Gray'>
                                
                                <!-- Inner buttons are larger than the outer so that they get ranked better by the XY focus algorithm. -->
                                <Button Content='Inner Left Button' HorizontalAlignment='Left' VerticalAlignment='Center'  Width='180' Height='180' />
                                <Button Content='Inner Top Button' HorizontalAlignment='Center' VerticalAlignment='Top' Width='180' Height='180' />
                                <Button Content='Inner Right Button' HorizontalAlignment='Right' VerticalAlignment='Center' Width='180' Height='180' />
                                <Button Content='Inner Bottom Button' HorizontalAlignment='Center' VerticalAlignment='Bottom' Width='180' Height='180' />

                                <Button x:Name='innerCenterButton' Content='Inner Center Button' HorizontalAlignment='Center' VerticalAlignment='Center' />
                            </Grid>
                        </controlsPrimitives:ScrollPresenter>
                    </Grid>"));

                var innerCenterButton = (Button)rootPanel.FindName("innerCenterButton");
                Content = rootPanel;
                Content.UpdateLayout();

                Log.Comment("Ensure inner center button has keyboard focus.");
                innerCenterButton.Focus(FocusState.Keyboard);
                Verify.AreEqual(innerCenterButton, FocusManager.GetFocusedElement(rootPanel.XamlRoot));

                Verify.AreEqual("Inner Right Button", ((Button)FocusManager.FindNextFocusableElement(FocusNavigationDirection.Right)).Content);
                Verify.AreEqual("Inner Left Button", ((Button)FocusManager.FindNextFocusableElement(FocusNavigationDirection.Left)).Content);
                Verify.AreEqual("Inner Top Button", ((Button)FocusManager.FindNextFocusableElement(FocusNavigationDirection.Up)).Content);
                Verify.AreEqual("Inner Bottom Button", ((Button)FocusManager.FindNextFocusableElement(FocusNavigationDirection.Down)).Content);
            });
        }

        [TestMethod]
        [TestProperty("Description", "Listens to the ScrollPresenter.Content.EffectiveViewportChanged event and expects it to be raised while changing offsets.")]
        public void ListenToContentEffectiveViewportChanged()
        {
            ScrollPresenter scrollPresenter = null;
            Rectangle rectangleScrollPresenterContent = null;
            AutoResetEvent scrollPresenterLoadedEvent = new AutoResetEvent(false);
            int effectiveViewportChangedCount = 0;

            RunOnUIThread.Execute(() =>
            {
                rectangleScrollPresenterContent = new Rectangle();
                scrollPresenter = new ScrollPresenter();

                SetupDefaultUI(scrollPresenter, rectangleScrollPresenterContent, scrollPresenterLoadedEvent);

                rectangleScrollPresenterContent.EffectiveViewportChanged += (FrameworkElement sender, EffectiveViewportChangedEventArgs args) =>
                {
                    Log.Comment("ScrollPresenter.Content.EffectiveViewportChanged: BringIntoViewDistance=" +
                        args.BringIntoViewDistanceX + "," + args.BringIntoViewDistanceY + ", EffectiveViewport=" +
                        args.EffectiveViewport.ToString() + ", MaxViewport=" + args.MaxViewport.ToString());
                    effectiveViewportChangedCount++;
                };
            });

            WaitForEvent("Waiting for Loaded event", scrollPresenterLoadedEvent);

            ScrollTo(
                scrollPresenter,
                horizontalOffset: 250,
                verticalOffset: 150,
                animationMode: ScrollingAnimationMode.Enabled,
                snapPointsMode: ScrollingSnapPointsMode.Ignore,
                hookViewChangingAndChanged: false);

            RunOnUIThread.Execute(() =>
            {
                Log.Comment("Expect multiple EffectiveViewportChanged occurrences during the animated offsets change.");
                Verify.IsGreaterThanOrEqual(effectiveViewportChangedCount, 1);
            });
        }

        [TestMethod]
        [TestProperty("Description", "Calls ElementCompositionPreview.GetElementVisual on the loaded ScrollPresenter.Content and verifies it succeeds and the content still scrolls (GH #10974).")]
        public void GetElementVisualOnContentAfterLoaded()
        {
            ScrollPresenter scrollPresenter = null;
            Rectangle rectangleScrollPresenterContent = null;
            AutoResetEvent scrollPresenterLoadedEvent = new AutoResetEvent(false);

            using (var unhandledErrorRecorder = new UnhandledErrorRecorder())
            {
                RunOnUIThread.Execute(() =>
                {
                    rectangleScrollPresenterContent = new Rectangle();
                    scrollPresenter = new ScrollPresenter();

                    SetupDefaultUI(scrollPresenter, rectangleScrollPresenterContent, scrollPresenterLoadedEvent);
                });

                WaitForEvent("Waiting for Loaded event", scrollPresenterLoadedEvent);
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Visual contentVisual = null;
                    string error = null;

                    try
                    {
                        contentVisual = ElementCompositionPreview.GetElementVisual(rectangleScrollPresenterContent);
                    }
                    catch (Exception ex)
                    {
                        error = ex.Message;
                    }

                    Verify.IsNull(error, "ElementCompositionPreview.GetElementVisual(ScrollPresenter.Content) succeeds after Loaded. Error: " + error);
                    Verify.IsNotNull(contentVisual);
                });

                ScrollToWithoutAnimationAndVerify(scrollPresenter, 100.0);
                unhandledErrorRecorder.VerifyNone("No unhandled error is raised.");
            }
        }

        [TestMethod]
        [TestProperty("Description", "Calls ElementCompositionPreview.GetElementVisual on the ScrollPresenter.Content before it is loaded and verifies the ScrollPresenter loads, scrolls and zooms without error (GH #10974).")]
        public void GetElementVisualOnContentBeforeLoaded()
        {
            ScrollPresenter scrollPresenter = null;
            Rectangle rectangleScrollPresenterContent = null;
            AutoResetEvent scrollPresenterLoadedEvent = new AutoResetEvent(false);
            AutoResetEvent zoomCompletedEvent = new AutoResetEvent(false);

            using (var unhandledErrorRecorder = new UnhandledErrorRecorder())
            {
                RunOnUIThread.Execute(() =>
                {
                    rectangleScrollPresenterContent = new Rectangle();
                    scrollPresenter = new ScrollPresenter();

                    Verify.IsNotNull(ElementCompositionPreview.GetElementVisual(rectangleScrollPresenterContent));

                    SetupDefaultUI(scrollPresenter, rectangleScrollPresenterContent, scrollPresenterLoadedEvent);
                });

                // The ScrollPresenter's own Loaded handler runs before the test's handler. When it throws, the test's handler is
                // not invoked, so the unhandled error is verified before the Loaded event.
                bool loaded = WaitForEventWithoutFailing("Waiting for Loaded event", scrollPresenterLoadedEvent);
                IdleSynchronizer.Wait();
                unhandledErrorRecorder.VerifyNone("No unhandled error is raised while the ScrollPresenter loads.");
                Verify.IsTrue(loaded, "The Loaded event is raised.");

                ScrollToWithoutAnimationAndVerify(scrollPresenter, 100.0);

                using (ScrollPresenterTestHooksHelper scrollPresenterTestHooksHelper = new ScrollPresenterTestHooksHelper(
                    enableAnchorNotifications: false,
                    enableInteractionSourcesNotifications: false,
                    enableExpressionAnimationStatusNotifications: true))
                {
                    RunOnUIThread.Execute(() =>
                    {
                        scrollPresenterTestHooksHelper.ResetExpressionAnimationStatusChanges(scrollPresenter);
                        scrollPresenter.ZoomCompleted += (sender, args) => zoomCompletedEvent.Set();
                        scrollPresenter.ZoomTo(2.0f, null, new ScrollingZoomOptions(ScrollingAnimationMode.Disabled));
                    });

                    WaitForEvent("Waiting for ZoomCompleted event", zoomCompletedEvent);
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        Verify.AreEqual(2.0f, scrollPresenter.ZoomFactor);

                        if (PlatformConfiguration.IsDebugBuildConfiguration())
                        {
                            // The expression animation status notifications are only raised by DBG builds.
                            List<ExpressionAnimationStatusChange> statusChanges = scrollPresenterTestHooksHelper.GetExpressionAnimationStatusChanges(scrollPresenter);
                            ScrollPresenterTestHooksHelper.LogExpressionAnimationStatusChanges(statusChanges);

                            Verify.IsGreaterThanOrEqual(CountScaleAnimationStarts(statusChanges), 1, "The Scale animation is started for the zoom factor change.");
                        }
                    });
                }

                unhandledErrorRecorder.VerifyNone("No unhandled error is raised while the ScrollPresenter scrolls and zooms.");
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the Scale animation is started on the ScrollPresenter.Content once the zoom factor can differ from 1: ZoomMode set to Enabled before or after loading, MaxZoomFactor below 1 or MinZoomFactor above 1 after loading (GH #10974).")]
        public void ScaleAnimationStartsWhenZoomBecomesPossible()
        {
            if (!PlatformConfiguration.IsDebugBuildConfiguration())
            {
                Log.Comment("Skipping test: the expression animation status notifications are only raised by DBG builds.");
                return;
            }

            foreach (string zoomChange in new string[] { "ZoomMode=Enabled before load", "ZoomMode=Enabled", "MaxZoomFactor=0.5", "MinZoomFactor=2" })
            {
                Log.Comment("Zoom change: " + zoomChange);

                ScrollPresenter scrollPresenter = null;
                Rectangle rectangleScrollPresenterContent = null;
                AutoResetEvent scrollPresenterLoadedEvent = new AutoResetEvent(false);

                using (ScrollPresenterTestHooksHelper scrollPresenterTestHooksHelper = new ScrollPresenterTestHooksHelper(
                    enableAnchorNotifications: false,
                    enableInteractionSourcesNotifications: false,
                    enableExpressionAnimationStatusNotifications: true))
                {
                    RunOnUIThread.Execute(() =>
                    {
                        rectangleScrollPresenterContent = new Rectangle();
                        scrollPresenter = new ScrollPresenter();

                        SetupDefaultUI(scrollPresenter, rectangleScrollPresenterContent, scrollPresenterLoadedEvent, setAsContentRoot: false);
                        if (zoomChange == "ZoomMode=Enabled before load")
                        {
                            scrollPresenter.ZoomMode = ScrollingZoomMode.Enabled;
                        }
                        scrollPresenterTestHooksHelper.ResetExpressionAnimationStatusChanges(scrollPresenter);
                        Content = scrollPresenter;
                    });

                    WaitForEvent("Waiting for Loaded event", scrollPresenterLoadedEvent);
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        switch (zoomChange)
                        {
                            case "ZoomMode=Enabled before load":
                                break;
                            case "ZoomMode=Enabled":
                                scrollPresenter.ZoomMode = ScrollingZoomMode.Enabled;
                                break;
                            case "MaxZoomFactor=0.5":
                                scrollPresenter.MaxZoomFactor = 0.5;
                                break;
                            default:
                                scrollPresenter.MinZoomFactor = 2.0;
                                break;
                        }
                    });

                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        List<ExpressionAnimationStatusChange> statusChanges = scrollPresenterTestHooksHelper.GetExpressionAnimationStatusChanges(scrollPresenter);
                        ScrollPresenterTestHooksHelper.LogExpressionAnimationStatusChanges(statusChanges);
                        Log.Comment($"ZoomFactor={scrollPresenter.ZoomFactor}");

                        Verify.IsGreaterThanOrEqual(CountScaleAnimationStarts(statusChanges), 1, "The Scale animation is started on the Content after " + zoomChange + ".");
                    });
                }

                RunOnUIThread.Execute(() => { Content = null; });
                IdleSynchronizer.Wait();
            }
        }

        [TestMethod]
        [TestProperty("Description", "Zooms a ScrollPresenter.Content on which ElementCompositionPreview.GetElementVisual was called before loading, unloads and reloads the ScrollPresenter, zooms again, then replaces the Content and verifies the new Content's zoom uses the Scale facade again (GH #10974).")]
        public void HandOffVisualZoomFallbackSurvivesReloadAndResetsOnContentChange()
        {
            ScrollPresenter scrollPresenter = null;
            Rectangle rectangleScrollPresenterContent = null;
            AutoResetEvent scrollPresenterLoadedEvent = new AutoResetEvent(false);

            using (var unhandledErrorRecorder = new UnhandledErrorRecorder())
            {
                RunOnUIThread.Execute(() =>
                {
                    rectangleScrollPresenterContent = new Rectangle();
                    scrollPresenter = new ScrollPresenter();

                    Verify.IsNotNull(ElementCompositionPreview.GetElementVisual(rectangleScrollPresenterContent));

                    SetupDefaultUI(scrollPresenter, rectangleScrollPresenterContent, scrollPresenterLoadedEvent);
                });

                bool loaded = WaitForEventWithoutFailing("Waiting for Loaded event", scrollPresenterLoadedEvent);
                IdleSynchronizer.Wait();
                unhandledErrorRecorder.VerifyNone("No unhandled error is raised while the ScrollPresenter loads.");
                Verify.IsTrue(loaded, "The Loaded event is raised.");

                ZoomToWithoutAnimationAndVerify(scrollPresenter, 2.0f);
                unhandledErrorRecorder.VerifyNone("No unhandled error is raised by the first zoom.");

                Log.Comment("Unloading and reloading the ScrollPresenter.");
                RunOnUIThread.Execute(() => { Content = null; });
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() => { Content = scrollPresenter; });
                WaitForEvent("Waiting for Loaded event", scrollPresenterLoadedEvent);
                IdleSynchronizer.Wait();

                ZoomToWithoutAnimationAndVerify(scrollPresenter, 1.5f);
                unhandledErrorRecorder.VerifyNone("No unhandled error is raised by the zoom after the reload.");

                Rectangle newContent = null;

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Replacing the Content with an element on which GetElementVisual was never called.");
                    newContent = new Rectangle() { Width = c_defaultUIScrollPresenterContentWidth, Height = c_defaultUIScrollPresenterContentHeight };
                    scrollPresenter.Content = newContent;
                });

                IdleSynchronizer.Wait();
                ZoomToWithoutAnimationAndVerify(scrollPresenter, 2.5f);
                unhandledErrorRecorder.VerifyNone("No unhandled error is raised by the zoom of the new Content.");

                RunOnUIThread.Execute(() =>
                {
                    // The new Content is zoomed through its strict-only Scale facade, not its hand-off Visual: the fallback
                    // does not carry over from the previous Content. So GetElementVisual on it is refused while zoom is in use.
                    string error = null;

                    try
                    {
                        ElementCompositionPreview.GetElementVisual(newContent);
                    }
                    catch (Exception ex)
                    {
                        error = ex.Message;
                    }

                    Log.Comment("GetElementVisual(new Content) error: " + error);
                    Verify.IsNotNull(error, "The new Content's Scale facade is animated, so GetElementVisual is refused.");
                    Verify.IsTrue(error.Contains("Scale"), "The error names the Scale property in use.");
                });
            }
        }

        private void ZoomToWithoutAnimationAndVerify(ScrollPresenter scrollPresenter, float zoomFactor)
        {
            AutoResetEvent zoomCompletedEvent = new AutoResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                scrollPresenter.ZoomCompleted += (sender, args) => zoomCompletedEvent.Set();
                scrollPresenter.ZoomTo(zoomFactor, null, new ScrollingZoomOptions(ScrollingAnimationMode.Disabled));
            });

            WaitForEvent("Waiting for ZoomCompleted event", zoomCompletedEvent);
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(zoomFactor, scrollPresenter.ZoomFactor);
            });
        }

        private bool WaitForEventWithoutFailing(string logComment, EventWaitHandle eventWaitHandle)
        {
            Log.Comment(logComment);
            return eventWaitHandle.WaitOne(TimeSpan.FromMilliseconds(c_MaxWaitDuration));
        }

        private static int CountScaleAnimationStarts(List<ExpressionAnimationStatusChange> statusChanges)
        {
            int scaleStartedCount = 0;

            if (statusChanges != null)
            {
                foreach (ExpressionAnimationStatusChange statusChange in statusChanges)
                {
                    if (statusChange.IsExpressionAnimationStarted && statusChange.PropertyName == "Scale")
                    {
                        scaleStartedCount++;
                    }
                }
            }

            return scaleStartedCount;
        }

        private void ScrollToWithoutAnimationAndVerify(ScrollPresenter scrollPresenter, double verticalOffset)
        {
            AutoResetEvent scrollCompletedEvent = new AutoResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                scrollPresenter.ScrollCompleted += (sender, args) => scrollCompletedEvent.Set();
                scrollPresenter.ScrollTo(0.0, verticalOffset, new ScrollingScrollOptions(ScrollingAnimationMode.Disabled));
            });

            WaitForEvent("Waiting for ScrollCompleted event", scrollCompletedEvent);
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(verticalOffset, scrollPresenter.VerticalOffset);
            });
        }

        // Errors raised by product code from XAML callbacks (Loaded, layout) are reported through Application.UnhandledException.
        // They are recorded and marked handled so that the test fails on them instead of the test host terminating.
        private sealed class UnhandledErrorRecorder : IDisposable
        {
            private readonly Microsoft.UI.Xaml.UnhandledExceptionEventHandler handler;
            private readonly List<string> errors = new List<string>();

            public UnhandledErrorRecorder()
            {
                handler = (s, e) =>
                {
                    lock (errors)
                    {
                        errors.Add(e.Message);
                    }
                    e.Handled = true;
                };
                RunOnUIThread.Execute(() => Application.Current.UnhandledException += handler);
            }

            public void VerifyNone(string message)
            {
                lock (errors)
                {
                    Verify.AreEqual(0, errors.Count, message + (errors.Count == 0 ? "" : " Errors: " + string.Join(" | ", errors)));
                }
            }

            public void Dispose()
            {
                RunOnUIThread.Execute(() => Application.Current.UnhandledException -= handler);
            }
        }

        private void SetupDefaultUI(
            ScrollPresenter scrollPresenter,
            Rectangle rectangleScrollPresenterContent,
            AutoResetEvent scrollPresenterLoadedEvent,
            bool setAsContentRoot = true)
        {
            Log.Comment("Setting up default UI with ScrollPresenter" + (rectangleScrollPresenterContent == null ? "" : " and Rectangle"));

            if (rectangleScrollPresenterContent != null)
            {
                LinearGradientBrush twoColorLGB = new LinearGradientBrush() { StartPoint = new Point(0, 0), EndPoint = new Point(1, 1) };

                GradientStop brownGS = new GradientStop() { Color = Microsoft.UI.Colors.Brown, Offset = 0.0 };
                twoColorLGB.GradientStops.Add(brownGS);

                GradientStop orangeGS = new GradientStop() { Color = Microsoft.UI.Colors.Orange, Offset = 1.0 };
                twoColorLGB.GradientStops.Add(orangeGS);

                rectangleScrollPresenterContent.Width = c_defaultUIScrollPresenterContentWidth;
                rectangleScrollPresenterContent.Height = c_defaultUIScrollPresenterContentHeight;
                rectangleScrollPresenterContent.Fill = twoColorLGB;
            }

            Verify.IsNotNull(scrollPresenter);
            scrollPresenter.Width = c_defaultUIScrollPresenterWidth;
            scrollPresenter.Height = c_defaultUIScrollPresenterHeight;
            if (rectangleScrollPresenterContent != null)
            {
                scrollPresenter.Content = rectangleScrollPresenterContent;
            }

            if (scrollPresenterLoadedEvent != null)
            {
                scrollPresenter.Loaded += (object sender, RoutedEventArgs e) =>
                {
                    Log.Comment("ScrollPresenter.Loaded event handler");
                    scrollPresenterLoadedEvent.Set();
                };
            }

            if (setAsContentRoot)
            {
                Log.Comment("Setting window content");
                Content = scrollPresenter;
            }
        }

        private void SpyTranslationAndScale(ScrollPresenter scrollPresenter, Compositor compositor, out float horizontalOffset, out float verticalOffset, out float zoomFactor)
        {
            float horizontalOffsetTmp = 0.0f;
            float verticalOffsetTmp = 0.0f;
            float zoomFactorTmp = 1.0f;

            horizontalOffset = verticalOffset = 0.0f;
            zoomFactor = 0.0f;

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNotNull(scrollPresenter);
                Verify.IsNotNull(scrollPresenter.Content);

                Log.Comment("Setting up spying on facades");

                CompositionPropertySpy.StartSpyingTranslationFacade(scrollPresenter.Content, compositor, Vector3.Zero);
                CompositionPropertySpy.StartSpyingScaleFacade(scrollPresenter.Content, compositor, Vector3.One);
            });

            Log.Comment("Waiting for spied properties to be captured");
            CompositionPropertySpy.SynchronouslyTickUIThread(10);

            Log.Comment("Cancelling spying");
            
            RunOnUIThread.Execute(() =>
            {
                CompositionPropertySpy.StopSpyingTranslationFacade(scrollPresenter.Content);
                CompositionPropertySpy.StopSpyingScaleFacade(scrollPresenter.Content);
            });

            Log.Comment("Waiting for captured properties to be updated");
            CompositionPropertySpy.SynchronouslyTickUIThread(10);

            Log.Comment("Reading ScrollPresenter.Content's Visual Transform");
            CompositionGetValueStatus status;

            RunOnUIThread.Execute(() =>
            {
                Vector3 translation = Vector3.Zero;
                status = CompositionPropertySpy.TryGetTranslationFacade(scrollPresenter.Content, out translation);
                Log.Comment("status={0}, horizontal offset={1}", status, translation.X);
                Log.Comment("status={0}, vertical offset={1}", status, translation.Y);
                horizontalOffsetTmp = translation.X;
                verticalOffsetTmp = translation.Y;

                Vector3 scale = Vector3.One;
                status = CompositionPropertySpy.TryGetScaleFacade(scrollPresenter.Content, out scale);
                Log.Comment("status={0}, zoomFactor={1}", status, zoomFactorTmp);
                zoomFactorTmp = scale.X;
            });

            horizontalOffset = horizontalOffsetTmp;
            verticalOffset = verticalOffsetTmp;
            zoomFactor = zoomFactorTmp;
        }
    }
}
