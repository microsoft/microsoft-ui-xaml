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

            string[] caseNames = { "ScrollViewer root", "shallow ScrollViewer", "ScrollViewer at the depth limit", "ScrollViewer beyond the depth limit", "no ScrollViewer" };
            for (int i = 0; i < cases.Count; i++)
            {
                VerifyNoExceptions(cases[i].Exceptions, "AdaptFromTree and SetAnimations do not throw for the tree with a " + caseNames[i] + ".");
            }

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
            var exceptions = new List<string>();

            RunOnUIThreadCatching(() =>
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
            }, exceptions);

            VerifyNoExceptions(exceptions, "Adapting twice and refreshing through both providers does not throw.");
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
            int interactionSources = -1;
            using (var unhandledErrors = new UnhandledErrorRecorder())
            {
                RunOnUIThread.Execute(() =>
                {
                    unloaded.Loaded += oldLoadedHandler;
                    host.Children.Add(unloaded);
                });
                Verify.IsTrue(oldLoaded.WaitOne(c_timeout), "Waiting for the replaced ScrollViewer's Loaded event.");
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    unloaded.Loaded -= oldLoadedHandler;
                    interactionSources = handler.Tracker?.InteractionSources.Count ?? -1;
                });
                unhandledErrors.VerifyNone("Loading the replaced ScrollViewer raises no error in the adapter.");
            }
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
            using (var unhandledErrors = new UnhandledErrorRecorder())
            {
                for (int i = 0; i < c_allPullDirections.Length; i++)
                {
                    var result = new TranslationResult { Direction = c_allPullDirections[i] };
                    results.Add(result);
                    var visualizer = visualizers[i];
                    var scrollViewer = scrollViewers[i];
                    UIElement scrollContent = null;

                    IRefreshInfoProvider provider = null;
                    ScrollViewerIRefreshInfoProviderAdapter adapter = null;
                    RunOnUIThreadCatching(() =>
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
                    }, result.Exceptions);
                    if (!result.ProviderCreated)
                    {
                        continue;
                    }

                    result.AtRest = ReadAnimatedTranslations(visualizer, scrollContent);

                    // The refresh-requested animation moves the visualizer into view and the content out of its way.
                    RunOnUIThreadCatching(() => provider.OnRefreshStarted(), result.Exceptions);
                    WaitForAnimationBatch(compositor);
                    result.AfterRefreshRequested = ReadAnimatedTranslations(visualizer, scrollContent);

                    // Completing the refresh leaves the tracker animation detached until the completion animation has finished.
                    RunOnUIThreadCatching(() =>
                    {
                        SeedTranslation(visualizer, scrollViewer);
                        provider.OnRefreshCompleted();
                        result.RightAfterRefreshCompleted = ReadTranslations(visualizer, scrollViewer);
                    }, result.Exceptions);
                    WaitForAnimationBatch(compositor);
                    result.AfterRefreshCompleted = ReadAnimatedTranslations(visualizer, scrollContent);

                    // The handler (owned by the adapter) has to stay alive until the animations have finished.
                    GC.KeepAlive(adapter);
                }

                unhandledErrors.VerifyNone("The default animation handler raises no error from its animation callbacks.");
            }

            // The execution ratio of the provider that the adapter creates.
            const float executionRatio = 0.8f;
            foreach (var result in results)
            {
                string when = Inv($"pull direction {result.Direction}");
                VerifyNoExceptions(result.Exceptions, "Adapting, SetAnimations and the refresh notifications do not throw, " + when);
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
        [TestProperty("Description", "With the default animation handler, SetAnimations may be called before a ScrollViewer was adapted: the handler then has no InteractionTracker to follow, the refresh animations still move the visualizer and the content, and the refresh-completed animation leaves the visualizer hidden beside the content and the content in place.")]
        public void DefaultAnimationHandlerWithoutTrackerEndsRefreshWithVisualizerHidden()
        {
            var visualizers = new List<Border>();
            var scrollViewers = new List<ScrollViewer>();
            Compositor compositor = null;

            RunOnUIThread.Execute(() =>
            {
                var host = new StackPanel();
                foreach (var direction in c_allPullDirections)
                {
                    // Not square, so that a wrong axis or sign moves the visualizer by a different amount.
                    var visualizer = new Border { Width = 160, Height = 60 };
                    var scrollViewer = new ScrollViewer { Width = 160, Height = 60, Content = new Border { Height = 1000 } };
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
            using (var unhandledErrors = new UnhandledErrorRecorder())
            {
                for (int i = 0; i < c_allPullDirections.Length; i++)
                {
                    var result = new TranslationResult { Direction = c_allPullDirections[i] };
                    results.Add(result);
                    var visualizer = visualizers[i];
                    var scrollViewer = scrollViewers[i];
                    UIElement scrollContent = null;
                    IRefreshInfoProvider provider = null;
                    ScrollViewerIRefreshInfoProviderAdapter adapter = null;

                    RunOnUIThreadCatching(() =>
                    {
                        scrollContent = (UIElement)scrollViewer.Content;
                        result.VisualizerWidth = visualizer.ActualWidth;
                        result.VisualizerHeight = visualizer.ActualHeight;

                        // The visualizer is handed over before anything was adapted: there is no tracker yet.
                        adapter = new ScrollViewerIRefreshInfoProviderAdapter(c_allPullDirections[i], null);
                        adapter.SetAnimations(visualizer);
                        provider = adapter.Adapt(scrollViewer, c_visualizerSize);
                        result.ProviderCreated = provider != null;
                    }, result.Exceptions);
                    if (!result.ProviderCreated)
                    {
                        continue;
                    }

                    // The animations read the size of the visualizer's visual, which XAML sets when it renders the
                    // element after its visual was first requested.
                    CompositionPropertySpy.SynchronouslyTickUIThread(5);

                    RunOnUIThreadCatching(() => provider.OnRefreshStarted(), result.Exceptions);
                    WaitForAnimationBatch(compositor);
                    result.AfterRefreshRequested = ReadAnimatedTranslations(visualizer, scrollContent);

                    // Nothing re-attaches a tracker animation when the refresh-completed animation has finished, so its end
                    // values stay in effect.
                    RunOnUIThreadCatching(() => provider.OnRefreshCompleted(), result.Exceptions);
                    WaitForAnimationBatch(compositor);
                    result.AfterRefreshCompleted = ReadAnimatedTranslations(visualizer, scrollContent);

                    GC.KeepAlive(adapter);
                }

                unhandledErrors.VerifyNone("The default animation handler raises no error from its animation callbacks.");
            }

            // The execution ratio of the provider that the adapter creates.
            const float executionRatio = 0.8f;
            foreach (var result in results)
            {
                Log.Comment(Inv($"Observed pull direction {result.Direction}: visualizer {result.VisualizerWidth}x{result.VisualizerHeight}, after the refresh request {result.AfterRefreshRequested?.Visualizer} / {result.AfterRefreshRequested?.Content}, after the refresh completed {result.AfterRefreshCompleted?.Visualizer} / {result.AfterRefreshCompleted?.Content}"));
            }

            foreach (var result in results)
            {
                string when = Inv($"pull direction {result.Direction}");
                VerifyNoExceptions(result.Exceptions, "SetAnimations before Adapt, Adapt and the refresh notifications do not throw, " + when);
                Verify.IsTrue(result.ProviderCreated, "Adapting the ScrollViewer returned a provider, " + when);
                if (!result.ProviderCreated)
                {
                    continue;
                }

                bool far = result.Direction == RefreshPullDirection.BottomToTop || result.Direction == RefreshPullDirection.RightToLeft;
                bool vertical = result.Direction == RefreshPullDirection.TopToBottom || result.Direction == RefreshPullDirection.BottomToTop;
                float size = (float)(vertical ? result.VisualizerHeight : result.VisualizerWidth);
                float sign = far ? 1.0f : -1.0f;
                Vector3 OnAxis(float value) => vertical ? new Vector3(0.0f, value, 0.0f) : new Vector3(value, 0.0f, 0.0f);

                VerifyAnimated(OnAxis(sign * size * (1.0f - executionRatio)), result.AfterRefreshRequested.Visualizer, "The refresh-requested animation reveals the visualizer, " + when);
                VerifyAnimated(OnAxis(-sign * size * executionRatio), result.AfterRefreshRequested.Content, "The refresh-requested animation makes room for the visualizer, " + when);

                // The refresh-completed animation's own end values: the visualizer hidden on the side the pull starts from,
                // the content back in place.
                VerifyAnimated(OnAxis(sign * size), result.AfterRefreshCompleted.Visualizer, "The refresh-completed animation hides the visualizer beside the content, " + when);
                VerifyAnimated(Vector3.Zero, result.AfterRefreshCompleted.Content, "The refresh-completed animation moves the content back in place, " + when);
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

        [TestMethod]
        [TestProperty("Description", "Resizing a RefreshContainer or its Visualizer while a refresh is running keeps the Visualizer in view and the content out of its way until the refresh completes.")]
        public void ResizingRefreshContainerDuringRefreshKeepsVisualizerVisible()
        {
            // The default adapter's execution ratio.
            const float executionRatio = 0.8f;

            foreach (var direction in c_allPullDirections)
            {
                string when = Inv($"pull direction {direction}");
                bool far = direction == RefreshPullDirection.BottomToTop || direction == RefreshPullDirection.RightToLeft;
                bool vertical = direction == RefreshPullDirection.TopToBottom || direction == RefreshPullDirection.BottomToTop;
                float sign = far ? 1.0f : -1.0f;
                Vector3 OnAxis(float value) => vertical ? new Vector3(0.0f, value, 0.0f) : new Vector3(value, 0.0f, 0.0f);

                ScrollViewer scrollViewer = null;
                RefreshContainer container = null;
                var loaded = new ManualResetEvent(false);
                RoutedEventHandler loadedHandler = (s, e) => loaded.Set();

                RunOnUIThread.Execute(() =>
                {
                    scrollViewer = CreateScrollViewer();
                    container = new RefreshContainer
                    {
                        Width = 300,
                        Height = 300,
                        HorizontalAlignment = HorizontalAlignment.Left,
                        VerticalAlignment = VerticalAlignment.Top,
                        PullDirection = direction,
                        Content = scrollViewer,
                    };
                    container.Loaded += loadedHandler;
                    Content = container;
                    Content.UpdateLayout();
                });
                Verify.IsTrue(loaded.WaitOne(c_timeout), "Waiting for RefreshContainer.Loaded, " + when);
                IdleSynchronizer.Wait();

                RefreshVisualizer visualizer = null;
                UIElement scrollContent = null;
                Compositor compositor = null;
                Deferral deferral = null;
                RunOnUIThread.Execute(() =>
                {
                    container.Loaded -= loadedHandler;
                    visualizer = container.Visualizer;
                    scrollContent = (UIElement)scrollViewer.Content;
                    compositor = ElementCompositionPreview.GetElementVisual(container).Compositor;
                    container.RefreshRequested += (s, e) => deferral = e.GetDeferral();
                    container.RequestRefresh();
                });
                WaitForAnimationBatch(compositor);
                var beforeResize = ReadAnimatedTranslations(visualizer, scrollContent);

                // Several steps in both directions, as when the user drags the edge of the window.
                double[] steps = { 340.0, 260.0, 220.0 };
                var visualizerSizes = new List<Size>();
                RunOnUIThread.Execute(() =>
                {
                    foreach (double step in steps)
                    {
                        if (vertical)
                        {
                            container.Width = step;
                        }
                        else
                        {
                            container.Height = step;
                        }
                        container.UpdateLayout();
                        visualizerSizes.Add(new Size(visualizer.ActualWidth, visualizer.ActualHeight));
                    }
                });
                WaitForAnimationBatch(compositor);
                var afterResize = ReadAnimatedTranslations(visualizer, scrollContent);

                // The positions depend on the size along the pull direction, so they have to follow it.
                const float grownSize = 120.0f;
                RunOnUIThread.Execute(() =>
                {
                    if (vertical)
                    {
                        visualizer.Height = grownSize;
                    }
                    else
                    {
                        visualizer.Width = grownSize;
                    }
                    container.UpdateLayout();
                });
                WaitForAnimationBatch(compositor);
                var afterGrowth = ReadAnimatedTranslations(visualizer, scrollContent);

                RefreshVisualizerState stateAfterResize = RefreshVisualizerState.Idle;
                RunOnUIThread.Execute(() =>
                {
                    stateAfterResize = visualizer.State;
                    deferral.Complete();
                });
                WaitForAnimationBatch(compositor);
                var afterComplete = ReadAnimatedTranslations(visualizer, scrollContent);

                float size = (float)(vertical ? visualizerSizes[0].Height : visualizerSizes[0].Width);
                for (int i = 0; i < steps.Length; i++)
                {
                    Verify.AreEqual(steps[i], vertical ? visualizerSizes[i].Width : visualizerSizes[i].Height, "The Visualizer follows the size of the container, " + when);
                }
                Verify.AreEqual(RefreshVisualizerState.Refreshing, stateAfterResize, "The refresh is still running after the resize, " + when);

                Vector3 visibleVisualizer = OnAxis(sign * size * (1.0f - executionRatio));
                Vector3 movedContent = OnAxis(-sign * size * executionRatio);
                VerifyAnimated(visibleVisualizer, beforeResize.Visualizer, "The refresh brings the Visualizer into view, " + when);
                VerifyAnimated(movedContent, beforeResize.Content, "The refresh makes room for the Visualizer, " + when);
                VerifyAnimated(visibleVisualizer, afterResize.Visualizer, "The Visualizer stays in view when the container is resized during the refresh, " + when);
                VerifyAnimated(movedContent, afterResize.Content, "The content stays out of the Visualizer's way when the container is resized during the refresh, " + when);
                VerifyAnimated(OnAxis(sign * grownSize * (1.0f - executionRatio)), afterGrowth.Visualizer, "The Visualizer stays in view when it grows during the refresh, " + when);
                VerifyAnimated(OnAxis(-sign * grownSize * executionRatio), afterGrowth.Content, "The content makes room for the larger Visualizer, " + when);
                VerifyAnimated(OnAxis(sign * grownSize), afterComplete.Visualizer, "The Visualizer is hidden after the refresh, " + when);
                VerifyAnimated(Vector3.Zero, afterComplete.Content, "The content is back in place after the refresh, " + when);
            }
        }

        [TestMethod]
        [TestProperty("Description", "While a refresh runs, the content moves back up as the scroll range runs out, so that its end can be scrolled into view.")]
        public void ScrollingDuringRefreshReachesTheEndOfTheContent()
        {
            var refresh = StartRefresh(RefreshPullDirection.TopToBottom);
            Border content = null;
            float shift = 0.0f;
            RunOnUIThread.Execute(() =>
            {
                content = (Border)refresh.ScrollContent;
                // The default adapter's execution ratio.
                shift = (float)refresh.Visualizer.ActualHeight * 0.8f;
            });

            Vector3 visualizerPosition = Vector3.Zero;
            float ScrollAndReadShift(double offset, double contentHeight)
            {
                RunOnUIThread.Execute(() =>
                {
                    content.Height = contentHeight;
                    refresh.ScrollViewer.UpdateLayout();
                    refresh.ScrollViewer.ChangeView(null, offset, null, true);
                });
                IdleSynchronizer.Wait();
                var translations = ReadAnimatedTranslations(refresh.Visualizer, content);
                visualizerPosition = translations.Visualizer;
                return translations.Content.Y;
            }

            // The viewport is 100 high, so the maximum offset is 900.
            float atTop = ScrollAndReadShift(0, 1000);
            var visualizerAtTop = visualizerPosition;
            float inTheMiddle = ScrollAndReadShift(500, 1000);
            float nearTheEnd = ScrollAndReadShift(870, 1000);
            float nearTheEndOfLargerContent = ScrollAndReadShift(870, 1020);
            float atTheEnd = ScrollAndReadShift(900, 1000);
            var visualizerAtTheEnd = visualizerPosition;
            float backAtTop = ScrollAndReadShift(0, 1000);

            // The scroll range is shorter than the shift.
            float shortContentAtTop = ScrollAndReadShift(0, 110);
            float shortContentHalfway = ScrollAndReadShift(5, 110);
            float shortContentAtTheEnd = ScrollAndReadShift(10, 110);

            RunOnUIThread.Execute(() => refresh.Deferral.Complete());
            WaitForAnimationBatch(refresh.Compositor);
            var afterComplete = ReadAnimatedTranslations(refresh.Visualizer, content);

            // Margins are part of the scroll range.
            RunOnUIThread.Execute(() => content.Margin = new Thickness(0, 20, 0, 20));
            StartRefresh(refresh);
            float contentWithMarginsAtTop = ScrollAndReadShift(0, 90);
            float contentWithMarginsAtTheEnd = ScrollAndReadShift(30, 90);
            RunOnUIThread.Execute(() => refresh.Deferral.Complete());

            void VerifyShift(float expected, float actual, string message) => VerifyAnimated(new Vector3(0.0f, expected, 0.0f), new Vector3(0.0f, actual, 0.0f), message);
            VerifyShift(shift, atTop, "At the top the content makes room for the visualizer.");
            VerifyShift(shift, inTheMiddle, "The content stays shifted while there is enough left to scroll.");
            VerifyShift(30.0f, nearTheEnd, "Near the end the content is shifted by what is left to scroll.");
            VerifyShift(50.0f, nearTheEndOfLargerContent, "The shift follows a content size change at the same offset.");
            VerifyShift(0.0f, atTheEnd, "At the end the content is not shifted.");
            VerifyShift(shift, backAtTop, "Back at the top the content makes room again.");
            VerifyShift(shift, shortContentAtTop, "Short content makes room at the top.");
            VerifyShift(shift / 2, shortContentHalfway, "Short content moves back gradually.");
            VerifyShift(0.0f, shortContentAtTheEnd, "At the end short content is not shifted.");
            VerifyShift(shift, contentWithMarginsAtTop, "Content with margins makes room at the top.");
            VerifyShift(0.0f, contentWithMarginsAtTheEnd, "At the end content with margins is not shifted.");
            VerifyAnimated(visualizerAtTop, visualizerAtTheEnd, "Scrolling does not move the visualizer.");
            VerifyAnimated(Vector3.Zero, afterComplete.Content, "After the refresh the content is back in place.");
        }

        [TestMethod]
        [TestProperty("Description", "A refresh that starts while the previous refresh is still animating out keeps the Visualizer in view.")]
        public void RefreshRequestedWhilePreviousRefreshAnimatesOutKeepsVisualizerVisible()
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
            IdleSynchronizer.Wait();

            RefreshVisualizer visualizer = null;
            UIElement scrollContent = null;
            Compositor compositor = null;
            Deferral deferral = null;
            RunOnUIThread.Execute(() =>
            {
                container.Loaded -= loadedHandler;
                visualizer = container.Visualizer;
                scrollContent = (UIElement)scrollViewer.Content;
                compositor = ElementCompositionPreview.GetElementVisual(container).Compositor;
                container.RefreshRequested += (s, e) => deferral = e.GetDeferral();
                container.RequestRefresh();
            });
            WaitForAnimationBatch(compositor);

            RunOnUIThread.Execute(() =>
            {
                deferral.Complete();
                container.RequestRefresh();
            });
            WaitForAnimationBatch(compositor);
            var duringSecondRefresh = ReadAnimatedTranslations(visualizer, scrollContent);

            RefreshVisualizerState stateDuringSecondRefresh = RefreshVisualizerState.Idle;
            RunOnUIThread.Execute(() =>
            {
                stateDuringSecondRefresh = visualizer.State;
                deferral.Complete();
            });
            WaitForAnimationBatch(compositor);
            var afterSecondRefresh = ReadAnimatedTranslations(visualizer, scrollContent);

            // The Visualizer is 100 high and the default adapter's execution ratio is 0.8.
            Verify.AreEqual(RefreshVisualizerState.Refreshing, stateDuringSecondRefresh, "The second refresh is running.");
            VerifyAnimated(new Vector3(0.0f, -20.0f, 0.0f), duringSecondRefresh.Visualizer, "The Visualizer is in view during the second refresh.");
            VerifyAnimated(new Vector3(0.0f, 80.0f, 0.0f), duringSecondRefresh.Content, "The content makes room for the Visualizer during the second refresh.");
            VerifyAnimated(new Vector3(0.0f, -100.0f, 0.0f), afterSecondRefresh.Visualizer, "The Visualizer is hidden after the second refresh.");
            VerifyAnimated(Vector3.Zero, afterSecondRefresh.Content, "The content is back in place after the second refresh.");
        }

        [TestMethod]
        [TestProperty("Description", "Content that is replaced during a refresh is not left shifted, with or without a resize before and after the replacement.")]
        public void ContentReplacedDuringRefreshIsNotLeftShifted()
        {
            foreach (var (resizeBefore, resizeAfter) in new[] { (false, false), (true, false), (false, true), (true, true) })
            {
                string when = Inv($"resize before: {resizeBefore}, resize after: {resizeAfter}");
                var refresh = StartRefresh(RefreshPullDirection.TopToBottom);
                UIElement oldContent = null;
                RunOnUIThread.Execute(() =>
                {
                    oldContent = (UIElement)refresh.ScrollViewer.Content;
                    if (resizeBefore)
                    {
                        refresh.ResizeContainer(260.0);
                    }
                    refresh.ScrollViewer.Content = new Border { Height = 1000 };
                    refresh.Container.UpdateLayout();
                    if (resizeAfter)
                    {
                        refresh.ResizeContainer(220.0);
                    }
                    refresh.Deferral.Complete();
                });
                WaitForAnimationBatch(refresh.Compositor);

                RunOnUIThread.Execute(() =>
                {
                    refresh.ScrollViewer.Content = oldContent;
                    refresh.Container.UpdateLayout();
                });
                var reused = ReadAnimatedTranslations(refresh.Visualizer, oldContent);
                VerifyAnimated(Vector3.Zero, reused.Content, "The replaced content is in place when it is used again, " + when);
                VerifyAnimated(new Vector3(0.0f, -100.0f, 0.0f), reused.Visualizer, "The Visualizer is hidden after the refresh, " + when);
            }
        }

        [TestMethod]
        [TestProperty("Description", "When the container's content is replaced during a refresh by content without a ScrollViewer and the container is resized, the Visualizer is hidden after the refresh and the old content is not left shifted.")]
        public void ContentWithoutScrollViewerDuringRefreshDoesNotLeaveVisualizerVisible()
        {
            foreach (bool resizeBefore in new[] { false, true })
            {
                string when = Inv($"resize before: {resizeBefore}");
                var refresh = StartRefresh(RefreshPullDirection.TopToBottom);
                UIElement oldContent = null;
                RunOnUIThread.Execute(() =>
                {
                    oldContent = (UIElement)refresh.ScrollViewer.Content;
                    if (resizeBefore)
                    {
                        refresh.ResizeContainer(260.0);
                    }
                    refresh.Container.Content = new Border();
                    refresh.Container.UpdateLayout();
                    refresh.ResizeContainer(220.0);
                    refresh.Deferral.Complete();
                });
                WaitForAnimationBatch(refresh.Compositor);

                var after = ReadAnimatedTranslations(refresh.Visualizer, oldContent);
                VerifyAnimated(new Vector3(0.0f, -100.0f, 0.0f), after.Visualizer, "The Visualizer is hidden after the refresh, " + when);
                VerifyAnimated(Vector3.Zero, after.Content, "The old content is back in place, " + when);
            }
        }

        [TestMethod]
        [TestProperty("Description", "The refresh icon keeps its place inside the visible part of the Visualizer when the Visualizer changes its size along the pull direction during a refresh.")]
        public void RefreshIconFollowsVisualizerSizeDuringRefresh()
        {
            foreach (var direction in c_allPullDirections)
            {
                string when = Inv($"pull direction {direction}");
                bool far = direction == RefreshPullDirection.BottomToTop || direction == RefreshPullDirection.RightToLeft;
                bool vertical = direction == RefreshPullDirection.TopToBottom || direction == RefreshPullDirection.BottomToTop;
                float sign = far ? -1.0f : 1.0f;
                var refresh = StartRefresh(direction);

                var iconOffsets = new List<Vector3>();
                RunOnUIThread.Execute(() =>
                {
                    foreach (double size in new[] { 280.0, 90.0 })
                    {
                        if (vertical)
                        {
                            refresh.Visualizer.Height = size;
                        }
                        else
                        {
                            refresh.Visualizer.Width = size;
                        }
                        refresh.Container.UpdateLayout();
                        ElementCompositionPreview.GetElementVisual(refresh.Visualizer.Content).Properties.TryGetVector3("Translation", out Vector3 offset);
                        iconOffsets.Add(offset);
                    }
                    refresh.Deferral.Complete();
                });

                // One fifth of the Visualizer is outside of the container (the execution ratio is 0.8), so the middle of the
                // visible part is a tenth of its size away from the middle of the Visualizer.
                VerifyAnimated(vertical ? new Vector3(0.0f, sign * 28.0f, 0.0f) : new Vector3(sign * 28.0f, 0.0f, 0.0f), iconOffsets[0], "The icon is in the middle of the visible part of the larger Visualizer, " + when);
                VerifyAnimated(vertical ? new Vector3(0.0f, sign * 9.0f, 0.0f) : new Vector3(sign * 9.0f, 0.0f, 0.0f), iconOffsets[1], "The icon is in the middle of the visible part of the smaller Visualizer, " + when);
            }
        }

        [TestMethod]
        [TestProperty("Description", "Changing the pull direction during a refresh keeps the Visualizer in view on the new axis and does not leave an offset on the old one.")]
        public void PullDirectionChangedDuringRefreshKeepsVisualizerVisible()
        {
            // In a container of 100x100 the change does not resize the Visualizer, and the container replaces its adapter directly.
            foreach (double size in new[] { 260.0, 100.0 })
            {
                string when = Inv($"container size {size}");
                var refresh = StartRefresh(RefreshPullDirection.TopToBottom);
                RunOnUIThread.Execute(() =>
                {
                    refresh.Container.Height = size;
                    refresh.ResizeContainer(size);
                });
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    refresh.Container.PullDirection = RefreshPullDirection.LeftToRight;
                    refresh.Container.UpdateLayout();
                });
                IdleSynchronizer.Wait();
                var afterChange = ReadAnimatedTranslations(refresh.Visualizer, refresh.ScrollContent);
                RunOnUIThread.Execute(() => refresh.Deferral.Complete());
                WaitForAnimationBatch(refresh.Compositor);
                var afterComplete = ReadAnimatedTranslations(refresh.Visualizer, refresh.ScrollContent);

                VerifyAnimated(new Vector3(-20.0f, 0.0f, 0.0f), afterChange.Visualizer, "The Visualizer stays in view on the new axis, " + when);
                VerifyAnimated(new Vector3(80.0f, 0.0f, 0.0f), afterChange.Content, "The content makes room for the Visualizer on the new axis, " + when);
                VerifyAnimated(new Vector3(-100.0f, 0.0f, 0.0f), afterComplete.Visualizer, "The Visualizer is hidden after the refresh, " + when);
                VerifyAnimated(Vector3.Zero, afterComplete.Content, "The content is back in place after the refresh, " + when);
            }
        }

        [TestMethod]
        [TestProperty("Description", "Content that moved to a second, refreshing container stays where that container holds it when the first container, which has other content now, completes its refresh.")]
        public void ContentMovedToRefreshingContainerStaysWhenFirstRefreshCompletes()
        {
            VerifyMovedContentStays(
                (first, second) => MoveContent(first, second, new Border { Height = 1000 }),
                first => first.Deferral.Complete(),
                first => { });
        }

        [TestMethod]
        [TestProperty("Description", "Content that moved to a second, refreshing container stays where that container holds it when the first container, which has no content now, completes its refresh.")]
        public void ContentMovedToRefreshingContainerStaysWhenEmptyFirstContainerCompletes()
        {
            VerifyMovedContentStays(
                (first, second) => MoveContent(first, second, null),
                first => first.Deferral.Complete(),
                first => { });
        }

        [TestMethod]
        [TestProperty("Description", "Content that moved to a second, refreshing container stays where that container holds it when the first container is resized during its refresh.")]
        public void ContentMovedToRefreshingContainerStaysWhenFirstContainerIsResized()
        {
            VerifyMovedContentStays(
                (first, second) => MoveContent(first, second, new Border { Height = 1000 }),
                first => first.ResizeContainer(260.0),
                first => first.Deferral.Complete());
        }

        [TestMethod]
        [TestProperty("Description", "Content that moves to a second, refreshing container while the first container's refresh animates out stays where the second container holds it.")]
        public void ContentMovedToRefreshingContainerStaysWhenFirstRefreshAnimatesOut()
        {
            VerifyMovedContentStays(
                (first, second) =>
                {
                    first.Deferral.Complete();
                    MoveContent(first, second, new Border { Height = 1000 });
                },
                first => { },
                first => { });
        }

        // Refreshes a first container, moves its content to a second one and refreshes that too. Then the first container acts.
        private void VerifyMovedContentStays(Action<RunningRefresh, RunningRefresh> move, Action<RunningRefresh> act, Action<RunningRefresh> finish)
        {
            // The second pull direction is on the other axis than the first container's.
            foreach (var secondDirection in new[] { RefreshPullDirection.TopToBottom, RefreshPullDirection.LeftToRight })
            {
                string when = Inv($"second pull direction {secondDirection}");
                var refreshes = LoadContainers(RefreshPullDirection.TopToBottom, secondDirection);
                var first = refreshes[0];
                var second = refreshes[1];
                StartRefresh(first);
                RunOnUIThread.Execute(() =>
                {
                    move(first, second);
                    second.Container.RequestRefresh();
                });
                WaitForAnimationBatch(first.Compositor);

                RunOnUIThread.Execute(() => act(first));
                WaitForAnimationBatch(first.Compositor);
                var held = ReadAnimatedTranslations(second.Visualizer, first.ScrollContent);

                RunOnUIThread.Execute(() =>
                {
                    finish(first);
                    second.Deferral.Complete();
                });
                WaitForAnimationBatch(first.Compositor);
                var atEnd = ReadAnimatedTranslations(second.Visualizer, first.ScrollContent);
                var firstAtEnd = ReadAnimatedTranslations(first.Visualizer, first.ScrollContent);

                bool vertical = secondDirection == RefreshPullDirection.TopToBottom;
                VerifyAnimated(vertical ? new Vector3(0.0f, 80.0f, 0.0f) : new Vector3(80.0f, 0.0f, 0.0f), held.Content, "The content stays where the second container's refresh holds it, " + when);
                VerifyAnimated(vertical ? new Vector3(0.0f, -20.0f, 0.0f) : new Vector3(-20.0f, 0.0f, 0.0f), held.Visualizer, "The second container's Visualizer is in view, " + when);
                VerifyAnimated(Vector3.Zero, atEnd.Content, "The content is back in place after both refreshes, " + when);
                VerifyAnimated(new Vector3(0.0f, -100.0f, 0.0f), firstAtEnd.Visualizer, "The first container's Visualizer is hidden after its refresh, " + when);
            }
        }

        [TestMethod]
        [TestProperty("Description", "Content that moves to a second container during a refresh is put back in place by the first container as long as the second one has not animated it.")]
        public void ContentMovedToIdleContainerIsPutBackInPlace()
        {
            foreach (bool resize in new[] { false, true })
            {
                string when = Inv($"first container resized: {resize}");
                var refreshes = LoadContainers(RefreshPullDirection.TopToBottom, RefreshPullDirection.TopToBottom);
                var first = refreshes[0];
                var second = refreshes[1];
                StartRefresh(first);
                RunOnUIThread.Execute(() =>
                {
                    MoveContent(first, second, new Border { Height = 1000 });
                    if (resize)
                    {
                        first.ResizeContainer(260.0);
                    }
                    else
                    {
                        first.Deferral.Complete();
                    }
                });
                WaitForAnimationBatch(first.Compositor);
                var moved = ReadAnimatedTranslations(second.Visualizer, first.ScrollContent);

                StartRefresh(second);
                var refreshing = ReadAnimatedTranslations(second.Visualizer, first.ScrollContent);
                RunOnUIThread.Execute(() =>
                {
                    second.Deferral.Complete();
                    if (resize)
                    {
                        first.Deferral.Complete();
                    }
                });

                VerifyAnimated(Vector3.Zero, moved.Content, "The moved content is back in place, " + when);
                VerifyAnimated(new Vector3(0.0f, 80.0f, 0.0f), refreshing.Content, "The moved content makes room when the second container refreshes, " + when);
            }
        }

        // Moves the ScrollViewer content of one container to the other. Must be called on the UI thread.
        private static void MoveContent(RunningRefresh from, RunningRefresh to, UIElement replacement)
        {
            from.ScrollViewer.Content = replacement;
            from.Container.UpdateLayout();
            to.ScrollViewer.Content = from.ScrollContent;
            to.Container.UpdateLayout();
        }

        private sealed class RunningRefresh
        {
            public RefreshContainer Container;
            public ScrollViewer ScrollViewer;
            public UIElement ScrollContent;
            public RefreshVisualizer Visualizer;
            public Compositor Compositor;
            public Deferral Deferral;

            // Changes the width, which resizes the Visualizer of a vertical pull. Must be called on the UI thread.
            public void ResizeContainer(double width)
            {
                Container.Width = width;
                Container.UpdateLayout();
            }
        }

        // Loads a RefreshContainer with ScrollViewer content and returns when its refresh runs and is fully in view.
        private RunningRefresh StartRefresh(RefreshPullDirection direction)
        {
            var refresh = LoadContainers(direction)[0];
            StartRefresh(refresh);
            return refresh;
        }

        private static void StartRefresh(RunningRefresh refresh)
        {
            RunOnUIThread.Execute(() => refresh.Container.RequestRefresh());
            WaitForAnimationBatch(refresh.Compositor);
        }

        // Loads one RefreshContainer with ScrollViewer content for each of the pull directions, side by side.
        private List<RunningRefresh> LoadContainers(params RefreshPullDirection[] directions)
        {
            var refreshes = new List<RunningRefresh>();
            var loaded = new ManualResetEvent(false);
            RoutedEventHandler loadedHandler = (s, e) => loaded.Set();
            StackPanel host = null;
            RunOnUIThread.Execute(() =>
            {
                host = new StackPanel { Orientation = Orientation.Horizontal };
                foreach (var direction in directions)
                {
                    var scrollViewer = CreateScrollViewer();
                    var container = new RefreshContainer
                    {
                        Width = 300,
                        Height = 300,
                        HorizontalAlignment = HorizontalAlignment.Left,
                        VerticalAlignment = VerticalAlignment.Top,
                        PullDirection = direction,
                        Content = scrollViewer,
                    };
                    refreshes.Add(new RunningRefresh { Container = container, ScrollViewer = scrollViewer, ScrollContent = (UIElement)scrollViewer.Content });
                    host.Children.Add(container);
                }
                host.Loaded += loadedHandler;
                Content = host;
                Content.UpdateLayout();
            });
            Verify.IsTrue(loaded.WaitOne(c_timeout), "Waiting for the RefreshContainers to load.");
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                host.Loaded -= loadedHandler;
                foreach (var refresh in refreshes)
                {
                    refresh.Visualizer = refresh.Container.Visualizer;
                    refresh.Compositor = ElementCompositionPreview.GetElementVisual(refresh.Container).Compositor;
                    refresh.Container.RefreshRequested += (s, e) => refresh.Deferral = e.GetDeferral();
                }
            });
            return refreshes;
        }

        private static ScrollViewer CreateScrollViewer()
        {
            return new ScrollViewer { Width = 200, Height = 100, Content = new Border { Height = 1000 } };
        }

        [TestMethod]
        [TestProperty("Description", "An adapter that is destroyed while the provider it created lives on stops handling the provider's refresh notifications: they no longer reach its animation handler.")]
        public void DestroyedAdapterNoLongerForwardsItsProviderRefreshes()
        {
            ScrollViewer scrollViewer = null;
            RunOnUIThread.Execute(() =>
            {
                scrollViewer = CreateScrollViewer();
                Content = scrollViewer;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            var calls = new AnimationCallCounts();
            var exceptions = new List<string>();
            WeakReference handlerReference = AdaptWithCountingHandler(scrollViewer, calls, exceptions, out IRefreshInfoProvider provider);
            int requestedWhileAlive = calls.Requested;
            int completedWhileAlive = calls.Completed;

            // The animation handler is only referenced by the adapter: once it is collected, the adapter was destroyed.
            bool destroyed = false;
            for (int attempt = 0; attempt < 20 && !destroyed; attempt++)
            {
                GC.Collect();
                GC.WaitForPendingFinalizers();
                GC.Collect();
                IdleSynchronizer.Wait();
                destroyed = !handlerReference.IsAlive;
            }

            if (provider != null)
            {
                RunOnUIThreadCatching(() =>
                {
                    provider.OnRefreshStarted();
                    provider.OnRefreshCompleted();
                }, exceptions);
            }

            VerifyNoExceptions(exceptions, "Adapting, refreshing and refreshing after the adapter was destroyed do not throw.");
            Verify.IsNotNull(provider, "Adapting the ScrollViewer returned a provider.");
            Verify.AreEqual(1, requestedWhileAlive, "While the adapter lives, the provider's refresh start reaches its animation handler.");
            Verify.AreEqual(1, completedWhileAlive, "While the adapter lives, the provider's refresh completion reaches its animation handler.");
            Verify.IsTrue(destroyed, "The released adapter was destroyed (its animation handler was collected).");
            Verify.AreEqual(1, calls.Requested, "After the adapter was destroyed, the provider's refresh start no longer reaches the animation handler.");
            Verify.AreEqual(1, calls.Completed, "After the adapter was destroyed, the provider's refresh completion no longer reaches the animation handler.");
            GC.KeepAlive(provider);
        }

        // Not inlined, so that no local of the test method keeps the adapter or its animation handler alive.
        [global::System.Runtime.CompilerServices.MethodImpl(global::System.Runtime.CompilerServices.MethodImplOptions.NoInlining)]
        private static WeakReference AdaptWithCountingHandler(ScrollViewer scrollViewer, AnimationCallCounts calls, List<string> exceptions, out IRefreshInfoProvider provider)
        {
            WeakReference reference = null;
            IRefreshInfoProvider adapted = null;
            RunOnUIThreadCatching(() =>
            {
                var handler = new CountingAnimationHandler(calls);
                reference = new WeakReference(handler);
                var adapter = new ScrollViewerIRefreshInfoProviderAdapter(RefreshPullDirection.TopToBottom, handler);
                adapted = adapter.Adapt(scrollViewer, c_visualizerSize);
                adapter.SetAnimations(new Border());
                adapted.OnRefreshStarted();
                adapted.OnRefreshCompleted();
            }, exceptions);
            provider = adapted;
            return reference;
        }

        [TestMethod]
        [TestProperty("Description", "An adapter that waits for its ScrollViewer to load reports an invalid argument when the ScrollViewer loads with content that is no longer a UIElement, or with content that its template does not place in the tree.")]
        public void ScrollViewerLoadingWithUnusableContentReportsAnError()
        {
            ScrollViewer textContent = null;
            ScrollViewer noPresenter = null;
            StackPanel host = null;
            var adapters = new List<ScrollViewerIRefreshInfoProviderAdapter>();
            var providers = new List<IRefreshInfoProvider>();
            var exceptions = new List<string>();
            var textContentLoaded = new ManualResetEvent(false);
            var noPresenterLoaded = new ManualResetEvent(false);
            RoutedEventHandler textContentLoadedHandler = (s, e) => textContentLoaded.Set();
            RoutedEventHandler noPresenterLoadedHandler = (s, e) => noPresenterLoaded.Set();

            RunOnUIThreadCatching(() =>
            {
                host = new StackPanel();
                Content = host;
                Content.UpdateLayout();

                // Neither ScrollViewer is loaded yet: both adapters wait for the Loaded event. The test's own Loaded
                // handlers are added first, so that they run before the adapters' handlers fail.
                textContent = CreateScrollViewer();
                noPresenter = CreateScrollViewer();
                noPresenter.Template = (ControlTemplate)Microsoft.UI.Xaml.Markup.XamlReader.Load(
                    "<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' TargetType='ScrollViewer'><Border /></ControlTemplate>");
                textContent.Loaded += textContentLoadedHandler;
                noPresenter.Loaded += noPresenterLoadedHandler;
                foreach (var scrollViewer in new[] { textContent, noPresenter })
                {
                    var adapter = new ScrollViewerIRefreshInfoProviderAdapter(RefreshPullDirection.TopToBottom, new RecordingAnimationHandler());
                    adapters.Add(adapter);
                    providers.Add(adapter.Adapt(scrollViewer, c_visualizerSize));
                }

                // Before loading, the content is replaced by something that is not a UIElement.
                textContent.Content = "Not an element";
            }, exceptions);
            VerifyNoExceptions(exceptions, "Adapting the unloaded ScrollViewers does not throw.");
            Verify.AreEqual(2, providers.Count(p => p != null), "Adapting an unloaded ScrollViewer returns a provider.");

            List<string> textContentErrors = LoadAndCollectErrors(host, textContent, textContentLoaded);
            List<string> noPresenterErrors = LoadAndCollectErrors(host, noPresenter, noPresenterLoaded);
            RunOnUIThread.Execute(() =>
            {
                textContent.Loaded -= textContentLoadedHandler;
                noPresenter.Loaded -= noPresenterLoadedHandler;
            });
            GC.KeepAlive(adapters);

            Verify.AreEqual(1, textContentErrors.Count, "Loading the ScrollViewer whose content is a string reports one error: " + string.Join(" | ", textContentErrors));
            Verify.IsTrue(textContentErrors.All(e => e.Contains("content property must be a UIElement")), "The error says that the content must be a UIElement: " + string.Join(" | ", textContentErrors));
            Verify.AreEqual(1, noPresenterErrors.Count, "Loading the ScrollViewer whose template has no presenter reports one error: " + string.Join(" | ", noPresenterErrors));
            Verify.IsTrue(noPresenterErrors.All(e => e.Contains("Adaptee cannot be null")), "The error says that the adaptee (the content's parent) is missing: " + string.Join(" | ", noPresenterErrors));
        }

        // Adds the ScrollViewer to the host and returns the errors reported while it loads.
        private static List<string> LoadAndCollectErrors(Panel host, ScrollViewer scrollViewer, ManualResetEvent loaded)
        {
            using (var unhandledErrors = new UnhandledErrorRecorder())
            {
                RunOnUIThread.Execute(() => host.Children.Add(scrollViewer));
                Verify.IsTrue(loaded.WaitOne(c_timeout), "Waiting for the ScrollViewer's Loaded event.");
                IdleSynchronizer.Wait();
                return unhandledErrors.TakeErrors();
            }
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
            RunOnUIThreadCatching(() =>
            {
                var handler = new RecordingAnimationHandler();
                var adapter = new ScrollViewerIRefreshInfoProviderAdapter(RefreshPullDirection.TopToBottom, handler);
                result.Provider = adapter.AdaptFromTree(root, c_visualizerSize);
                adapter.SetAnimations(new Border());
                result.AnimatedContent = handler.LastInfoProvider;
            }, result.Exceptions);
            return result;
        }

        // An exception that escapes a UI-thread callback ends the test host: product calls that may throw run through
        // this helper, which records the exception for the test thread to verify.
        private static void RunOnUIThreadCatching(Action action, List<string> exceptions)
        {
            RunOnUIThread.Execute(() =>
            {
                try
                {
                    action();
                }
                catch (Exception e)
                {
                    exceptions.Add(e.GetType().Name + ": " + e.Message);
                }
            });
        }

        private static void VerifyNoExceptions(List<string> exceptions, string message)
        {
            Verify.AreEqual(0, exceptions.Count, message + (exceptions.Count == 0 ? "" : " Exceptions: " + string.Join(" | ", exceptions)));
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
            public List<string> Exceptions = new List<string>();
        }

        // Errors that product code raises from XAML or composition callbacks (Loaded, animation batch completion) are
        // reported through Application.UnhandledException; they are recorded and marked handled so that the test can
        // fail on them instead of the test host terminating.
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

            public List<string> TakeErrors()
            {
                lock (errors)
                {
                    var taken = new List<string>(errors);
                    errors.Clear();
                    return taken;
                }
            }

            public void Dispose()
            {
                RunOnUIThread.Execute(() => Application.Current.UnhandledException -= handler);
            }
        }

        private sealed class TranslationResult
        {
            public RefreshPullDirection Direction;
            public bool ProviderCreated;
            public List<string> Exceptions = new List<string>();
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

        private sealed class AnimationCallCounts
        {
            public int Requested;
            public int Completed;
        }

        // Counts the refresh animations into counts that outlive the handler, so that the test does not keep it alive.
        private sealed partial class CountingAnimationHandler : IAdapterAnimationHandler
        {
            private readonly AnimationCallCounts calls;

            public CountingAnimationHandler(AnimationCallCounts calls)
            {
                this.calls = calls;
            }

            public void InteractionTrackerAnimation(UIElement refreshVisualizer, UIElement infoProvider, InteractionTracker interactionTracker)
            {
            }

            public void RefreshRequestedAnimation(UIElement refreshVisualizer, UIElement infoProvider, double executionRatio)
            {
                calls.Requested++;
            }

            public void RefreshCompletedAnimation(UIElement refreshVisualizer, UIElement infoProvider)
            {
                calls.Completed++;
            }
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
