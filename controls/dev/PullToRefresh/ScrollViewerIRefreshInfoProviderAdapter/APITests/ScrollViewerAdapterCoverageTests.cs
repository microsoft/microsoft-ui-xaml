// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections.Generic;
using System.Linq;
using System.Numerics;
using System.Threading;

using MUXControlsTestApp.Utilities;

using Microsoft.UI.Composition;
using Microsoft.UI.Composition.Interactions;
using Microsoft.UI.Private.Controls;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Hosting;
using Windows.Foundation;
using Common;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    // Covers ScrollViewerIRefreshInfoProviderAdapter (tree search, re-adaptation, forwarding of the provider's refresh
    // notifications) and the default animation handler that it creates when it is given none. The default handler's
    // animations run on the compositor, so the tests observe its effect on the "Translation" property that it resets on
    // the visuals it animates. Observations are captured on the UI thread and verified on the test thread so that a
    // failed check does not end a UI-thread callback early.
    [TestClass]
    public partial class ScrollViewerAdapterCoverageTests : ApiTestBase
    {
        private static readonly TimeSpan c_timeout = TimeSpan.FromMilliseconds(5000);

        // Not square, so that width and height cannot be confused.
        private static readonly Size c_visualizerSize = new Size(200.0, 100.0);

        // The default handler adopts an element by resetting its "Translation" to zero: the tests seed this value.
        private static readonly Vector3 c_seededTranslation = new Vector3(5.0f, 6.0f, 7.0f);
        private const float c_tolerance = 0.0001f;

        // Animated values are read back from the compositor in single precision.
        private const float c_animationTolerance = 0.01f;

        // The farthest down the tree that AdaptFromTree searches: the ScrollViewer may be this many levels below the root.
        private const int c_maxSearchLevels = 10;

        private static readonly RefreshPullDirection[] c_allPullDirections =
        {
            RefreshPullDirection.TopToBottom,
            RefreshPullDirection.BottomToTop,
            RefreshPullDirection.LeftToRight,
            RefreshPullDirection.RightToLeft,
        };

        [TestMethod]
        [TestProperty("Description", "AdaptFromTree adapts the shallowest ScrollViewer within ten levels below the root, the root itself if it is one, and nothing otherwise.")]
        public void AdaptFromTreeFindsTheShallowestScrollViewerWithinTheSearchDepth()
        {
            ScrollViewer rootIsScrollViewer = null;
            UIElement shallowRoot = null;
            UIElement atLimitRoot = null;
            UIElement beyondLimitRoot = null;
            UIElement noScrollViewerRoot = null;
            UIElement rootContent = null;
            UIElement shallowContent = null;
            UIElement deepContent = null;
            UIElement atLimitContent = null;

            RunOnUIThread.Execute(() =>
            {
                rootIsScrollViewer = CreateScrollViewer();
                var shallow = CreateScrollViewer();
                var deep = CreateScrollViewer();
                var atLimit = CreateScrollViewer();
                var beyondLimit = CreateScrollViewer();
                rootContent = (UIElement)rootIsScrollViewer.Content;
                shallowContent = (UIElement)shallow.Content;
                deepContent = (UIElement)deep.Content;
                atLimitContent = (UIElement)atLimit.Content;

                // The deeper ScrollViewer comes first in child order: the shallower one must still win.
                var shallowGrid = new Grid();
                shallowGrid.Children.Add(new Border { Child = deep });
                shallowGrid.Children.Add(shallow);
                shallowRoot = shallowGrid;

                atLimitRoot = NestInBorders(atLimit, c_maxSearchLevels);
                beyondLimitRoot = NestInBorders(beyondLimit, c_maxSearchLevels + 1);
                noScrollViewerRoot = new Border { Child = new Button() };

                var host = new StackPanel();
                host.Children.Add(rootIsScrollViewer);
                host.Children.Add(shallowRoot);
                host.Children.Add(atLimitRoot);
                host.Children.Add(beyondLimitRoot);
                host.Children.Add(noScrollViewerRoot);
                Content = host;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            var cases = new List<AdaptedTree>
            {
                AdaptFromTree(rootIsScrollViewer),
                AdaptFromTree(shallowRoot),
                AdaptFromTree(atLimitRoot),
                AdaptFromTree(beyondLimitRoot),
                AdaptFromTree(noScrollViewerRoot),
            };

            Verify.IsNotNull(cases[0].Provider, "A ScrollViewer root is adapted itself.");
            Verify.IsTrue(ReferenceEquals(rootContent, cases[0].AnimatedContent), "The adapter animates the root ScrollViewer's content.");

            Verify.IsNotNull(cases[1].Provider, "A ScrollViewer below the root is adapted.");
            Verify.IsTrue(ReferenceEquals(shallowContent, cases[1].AnimatedContent), "The shallowest ScrollViewer is adapted, not the first one in child order.");
            Verify.IsFalse(ReferenceEquals(deepContent, cases[1].AnimatedContent), "The deeper ScrollViewer is not adapted.");

            Verify.IsNotNull(cases[2].Provider, "A ScrollViewer ten levels below the root is still found.");
            Verify.IsTrue(ReferenceEquals(atLimitContent, cases[2].AnimatedContent), "The ScrollViewer ten levels below the root is the one adapted.");

            Verify.IsNull(cases[3].Provider, "A ScrollViewer eleven levels below the root is not searched for.");
            Verify.IsNull(cases[4].Provider, "A tree without a ScrollViewer is not adapted.");
            Verify.IsNull(cases[4].AnimatedContent, "Nothing is animated when no ScrollViewer was adapted.");
        }

        [TestMethod]
        [TestProperty("Description", "Adapting another ScrollViewer replaces the adapter's provider and ScrollViewer: the previous provider's notifications no longer reach the animation handler.")]
        public void ReadaptingReleasesThePreviousProviderAndScrollViewer()
        {
            var handler = new RecordingAnimationHandler();
            ScrollViewerIRefreshInfoProviderAdapter adapter = null;
            ScrollViewer unloaded = null;
            ScrollViewer loaded = null;
            StackPanel host = null;
            IRefreshInfoProvider first = null;
            IRefreshInfoProvider second = null;
            bool sameProvider = true;
            UIElement animatedContent = null;
            UIElement loadedContent = null;
            int firstStartedAnimations = -1;
            int firstCompletedAnimations = -1;
            int secondStartedAnimations = -1;
            int secondCompletedAnimations = -1;

            RunOnUIThread.Execute(() =>
            {
                loaded = CreateScrollViewer();
                loadedContent = (UIElement)loaded.Content;
                host = new StackPanel();
                host.Children.Add(loaded);
                Content = host;
                Content.UpdateLayout();

                // This ScrollViewer is not in the tree: adapting it has to wait for its Loaded event.
                unloaded = CreateScrollViewer();
                adapter = new ScrollViewerIRefreshInfoProviderAdapter(RefreshPullDirection.TopToBottom, handler);
                first = adapter.Adapt(unloaded, c_visualizerSize);

                second = adapter.Adapt(loaded, c_visualizerSize);
                sameProvider = ReferenceEquals(first, second);
                adapter.SetAnimations(new Border());
                animatedContent = handler.LastInfoProvider;

                first.OnRefreshStarted();
                first.OnRefreshCompleted();
                firstStartedAnimations = handler.RefreshRequestedAnimationCalls;
                firstCompletedAnimations = handler.RefreshCompletedAnimationCalls;

                second.OnRefreshStarted();
                second.OnRefreshCompleted();
                secondStartedAnimations = handler.RefreshRequestedAnimationCalls;
                secondCompletedAnimations = handler.RefreshCompletedAnimationCalls;
            });

            Verify.IsNotNull(first, "Adapting an unloaded ScrollViewer returns a provider.");
            Verify.IsNotNull(second, "Adapting again returns a provider.");
            Verify.IsFalse(sameProvider, "Adapting again creates a new provider.");
            Verify.IsTrue(ReferenceEquals(loadedContent, animatedContent), "After adapting again the adapter animates the new ScrollViewer's content.");
            Verify.AreEqual(0, firstStartedAnimations, "The replaced provider's refresh start no longer reaches the animation handler.");
            Verify.AreEqual(0, firstCompletedAnimations, "The replaced provider's refresh completion no longer reaches the animation handler.");
            Verify.AreEqual(1, secondStartedAnimations, "The new provider's refresh start reaches the animation handler.");
            Verify.AreEqual(1, secondCompletedAnimations, "The new provider's refresh completion reaches the animation handler.");

            // The replaced ScrollViewer's Loaded event must no longer reach the adapter: it would add another
            // interaction source to the new tracker.
            var oldLoaded = new ManualResetEvent(false);
            RoutedEventHandler oldLoadedHandler = (s, e) => oldLoaded.Set();
            RunOnUIThread.Execute(() =>
            {
                unloaded.Loaded += oldLoadedHandler;
                host.Children.Add(unloaded);
            });
            Verify.IsTrue(oldLoaded.WaitOne(c_timeout), "Waiting for the replaced ScrollViewer's Loaded event.");
            IdleSynchronizer.Wait();

            int interactionSources = -1;
            RunOnUIThread.Execute(() =>
            {
                unloaded.Loaded -= oldLoadedHandler;
                interactionSources = handler.Tracker.InteractionSources.Count;
            });
            Verify.AreEqual(1, interactionSources, "Loading the replaced ScrollViewer does not add an interaction source to the new tracker.");
            GC.KeepAlive(adapter);
        }

        [TestMethod]
        [TestProperty("Description", "The provider's refresh notifications are forwarded to the animation handler together with the ScrollViewer's content and the provider's execution ratio; scrolling an idle ScrollViewer does not make the provider interact.")]
        public void ProviderRefreshNotificationsReachTheAnimationHandler()
        {
            var handler = new RecordingAnimationHandler();
            ScrollViewer scrollViewer = null;
            UIElement scrollViewerContent = null;
            UIElement visualizer = null;
            IRefreshInfoProvider provider = null;
            ScrollViewerIRefreshInfoProviderAdapter adapter = null;
            TrackerState tracker = null;
            double executionRatio = double.NaN;
            bool trackerHandedOver = false;
            int viewChangingCount = 0;
            int interactionChanges = 0;
            bool interactingAfterScroll = true;
            double verticalOffsetAfterScroll = double.NaN;

            RunOnUIThread.Execute(() =>
            {
                scrollViewer = CreateScrollViewer();
                scrollViewerContent = (UIElement)scrollViewer.Content;
                Content = scrollViewer;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                adapter = new ScrollViewerIRefreshInfoProviderAdapter(RefreshPullDirection.TopToBottom, handler);
                provider = adapter.Adapt(scrollViewer, c_visualizerSize);
                visualizer = new Border();
                adapter.SetAnimations(visualizer);
                trackerHandedOver = handler.Tracker != null;
                if (trackerHandedOver)
                {
                    tracker = new TrackerState
                    {
                        MinPosition = handler.Tracker.MinPosition,
                        MaxPosition = handler.Tracker.MaxPosition,
                        MinScale = handler.Tracker.MinScale,
                        MaxScale = handler.Tracker.MaxScale,
                        InteractionSourceCount = handler.Tracker.InteractionSources.Count,
                    };
                }
                executionRatio = provider.ExecutionRatio;

                provider.OnRefreshStarted();
                provider.OnRefreshCompleted();
            });

            Verify.IsNotNull(provider, "Adapting a loaded ScrollViewer returns a provider.");
            Verify.IsTrue(trackerHandedOver, "SetAnimations hands the adapter's InteractionTracker to the animation handler.");
            if (tracker != null)
            {
                // The tracker is pinned: a pull can only overpan, and the adapter never scales or scrolls it itself.
                VerifyVector(Vector3.Zero, tracker.MinPosition, "The tracker cannot move below zero.");
                VerifyVector(Vector3.Zero, tracker.MaxPosition, "The tracker cannot move above zero.");
                Verify.AreEqual(1.0f, tracker.MinScale, "The tracker's minimal scale is 1.");
                Verify.AreEqual(1.0f, tracker.MaxScale, "The tracker's maximal scale is 1.");
                Verify.AreEqual(1, tracker.InteractionSourceCount, "The tracker has the ScrollViewer's interaction source of a loaded ScrollViewer.");
            }
            Verify.IsTrue(ReferenceEquals(visualizer, handler.LastRefreshVisualizer), "SetAnimations passes the visualizer container on.");
            Verify.IsTrue(ReferenceEquals(scrollViewerContent, handler.LastInfoProvider), "SetAnimations passes the ScrollViewer's content on.");
            Verify.AreEqual(1, handler.RefreshRequestedAnimationCalls, "The provider's refresh start is forwarded once.");
            Verify.IsTrue(ReferenceEquals(scrollViewerContent, handler.LastRequestedInfoProvider), "The refresh-start animation targets the ScrollViewer's content.");
            Verify.AreEqual(executionRatio, handler.LastExecutionRatio, "The refresh-start animation receives the provider's execution ratio.");
            Verify.AreEqual(1, handler.RefreshCompletedAnimationCalls, "The provider's refresh completion is forwarded once.");
            Verify.IsTrue(ReferenceEquals(scrollViewerContent, handler.LastCompletedInfoProvider), "The refresh-completion animation targets the ScrollViewer's content.");

            TypedEventHandler<IRefreshInfoProvider, object> interactionHandler = (s, e) => interactionChanges++;
            EventHandler<ScrollViewerViewChangingEventArgs> viewChangingHandler = (s, e) => viewChangingCount++;
            RunOnUIThread.Execute(() =>
            {
                provider.IsInteractingForRefreshChanged += interactionHandler;
                scrollViewer.ViewChanging += viewChangingHandler;
                scrollViewer.ChangeView(null, 50.0, null, true);
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                interactingAfterScroll = provider.IsInteractingForRefresh;
                verticalOffsetAfterScroll = scrollViewer.VerticalOffset;
                provider.IsInteractingForRefreshChanged -= interactionHandler;
                scrollViewer.ViewChanging -= viewChangingHandler;
            });

            Verify.IsTrue(viewChangingCount > 0, "The ScrollViewer raised ViewChanging.");
            Verify.AreEqual(50.0, verticalOffsetAfterScroll, "The ScrollViewer scrolled.");
            Verify.IsFalse(interactingAfterScroll, "Scrolling a ScrollViewer without a manipulation does not make the provider interact.");
            Verify.AreEqual(0, interactionChanges, "Scrolling a ScrollViewer without a manipulation does not raise IsInteractingForRefreshChanged.");

            // The adapter owns the ScrollViewer subscriptions: keep it alive until the scrolling has been observed.
            GC.KeepAlive(adapter);
        }

        [TestMethod]
        [TestProperty("Description", "The interaction source that the adapter attaches to the tracker only takes manipulations along the pull axis, never chains that axis on, hands the other axis on to the ScrollViewer and ignores scaling.")]
        public void InteractionSourceIsConfiguredForThePullAxis()
        {
            var scrollViewers = new List<ScrollViewer>();
            RunOnUIThread.Execute(() =>
            {
                var host = new StackPanel();
                foreach (var direction in c_allPullDirections)
                {
                    var scrollViewer = CreateScrollViewer();
                    scrollViewers.Add(scrollViewer);
                    host.Children.Add(scrollViewer);
                }
                Content = host;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            var results = new List<InteractionSourceState>();
            var adapters = new List<ScrollViewerIRefreshInfoProviderAdapter>();
            RunOnUIThread.Execute(() =>
            {
                for (int i = 0; i < c_allPullDirections.Length; i++)
                {
                    var handler = new RecordingAnimationHandler();
                    var adapter = new ScrollViewerIRefreshInfoProviderAdapter(c_allPullDirections[i], handler);
                    adapters.Add(adapter);
                    adapter.Adapt(scrollViewers[i], c_visualizerSize);
                    adapter.SetAnimations(new Border());

                    var result = new InteractionSourceState { Direction = c_allPullDirections[i] };
                    results.Add(result);
                    result.Count = handler.Tracker.InteractionSources.Count;
                    if (handler.Tracker.InteractionSources.FirstOrDefault() is VisualInteractionSource source)
                    {
                        result.Found = true;
                        result.Redirection = source.ManipulationRedirectionMode;
                        result.Scale = source.ScaleSourceMode;
                        result.PositionX = source.PositionXSourceMode;
                        result.PositionXChaining = source.PositionXChainingMode;
                        result.PositionY = source.PositionYSourceMode;
                        result.PositionYChaining = source.PositionYChainingMode;
                    }
                }
            });

            foreach (var result in results)
            {
                string when = Inv($"pull direction {result.Direction}");
                bool vertical = result.Direction == RefreshPullDirection.TopToBottom || result.Direction == RefreshPullDirection.BottomToTop;
                Verify.AreEqual(1, result.Count, "The tracker has one interaction source, " + when);
                Verify.IsTrue(result.Found, "The interaction source is a VisualInteractionSource, " + when);
                if (!result.Found)
                {
                    continue;
                }

                Verify.AreEqual(VisualInteractionSourceRedirectionMode.CapableTouchpadOnly, result.Redirection, "Only precision touchpads are redirected automatically, " + when);
                Verify.AreEqual(InteractionSourceMode.Disabled, result.Scale, "Scaling is disabled, " + when);
                Verify.AreEqual(vertical ? InteractionSourceMode.Disabled : InteractionSourceMode.EnabledWithInertia, result.PositionX, "Horizontal manipulations are taken only for horizontal pulls, " + when);
                Verify.AreEqual(vertical ? InteractionChainingMode.Auto : InteractionChainingMode.Never, result.PositionXChaining, "Horizontal manipulations chain on unless they are the pull axis, " + when);
                Verify.AreEqual(vertical ? InteractionSourceMode.EnabledWithInertia : InteractionSourceMode.Disabled, result.PositionY, "Vertical manipulations are taken only for vertical pulls, " + when);
                Verify.AreEqual(vertical ? InteractionChainingMode.Never : InteractionChainingMode.Auto, result.PositionYChaining, "Vertical manipulations chain on unless they are the pull axis, " + when);
            }

            GC.KeepAlive(adapters);
        }

        [TestMethod]
        [TestProperty("Description", "SetAnimations rejects a null container, and before any ScrollViewer was adapted it hands the container to the animation handler without content or tracker (the default handler accepts that too).")]
        public void SetAnimationsRequiresAContainerAndToleratesNothingAdapted()
        {
            var handler = new RecordingAnimationHandler();
            Border container = null;
            bool nullThrewArgumentException = false;
            bool nullReachedHandler = true;
            int callsWithContainer = -1;
            bool contentWasNull = false;
            bool trackerWasNull = false;
            bool defaultHandlerAccepted = false;

            RunOnUIThread.Execute(() =>
            {
                container = new Border();

                var adapter = new ScrollViewerIRefreshInfoProviderAdapter(RefreshPullDirection.TopToBottom, handler);
                try
                {
                    adapter.SetAnimations(null);
                }
                catch (ArgumentException)
                {
                    nullThrewArgumentException = true;
                }
                nullReachedHandler = handler.InteractionTrackerAnimationCalls != 0;

                adapter.SetAnimations(container);
                callsWithContainer = handler.InteractionTrackerAnimationCalls;
                contentWasNull = handler.LastInfoProvider == null;
                trackerWasNull = handler.Tracker == null;

                var defaultAdapter = new ScrollViewerIRefreshInfoProviderAdapter(RefreshPullDirection.LeftToRight, null);
                defaultAdapter.SetAnimations(container);
                defaultHandlerAccepted = true;
            });

            Verify.IsTrue(nullThrewArgumentException, "SetAnimations(null) throws ArgumentException.");
            Verify.IsFalse(nullReachedHandler, "A rejected container does not reach the animation handler.");
            Verify.AreEqual(1, callsWithContainer, "SetAnimations calls the animation handler once.");
            Verify.IsTrue(ReferenceEquals(container, handler.LastRefreshVisualizer), "The handler receives the container.");
            Verify.IsTrue(contentWasNull, "Without an adapted ScrollViewer there is no content to animate.");
            Verify.IsTrue(trackerWasNull, "Without an adapted ScrollViewer there is no InteractionTracker.");
            Verify.IsTrue(defaultHandlerAccepted, "The default animation handler accepts a container before anything was adapted.");
        }

        [TestMethod]
        [TestProperty("Description", "With the default animation handler, SetAnimations adopts the visualizer and the ScrollViewer content in every pull direction, and the tracker animation is re-attached only after the refresh-completed animation has finished.")]
        public void DefaultAnimationHandlerReattachesTrackerAnimationAfterRefreshCompletes()
        {
            var visualizers = new List<Border>();
            var scrollViewers = new List<ScrollViewer>();
            Compositor compositor = null;

            RunOnUIThread.Execute(() =>
            {
                var host = new StackPanel();
                foreach (var direction in c_allPullDirections)
                {
                    var visualizer = new Border { Width = 200, Height = 50 };
                    var scrollViewer = new ScrollViewer { Width = 200, Height = 50, Content = new Border { Height = 1000 } };
                    visualizers.Add(visualizer);
                    scrollViewers.Add(scrollViewer);
                    host.Children.Add(visualizer);
                    host.Children.Add(scrollViewer);
                }
                Content = host;
                Content.UpdateLayout();
                compositor = ElementCompositionPreview.GetElementVisual(host).Compositor;
            });
            IdleSynchronizer.Wait();

            var results = new List<TranslationResult>();
            for (int i = 0; i < c_allPullDirections.Length; i++)
            {
                var result = new TranslationResult { Direction = c_allPullDirections[i] };
                results.Add(result);
                var visualizer = visualizers[i];
                var scrollViewer = scrollViewers[i];
                UIElement scrollContent = null;

                IRefreshInfoProvider provider = null;
                ScrollViewerIRefreshInfoProviderAdapter adapter = null;
                RunOnUIThread.Execute(() =>
                {
                    scrollContent = (UIElement)scrollViewer.Content;
                    result.VisualizerWidth = visualizer.ActualWidth;
                    result.VisualizerHeight = visualizer.ActualHeight;

                    adapter = new ScrollViewerIRefreshInfoProviderAdapter(c_allPullDirections[i], null);
                    provider = adapter.Adapt(scrollViewer, c_visualizerSize);
                    result.ProviderCreated = provider != null;
                    if (provider == null)
                    {
                        return;
                    }

                    // The default handler adopts both elements and resets their translation.
                    SeedTranslation(visualizer, scrollViewer);
                    adapter.SetAnimations(visualizer);
                    result.AfterSetAnimations = ReadTranslations(visualizer, scrollViewer);
                });
                if (!result.ProviderCreated)
                {
                    continue;
                }

                result.AtRest = ReadAnimatedTranslations(visualizer, scrollContent);

                // The refresh-requested animation moves the visualizer into view and the content out of its way.
                RunOnUIThread.Execute(() => provider.OnRefreshStarted());
                WaitForAnimationBatch(compositor);
                result.AfterRefreshRequested = ReadAnimatedTranslations(visualizer, scrollContent);

                // Completing the refresh leaves the tracker animation detached until the completion animation has finished.
                RunOnUIThread.Execute(() =>
                {
                    SeedTranslation(visualizer, scrollViewer);
                    provider.OnRefreshCompleted();
                    result.RightAfterRefreshCompleted = ReadTranslations(visualizer, scrollViewer);
                });
                WaitForAnimationBatch(compositor);
                result.AfterRefreshCompleted = ReadAnimatedTranslations(visualizer, scrollContent);

                // The handler (owned by the adapter) has to stay alive until the animations have finished.
                GC.KeepAlive(adapter);
            }

            // The execution ratio of the provider that the adapter creates.
            const float executionRatio = 0.8f;
            foreach (var result in results)
            {
                string when = Inv($"pull direction {result.Direction}");
                Verify.IsTrue(result.ProviderCreated, "Adapting the ScrollViewer returned a provider, " + when);
                if (!result.ProviderCreated)
                {
                    continue;
                }

                bool far = result.Direction == RefreshPullDirection.BottomToTop || result.Direction == RefreshPullDirection.RightToLeft;
                bool vertical = result.Direction == RefreshPullDirection.TopToBottom || result.Direction == RefreshPullDirection.BottomToTop;
                float size = (float)(vertical ? result.VisualizerHeight : result.VisualizerWidth);
                float sign = far ? 1.0f : -1.0f;

                // On the pull axis only; the other axes stay at zero.
                Vector3 OnAxis(float value) => vertical ? new Vector3(0.0f, value, 0.0f) : new Vector3(value, 0.0f, 0.0f);

                VerifyTranslations(Vector3.Zero, result.AfterSetAnimations, "SetAnimations resets the translation of the visualizer and of the content to attach the tracker animation, " + when);

                // The visualizer rests just outside of the content, on the side that the pull starts from.
                VerifyAnimated(OnAxis(sign * size), result.AtRest.Visualizer, "At rest the visualizer is hidden beside the content, " + when);
                VerifyAnimated(Vector3.Zero, result.AtRest.Content, "At rest the content is not moved, " + when);

                // A refresh that was requested reveals the visualizer except for the part the execution ratio leaves, and
                // moves the content by the execution ratio of the visualizer's size.
                VerifyAnimated(OnAxis(sign * size * (1.0f - executionRatio)), result.AfterRefreshRequested.Visualizer, "The refresh-requested animation reveals the visualizer, " + when);
                VerifyAnimated(OnAxis(-sign * size * executionRatio), result.AfterRefreshRequested.Content, "The refresh-requested animation makes room for the visualizer, " + when);

                VerifyTranslations(c_seededTranslation, result.RightAfterRefreshCompleted, "The tracker animation is not re-attached while the refresh-completed animation runs, " + when);

                // Hidden and in place again, with the translation reset by the re-attachment on the axis that does not animate.
                VerifyAnimated(OnAxis(sign * size), result.AfterRefreshCompleted.Visualizer, "After the refresh the visualizer is hidden again, " + when);
                VerifyAnimated(Vector3.Zero, result.AfterRefreshCompleted.Content, "After the refresh the content is back in place, " + when);
            }
        }

        [TestMethod]
        [TestProperty("Description", "A RefreshContainer whose content is a ScrollViewer adapts it with the default adapter: refreshing through the container animates the visualizer and the content, and re-attaches the tracker animation when the refresh completes.")]
        public void RefreshContainerWithScrollViewerContentRefreshesThroughTheDefaultAdapter()
        {
            ScrollViewer scrollViewer = null;
            RefreshContainer container = null;
            var loaded = new ManualResetEvent(false);
            RoutedEventHandler loadedHandler = (s, e) => loaded.Set();

            RunOnUIThread.Execute(() =>
            {
                scrollViewer = CreateScrollViewer();
                container = new RefreshContainer
                {
                    Width = 200,
                    Height = 300,
                    HorizontalAlignment = HorizontalAlignment.Left,
                    VerticalAlignment = VerticalAlignment.Top,
                    Content = scrollViewer,
                };
                container.Loaded += loadedHandler;
                Content = container;
                Content.UpdateLayout();
            });
            Verify.IsTrue(loaded.WaitOne(c_timeout), "Waiting for RefreshContainer.Loaded.");
            RunOnUIThread.Execute(() => { container.Loaded -= loadedHandler; });
            IdleSynchronizer.Wait();

            bool hasVisualizer = false;
            bool providerIsNative = false;
            bool hasProvider = false;
            Compositor compositor = null;
            RefreshVisualizer visualizer = null;
            UIElement scrollContent = null;
            double visualizerHeight = double.NaN;
            RunOnUIThread.Execute(() =>
            {
                hasVisualizer = container.Visualizer != null;
                if (hasVisualizer)
                {
                    visualizer = container.Visualizer;
                    scrollContent = (UIElement)scrollViewer.Content;
                    visualizerHeight = visualizer.ActualHeight;
                    var provider = ((IRefreshVisualizerPrivate)visualizer).InfoProvider;
                    hasProvider = provider != null;
                    providerIsNative = hasProvider && !(provider is RefreshInfoProviderImpl);
                    compositor = ElementCompositionPreview.GetElementVisual(container).Compositor;
                }
            });
            Verify.IsTrue(hasVisualizer, "A loaded RefreshContainer has a Visualizer.");
            Verify.IsTrue(hasProvider, "The container adapted its ScrollViewer content: the Visualizer has an info provider.");
            Verify.IsTrue(providerIsNative, "The info provider is the one created by the ScrollViewer adapter.");

            // The default pull direction is top to bottom: the Visualizer waits above the content.
            var atRest = ReadAnimatedTranslations(visualizer, scrollContent);

            Deferral deferral = null;
            int refreshRequestedCount = 0;
            TypedEventHandler<RefreshContainer, RefreshRequestedEventArgs> requestedHandler = (s, e) =>
            {
                refreshRequestedCount++;
                deferral = e.GetDeferral();
            };

            RefreshVisualizerState stateWhileRefreshing = RefreshVisualizerState.Idle;
            Translations rightAfterComplete = null;
            RefreshVisualizerState stateAfterComplete = RefreshVisualizerState.Refreshing;

            RunOnUIThread.Execute(() =>
            {
                container.RefreshRequested += requestedHandler;
                container.RequestRefresh();
                stateWhileRefreshing = visualizer.State;
            });
            WaitForAnimationBatch(compositor);
            var afterRequest = ReadAnimatedTranslations(visualizer, scrollContent);

            RunOnUIThread.Execute(() =>
            {
                try
                {
                    SeedTranslation(visualizer, scrollViewer);
                    deferral?.Complete();
                    stateAfterComplete = visualizer.State;
                    rightAfterComplete = ReadTranslations(visualizer, scrollViewer);
                }
                finally
                {
                    container.RefreshRequested -= requestedHandler;
                }
            });
            WaitForAnimationBatch(compositor);
            var afterComplete = ReadAnimatedTranslations(visualizer, scrollContent);

            // The default adapter's execution ratio.
            const float executionRatio = 0.8f;
            Verify.AreEqual(1, refreshRequestedCount, "RequestRefresh raises RefreshRequested once.");
            Verify.AreEqual(RefreshVisualizerState.Refreshing, stateWhileRefreshing, "The Visualizer is Refreshing while the deferral is pending.");
            Verify.AreEqual(RefreshVisualizerState.Idle, stateAfterComplete, "Completing the deferral returns the Visualizer to Idle.");

            float height = (float)visualizerHeight;
            VerifyAnimated(new Vector3(0.0f, -height, 0.0f), atRest.Visualizer, "At rest the Visualizer is hidden above the content.");
            VerifyAnimated(Vector3.Zero, atRest.Content, "At rest the content is not moved.");
            VerifyAnimated(new Vector3(0.0f, -height * (1.0f - executionRatio), 0.0f), afterRequest.Visualizer, "The refresh-requested animation reveals the Visualizer.");
            VerifyAnimated(new Vector3(0.0f, height * executionRatio, 0.0f), afterRequest.Content, "The refresh-requested animation moves the content down to make room.");
            VerifyTranslations(c_seededTranslation, rightAfterComplete, "The tracker animation is not re-attached while the refresh-completed animation runs.");
            VerifyAnimated(new Vector3(0.0f, -height, 0.0f), afterComplete.Visualizer, "After the refresh the Visualizer is hidden above the content again.");
            VerifyAnimated(Vector3.Zero, afterComplete.Content, "After the refresh the content is back in place.");
        }

        private static ScrollViewer CreateScrollViewer()
        {
            return new ScrollViewer { Width = 200, Height = 100, Content = new Border { Height = 1000 } };
        }

        private static UIElement NestInBorders(UIElement innermost, int borderCount)
        {
            UIElement current = innermost;
            for (int i = 0; i < borderCount; i++)
            {
                current = new Border { Child = current };
            }
            return current;
        }

        // Adapts the tree below root with a fresh adapter, then records which content the adapter animates.
        private static AdaptedTree AdaptFromTree(UIElement root)
        {
            var result = new AdaptedTree();
            RunOnUIThread.Execute(() =>
            {
                var handler = new RecordingAnimationHandler();
                var adapter = new ScrollViewerIRefreshInfoProviderAdapter(RefreshPullDirection.TopToBottom, handler);
                result.Provider = adapter.AdaptFromTree(root, c_visualizerSize);
                adapter.SetAnimations(new Border());
                result.AnimatedContent = handler.LastInfoProvider;
            });
            return result;
        }

        // Must be called on the UI thread.
        private static void SeedTranslation(UIElement visualizer, ScrollViewer scrollViewer)
        {
            foreach (var element in new[] { visualizer, (UIElement)scrollViewer.Content })
            {
                ElementCompositionPreview.GetElementVisual(element).Properties.InsertVector3("Translation", c_seededTranslation);
            }
        }

        // Reads the translation of the visualizer and of the ScrollViewer's content. Must be called on the UI thread.
        private static Translations ReadTranslations(UIElement visualizer, ScrollViewer scrollViewer)
        {
            var result = new Translations();
            result.HasVisualizer = ElementCompositionPreview.GetElementVisual(visualizer).Properties.TryGetVector3("Translation", out result.Visualizer) == CompositionGetValueStatus.Succeeded;
            result.HasContent = ElementCompositionPreview.GetElementVisual((UIElement)scrollViewer.Content).Properties.TryGetVector3("Translation", out result.Content) == CompositionGetValueStatus.Succeeded;
            return result;
        }

        private static void VerifyTranslations(Vector3 expected, Translations actual, string message)
        {
            Verify.IsNotNull(actual, message + " (no observation)");
            if (actual == null)
            {
                return;
            }

            Verify.IsTrue(actual.HasVisualizer, message + ": the visualizer has a translation.");
            Verify.IsTrue(actual.HasContent, message + ": the content has a translation.");
            Verify.IsTrue(Vector3.Distance(expected, actual.Visualizer) < c_tolerance, Inv($"{message}: visualizer (expected {expected}, actual {actual.Visualizer})"));
            Verify.IsTrue(Vector3.Distance(expected, actual.Content) < c_tolerance, Inv($"{message}: content (expected {expected}, actual {actual.Content})"));
        }

        // Reads the translations that the compositor currently applies to the visuals of the two elements, including
        // running animations. The product animates the "Translation" of the visuals, which is not the XAML Translation
        // property of the elements.
        private static AnimatedTranslations ReadAnimatedTranslations(UIElement visualizer, UIElement content)
        {
            string[] names = { "Translation.X", "Translation.Y", "Translation.Z" };
            Visual visualizerVisual = null;
            Visual contentVisual = null;
            RunOnUIThread.Execute(() =>
            {
                visualizerVisual = ElementCompositionPreview.GetElementVisual(visualizer);
                contentVisual = ElementCompositionPreview.GetElementVisual(content);
                foreach (string name in names)
                {
                    CompositionPropertySpy.StartSpyingScalarProperty(visualizerVisual, name, float.NaN);
                    CompositionPropertySpy.StartSpyingScalarProperty(contentVisual, name, float.NaN);
                }
            });
            CompositionPropertySpy.SynchronouslyTickUIThread(10);
            RunOnUIThread.Execute(() =>
            {
                foreach (string name in names)
                {
                    CompositionPropertySpy.StopSpyingProperty(visualizerVisual, name);
                    CompositionPropertySpy.StopSpyingProperty(contentVisual, name);
                }
            });
            CompositionPropertySpy.SynchronouslyTickUIThread(10);

            var visualizerValues = new float[names.Length];
            var contentValues = new float[names.Length];
            var statuses = new List<CompositionGetValueStatus>();
            RunOnUIThread.Execute(() =>
            {
                for (int i = 0; i < names.Length; i++)
                {
                    statuses.Add(CompositionPropertySpy.TryGetScalar(visualizerVisual, names[i], out visualizerValues[i]));
                    statuses.Add(CompositionPropertySpy.TryGetScalar(contentVisual, names[i], out contentValues[i]));
                }
            });
            Verify.IsTrue(statuses.Count == 2 * names.Length && statuses.All(s => s == CompositionGetValueStatus.Succeeded), "Reading the animated translations.");

            return new AnimatedTranslations
            {
                Visualizer = new Vector3(visualizerValues[0], visualizerValues[1], visualizerValues[2]),
                Content = new Vector3(contentValues[0], contentValues[1], contentValues[2]),
            };
        }

        private static void VerifyAnimated(Vector3 expected, Vector3 actual, string message)
        {
            Verify.IsTrue(Vector3.Distance(expected, actual) < c_animationTolerance, Inv($"{message} (expected {expected}, actual {actual})"));
        }

        private static void VerifyVector(Vector3 expected, Vector3 actual, string message)
        {
            Verify.IsTrue(Vector3.Distance(expected, actual) < c_tolerance, Inv($"{message} (expected {expected}, actual {actual})"));
        }

        // Returns once an animation batch that was started now (and lasts longer than the default handler's animations)
        // has completed, so that the handler's own completion callbacks have run too.
        private static void WaitForAnimationBatch(Compositor compositor)
        {
            var done = new ManualResetEvent(false);
            RunOnUIThread.Execute(() =>
            {
                var visual = compositor.CreateSpriteVisual();
                var batch = compositor.CreateScopedBatch(CompositionBatchTypes.Animation);
                var animation = compositor.CreateScalarKeyFrameAnimation();
                animation.InsertKeyFrame(1.0f, 0.5f);
                animation.Duration = TimeSpan.FromMilliseconds(500);
                visual.StartAnimation("Opacity", animation);
                batch.End();
                batch.Completed += (s, e) => done.Set();
            });

            Verify.IsTrue(done.WaitOne(c_timeout), "Waiting for the animation batch to complete.");
            IdleSynchronizer.Wait();
        }

        private static string Inv(FormattableString value)
        {
            return FormattableString.Invariant(value);
        }

        private sealed class AdaptedTree
        {
            public IRefreshInfoProvider Provider;
            public UIElement AnimatedContent;
        }

        private sealed class TranslationResult
        {
            public RefreshPullDirection Direction;
            public bool ProviderCreated;
            public double VisualizerWidth;
            public double VisualizerHeight;
            public Translations AfterSetAnimations;
            public Translations RightAfterRefreshCompleted;
            public AnimatedTranslations AtRest;
            public AnimatedTranslations AfterRefreshRequested;
            public AnimatedTranslations AfterRefreshCompleted;
        }

        private sealed class Translations
        {
            public Vector3 Visualizer;
            public Vector3 Content;
            public bool HasVisualizer;
            public bool HasContent;
        }

        private sealed class AnimatedTranslations
        {
            public Vector3 Visualizer;
            public Vector3 Content;
        }

        private sealed class InteractionSourceState
        {
            public RefreshPullDirection Direction;
            public int Count;
            public bool Found;
            public VisualInteractionSourceRedirectionMode Redirection;
            public InteractionSourceMode Scale;
            public InteractionSourceMode PositionX;
            public InteractionChainingMode PositionXChaining;
            public InteractionSourceMode PositionY;
            public InteractionChainingMode PositionYChaining;
        }

        private sealed class TrackerState
        {
            public Vector3 MinPosition;
            public Vector3 MaxPosition;
            public float MinScale;
            public float MaxScale;
            public int InteractionSourceCount;
        }

        // Records the calls that ScrollViewerIRefreshInfoProviderAdapter makes on its animation handler.
        private sealed partial class RecordingAnimationHandler : IAdapterAnimationHandler
        {
            public InteractionTracker Tracker { get; private set; }
            public int InteractionTrackerAnimationCalls { get; private set; }
            public UIElement LastRefreshVisualizer { get; private set; }
            public UIElement LastInfoProvider { get; private set; }

            public int RefreshRequestedAnimationCalls { get; private set; }
            public UIElement LastRequestedInfoProvider { get; private set; }
            public double LastExecutionRatio { get; private set; } = double.NaN;

            public int RefreshCompletedAnimationCalls { get; private set; }
            public UIElement LastCompletedInfoProvider { get; private set; }

            public void InteractionTrackerAnimation(UIElement refreshVisualizer, UIElement infoProvider, Microsoft.UI.Composition.Interactions.InteractionTracker interactionTracker)
            {
                InteractionTrackerAnimationCalls++;
                LastRefreshVisualizer = refreshVisualizer;
                LastInfoProvider = infoProvider;
                Tracker = interactionTracker;
            }

            public void RefreshRequestedAnimation(UIElement refreshVisualizer, UIElement infoProvider, double executionRatio)
            {
                RefreshRequestedAnimationCalls++;
                LastRequestedInfoProvider = infoProvider;
                LastExecutionRatio = executionRatio;
            }

            public void RefreshCompletedAnimation(UIElement refreshVisualizer, UIElement infoProvider)
            {
                RefreshCompletedAnimationCalls++;
                LastCompletedInfoProvider = infoProvider;
            }
        }
    }
}
