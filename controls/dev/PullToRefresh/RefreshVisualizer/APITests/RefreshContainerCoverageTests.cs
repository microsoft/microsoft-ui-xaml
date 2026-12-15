// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections.Generic;
using System.Globalization;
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
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using Windows.Foundation;
using Common;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
#if CSWINRT3_0
    using RefreshContainerRefreshRequestedHandler = global::System.EventHandler<RefreshContainer, RefreshRequestedEventArgs>;
    using RefreshVisualizerRefreshStateChangedHandler = global::System.EventHandler<RefreshVisualizer, RefreshStateChangedEventArgs>;
    using RefreshVisualizerRefreshRequestedHandler = global::System.EventHandler<RefreshVisualizer, RefreshRequestedEventArgs>;
    using IRefreshInfoProviderObjectHandler = global::System.EventHandler<IRefreshInfoProvider, object>;
    using IRefreshInfoProviderRefreshInteractionRatioChangedHandler = global::System.EventHandler<IRefreshInfoProvider, RefreshInteractionRatioChangedEventArgs>;
#else
    using RefreshContainerRefreshRequestedHandler = global::Windows.Foundation.TypedEventHandler<RefreshContainer, RefreshRequestedEventArgs>;
    using RefreshVisualizerRefreshStateChangedHandler = global::Windows.Foundation.TypedEventHandler<RefreshVisualizer, RefreshStateChangedEventArgs>;
    using RefreshVisualizerRefreshRequestedHandler = global::Windows.Foundation.TypedEventHandler<RefreshVisualizer, RefreshRequestedEventArgs>;
    using IRefreshInfoProviderObjectHandler = global::Windows.Foundation.TypedEventHandler<IRefreshInfoProvider, object>;
    using IRefreshInfoProviderRefreshInteractionRatioChangedHandler = global::Windows.Foundation.TypedEventHandler<IRefreshInfoProvider, RefreshInteractionRatioChangedEventArgs>;
#endif

    // Covers RefreshContainer (refresh requests, deferrals, pull direction, info provider adapter and
    // tree search), the native IRefreshInfoProvider that ScrollViewerIRefreshInfoProviderAdapter creates
    // (driven through the InteractionTracker that the adapter hands to its IAdapterAnimationHandler), and
    // the PullToRefresh event args. Observations are captured on the UI thread and verified on the test
    // thread so that a failed check does not escape a UI-thread callback.
    [TestClass]
    public partial class RefreshContainerCoverageTests : ApiTestBase
    {
        private static readonly TimeSpan c_timeout = TimeSpan.FromMilliseconds(5000);

        // Values the product defines: RefreshContainer.cpp DEFAULT_PULL_DIMENSION_SIZE, RefreshInfoProviderImpl.h
        // DEFAULT_EXECUTION_RATIO and the composition property name published by RefreshInfoProviderImpl.
        private const double c_defaultPullDimension = 100.0;
        internal const double c_nativeExecutionRatio = 0.8;
        internal const string c_interactionRatioProperty = "InteractionRatio";

        private const float c_halfPi = (float)(Math.PI / 2.0);
        private const float c_angleTolerance = 0.0001f;
        private const double c_ratioTolerance = 0.000001;

        // Visualizer size passed to the adapter in the standalone provider tests: deliberately not square so that
        // width and height cannot be confused.
        private const float c_providerWidth = 200.0f;
        private const float c_providerHeight = 100.0f;

        [TestMethod]
        [TestProperty("Description", "RequestRefresh on a container without a template or Visualizer is a no-op; the adapter property is readable and settable before the template is applied.")]
        public void RequestRefreshWithoutVisualizerDoesNothing()
        {
            int refreshRequestedCount = -1;
            bool visualizerWasNull = false;
            bool visualizerStillNull = false;
            object defaultAdapter = null;
            bool getterReturnsSetAdapter = false;
            int adaptFromTreeCalls = -1;
            int setAnimationsCalls = -1;

            RunOnUIThread.Execute(() =>
            {
                var container = new RefreshContainer();
                int count = 0;
                RefreshContainerRefreshRequestedHandler handler = (s, e) => count++;
                container.RefreshRequested += handler;

                visualizerWasNull = container.Visualizer == null;
                container.RequestRefresh();
                container.RequestRefresh();
                visualizerStillNull = container.Visualizer == null;
                refreshRequestedCount = count;

                defaultAdapter = ((IRefreshContainerPrivate)container).RefreshInfoProviderAdapter;

                var recordingAdapter = new RecordingAdapter(null);
                ((IRefreshContainerPrivate)container).RefreshInfoProviderAdapter = recordingAdapter;
                getterReturnsSetAdapter = ReferenceEquals(recordingAdapter, ((IRefreshContainerPrivate)container).RefreshInfoProviderAdapter);
                adaptFromTreeCalls = recordingAdapter.AdaptFromTreeCalls;
                setAnimationsCalls = recordingAdapter.SetAnimationsCalls;

                container.RefreshRequested -= handler;
            });

            Verify.IsTrue(visualizerWasNull, "A RefreshContainer that has not applied its template has no Visualizer.");
            Verify.IsTrue(visualizerStillNull, "RequestRefresh must not create a Visualizer.");
            Verify.AreEqual(0, refreshRequestedCount, "RequestRefresh without a Visualizer must not raise RefreshRequested.");
            Verify.IsNotNull(defaultAdapter, "A new RefreshContainer has a default RefreshInfoProviderAdapter.");
            Verify.IsTrue(defaultAdapter is ScrollViewerIRefreshInfoProviderAdapter, "The default adapter is a ScrollViewerIRefreshInfoProviderAdapter, actual: " + defaultAdapter.GetType().FullName);
            Verify.IsTrue(getterReturnsSetAdapter, "The RefreshInfoProviderAdapter getter returns the adapter that was set.");
            Verify.AreEqual(0, adaptFromTreeCalls, "Without an applied template there is no tree to adapt, so AdaptFromTree must not be called.");
            Verify.AreEqual(0, setAnimationsCalls, "SetAnimations must not be called when nothing was adapted.");
        }

        [TestMethod]
        [TestProperty("Description", "RequestRefresh moves the Visualizer to Refreshing, raises RefreshRequested once and returns to Idle only when the handler's deferral completes on the UI thread.")]
        public void RequestRefreshRaisesRefreshRequestedAndWaitsForDeferral()
        {
            var container = LoadContainer(200, 300, () => new TextBlock { Text = "Content" });

            var stateChanges = new List<(RefreshVisualizerState Old, RefreshVisualizerState New)>();
            int refreshRequestedCount = 0;
            object lastSender = null;
            bool argsWereNull = true;
            Deferral deferral = null;
            RefreshVisualizerState initialState = RefreshVisualizerState.Pending;
            RefreshVisualizerState stateAfterRequest = RefreshVisualizerState.Idle;
            int changesAfterRequest = -1;

            RefreshVisualizerRefreshStateChangedHandler stateHandler = (s, e) => stateChanges.Add((e.OldState, e.NewState));
            RefreshContainerRefreshRequestedHandler requestedHandler = (s, e) =>
            {
                refreshRequestedCount++;
                lastSender = s;
                argsWereNull = e == null;
                deferral = e.GetDeferral();
            };

            RunOnUIThread.Execute(() =>
            {
                initialState = container.Visualizer.State;
                container.Visualizer.RefreshStateChanged += stateHandler;
                container.RefreshRequested += requestedHandler;

                container.RequestRefresh();

                stateAfterRequest = container.Visualizer.State;
                changesAfterRequest = stateChanges.Count;
            });

            Verify.AreEqual(RefreshVisualizerState.Idle, initialState, "The Visualizer starts in the Idle state.");
            Verify.AreEqual(1, refreshRequestedCount, "RequestRefresh raises RefreshRequested exactly once.");
            Verify.IsTrue(ReferenceEquals(container, lastSender), "RefreshRequested is raised by the RefreshContainer.");
            Verify.IsFalse(argsWereNull, "RefreshRequested provides event args.");
            Verify.AreEqual(RefreshVisualizerState.Refreshing, stateAfterRequest, "The Visualizer is Refreshing while the deferral is pending.");
            Verify.AreEqual(1, changesAfterRequest, "Only the Idle -> Refreshing transition happened so far.");
            VerifyStateChange(stateChanges[0], RefreshVisualizerState.Idle, RefreshVisualizerState.Refreshing, "first transition");
            Verify.IsNotNull(deferral, "The RefreshRequested handler obtained a deferral.");

            IdleSynchronizer.Wait();

            RefreshVisualizerState stateWhilePending = RefreshVisualizerState.Idle;
            int changesWhilePending = -1;
            RefreshVisualizerState stateAfterComplete = RefreshVisualizerState.Refreshing;
            int changesAfterComplete = -1;
            int refreshRequestedAfterComplete = -1;

            RunOnUIThread.Execute(() =>
            {
                stateWhilePending = container.Visualizer.State;
                changesWhilePending = stateChanges.Count;

                deferral?.Complete();

                stateAfterComplete = container.Visualizer.State;
                changesAfterComplete = stateChanges.Count;
                refreshRequestedAfterComplete = refreshRequestedCount;

                container.Visualizer.RefreshStateChanged -= stateHandler;
                container.RefreshRequested -= requestedHandler;
            });

            Verify.AreEqual(RefreshVisualizerState.Refreshing, stateWhilePending, "The refresh must not complete on its own while the deferral is pending.");
            Verify.AreEqual(1, changesWhilePending, "No state change happens while the deferral is pending.");
            Verify.AreEqual(RefreshVisualizerState.Idle, stateAfterComplete, "Completing the deferral returns the Visualizer to Idle.");
            Verify.AreEqual(2, changesAfterComplete, "Completing the deferral produces exactly one more state change.");
            VerifyStateChange(stateChanges[1], RefreshVisualizerState.Refreshing, RefreshVisualizerState.Idle, "second transition");
            Verify.AreEqual(1, refreshRequestedAfterComplete, "Completing the deferral does not raise RefreshRequested again.");
        }

        [TestMethod]
        [TestProperty("Description", "Without an outstanding deferral a refresh completes before RequestRefresh returns, and refreshes can be repeated.")]
        public void RequestRefreshWithoutDeferralCompletesImmediatelyAndRepeats()
        {
            var container = LoadContainer(200, 300, () => new TextBlock { Text = "Content" });

            var stateChanges = new List<(RefreshVisualizerState Old, RefreshVisualizerState New)>();
            var statesAfterRequest = new List<RefreshVisualizerState>();
            var changeCountsAfterRequest = new List<int>();
            int plainHandlerCount = 0;
            int deferringHandlerCount = 0;

            RefreshVisualizerRefreshStateChangedHandler stateHandler = (s, e) => stateChanges.Add((e.OldState, e.NewState));
            RefreshContainerRefreshRequestedHandler plainHandler = (s, e) => plainHandlerCount++;
            RefreshContainerRefreshRequestedHandler deferringHandler = (s, e) =>
            {
                deferringHandlerCount++;
                // A deferral that is taken and completed synchronously must not delay the completion.
                e.GetDeferral().Complete();
            };

            RunOnUIThread.Execute(() =>
            {
                container.Visualizer.RefreshStateChanged += stateHandler;

                // 1) No RefreshRequested subscriber.
                container.RequestRefresh();
                statesAfterRequest.Add(container.Visualizer.State);
                changeCountsAfterRequest.Add(stateChanges.Count);

                // 2) A subscriber that does not take a deferral.
                container.RefreshRequested += plainHandler;
                container.RequestRefresh();
                statesAfterRequest.Add(container.Visualizer.State);
                changeCountsAfterRequest.Add(stateChanges.Count);

                // 3) Same again, plus a subscriber that completes its deferral synchronously.
                container.RefreshRequested += deferringHandler;
                container.RequestRefresh();
                statesAfterRequest.Add(container.Visualizer.State);
                changeCountsAfterRequest.Add(stateChanges.Count);

                container.RefreshRequested -= plainHandler;
                container.RefreshRequested -= deferringHandler;
                container.Visualizer.RefreshStateChanged -= stateHandler;
            });

            for (int i = 0; i < 3; i++)
            {
                Verify.AreEqual(RefreshVisualizerState.Idle, statesAfterRequest[i], Inv($"Refresh {i + 1} completed before RequestRefresh returned."));
                Verify.AreEqual(2 * (i + 1), changeCountsAfterRequest[i], Inv($"Refresh {i + 1} produced exactly two state changes."));
                VerifyStateChange(stateChanges[2 * i], RefreshVisualizerState.Idle, RefreshVisualizerState.Refreshing, Inv($"refresh {i + 1} start"));
                VerifyStateChange(stateChanges[2 * i + 1], RefreshVisualizerState.Refreshing, RefreshVisualizerState.Idle, Inv($"refresh {i + 1} end"));
            }

            Verify.AreEqual(2, plainHandlerCount, "The plain subscriber saw refreshes 2 and 3.");
            Verify.AreEqual(1, deferringHandlerCount, "The deferring subscriber saw refresh 3 only.");
        }

        [TestMethod]
        [TestProperty("Description", "A refresh started by the Visualizer completes only after every deferral from the container's and the Visualizer's RefreshRequested handlers completes.")]
        public void RefreshCompletesOnlyAfterEveryDeferralCompletes()
        {
            var container = LoadContainer(200, 300, () => new TextBlock { Text = "Content" });

            var stateChanges = new List<(RefreshVisualizerState Old, RefreshVisualizerState New)>();
            Deferral containerDeferral1 = null;
            Deferral containerDeferral2 = null;
            Deferral visualizerDeferral = null;
            int containerHandler1Count = 0;
            int containerHandler2Count = 0;
            int visualizerHandlerCount = 0;
            object containerSender = null;

            RefreshVisualizerRefreshStateChangedHandler stateHandler = (s, e) => stateChanges.Add((e.OldState, e.NewState));
            RefreshContainerRefreshRequestedHandler containerHandler1 = (s, e) => { containerHandler1Count++; containerSender = s; containerDeferral1 = e.GetDeferral(); };
            RefreshContainerRefreshRequestedHandler containerHandler2 = (s, e) => { containerHandler2Count++; containerDeferral2 = e.GetDeferral(); };
            RefreshVisualizerRefreshRequestedHandler visualizerHandler = (s, e) => { visualizerHandlerCount++; visualizerDeferral = e.GetDeferral(); };

            var states = new List<RefreshVisualizerState>();
            var changeCounts = new List<int>();

            RunOnUIThread.Execute(() =>
            {
                container.Visualizer.RefreshStateChanged += stateHandler;
                container.RefreshRequested += containerHandler1;
                container.RefreshRequested += containerHandler2;
                container.Visualizer.RefreshRequested += visualizerHandler;

                // Start the refresh from the Visualizer: the container must still raise its own RefreshRequested.
                container.Visualizer.RequestRefresh();
                states.Add(container.Visualizer.State);
                changeCounts.Add(stateChanges.Count);
            });

            try
            {
                Verify.IsNotNull(containerDeferral1, "The container's first RefreshRequested handler obtained a deferral.");
                Verify.IsNotNull(containerDeferral2, "The container's second RefreshRequested handler obtained a deferral.");
                Verify.IsNotNull(visualizerDeferral, "The Visualizer's RefreshRequested handler obtained a deferral.");

                // Verified before any deferral completes: completing a deferral that the args did not count would
                // underflow their deferral count and fail-fast the test host on chk builds instead of failing a check.
                Verify.AreEqual(RefreshVisualizerState.Refreshing, states[0], "Refreshing after Visualizer.RequestRefresh.");
                Verify.AreEqual(1, changeCounts[0], "One state change after the request.");

                RunOnUIThread.Execute(() =>
                {
                    containerDeferral1.Complete();
                    states.Add(container.Visualizer.State);
                    changeCounts.Add(stateChanges.Count);

                    containerDeferral2.Complete();
                    states.Add(container.Visualizer.State);
                    changeCounts.Add(stateChanges.Count);

                    visualizerDeferral.Complete();
                    states.Add(container.Visualizer.State);
                    changeCounts.Add(stateChanges.Count);
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    container.Visualizer.RefreshStateChanged -= stateHandler;
                    container.RefreshRequested -= containerHandler1;
                    container.RefreshRequested -= containerHandler2;
                    container.Visualizer.RefreshRequested -= visualizerHandler;
                });
            }

            Verify.AreEqual(1, containerHandler1Count, "The container's first RefreshRequested handler ran once.");
            Verify.AreEqual(1, containerHandler2Count, "The container's second RefreshRequested handler ran once.");
            Verify.AreEqual(1, visualizerHandlerCount, "The Visualizer's RefreshRequested handler ran once.");
            Verify.IsTrue(ReferenceEquals(container, containerSender), "The container raises its RefreshRequested event when the Visualizer requests a refresh.");

            Verify.AreEqual(RefreshVisualizerState.Refreshing, states[1], "Still Refreshing after the first container deferral completed.");
            Verify.AreEqual(RefreshVisualizerState.Refreshing, states[2], "Still Refreshing after both container deferrals completed while the Visualizer's own deferral is pending.");
            Verify.AreEqual(RefreshVisualizerState.Idle, states[3], "Idle after the last deferral completed.");
            Verify.AreEqual(1, changeCounts[1], "No state change after the first deferral.");
            Verify.AreEqual(1, changeCounts[2], "No state change after the second deferral.");
            Verify.AreEqual(2, changeCounts[3], "Exactly one state change after the last deferral.");
            VerifyStateChange(stateChanges[1], RefreshVisualizerState.Refreshing, RefreshVisualizerState.Idle, "completion");
        }

        [TestMethod]
        [TestProperty("Description", "PullDirection positions and sizes the default Visualizer, both when set before the template is applied and when changed afterwards.")]
        public void PullDirectionRepositionsDefaultVisualizer()
        {
            // PullDirection set before the template is applied takes effect when the template is applied.
            var container = LoadContainer(200, 300, () => new TextBlock { Text = "Content" }, c => c.PullDirection = RefreshPullDirection.BottomToTop);

            var observations = new List<PullDirectionObservation>();
            const int expectationsCount = 5;
            RefreshVisualizerOrientation orientation = RefreshVisualizerOrientation.Normal;

            RunOnUIThread.Execute(() =>
            {
                orientation = container.Visualizer?.Orientation ?? RefreshVisualizerOrientation.Normal;
                observations.Add(ObservePullDirection(container));

                foreach (var direction in new[] { RefreshPullDirection.LeftToRight, RefreshPullDirection.RightToLeft, RefreshPullDirection.TopToBottom, RefreshPullDirection.BottomToTop })
                {
                    container.PullDirection = direction;
                    observations.Add(ObservePullDirection(container));
                }
            });

            Verify.AreEqual(expectationsCount, observations.Count, "One observation per pull direction step.");
            Verify.AreEqual(RefreshVisualizerOrientation.Auto, orientation, "The default Visualizer's Orientation is Auto, so its rotation follows the pull direction.");

            var expectations = new[]
            {
                (Direction: RefreshPullDirection.BottomToTop, V: VerticalAlignment.Bottom, H: HorizontalAlignment.Stretch, Vertical: true, Angle: 0.0f),
                (Direction: RefreshPullDirection.LeftToRight, V: VerticalAlignment.Stretch, H: HorizontalAlignment.Left, Vertical: false, Angle: -c_halfPi),
                (Direction: RefreshPullDirection.RightToLeft, V: VerticalAlignment.Stretch, H: HorizontalAlignment.Right, Vertical: false, Angle: c_halfPi),
                (Direction: RefreshPullDirection.TopToBottom, V: VerticalAlignment.Top, H: HorizontalAlignment.Stretch, Vertical: true, Angle: 0.0f),
                (Direction: RefreshPullDirection.BottomToTop, V: VerticalAlignment.Bottom, H: HorizontalAlignment.Stretch, Vertical: true, Angle: 0.0f),
            };

            for (int i = 0; i < expectations.Length; i++)
            {
                var expected = expectations[i];
                var actual = observations[i];
                string step = Inv($"step {i} ({expected.Direction})");
                VerifyObservationHosted(actual, step);
                Verify.AreEqual(expected.Direction, actual.PullDirection, "PullDirection round-trips, " + step);
                Verify.AreEqual(expected.V, actual.PresenterVerticalAlignment, "RefreshVisualizerPresenter.VerticalAlignment, " + step);
                Verify.AreEqual(expected.H, actual.PresenterHorizontalAlignment, "RefreshVisualizerPresenter.HorizontalAlignment, " + step);
                if (expected.Vertical)
                {
                    Verify.AreEqual(c_defaultPullDimension, actual.VisualizerHeight, "Default Visualizer height for a vertical pull, " + step);
                    Verify.IsTrue(double.IsNaN(actual.VisualizerWidth), "Default Visualizer width is Auto (NaN) for a vertical pull, " + step);
                }
                else
                {
                    Verify.IsTrue(double.IsNaN(actual.VisualizerHeight), "Default Visualizer height is Auto (NaN) for a horizontal pull, " + step);
                    Verify.AreEqual(c_defaultPullDimension, actual.VisualizerWidth, "Default Visualizer width for a horizontal pull, " + step);
                }
                Verify.IsTrue(Math.Abs(expected.Angle - actual.ContentRotationAngle) < c_angleTolerance,
                    Inv($"The default Visualizer's indicator rotation follows the pull direction, {step}: expected {expected.Angle}, actual {actual.ContentRotationAngle}"));
            }
        }

        [TestMethod]
        [TestProperty("Description", "A Visualizer supplied before the template is applied is hosted by the template, and PullDirection moves it without resizing or rotating it.")]
        public void CustomVisualizerIsHostedButNotResizedByPullDirection()
        {
            RefreshVisualizer customVisualizer = null;
            var container = LoadContainer(200, 300, () => new TextBlock { Text = "Content" }, c =>
            {
                customVisualizer = new RefreshVisualizer { Height = 40 };
                c.Visualizer = customVisualizer;
            });

            bool visualizerKept = false;
            bool hostedByPresenter = false;
            int presenterChildCount = -1;
            var observations = new List<PullDirectionObservation>();

            RunOnUIThread.Execute(() =>
            {
                visualizerKept = ReferenceEquals(customVisualizer, container.Visualizer);
                var presenter = GetVisualizerPresenter(container);
                hostedByPresenter = presenter != null && ReferenceEquals(presenter, VisualTreeHelper.GetParent(customVisualizer));
                presenterChildCount = presenter?.Children.Count ?? -1;
                observations.Add(ObservePullDirection(container));

                foreach (var direction in new[] { RefreshPullDirection.LeftToRight, RefreshPullDirection.RightToLeft, RefreshPullDirection.BottomToTop })
                {
                    container.PullDirection = direction;
                    observations.Add(ObservePullDirection(container));
                }
            });

            Verify.IsTrue(visualizerKept, "The container keeps the Visualizer that the app supplied.");
            Verify.IsTrue(hostedByPresenter, "The supplied Visualizer is parented by the RefreshVisualizerPresenter template part.");
            Verify.AreEqual(1, presenterChildCount, "The presenter hosts only the supplied Visualizer.");
            Verify.AreEqual(4, observations.Count, "One observation per pull direction step.");

            var expectations = new[]
            {
                (V: VerticalAlignment.Top, H: HorizontalAlignment.Stretch),
                (V: VerticalAlignment.Stretch, H: HorizontalAlignment.Left),
                (V: VerticalAlignment.Stretch, H: HorizontalAlignment.Right),
                (V: VerticalAlignment.Bottom, H: HorizontalAlignment.Stretch),
            };

            for (int i = 0; i < expectations.Length; i++)
            {
                string step = Inv($"step {i} ({observations[i].PullDirection})");
                VerifyObservationHosted(observations[i], step);
                Verify.AreEqual(expectations[i].V, observations[i].PresenterVerticalAlignment, "Presenter VerticalAlignment still follows PullDirection, " + step);
                Verify.AreEqual(expectations[i].H, observations[i].PresenterHorizontalAlignment, "Presenter HorizontalAlignment still follows PullDirection, " + step);
                Verify.AreEqual(40.0, observations[i].VisualizerHeight, "An app-supplied Visualizer keeps its own Height, " + step);
                Verify.IsTrue(double.IsNaN(observations[i].VisualizerWidth), "An app-supplied Visualizer keeps its own (Auto) Width, " + step);
                Verify.IsTrue(Math.Abs(observations[i].ContentRotationAngle) < c_angleTolerance,
                    Inv($"An app-supplied Visualizer is not re-oriented by the container, {step}: rotation {observations[i].ContentRotationAngle}"));
            }
        }

        [TestMethod]
        [TestProperty("Description", "Replacing the Visualizer after the template is applied hosts the new Visualizer instead of the default one, treats it as app-supplied for PullDirection, and routes RequestRefresh to it.")]
        public void ReplacingVisualizerAfterTemplateHostsNewVisualizer()
        {
            var container = LoadContainer(200, 300, () => new TextBlock { Text = "Content" });

            RefreshVisualizer oldVisualizer = null;
            RefreshVisualizer newVisualizer = null;
            bool containerReturnsNew = false;
            int presenterChildCount = -1;
            bool presenterHostsNew = false;
            bool oldHasNoParent = false;
            double oldHeightBeforeReplacement = double.NaN;
            var observations = new List<PullDirectionObservation>();

            RunOnUIThread.Execute(() =>
            {
                oldVisualizer = container.Visualizer;
                oldHeightBeforeReplacement = oldVisualizer?.Height ?? double.NaN;

                newVisualizer = new RefreshVisualizer { Height = 40 };
                container.Visualizer = newVisualizer;
                container.UpdateLayout();

                containerReturnsNew = ReferenceEquals(newVisualizer, container.Visualizer);
                var presenter = GetVisualizerPresenter(container);
                presenterChildCount = presenter?.Children.Count ?? -1;
                presenterHostsNew = presenterChildCount == 1 && ReferenceEquals(newVisualizer, presenter.Children[0]);
                oldHasNoParent = oldVisualizer != null && VisualTreeHelper.GetParent(oldVisualizer) == null;

                observations.Add(ObservePullDirection(container));
                container.PullDirection = RefreshPullDirection.LeftToRight;
                observations.Add(ObservePullDirection(container));
                container.PullDirection = RefreshPullDirection.BottomToTop;
                observations.Add(ObservePullDirection(container));
            });

            Verify.AreEqual(c_defaultPullDimension, oldHeightBeforeReplacement, "Setup: the template created the default Visualizer.");
            Verify.IsTrue(containerReturnsNew, "Visualizer returns the replacement.");
            Verify.AreEqual(1, presenterChildCount, "The presenter hosts exactly one Visualizer after the replacement.");
            Verify.IsTrue(presenterHostsNew, "The presenter hosts the replacement Visualizer.");
            Verify.IsTrue(oldHasNoParent, "The replaced default Visualizer is removed from the tree.");
            Verify.AreEqual(3, observations.Count, "One observation per pull direction step.");

            var expectations = new[]
            {
                (V: VerticalAlignment.Top, H: HorizontalAlignment.Stretch),
                (V: VerticalAlignment.Stretch, H: HorizontalAlignment.Left),
                (V: VerticalAlignment.Bottom, H: HorizontalAlignment.Stretch),
            };
            for (int i = 0; i < expectations.Length; i++)
            {
                string step = Inv($"step {i} ({observations[i].PullDirection})");
                VerifyObservationHosted(observations[i], step);
                Verify.AreEqual(expectations[i].V, observations[i].PresenterVerticalAlignment, "Presenter VerticalAlignment follows PullDirection, " + step);
                Verify.AreEqual(expectations[i].H, observations[i].PresenterHorizontalAlignment, "Presenter HorizontalAlignment follows PullDirection, " + step);
                Verify.AreEqual(40.0, observations[i].VisualizerHeight, "The replacement Visualizer keeps its own Height, " + step);
                Verify.IsTrue(double.IsNaN(observations[i].VisualizerWidth), "The replacement Visualizer keeps its own (Auto) Width, " + step);
                Verify.IsTrue(Math.Abs(observations[i].ContentRotationAngle) < c_angleTolerance,
                    Inv($"The replacement Visualizer is not re-oriented by the container, {step}: rotation {observations[i].ContentRotationAngle}"));
            }

            // RequestRefresh goes to the replacement. After the template is applied, the Visualizer property change is the
            // only place that attaches the container to the new Visualizer (RefreshContainer.cpp:115 -> :133 -> :150), so
            // RefreshRequested is raised exactly once.
            int refreshRequestedCount = 0;
            object sender = null;
            Deferral deferral = null;
            var newStateChanges = new List<(RefreshVisualizerState Old, RefreshVisualizerState New)>();
            RefreshVisualizerRefreshStateChangedHandler stateHandler = (s, e) => newStateChanges.Add((e.OldState, e.NewState));
            RefreshContainerRefreshRequestedHandler requestedHandler = (s, e) => { refreshRequestedCount++; sender = s; deferral = e.GetDeferral(); };
            RefreshVisualizerState stateWhilePending = RefreshVisualizerState.Idle;
            RefreshVisualizerState stateAfterComplete = RefreshVisualizerState.Refreshing;
            int requestedAfterComplete = -1;

            RunOnUIThread.Execute(() =>
            {
                newVisualizer.RefreshStateChanged += stateHandler;
                container.RefreshRequested += requestedHandler;

                container.RequestRefresh();
                stateWhilePending = newVisualizer.State;

                deferral?.Complete();
                stateAfterComplete = newVisualizer.State;
                requestedAfterComplete = refreshRequestedCount;

                newVisualizer.RefreshStateChanged -= stateHandler;
                container.RefreshRequested -= requestedHandler;
            });

            Verify.AreEqual(1, requestedAfterComplete, "RefreshRequested is raised exactly once for a refresh through the replacement Visualizer.");
            Verify.IsTrue(ReferenceEquals(container, sender), "RefreshRequested is raised by the container.");
            Verify.AreEqual(RefreshVisualizerState.Refreshing, stateWhilePending, "The replacement Visualizer is Refreshing while the deferral is pending.");
            Verify.AreEqual(RefreshVisualizerState.Idle, stateAfterComplete, "Completing the deferral returns the replacement Visualizer to Idle.");
            Verify.AreEqual(2, newStateChanges.Count, "The replacement Visualizer went through exactly two state changes.");
            VerifyStateChange(newStateChanges[0], RefreshVisualizerState.Idle, RefreshVisualizerState.Refreshing, "refresh start");
            VerifyStateChange(newStateChanges[1], RefreshVisualizerState.Refreshing, RefreshVisualizerState.Idle, "refresh end");
        }

        [TestMethod]
        [TestProperty("Description", "When a pull direction change keeps the default Visualizer at 100x100 (so it is not resized), the container recreates its default adapter immediately; a resized Visualizer gets a new adapter after layout; an app-supplied adapter is never replaced.")]
        public void PullDirectionChangeOnSquareVisualizerReplacesDefaultAdapter()
        {
            // Note: a ScrollViewer can only be adapted while no other live adapter still owns its interaction source
            // (VisualInteractionSource.Create fails with "PointerEventRouter (Interaction) object already has an owner").
            // The adapter-identity checks below therefore hold adapter references only for containers whose content has
            // no ScrollViewer; the re-adaptation of a ScrollViewer is observed through the Visualizer's info provider.

            // 1) Square case with ScrollViewer content: a 100x100 container keeps the default Visualizer at 100x100 for
            //    every pull direction, so the container re-adapts its content immediately on a pull direction change.
            var squareScrollContainer = LoadContainer(100, 100, CreateScrollViewerContent);

            Size squareSizeBefore = Size.Empty;
            object providerBefore = null, providerAfter = null, providerAfterLayout = null;

            RunOnUIThread.Execute(() =>
            {
                squareSizeBefore = new Size((float)(VisualizerActualWidth(squareScrollContainer)), (float)(VisualizerActualHeight(squareScrollContainer)));
                providerBefore = GetInfoProvider(squareScrollContainer.Visualizer);

                squareScrollContainer.PullDirection = RefreshPullDirection.LeftToRight;

                providerAfter = GetInfoProvider(squareScrollContainer.Visualizer);
            });

            Verify.AreEqual(new Size((float)c_defaultPullDimension, (float)c_defaultPullDimension), squareSizeBefore, "Setup: the default Visualizer is 100x100 in a 100x100 container.");
            Verify.IsNotNull(providerBefore, "Setup: the ScrollViewer content was adapted to an info provider.");
            Verify.IsNotNull(providerAfter, "A pull direction change that does not resize the Visualizer re-adapts the ScrollViewer synchronously.");
            Verify.IsFalse(ReferenceEquals(providerBefore, providerAfter), "The Visualizer received a new info provider from the replacement adapter.");

            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() => { providerAfterLayout = GetInfoProvider(squareScrollContainer.Visualizer); });
            Verify.IsTrue(ReferenceEquals(providerAfter, providerAfterLayout), "The Visualizer kept its 100x100 size, so layout does not re-adapt again.");

            // 2) Square case, adapter identity (content without a ScrollViewer).
            var squareContainer = LoadContainer(100, 100, () => new TextBlock { Text = "Content" });

            Size squareTextSizeBefore = Size.Empty;
            object adapterBefore = null, adapterAfter = null, adapterAfterLayout = null;
            bool newAdapterIsDefaultType = false;

            RunOnUIThread.Execute(() =>
            {
                squareTextSizeBefore = new Size((float)(VisualizerActualWidth(squareContainer)), (float)(VisualizerActualHeight(squareContainer)));
                adapterBefore = ((IRefreshContainerPrivate)squareContainer).RefreshInfoProviderAdapter;

                squareContainer.PullDirection = RefreshPullDirection.LeftToRight;

                adapterAfter = ((IRefreshContainerPrivate)squareContainer).RefreshInfoProviderAdapter;
                newAdapterIsDefaultType = adapterAfter is ScrollViewerIRefreshInfoProviderAdapter;
            });

            Verify.AreEqual(new Size((float)c_defaultPullDimension, (float)c_defaultPullDimension), squareTextSizeBefore, "Setup: the default Visualizer is 100x100 in a 100x100 container.");
            Verify.IsFalse(ReferenceEquals(adapterBefore, adapterAfter), "A pull direction change that does not resize the Visualizer replaces the default adapter synchronously.");
            Verify.IsTrue(newAdapterIsDefaultType, "The replacement adapter is a ScrollViewerIRefreshInfoProviderAdapter.");

            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() => { adapterAfterLayout = ((IRefreshContainerPrivate)squareContainer).RefreshInfoProviderAdapter; });
            Verify.IsTrue(ReferenceEquals(adapterAfter, adapterAfterLayout), "The Visualizer kept its 100x100 size, so layout does not replace the adapter again.");

            // An app-supplied adapter is never replaced by a pull direction change.
            var recordingAdapter = new RecordingAdapter(null);
            object adapterAfterCustomDirectionChange = null;
            int adaptCallsAfterSet = -1, adaptCallsAfterDirectionChange = -1;
            RunOnUIThread.Execute(() =>
            {
                ((IRefreshContainerPrivate)squareContainer).RefreshInfoProviderAdapter = recordingAdapter;
                adaptCallsAfterSet = recordingAdapter.AdaptFromTreeCalls;
                squareContainer.PullDirection = RefreshPullDirection.RightToLeft;
                adapterAfterCustomDirectionChange = ((IRefreshContainerPrivate)squareContainer).RefreshInfoProviderAdapter;
                adaptCallsAfterDirectionChange = recordingAdapter.AdaptFromTreeCalls;
            });
            Verify.AreEqual(1, adaptCallsAfterSet, "Setting an adapter on a templated container adapts the tree once.");
            Verify.IsTrue(ReferenceEquals(recordingAdapter, adapterAfterCustomDirectionChange), "A pull direction change keeps the app-supplied adapter.");
            Verify.AreEqual(1, adaptCallsAfterDirectionChange, "A pull direction change does not re-adapt with the app-supplied adapter.");

            // 3) An app-supplied Visualizer is not resized by the container, so even a 100x100 one does not trigger the
            //    immediate adapter replacement (the Visualizer's own SizeChanged handles any later resize).
            var customSquareContainer = LoadContainer(100, 100, () => new TextBlock { Text = "Content" }, c => c.Visualizer = new RefreshVisualizer { Height = c_defaultPullDimension });
            object customSquareAdapterBefore = null, customSquareAdapterAfter = null;
            Size customSquareSizeBefore = Size.Empty;
            RunOnUIThread.Execute(() =>
            {
                customSquareSizeBefore = new Size((float)(VisualizerActualWidth(customSquareContainer)), (float)(VisualizerActualHeight(customSquareContainer)));
                customSquareAdapterBefore = ((IRefreshContainerPrivate)customSquareContainer).RefreshInfoProviderAdapter;
                customSquareContainer.PullDirection = RefreshPullDirection.LeftToRight;
                customSquareAdapterAfter = ((IRefreshContainerPrivate)customSquareContainer).RefreshInfoProviderAdapter;
            });
            Verify.AreEqual(new Size((float)c_defaultPullDimension, (float)c_defaultPullDimension), customSquareSizeBefore, "Setup: the app-supplied Visualizer is 100x100.");
            Verify.IsTrue(ReferenceEquals(customSquareAdapterBefore, customSquareAdapterAfter), "With an app-supplied Visualizer the adapter is not replaced synchronously by a pull direction change.");

            // 4) Non-square case: the Visualizer is 300x100, so the direction change resizes it and the adapter is
            //    replaced only after layout (by the Visualizer's SizeChanged), not synchronously.
            var wideContainer = LoadContainer(300, 300, () => new TextBlock { Text = "Content" });
            object wideAdapterBefore = null, wideAdapterAfter = null;
            Size wideSizeBefore = Size.Empty;
            RunOnUIThread.Execute(() =>
            {
                wideSizeBefore = new Size((float)(VisualizerActualWidth(wideContainer)), (float)(VisualizerActualHeight(wideContainer)));
                wideAdapterBefore = ((IRefreshContainerPrivate)wideContainer).RefreshInfoProviderAdapter;
                wideContainer.PullDirection = RefreshPullDirection.LeftToRight;
                wideAdapterAfter = ((IRefreshContainerPrivate)wideContainer).RefreshInfoProviderAdapter;
            });
            Verify.AreEqual(new Size(300, (float)c_defaultPullDimension), wideSizeBefore, "Setup: the default Visualizer is 300x100 in a 300x300 container.");
            Verify.IsTrue(ReferenceEquals(wideAdapterBefore, wideAdapterAfter), "When the Visualizer is not 100x100 the adapter is not replaced synchronously.");

            WaitForCondition(() => !ReferenceEquals(wideAdapterBefore, ((IRefreshContainerPrivate)wideContainer).RefreshInfoProviderAdapter),
                "the default adapter to be replaced after the Visualizer was resized");
        }

        [TestMethod]
        [TestProperty("Description", "An app-supplied IRefreshInfoProviderAdapter adapts the template root with the Visualizer's size; a non-null result becomes the Visualizer's provider and gets animations, a null result does not.")]
        public void CustomAdapterAdaptsTemplateRootAndSetsAnimations()
        {
            var container = LoadContainer(200, 300, () => new Border { Height = 400 });

            RefreshInfoProviderImpl managedProvider = null;
            RecordingAdapter adapter = null;
            UIElement expectedRoot = null;
            string expectedRootName = null;
            bool setAnimationsGotVisualizer = false;
            Size visualizerRenderSize = Size.Empty;
            bool providerAttached = false;
            bool getterReturnsAdapter = false;
            var stateChanges = new List<(RefreshVisualizerState Old, RefreshVisualizerState New)>();
            RefreshVisualizerRefreshStateChangedHandler stateHandler = (s, e) => stateChanges.Add((e.OldState, e.NewState));
            RefreshVisualizerState stateAfterRatio = RefreshVisualizerState.Idle;
            RefreshVisualizerState stateAfterZero = RefreshVisualizerState.Peeking;

            RunOnUIThread.Execute(() =>
            {
                expectedRoot = (UIElement)VisualTreeHelper.GetChild(container, 0);
                expectedRootName = ((FrameworkElement)expectedRoot).Name;
                visualizerRenderSize = container.Visualizer.RenderSize;
                managedProvider = new RefreshInfoProviderImpl(ElementCompositionPreview.GetElementVisual(container).Compositor);
                adapter = new RecordingAdapter(managedProvider);

                ((IRefreshContainerPrivate)container).RefreshInfoProviderAdapter = adapter;

                providerAttached = ReferenceEquals(managedProvider, GetInfoProvider(container.Visualizer));
                getterReturnsAdapter = ReferenceEquals(adapter, ((IRefreshContainerPrivate)container).RefreshInfoProviderAdapter);
                setAnimationsGotVisualizer = ReferenceEquals(container.Visualizer, adapter.LastAnimatedContainer);

                // The Visualizer is now listening to the managed provider: a positive ratio while not interacting peeks.
                container.Visualizer.RefreshStateChanged += stateHandler;
                managedProvider.RaiseInteractionRatioChangedEvent(0.5f);
                stateAfterRatio = container.Visualizer.State;
                managedProvider.RaiseInteractionRatioChangedEvent(0.0f);
                stateAfterZero = container.Visualizer.State;
            });

            Verify.AreEqual("Root", expectedRootName, "Setup: the container's first visual child is the template's Root panel.");
            Verify.AreEqual(1, adapter.AdaptFromTreeCalls, "Setting the adapter adapts the tree once.");
            Verify.IsTrue(ReferenceEquals(expectedRoot, adapter.LastRoot), "AdaptFromTree receives the template's Root panel.");
            Verify.AreEqual(visualizerRenderSize, adapter.LastVisualizerSize, "AdaptFromTree receives the Visualizer's render size.");
            Verify.AreEqual(new Size(200, (float)c_defaultPullDimension), adapter.LastVisualizerSize, "The default Visualizer is container-wide and 100 tall.");
            Verify.IsTrue(providerAttached, "The adapter's result becomes the Visualizer's info provider.");
            Verify.AreEqual(1, adapter.SetAnimationsCalls, "SetAnimations is called once after a successful adaptation.");
            Verify.IsTrue(setAnimationsGotVisualizer, "SetAnimations receives the Visualizer.");
            Verify.IsTrue(getterReturnsAdapter, "RefreshInfoProviderAdapter returns the app-supplied adapter.");
            Verify.AreEqual(RefreshVisualizerState.Peeking, stateAfterRatio, "The Visualizer reacts to the adapted provider's InteractionRatioChanged.");
            Verify.AreEqual(RefreshVisualizerState.Idle, stateAfterZero, "A zero ratio returns the Visualizer to Idle.");
            Verify.AreEqual(2, stateChanges.Count, "Peeking and back to Idle.");
            VerifyStateChange(stateChanges[0], RefreshVisualizerState.Idle, RefreshVisualizerState.Peeking, "peek");
            VerifyStateChange(stateChanges[1], RefreshVisualizerState.Peeking, RefreshVisualizerState.Idle, "unpeek");

            // An adapter that cannot adapt the tree: no provider is found in the tree, no animations are set and the
            // previous provider is detached from the Visualizer.
            var nullAdapter = new RecordingAdapter(null);
            bool providerCleared = false;
            RefreshVisualizerState stateAfterOldProviderRatio = RefreshVisualizerState.Peeking;
            RunOnUIThread.Execute(() =>
            {
                ((IRefreshContainerPrivate)container).RefreshInfoProviderAdapter = nullAdapter;
                providerCleared = GetInfoProvider(container.Visualizer) == null;
                managedProvider.RaiseInteractionRatioChangedEvent(0.5f);
                stateAfterOldProviderRatio = container.Visualizer.State;
            });

            Verify.AreEqual(1, nullAdapter.AdaptFromTreeCalls, "The new adapter is asked to adapt the tree once.");
            Verify.AreEqual(0, nullAdapter.SetAnimationsCalls, "SetAnimations is not called when the adapter returns no provider.");
            Verify.IsTrue(providerCleared, "With no adaptable element and no provider in the tree the Visualizer has no info provider.");
            Verify.AreEqual(RefreshVisualizerState.Idle, stateAfterOldProviderRatio, "The previous provider no longer drives the Visualizer.");

            // The app-supplied adapter survives a Visualizer resize: it is neither replaced nor asked to adapt again.
            RunOnUIThread.Execute(() => { container.Width = 260; });
            WaitForCondition(() => container.Visualizer.ActualWidth == 260, "the Visualizer to be resized with the container");
            object adapterAfterResize = null;
            RunOnUIThread.Execute(() =>
            {
                adapterAfterResize = ((IRefreshContainerPrivate)container).RefreshInfoProviderAdapter;
                container.Visualizer.RefreshStateChanged -= stateHandler;
            });
            Verify.IsTrue(ReferenceEquals(nullAdapter, adapterAfterResize), "Resizing the Visualizer keeps the app-supplied adapter.");
            Verify.AreEqual(1, nullAdapter.AdaptFromTreeCalls, "Resizing the Visualizer does not re-adapt with the app-supplied adapter.");
        }

        [TestMethod]
        [TestProperty("Description", "An info provider that is the template Root's first child is used directly, without consulting the adapter.")]
        public void FirstTemplateRootChildInfoProviderTakesPrecedence()
        {
            var container = LoadContainer(200, 300, () => new TextBlock { Text = "Content" });

            ProviderGrid provider = null;
            var adapter = new RecordingAdapter(null);
            bool providerAttached = false;
            int subscribersAfterAttach = -1;
            int subscribersAfterRemoval = -1;

            RunOnUIThread.Execute(() =>
            {
                var root = (Panel)VisualTreeHelper.GetChild(container, 0);
                provider = new ProviderGrid(ElementCompositionPreview.GetElementVisual(container).Compositor);

                // The tree an app re-template produces when its Root panel's first child is an info provider.
                root.Children.Insert(0, provider);
                ((IRefreshContainerPrivate)container).RefreshInfoProviderAdapter = adapter;

                providerAttached = ReferenceEquals(provider, GetInfoProvider(container.Visualizer));
                subscribersAfterAttach = provider.InteractionRatioChangedSubscriberCount;

                // Detach the provider from the Visualizer again before restoring the template tree.
                ((IRefreshVisualizerPrivate)container.Visualizer).InfoProvider = null;
                subscribersAfterRemoval = provider.InteractionRatioChangedSubscriberCount;
                root.Children.Remove(provider);
            });

            Verify.IsTrue(providerAttached, "The Root panel's first child is used as the Visualizer's info provider.");
            Verify.AreEqual(0, adapter.AdaptFromTreeCalls, "The adapter is not consulted when the Root panel's first child is an info provider.");
            Verify.AreEqual(0, adapter.SetAnimationsCalls, "SetAnimations is not called when the adapter was not used.");
            Verify.AreEqual(1, subscribersAfterAttach, "The Visualizer subscribed once to the provider's InteractionRatioChanged.");
            Verify.AreEqual(0, subscribersAfterRemoval, "Clearing the Visualizer's provider unsubscribes from it.");
        }

        [TestMethod]
        [TestProperty("Description", "Without an adaptable ScrollViewer the container finds an info provider in its content up to 10 levels below the template Root, and the Visualizer then follows that provider's interaction ratio.")]
        public void SearchTreeFindsDescendantInfoProviderWithinDepthLimit()
        {
            // 1) A provider behind a non-provider sibling at visual level 4 below Root
            //    (Root > ContentPresenter > StackPanel > Border > provider).
            ProviderGrid nearProvider = null;
            var container = LoadContainer(200, 300, () =>
            {
                nearProvider = new ProviderGrid(null);
                var panel = new StackPanel();
                panel.Children.Add(new TextBlock { Text = "Not a provider" });
                panel.Children.Add(new Border { Child = nearProvider });
                return panel;
            });

            bool nearAttached = false;
            int nearSubscribers = -1;
            var stateChanges = new List<(RefreshVisualizerState Old, RefreshVisualizerState New)>();
            RefreshVisualizerRefreshStateChangedHandler stateHandler = (s, e) => stateChanges.Add((e.OldState, e.NewState));
            RefreshVisualizerState stateAfterRatio = RefreshVisualizerState.Idle;
            RefreshVisualizerState stateAfterZero = RefreshVisualizerState.Peeking;

            RunOnUIThread.Execute(() =>
            {
                nearAttached = ReferenceEquals(nearProvider, GetInfoProvider(container.Visualizer));
                nearSubscribers = nearProvider.InteractionRatioChangedSubscriberCount;

                container.Visualizer.RefreshStateChanged += stateHandler;
                nearProvider.RaiseInteractionRatio(0.5);
                stateAfterRatio = container.Visualizer.State;
                nearProvider.RaiseInteractionRatio(0.0);
                stateAfterZero = container.Visualizer.State;
                container.Visualizer.RefreshStateChanged -= stateHandler;
            });

            Verify.IsTrue(nearAttached, "The info provider found in the content becomes the Visualizer's provider.");
            Verify.AreEqual(1, nearSubscribers, "The Visualizer subscribed once to the found provider's InteractionRatioChanged.");
            Verify.AreEqual(RefreshVisualizerState.Peeking, stateAfterRatio, "A positive interaction ratio (event args created by the product test API) makes the Visualizer peek.");
            Verify.AreEqual(RefreshVisualizerState.Idle, stateAfterZero, "A zero interaction ratio returns the Visualizer to Idle.");
            Verify.AreEqual(2, stateChanges.Count, "Exactly two state changes.");
            VerifyStateChange(stateChanges[0], RefreshVisualizerState.Idle, RefreshVisualizerState.Peeking, "peek");
            VerifyStateChange(stateChanges[1], RefreshVisualizerState.Peeking, RefreshVisualizerState.Idle, "unpeek");

            // 2) The deepest level that is searched: Root > ContentPresenter (1) > 8 nested Borders (2..9) > provider (10).
            ProviderGrid deepestProvider = null;
            var deepContainer = LoadContainer(200, 300, () => NestInBorders(deepestProvider = new ProviderGrid(null), 8));
            bool deepestAttached = false;
            RunOnUIThread.Execute(() => { deepestAttached = ReferenceEquals(deepestProvider, GetInfoProvider(deepContainer.Visualizer)); });
            Verify.IsTrue(deepestAttached, "A provider 10 levels below the template Root is found.");

            // 3) One level deeper is beyond the search depth.
            ProviderGrid tooDeepProvider = null;
            var tooDeepContainer = LoadContainer(200, 300, () => NestInBorders(tooDeepProvider = new ProviderGrid(null), 9));
            bool tooDeepNotAttached = false;
            int tooDeepSubscribers = -1;
            RunOnUIThread.Execute(() =>
            {
                tooDeepNotAttached = GetInfoProvider(tooDeepContainer.Visualizer) == null;
                tooDeepSubscribers = tooDeepProvider.InteractionRatioChangedSubscriberCount;
            });
            Verify.IsTrue(tooDeepNotAttached, "A provider 11 levels below the template Root is not found.");
            Verify.AreEqual(0, tooDeepSubscribers, "Nothing subscribed to the provider that was not found.");
        }

        [TestMethod]
        [TestProperty("Description", "When an app template's Root panel is itself an info provider and the tree has neither a first-child provider nor an adaptable ScrollViewer, the Root becomes the Visualizer's provider and drives its state.")]
        public void TemplateRootInfoProviderIsUsedWhenTreeHasNoScrollViewer()
        {
            var container = LoadContainer(200, 300, () => new TextBlock { Text = "Content" }, c =>
            {
                c.Template = (ControlTemplate)XamlReader.Load(
                    @"<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                        xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                        xmlns:controls='using:Microsoft.UI.Xaml.Controls'
                        xmlns:local='using:Microsoft.UI.Xaml.Tests.MUXControls.ApiTests'
                        TargetType='controls:RefreshContainer'>
                        <local:RefreshContainerCoverageProviderGrid x:Name='Root'>
                            <ContentPresenter x:Name='ContentPresenter' Content='{TemplateBinding Content}'/>
                            <Grid x:Name='RefreshVisualizerPresenter'/>
                        </local:RefreshContainerCoverageProviderGrid>
                    </ControlTemplate>");
            });

            bool rootIsProvider = false;
            bool visualizerHosted = false;
            bool rootAttached = false;
            int rootSubscribers = -1;
            var stateChanges = new List<(RefreshVisualizerState Old, RefreshVisualizerState New)>();
            RefreshVisualizerRefreshStateChangedHandler stateHandler = (s, e) => stateChanges.Add((e.OldState, e.NewState));
            RefreshVisualizerState stateAfterRatio = RefreshVisualizerState.Idle;
            RefreshVisualizerState stateAfterZero = RefreshVisualizerState.Peeking;

            RunOnUIThread.Execute(() =>
            {
                var root = VisualTreeHelper.GetChildrenCount(container) > 0 ? VisualTreeHelper.GetChild(container, 0) as RefreshContainerCoverageProviderGrid : null;
                rootIsProvider = root != null;
                var presenter = GetVisualizerPresenter(container);
                visualizerHosted = presenter != null && ReferenceEquals(presenter, VisualTreeHelper.GetParent(container.Visualizer));
                if (root != null)
                {
                    rootAttached = ReferenceEquals(root, GetInfoProvider(container.Visualizer));
                    rootSubscribers = root.InteractionRatioChangedSubscriberCount;

                    container.Visualizer.RefreshStateChanged += stateHandler;
                    root.RaiseInteractionRatio(0.5);
                    stateAfterRatio = container.Visualizer.State;
                    root.RaiseInteractionRatio(0.0);
                    stateAfterZero = container.Visualizer.State;
                    container.Visualizer.RefreshStateChanged -= stateHandler;
                }
            });

            Verify.IsTrue(rootIsProvider, "The app template's Root panel (an info provider) is the container's template root.");
            Verify.IsTrue(visualizerHosted, "The default Visualizer is hosted by the app template's RefreshVisualizerPresenter.");
            Verify.IsTrue(rootAttached, "With no provider below it and no ScrollViewer to adapt, the template Root itself becomes the Visualizer's info provider.");
            Verify.AreEqual(1, rootSubscribers, "The Visualizer subscribed once to the Root's InteractionRatioChanged.");
            Verify.AreEqual(RefreshVisualizerState.Peeking, stateAfterRatio, "A positive interaction ratio from the Root provider makes the Visualizer peek.");
            Verify.AreEqual(RefreshVisualizerState.Idle, stateAfterZero, "A zero interaction ratio from the Root provider returns the Visualizer to Idle.");
            Verify.AreEqual(2, stateChanges.Count, "Exactly two state changes.");
            if (stateChanges.Count == 2)
            {
                VerifyStateChange(stateChanges[0], RefreshVisualizerState.Idle, RefreshVisualizerState.Peeking, "peek");
                VerifyStateChange(stateChanges[1], RefreshVisualizerState.Peeking, RefreshVisualizerState.Idle, "unpeek");
            }
        }

        [TestMethod]
        [TestProperty("Description", "The provider created by ScrollViewerIRefreshInfoProviderAdapter publishes the interaction ratio computed from its InteractionTracker, the Visualizer follows it, and a replaced provider no longer drives the Visualizer.")]
        public void NativeProviderInteractionRatioDrivesVisualizerState()
        {
            var scrollViewer = (ScrollViewer)null;
            var container = LoadContainer(200, 300, () => scrollViewer = (ScrollViewer)CreateScrollViewerContent());

            var handler = new RecordingAnimationHandler();
            IRefreshInfoProvider provider = null;
            bool providerIsNative = false;
            double executionRatio = 0;
            string ratioPropertyName = null;
            bool hasPropertySet = false;
            bool samePropertySet = false;
            bool isInteracting = true;
            bool trackerTargetsVisualizer = false;
            UIElement scrollContent = null;
            var stateChanges = new List<(RefreshVisualizerState Old, RefreshVisualizerState New)>();
            RefreshVisualizerRefreshStateChangedHandler stateHandler = (s, e) => stateChanges.Add((e.OldState, e.NewState));

            RunOnUIThread.Execute(() =>
            {
                scrollContent = (UIElement)scrollViewer.Content;
                var adapter = new ScrollViewerIRefreshInfoProviderAdapter(RefreshPullDirection.TopToBottom, handler);
                ((IRefreshContainerPrivate)container).RefreshInfoProviderAdapter = adapter;

                provider = GetInfoProvider(container.Visualizer);
                trackerTargetsVisualizer = ReferenceEquals(container.Visualizer, handler.LastRefreshVisualizer);
            });

            // Check the provider and the tracker on the test thread before any UI-thread call dereferences them.
            Verify.IsNotNull(provider, "Adapting through the container gives the Visualizer an info provider.");
            Verify.AreEqual(1, handler.InteractionTrackerAnimationCalls, "Adapting through the container sets up the tracker animation once.");
            Verify.IsNotNull(handler.Tracker, "The adapter hands its InteractionTracker to the animation handler.");

            RunOnUIThread.Execute(() =>
            {
                providerIsNative = !(provider is RefreshInfoProviderImpl) && !(provider is ProviderGrid);
                executionRatio = provider.ExecutionRatio;
                ratioPropertyName = provider.InteractionRatioCompositionProperty;
                hasPropertySet = provider.CompositionProperties != null;
                samePropertySet = ReferenceEquals(provider.CompositionProperties, provider.CompositionProperties);
                isInteracting = provider.IsInteractingForRefresh;

                PrepareTracker(handler.Tracker);
                container.Visualizer.RefreshStateChanged += stateHandler;
            });

            Verify.IsTrue(trackerTargetsVisualizer, "The tracker animation targets the container's Visualizer.");
            Verify.IsTrue(ReferenceEquals(scrollContent, handler.LastInfoProvider), "The tracker animation targets the ScrollViewer's content.");
            Verify.IsTrue(providerIsNative, "The Visualizer's provider is the one created by the ScrollViewer adapter.");
            Verify.AreEqual(c_nativeExecutionRatio, executionRatio, "The adapter's provider uses the default execution ratio.");
            Verify.AreEqual(c_interactionRatioProperty, ratioPropertyName, "The provider publishes the interaction ratio under 'InteractionRatio'.");
            Verify.IsTrue(hasPropertySet, "The provider exposes a composition property set.");
            Verify.IsTrue(samePropertySet, "The provider returns the same property set each time.");
            Verify.IsFalse(isInteracting, "The provider is not interacting for refresh before any manipulation.");

            // Pulling 80% of the 100 px Visualizer height (always reported: it is at the execution ratio).
            MoveTracker(handler.Tracker, new Vector3(0, -80, 0));
            WaitForCondition(() => container.Visualizer.State == RefreshVisualizerState.Peeking, "the Visualizer to peek");
            VerifyClose(0.8, ReadRatio(provider), "The published ratio is the pulled distance over the Visualizer height.");

            MoveTracker(handler.Tracker, new Vector3(0, 0, 0));
            WaitForCondition(() => container.Visualizer.State == RefreshVisualizerState.Idle, "the Visualizer to return to Idle");
            VerifyClose(0.0, ReadRatio(provider), "The published ratio is 0 when nothing is pulled.");

            int changesBeforeDetach = -1;
            RunOnUIThread.Execute(() => { changesBeforeDetach = stateChanges.Count; });
            Verify.AreEqual(2, changesBeforeDetach, "Two state changes: peek and back to Idle.");
            VerifyStateChange(stateChanges[0], RefreshVisualizerState.Idle, RefreshVisualizerState.Peeking, "peek");
            VerifyStateChange(stateChanges[1], RefreshVisualizerState.Peeking, RefreshVisualizerState.Idle, "unpeek");

            // Replace the adapter: the Visualizer drops the old provider, whose ratio changes must no longer reach it.
            var nullAdapter = new RecordingAdapter(null);
            bool providerCleared = false;
            RunOnUIThread.Execute(() =>
            {
                ((IRefreshContainerPrivate)container).RefreshInfoProviderAdapter = nullAdapter;
                providerCleared = GetInfoProvider(container.Visualizer) == null;
            });
            Verify.IsTrue(providerCleared, "Setup: the replacement adapter found no provider.");

            MoveTracker(handler.Tracker, new Vector3(0, -80, 0));
            WaitForCondition(() => Math.Abs(ReadRatioOnUIThread(provider) - 0.8) < c_ratioTolerance, "the old provider to process the tracker move");
            IdleSynchronizer.Wait();

            RefreshVisualizerState stateAfterOldProviderMove = RefreshVisualizerState.Peeking;
            int changesAfterDetach = -1;
            RunOnUIThread.Execute(() =>
            {
                stateAfterOldProviderMove = container.Visualizer.State;
                changesAfterDetach = stateChanges.Count;
                container.Visualizer.RefreshStateChanged -= stateHandler;
            });
            Verify.AreEqual(RefreshVisualizerState.Idle, stateAfterOldProviderMove, "A detached provider does not drive the Visualizer.");
            Verify.AreEqual(2, changesAfterDetach, "No state change after the provider was detached.");
        }

        [TestMethod]
        [TestProperty("Description", "A refresh through the container notifies the adapter's provider, which forwards the start and the completion to the adapter's animation handler.")]
        public void NativeProviderForwardsRefreshStartedAndCompletedToAnimationHandler()
        {
            var scrollViewer = (ScrollViewer)null;
            var container = LoadContainer(200, 300, () => scrollViewer = (ScrollViewer)CreateScrollViewerContent());

            var handler = new RecordingAnimationHandler();
            IRefreshInfoProvider provider = null;
            UIElement scrollContent = null;
            int providerStarted = 0, providerCompleted = 0;
            object startedSender = null, completedSender = null;
            object startedArgs = "not raised", completedArgs = "not raised";
            Deferral deferral = null;
            var startedAnimationCallsSeen = new List<int>();
            var completedAnimationCallsSeen = new List<int>();
            var providerCompletedSeen = new List<int>();

            IRefreshInfoProviderObjectHandler startedHandler = (s, e) => { providerStarted++; startedSender = s; startedArgs = e; };
            IRefreshInfoProviderObjectHandler completedHandler = (s, e) => { providerCompleted++; completedSender = s; completedArgs = e; };
            RefreshContainerRefreshRequestedHandler requestedHandler = (s, e) =>
            {
                // The start must already have been forwarded when the app is asked to refresh.
                startedAnimationCallsSeen.Add(handler.RefreshRequestedAnimationCalls);
                deferral = e.GetDeferral();
            };

            RunOnUIThread.Execute(() =>
            {
                scrollContent = (UIElement)scrollViewer.Content;
                ((IRefreshContainerPrivate)container).RefreshInfoProviderAdapter = new ScrollViewerIRefreshInfoProviderAdapter(RefreshPullDirection.TopToBottom, handler);
                provider = GetInfoProvider(container.Visualizer);
            });

            Verify.IsNotNull(provider, "Adapting through the container gives the Visualizer an info provider.");

            RunOnUIThread.Execute(() =>
            {
                provider.RefreshStarted += startedHandler;
                provider.RefreshCompleted += completedHandler;
                container.RefreshRequested += requestedHandler;

                container.RequestRefresh();

                completedAnimationCallsSeen.Add(handler.RefreshCompletedAnimationCalls);
                providerCompletedSeen.Add(providerCompleted);
            });

            Verify.AreEqual(1, startedAnimationCallsSeen.Count, "RefreshRequested was raised once.");
            Verify.AreEqual(1, startedAnimationCallsSeen[0], "The provider forwarded the refresh start to the animation handler before RefreshRequested.");
            Verify.AreEqual(1, providerStarted, "The provider raised RefreshStarted once.");
            Verify.IsTrue(ReferenceEquals(provider, startedSender), "RefreshStarted is raised by the provider.");
            Verify.IsNull(startedArgs, "RefreshStarted carries no args.");
            Verify.IsNull(handler.LastRequestedRefreshVisualizer, "The adapter does not pass a Visualizer to RefreshRequestedAnimation.");
            Verify.IsTrue(ReferenceEquals(scrollContent, handler.LastRequestedInfoProvider), "RefreshRequestedAnimation targets the ScrollViewer's content.");
            Verify.AreEqual(c_nativeExecutionRatio, handler.LastExecutionRatio, "RefreshRequestedAnimation receives the provider's execution ratio.");
            Verify.AreEqual(0, completedAnimationCallsSeen[0], "The completion is not forwarded while the deferral is pending.");
            Verify.AreEqual(0, providerCompletedSeen[0], "RefreshCompleted is not raised while the deferral is pending.");
            Verify.IsNotNull(deferral, "The RefreshRequested handler obtained a deferral.");

            IdleSynchronizer.Wait();

            int completedCallsWhilePending = -1, providerCompletedWhilePending = -1;
            RunOnUIThread.Execute(() =>
            {
                completedCallsWhilePending = handler.RefreshCompletedAnimationCalls;
                providerCompletedWhilePending = providerCompleted;

                deferral?.Complete();

                provider.RefreshStarted -= startedHandler;
                provider.RefreshCompleted -= completedHandler;
                container.RefreshRequested -= requestedHandler;
            });

            Verify.AreEqual(0, completedCallsWhilePending, "Still no completion forwarded before the deferral completes.");
            Verify.AreEqual(0, providerCompletedWhilePending, "Still no RefreshCompleted before the deferral completes.");
            Verify.AreEqual(1, providerCompleted, "Completing the deferral makes the provider raise RefreshCompleted once.");
            Verify.IsTrue(ReferenceEquals(provider, completedSender), "RefreshCompleted is raised by the provider.");
            Verify.IsNull(completedArgs, "RefreshCompleted carries no args.");
            Verify.AreEqual(1, handler.RefreshCompletedAnimationCalls, "The provider forwarded the completion to the animation handler once.");
            Verify.IsNull(handler.LastCompletedRefreshVisualizer, "The adapter does not pass a Visualizer to RefreshCompletedAnimation.");
            Verify.IsTrue(ReferenceEquals(scrollContent, handler.LastCompletedInfoProvider), "RefreshCompletedAnimation targets the ScrollViewer's content.");
            Verify.AreEqual(1, handler.RefreshRequestedAnimationCalls, "The start was forwarded only once.");
        }

        [TestMethod]
        [TestProperty("Description", "The adapter's provider computes the interaction ratio from the tracker position along the pull direction only, relative to the Visualizer size, capped at 1, and reports exactly 1 when the Visualizer dimension along the pull direction is zero.")]
        public void AdaptedProviderComputesRatioForEachPullDirection()
        {
            // Each adapter gets its own ScrollViewer: a ScrollViewer cannot be adapted again while a previous adapter that
            // still owns its interaction source is alive ("PointerEventRouter (Interaction) object already has an owner").

            var directions = new[]
            {
                (Direction: RefreshPullDirection.TopToBottom, Pull: new Vector3(0, -1, 0), Cross: new Vector3(1, 0, 0), Dimension: c_providerHeight, ZeroPullSize: new Size((float)c_providerWidth, 0), ZeroCrossSize: new Size(0, (float)c_providerHeight)),
                (Direction: RefreshPullDirection.BottomToTop, Pull: new Vector3(0, 1, 0), Cross: new Vector3(1, 0, 0), Dimension: c_providerHeight, ZeroPullSize: new Size((float)c_providerWidth, 0), ZeroCrossSize: new Size(0, (float)c_providerHeight)),
                (Direction: RefreshPullDirection.LeftToRight, Pull: new Vector3(-1, 0, 0), Cross: new Vector3(0, 1, 0), Dimension: c_providerWidth, ZeroPullSize: new Size(0, (float)c_providerHeight), ZeroCrossSize: new Size((float)c_providerWidth, 0)),
                (Direction: RefreshPullDirection.RightToLeft, Pull: new Vector3(1, 0, 0), Cross: new Vector3(0, 1, 0), Dimension: c_providerWidth, ZeroPullSize: new Size(0, (float)c_providerHeight), ZeroCrossSize: new Size((float)c_providerWidth, 0)),
            };

            foreach (var d in directions)
            {
                Log.Comment("Pull direction " + d.Direction);
                var adapted = AdaptStandalone(LoadScrollViewer(), d.Direction, new Size((float)c_providerWidth, (float)c_providerHeight));
                var raised = new List<double>();
                var senders = new List<object>();
                IRefreshInfoProviderRefreshInteractionRatioChangedHandler ratioHandler = (s, e) => { raised.Add(e.InteractionRatio); senders.Add(s); };
                RunOnUIThread.Execute(() => { adapted.Provider.InteractionRatioChanged += ratioHandler; });

                // 80% of the pull dimension: at the execution ratio, so the change is always raised.
                MoveAndWaitForRatio(adapted, d.Pull * (0.8f * d.Dimension), 0.8);
                int raisedCount = 0;
                double lastRaised = double.NaN;
                bool senderIsProvider = false;
                RunOnUIThread.Execute(() => { raisedCount = raised.Count; lastRaised = raisedCount > 0 ? raised[raisedCount - 1] : double.NaN; senderIsProvider = raisedCount > 0 && ReferenceEquals(adapted.Provider, senders[raisedCount - 1]); });
                Verify.IsTrue(raisedCount >= 1, "InteractionRatioChanged is raised at the execution ratio, " + d.Direction);
                VerifyClose(0.8, lastRaised, "InteractionRatioChanged reports the ratio, " + d.Direction);
                Verify.IsTrue(senderIsProvider, "InteractionRatioChanged is raised by the provider, " + d.Direction);

                // Movement across the pull axis does not contribute.
                MoveAndWaitForRatio(adapted, d.Pull * (0.3f * d.Dimension) + d.Cross * 37.0f, 0.3);

                // Pulling further than the Visualizer size is capped at 1.
                MoveAndWaitForRatio(adapted, d.Pull * (1.5f * d.Dimension), 1.0);

                // Pushing the other way never reports a positive ratio.
                MoveTracker(adapted.Handler.Tracker, d.Pull * (-0.2f * d.Dimension));
                WaitForCondition(() => Math.Abs(ReadRatioOnUIThread(adapted.Provider) - 1.0) > c_ratioTolerance, "the provider to process the reverse move");
                double reverseRatio = ReadRatio(adapted.Provider);
                Verify.IsTrue(reverseRatio <= 0.0, Inv($"Pulling against {d.Direction} reports a non-positive ratio, actual {reverseRatio}"));

                MoveAndWaitForRatio(adapted, Vector3.Zero, 0.0);
                RunOnUIThread.Execute(() => { adapted.Provider.InteractionRatioChanged -= ratioHandler; });

                // A zero-size Visualizer always reports a full pull. Wait for the move itself (not just for any published
                // value), so that an update from before the move cannot satisfy the check.
                var zeroSize = AdaptStandalone(LoadScrollViewer(), d.Direction, new Size(0, 0));
                MoveAndWaitForPosition(zeroSize.Handler.Tracker, d.Pull * 10.0f);
                Verify.AreEqual(1.0, ReadRatio(zeroSize.Provider), Inv($"A zero-size Visualizer reports exactly 1 for a pull along {d.Direction}"));

                // Only the dimension along the pull direction matters. When it is zero the ratio is 1 even for a move
                // against the pull direction (without that guard the quotient would be -infinity).
                var zeroPullDimension = AdaptStandalone(LoadScrollViewer(), d.Direction, d.ZeroPullSize);
                MoveAndWaitForPosition(zeroPullDimension.Handler.Tracker, d.Pull * -10.0f);
                double zeroPullRatio = ReadRatio(zeroPullDimension.Provider);
                Verify.AreEqual(1.0, zeroPullRatio, Inv($"A zero Visualizer dimension along {d.Direction} reports exactly 1 for a move against the pull direction"));

                // A zero dimension ACROSS the pull direction has no effect: the ratio is still the pulled distance over
                // the (nonzero) dimension along the pull direction, not the full-pull value 1.
                var zeroCrossDimension = AdaptStandalone(LoadScrollViewer(), d.Direction, d.ZeroCrossSize);
                MoveAndWaitForPosition(zeroCrossDimension.Handler.Tracker, d.Pull * (0.6f * d.Dimension));
                VerifyClose(0.6, ReadRatio(zeroCrossDimension.Provider),
                    Inv($"A zero Visualizer dimension across {d.Direction} does not affect the ratio (pulled distance over the pull-axis dimension)"));

                GC.KeepAlive(adapted);
                GC.KeepAlive(zeroSize);
                GC.KeepAlive(zeroPullDimension);
                GC.KeepAlive(zeroCrossDimension);
            }
        }

        [TestMethod]
        [TestProperty("Description", "InteractionRatioChanged is raised for the first change, near 0 and near the execution ratio, and otherwise only every sixth change; the property set is updated on every change.")]
        public void AdaptedProviderThrottlesInteractionRatioChangedOutsideThresholds()
        {
            var scrollViewer = LoadScrollViewer();
            var adapted = AdaptStandalone(scrollViewer, RefreshPullDirection.TopToBottom, new Size((float)c_providerWidth, (float)c_providerHeight));

            // Without a subscriber the change at the execution ratio is still counted as a reported change.
            MoveAndWaitForRatio(adapted, PullDown(0.8), 0.8);

            var raised = new List<double>();
            IRefreshInfoProviderRefreshInteractionRatioChangedHandler ratioHandler = (s, e) => raised.Add(e.InteractionRatio);
            RunOnUIThread.Execute(() => { adapted.Provider.InteractionRatioChanged += ratioHandler; });

            // Each step: ratio, and whether InteractionRatioChanged is expected for it.
            var steps = new[]
            {
                (Ratio: 0.30, Raised: false), // 2nd change since the last report
                (Ratio: 0.35, Raised: false), // 3rd
                (Ratio: 0.40, Raised: false), // 4th
                (Ratio: 0.45, Raised: false), // 5th
                (Ratio: 0.50, Raised: false), // 6th: resets the throttle
                (Ratio: 0.55, Raised: true),  // first change after the reset
                (Ratio: 0.60, Raised: false),
                (Ratio: 0.05, Raised: false), // exactly the tolerance away from 0 is not "near 0"
                (Ratio: 0.04, Raised: true),  // near 0
                (Ratio: 0.70, Raised: false),
                (Ratio: 0.76, Raised: true),  // near the execution ratio (0.8)
                (Ratio: 0.00, Raised: true),  // back to 0
            };

            var expectedRaised = new List<double>();
            foreach (var step in steps)
            {
                MoveAndWaitForRatio(adapted, PullDown(step.Ratio), step.Ratio);
                if (step.Raised)
                {
                    expectedRaised.Add(step.Ratio);
                }

                List<double> raisedSoFar = null;
                RunOnUIThread.Execute(() => { raisedSoFar = raised.ToList(); });
                VerifyRatioList(expectedRaised, raisedSoFar, Inv($"after the move to ratio {step.Ratio}"));
            }

            // After unsubscribing, the handler is no longer called even for a change that is always reported.
            RunOnUIThread.Execute(() => { adapted.Provider.InteractionRatioChanged -= ratioHandler; });
            MoveAndWaitForRatio(adapted, PullDown(0.8), 0.8);
            List<double> raisedAtEnd = null;
            RunOnUIThread.Execute(() => { raisedAtEnd = raised.ToList(); });
            VerifyRatioList(expectedRaised, raisedAtEnd, "after unsubscribing");
            GC.KeepAlive(adapted);
        }

        [TestMethod]
        [TestProperty("Description", "Tracker custom animations and inertia update the interaction ratio but never make the provider interacting for refresh.")]
        public void TrackerInertiaAndCustomAnimationDoNotStartInteractingForRefresh()
        {
            var scrollViewer = LoadScrollViewer();
            var adapted = AdaptStandalone(scrollViewer, RefreshPullDirection.TopToBottom, new Size((float)c_providerWidth, (float)c_providerHeight));

            int interactingChangedCount = 0;
            IRefreshInfoProviderObjectHandler interactingHandler = (s, e) => interactingChangedCount++;
            RunOnUIThread.Execute(() => { adapted.Provider.IsInteractingForRefreshChanged += interactingHandler; });

            // Custom animation state: animate the tracker to a 30% pull. (AdaptStandalone already verified the tracker on
            // the test thread; check it again here so the UI-thread calls below can never see a null tracker.)
            var tracker = adapted.Handler.Tracker;
            Verify.IsNotNull(tracker, "The adapter's InteractionTracker is available.");
            RunOnUIThread.Execute(() =>
            {
                var compositor = tracker.Compositor;
                var animation = compositor.CreateVector3KeyFrameAnimation();
                animation.InsertKeyFrame(1.0f, PullDown(0.3));
                animation.Duration = TimeSpan.FromMilliseconds(150);
                tracker.TryUpdatePositionWithAnimation(animation);
            });
            WaitForCondition(() => Math.Abs(ReadRatioOnUIThread(adapted.Provider) - 0.3) < c_ratioTolerance, "the custom animation to reach a 0.3 ratio");

            // Inertia state: add velocity in the pull direction; the ratio grows beyond the animated value.
            RunOnUIThread.Execute(() => { tracker.TryUpdatePositionWithAdditionalVelocity(new Vector3(0, -600, 0)); });
            WaitForCondition(() => ReadRatioOnUIThread(adapted.Provider) > 0.35, "inertia to move the tracker further");

            // Back to idle at a known position.
            MoveAndWaitForRatio(adapted, PullDown(0.1), 0.1);
            IdleSynchronizer.Wait();

            bool isInteracting = true;
            int interactingChangedAtEnd = -1;
            RunOnUIThread.Execute(() =>
            {
                isInteracting = adapted.Provider.IsInteractingForRefresh;
                interactingChangedAtEnd = interactingChangedCount;
                adapted.Provider.IsInteractingForRefreshChanged -= interactingHandler;
            });

            Verify.IsFalse(isInteracting, "Animations and inertia are not a user interaction for refresh.");
            Verify.AreEqual(0, interactingChangedAtEnd, "IsInteractingForRefreshChanged is not raised by animations or inertia.");
            GC.KeepAlive(adapted);
        }

        [TestMethod]
        [TestProperty("Description", "Adapting a second ScrollViewer with the same adapter detaches the adapter from the first provider; removing one RefreshStarted handler keeps the others.")]
        public void ReAdaptDetachesPreviousProviderFromAdapter()
        {
            ScrollViewer first = null, second = null;
            UIElement firstContent = null, secondContent = null;
            var panelLoaded = new ManualResetEvent(false);
            RoutedEventHandler loadedHandler = (s, e) => panelLoaded.Set();
            StackPanel host = null;
            RunOnUIThread.Execute(() =>
            {
                firstContent = new Border { Height = 300 };
                secondContent = new Border { Height = 300 };
                first = new ScrollViewer { Height = 100, Content = firstContent };
                second = new ScrollViewer { Height = 100, Content = secondContent };
                host = new StackPanel();
                host.Children.Add(first);
                host.Children.Add(second);
                host.Loaded += loadedHandler;
                Content = host;
                Content.UpdateLayout();
            });
            Verify.IsTrue(panelLoaded.WaitOne(c_timeout), "Waiting for the ScrollViewers to load.");
            RunOnUIThread.Execute(() => { host.Loaded -= loadedHandler; });
            IdleSynchronizer.Wait();

            var handler = new RecordingAnimationHandler();
            int firstStarted = 0, secondStarted = 0;
            IRefreshInfoProviderObjectHandler firstStartedHandler = (s, e) => firstStarted++;
            IRefreshInfoProviderObjectHandler secondStartedHandler = (s, e) => secondStarted++;

            bool distinctProviders = false;
            var observations = new Dictionary<string, (int Started, int Completed, object Content)>();
            ScrollViewerIRefreshInfoProviderAdapter adapter = null;
            IRefreshInfoProvider firstProvider = null;

            RunOnUIThread.Execute(() =>
            {
                adapter = new ScrollViewerIRefreshInfoProviderAdapter(RefreshPullDirection.TopToBottom, handler);
                firstProvider = adapter.Adapt(first, new Size((float)c_providerWidth, (float)c_providerHeight));
            });
            Verify.IsNotNull(firstProvider, "Adapt returns an info provider for the first ScrollViewer.");

            IRefreshInfoProvider secondProvider = null;
            RunOnUIThread.Execute(() =>
            {
                firstProvider.RefreshStarted += firstStartedHandler;

                firstProvider.OnRefreshStarted();
                observations["first provider before re-adapt"] = (handler.RefreshRequestedAnimationCalls, handler.RefreshCompletedAnimationCalls, handler.LastRequestedInfoProvider);

                secondProvider = adapter.Adapt(second, new Size((float)c_providerWidth, (float)c_providerHeight));
                distinctProviders = secondProvider != null && !ReferenceEquals(firstProvider, secondProvider);
            });
            Verify.IsNotNull(secondProvider, "Adapt returns an info provider for the second ScrollViewer.");

            RunOnUIThread.Execute(() =>
            {
                firstProvider.OnRefreshStarted();
                firstProvider.OnRefreshCompleted();
                observations["first provider after re-adapt"] = (handler.RefreshRequestedAnimationCalls, handler.RefreshCompletedAnimationCalls, handler.LastRequestedInfoProvider);

                secondProvider.RefreshStarted += secondStartedHandler;
                secondProvider.OnRefreshStarted();
                observations["second provider started"] = (handler.RefreshRequestedAnimationCalls, handler.RefreshCompletedAnimationCalls, handler.LastRequestedInfoProvider);
                secondProvider.OnRefreshCompleted();
                observations["second provider completed"] = (handler.RefreshRequestedAnimationCalls, handler.RefreshCompletedAnimationCalls, handler.LastCompletedInfoProvider);

                // Removing the test's handler leaves the adapter's subscription in place.
                secondProvider.RefreshStarted -= secondStartedHandler;
                secondProvider.OnRefreshStarted();
                observations["second provider after handler removal"] = (handler.RefreshRequestedAnimationCalls, handler.RefreshCompletedAnimationCalls, handler.LastRequestedInfoProvider);

                firstProvider.RefreshStarted -= firstStartedHandler;

                // The adapter must stay alive while its subscriptions are being observed.
                GC.KeepAlive(adapter);
            });

            Verify.IsTrue(distinctProviders, "Adapting another ScrollViewer creates a new provider.");

            var o = observations["first provider before re-adapt"];
            Verify.AreEqual(1, o.Started, "Before re-adapting, the first provider's start reaches the animation handler.");
            Verify.IsTrue(ReferenceEquals(firstContent, o.Content), "The start animation targets the first ScrollViewer's content.");

            o = observations["first provider after re-adapt"];
            Verify.AreEqual(1, o.Started, "After re-adapting, the first provider's start no longer reaches the animation handler.");
            Verify.AreEqual(0, o.Completed, "After re-adapting, the first provider's completion no longer reaches the animation handler.");
            Verify.AreEqual(2, firstStarted, "The first provider still raises RefreshStarted to its other subscribers.");

            o = observations["second provider started"];
            Verify.AreEqual(2, o.Started, "The second provider's start reaches the animation handler.");
            Verify.IsTrue(ReferenceEquals(secondContent, o.Content), "The start animation targets the second ScrollViewer's content.");
            Verify.AreEqual(c_nativeExecutionRatio, handler.LastExecutionRatio, "The start animation uses the provider's execution ratio.");

            o = observations["second provider completed"];
            Verify.AreEqual(1, o.Completed, "The second provider's completion reaches the animation handler.");
            Verify.IsTrue(ReferenceEquals(secondContent, o.Content), "The completion animation targets the second ScrollViewer's content.");

            o = observations["second provider after handler removal"];
            Verify.AreEqual(3, o.Started, "The adapter still receives the second provider's start after the test handler was removed.");
            Verify.AreEqual(1, secondStarted, "The removed handler is not called again.");
        }

        [TestMethod]
        [TestProperty("Description", "PullToRefreshHelperTestApi creates event args that report the supplied values; RefreshRequestedEventArgs completes its deferral once, after every deferral it handed out completes.")]
        public void TestApiEventArgsRoundTripAndDeferralCounting()
        {
            var ratios = new[] { 0.0, 0.5, 1.0, -0.25, 1.75 };
            var reportedRatios = new List<double>();
            var statePairs = new[]
            {
                (Old: RefreshVisualizerState.Idle, New: RefreshVisualizerState.Refreshing),
                (Old: RefreshVisualizerState.Refreshing, New: RefreshVisualizerState.Idle),
                (Old: RefreshVisualizerState.Peeking, New: RefreshVisualizerState.Interacting),
                (Old: RefreshVisualizerState.Interacting, New: RefreshVisualizerState.Pending),
                (Old: RefreshVisualizerState.Pending, New: RefreshVisualizerState.Peeking),
            };
            var reportedStates = new List<(RefreshVisualizerState Old, RefreshVisualizerState New)>();
            int twoDeferralsCompleted = 0, afterFirst = -1, afterSecond = -1;
            int noDeferralCompleted = 0;
            int oneDeferralCompleted = 0, afterOnly = -1;
            int nullStateArgs = 0;
            bool onlyDeferralReturned = false;
            bool twoDeferralsReturned = false;

            RunOnUIThread.Execute(() =>
            {
                foreach (var ratio in ratios)
                {
                    reportedRatios.Add(PullToRefreshHelperTestApi.CreateRefreshInteractionRatioChangedEventArgsInstance(ratio)?.InteractionRatio ?? double.NaN);
                }

                foreach (var pair in statePairs)
                {
                    var args = PullToRefreshHelperTestApi.CreateRefreshStateChangedEventArgsInstance(pair.Old, pair.New);
                    if (args == null)
                    {
                        nullStateArgs++;
                        continue;
                    }
                    reportedStates.Add((args.OldState, args.NewState));
                }

                PullToRefreshHelperTestApi.CreateRefreshRequestedEventArgsInstance(new Deferral(() => noDeferralCompleted++));

                var oneDeferralArgs = PullToRefreshHelperTestApi.CreateRefreshRequestedEventArgsInstance(new Deferral(() => oneDeferralCompleted++));
                var onlyDeferral = oneDeferralArgs?.GetDeferral();
                onlyDeferralReturned = onlyDeferral != null;
                onlyDeferral?.Complete();
                afterOnly = oneDeferralCompleted;
            });

            Verify.AreEqual(0, nullStateArgs, "CreateRefreshStateChangedEventArgsInstance returns args for every state pair.");
            Verify.AreEqual(statePairs.Length, reportedStates.Count, "One state args instance per pair.");
            for (int i = 0; i < ratios.Length; i++)
            {
                Verify.AreEqual(ratios[i], reportedRatios[i], Inv($"InteractionRatio reports the supplied value {ratios[i]} unchanged."));
            }

            for (int i = 0; i < statePairs.Length; i++)
            {
                VerifyStateChange(reportedStates[i], statePairs[i].Old, statePairs[i].New, Inv($"state pair {i}"));
            }

            Verify.IsTrue(onlyDeferralReturned, "RefreshRequestedEventArgs.GetDeferral returns a deferral (single-deferral args).");
            Verify.AreEqual(0, noDeferralCompleted, "Args that handed out no deferral do not complete the underlying deferral by themselves.");

            // Verified before the two-deferral case runs: if handed-out deferrals were not counted, completing a second
            // one would underflow the deferral count and fail-fast the test host on chk builds instead of failing a check.
            Verify.AreEqual(1, afterOnly, "A single handed-out deferral completes the underlying deferral once.");

            RunOnUIThread.Execute(() =>
            {
                var twoDeferralsArgs = PullToRefreshHelperTestApi.CreateRefreshRequestedEventArgsInstance(new Deferral(() => twoDeferralsCompleted++));
                var deferral1 = twoDeferralsArgs?.GetDeferral();
                var deferral2 = twoDeferralsArgs?.GetDeferral();
                twoDeferralsReturned = deferral1 != null && deferral2 != null;
                deferral1?.Complete();
                afterFirst = twoDeferralsCompleted;
                deferral2?.Complete();
                afterSecond = twoDeferralsCompleted;
            });

            Verify.IsTrue(twoDeferralsReturned, "RefreshRequestedEventArgs.GetDeferral returns a deferral each time (two-deferral args).");
            Verify.AreEqual(0, afterFirst, "The underlying deferral is not completed while another handed-out deferral is pending.");
            Verify.AreEqual(1, afterSecond, "The underlying deferral is completed once when the last handed-out deferral completes.");
        }

        // ---------------------------------------------------------------------------------------------------------
        // Helpers
        // ---------------------------------------------------------------------------------------------------------

        private struct PullDirectionObservation
        {
            // Hosting state, captured null-safely on the UI thread and verified on the test thread before any other
            // value of the observation is used.
            public bool PresenterFound;
            public bool VisualizerFound;
            public bool VisualizerHostedByPresenter;
            public int PresenterChildCount;
            public bool IndicatorFound;

            public RefreshPullDirection PullDirection;
            public VerticalAlignment PresenterVerticalAlignment;
            public HorizontalAlignment PresenterHorizontalAlignment;
            public double VisualizerHeight;
            public double VisualizerWidth;
            public float ContentRotationAngle;
        }

        private sealed class AdaptedProvider
        {
            public ScrollViewerIRefreshInfoProviderAdapter Adapter;
            public IRefreshInfoProvider Provider;
            public RecordingAnimationHandler Handler;
        }

        private static string Inv(FormattableString value)
        {
            return FormattableString.Invariant(value);
        }

        private static void VerifyStateChange((RefreshVisualizerState Old, RefreshVisualizerState New) actual, RefreshVisualizerState expectedOld, RefreshVisualizerState expectedNew, string what)
        {
            Verify.AreEqual(expectedOld, actual.Old, "RefreshStateChangedEventArgs.OldState, " + what);
            Verify.AreEqual(expectedNew, actual.New, "RefreshStateChangedEventArgs.NewState, " + what);
        }

        private static void VerifyClose(double expected, double actual, string message)
        {
            Verify.IsTrue(Math.Abs(expected - actual) < c_ratioTolerance,
                Inv($"{message} (expected {expected}, actual {actual})"));
        }

        private static void VerifyRatioList(List<double> expected, List<double> actual, string when)
        {
            string Format(List<double> list) => string.Join(", ", list.Select(v => v.ToString("0.######", CultureInfo.InvariantCulture)));
            Verify.AreEqual(expected.Count, actual.Count, Inv($"Number of InteractionRatioChanged events {when}: expected [{Format(expected)}], actual [{Format(actual)}]"));
            for (int i = 0; i < Math.Min(expected.Count, actual.Count); i++)
            {
                VerifyClose(expected[i], actual[i], Inv($"InteractionRatioChanged event {i} {when}"));
            }
        }

        private RefreshContainer LoadContainer(double width, double height, Func<UIElement> createContent, Action<RefreshContainer> beforeLoad = null)
        {
            RefreshContainer container = null;
            var loaded = new ManualResetEvent(false);
            RoutedEventHandler loadedHandler = (s, e) => loaded.Set();

            RunOnUIThread.Execute(() =>
            {
                container = new RefreshContainer
                {
                    Width = width,
                    Height = height,
                    HorizontalAlignment = HorizontalAlignment.Left,
                    VerticalAlignment = VerticalAlignment.Top,
                    Content = createContent(),
                };
                beforeLoad?.Invoke(container);
                container.Loaded += loadedHandler;
                Content = container;
                Content.UpdateLayout();
            });

            Verify.IsTrue(loaded.WaitOne(c_timeout), "Waiting for RefreshContainer.Loaded.");
            bool hasVisualizer = false;
            RunOnUIThread.Execute(() =>
            {
                container.Loaded -= loadedHandler;
                hasVisualizer = container.Visualizer != null;
            });
            // Every caller uses container.Visualizer inside UI-thread callbacks; fail here instead of crashing the host.
            Verify.IsTrue(hasVisualizer, "A loaded RefreshContainer has a Visualizer (the default one or the app-supplied one).");
            IdleSynchronizer.Wait();
            return container;
        }

        private ScrollViewer LoadScrollViewer()
        {
            ScrollViewer scrollViewer = null;
            var loaded = new ManualResetEvent(false);
            RoutedEventHandler loadedHandler = (s, e) => loaded.Set();
            RunOnUIThread.Execute(() =>
            {
                scrollViewer = (ScrollViewer)CreateScrollViewerContent();
                scrollViewer.Width = 200;
                scrollViewer.Height = 300;
                scrollViewer.Loaded += loadedHandler;
                Content = scrollViewer;
                Content.UpdateLayout();
            });
            Verify.IsTrue(loaded.WaitOne(c_timeout), "Waiting for ScrollViewer.Loaded.");
            RunOnUIThread.Execute(() => { scrollViewer.Loaded -= loadedHandler; });
            IdleSynchronizer.Wait();
            return scrollViewer;
        }

        private static UIElement CreateScrollViewerContent()
        {
            return new ScrollViewer { Content = new Border { Height = 1000 } };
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

        // Returns null when the template part is missing (for example when the template has not been applied).
        private static Grid GetVisualizerPresenter(RefreshContainer container)
        {
            if (VisualTreeHelper.GetChildrenCount(container) == 0)
            {
                return null;
            }

            var root = VisualTreeHelper.GetChild(container, 0) as Panel;
            return root?.Children.OfType<Grid>().FirstOrDefault(g => g.Name == "RefreshVisualizerPresenter");
        }

        private static double VisualizerActualWidth(RefreshContainer container)
        {
            return container.Visualizer?.ActualWidth ?? double.NaN;
        }

        private static double VisualizerActualHeight(RefreshContainer container)
        {
            return container.Visualizer?.ActualHeight ?? double.NaN;
        }

        private static IRefreshInfoProvider GetInfoProvider(RefreshVisualizer visualizer)
        {
            return ((IRefreshVisualizerPrivate)visualizer).InfoProvider;
        }

        // Runs on the UI thread and never throws for a missing presenter, Visualizer or indicator: it records what is
        // missing so that the test thread can fail with a clear message (VerifyObservationHosted) instead of an
        // exception escaping RunOnUIThread and terminating the test host.
        private static PullDirectionObservation ObservePullDirection(RefreshContainer container)
        {
            var presenter = GetVisualizerPresenter(container);
            var visualizer = container.Visualizer;
            var indicator = visualizer?.Content as UIElement;
            return new PullDirectionObservation
            {
                PresenterFound = presenter != null,
                VisualizerFound = visualizer != null,
                VisualizerHostedByPresenter = presenter != null && visualizer != null && ReferenceEquals(presenter, VisualTreeHelper.GetParent(visualizer)),
                PresenterChildCount = presenter?.Children.Count ?? -1,
                IndicatorFound = indicator != null,
                PullDirection = container.PullDirection,
                PresenterVerticalAlignment = presenter?.VerticalAlignment ?? VerticalAlignment.Stretch,
                PresenterHorizontalAlignment = presenter?.HorizontalAlignment ?? HorizontalAlignment.Stretch,
                VisualizerHeight = visualizer?.Height ?? double.NaN,
                VisualizerWidth = visualizer?.Width ?? double.NaN,
                ContentRotationAngle = indicator != null ? ElementCompositionPreview.GetElementVisual(indicator).RotationAngle : float.NaN,
            };
        }

        // Verifies, on the test thread, that the observed Visualizer was hosted by the RefreshVisualizerPresenter as its
        // only child and had applied its template (indicator present) before the observation's values are checked.
        private static void VerifyObservationHosted(PullDirectionObservation observation, string step)
        {
            Verify.IsTrue(observation.PresenterFound, "The RefreshVisualizerPresenter template part exists, " + step);
            Verify.IsTrue(observation.VisualizerFound, "The container has a Visualizer, " + step);
            Verify.IsTrue(observation.VisualizerHostedByPresenter, "The Visualizer is hosted by the RefreshVisualizerPresenter, " + step);
            Verify.AreEqual(1, observation.PresenterChildCount, "The RefreshVisualizerPresenter hosts exactly one child (the Visualizer), " + step);
            Verify.IsTrue(observation.IndicatorFound, "The hosted Visualizer applied its template and has an indicator, " + step);
        }

        private static Vector3 PullDown(double ratio)
        {
            // TopToBottom pulls move the tracker to negative Y; the ratio is relative to the Visualizer height.
            return new Vector3(0, (float)(-ratio * c_providerHeight), 0);
        }

        private static void PrepareTracker(InteractionTracker tracker)
        {
            // The adapter pins the tracker to [0, 0] and relies on overpan during a real manipulation. Widen the range so
            // that programmatic position updates are not clamped.
            tracker.MinPosition = new Vector3(-1000.0f, -1000.0f, 0.0f);
            tracker.MaxPosition = new Vector3(1000.0f, 1000.0f, 0.0f);
        }

        private static void MoveTracker(InteractionTracker tracker, Vector3 position)
        {
            RunOnUIThread.Execute(() => { tracker.TryUpdatePosition(position); });
        }

        private static double ReadRatioOnUIThread(IRefreshInfoProvider provider)
        {
            float value = float.NaN;
            if (provider.CompositionProperties.TryGetScalar(provider.InteractionRatioCompositionProperty, out float scalar) == CompositionGetValueStatus.Succeeded)
            {
                value = scalar;
            }
            return value;
        }

        private static double ReadRatio(IRefreshInfoProvider provider)
        {
            double value = double.NaN;
            RunOnUIThread.Execute(() => { value = ReadRatioOnUIThread(provider); });
            return value;
        }

        private static void MoveAndWaitForPosition(InteractionTracker tracker, Vector3 position)
        {
            MoveTracker(tracker, position);
            WaitForCondition(() => Vector3.Distance(tracker.Position, position) < 0.01f,
                Inv($"the InteractionTracker to reach ({position.X}, {position.Y})"));
            // The owner callback (ValuesChanged) for this position is delivered on the UI thread; let it run.
            IdleSynchronizer.Wait();
        }

        private static void MoveAndWaitForRatio(AdaptedProvider adapted, Vector3 position, double expectedRatio)
        {
            MoveTracker(adapted.Handler.Tracker, position);
            WaitForCondition(() => Math.Abs(ReadRatioOnUIThread(adapted.Provider) - expectedRatio) < c_ratioTolerance,
                Inv($"the published interaction ratio to become {expectedRatio} after moving the tracker to ({position.X}, {position.Y})"));
        }

        private static void WaitForCondition(Func<bool> conditionOnUIThread, string description)
        {
            var deadline = DateTime.UtcNow + c_timeout;
            while (true)
            {
                bool met = false;
                RunOnUIThread.Execute(() => { met = conditionOnUIThread(); });
                if (met)
                {
                    return;
                }

                if (DateTime.UtcNow > deadline)
                {
                    Verify.Fail("Timed out waiting for " + description);
                    return;
                }

                IdleSynchronizer.Wait();
            }
        }

        private AdaptedProvider AdaptStandalone(ScrollViewer scrollViewer, RefreshPullDirection direction, Size visualizerSize)
        {
            var adapted = new AdaptedProvider { Handler = new RecordingAnimationHandler() };
            RunOnUIThread.Execute(() =>
            {
                adapted.Adapter = new ScrollViewerIRefreshInfoProviderAdapter(direction, adapted.Handler);
                adapted.Provider = adapted.Adapter.Adapt(scrollViewer, visualizerSize);
                adapted.Adapter.SetAnimations(scrollViewer);
            });
            Verify.IsNotNull(adapted.Provider, "Adapt returns an info provider.");
            Verify.IsNotNull(adapted.Handler.Tracker, "SetAnimations hands the adapter's InteractionTracker to the animation handler.");

            // Only touch the tracker once it is known to exist (a null tracker must fail above, not crash the UI thread).
            RunOnUIThread.Execute(() => { PrepareTracker(adapted.Handler.Tracker); });
            return adapted;
        }

        // Records the calls ScrollViewerIRefreshInfoProviderAdapter makes on its animation handler.
        private partial class RecordingAnimationHandler : IAdapterAnimationHandler
        {
            public InteractionTracker Tracker { get; private set; }
            public int InteractionTrackerAnimationCalls { get; private set; }
            public UIElement LastRefreshVisualizer { get; private set; }
            public UIElement LastInfoProvider { get; private set; }

            public int RefreshRequestedAnimationCalls { get; private set; }
            public UIElement LastRequestedRefreshVisualizer { get; private set; }
            public UIElement LastRequestedInfoProvider { get; private set; }
            public double LastExecutionRatio { get; private set; } = double.NaN;

            public int RefreshCompletedAnimationCalls { get; private set; }
            public UIElement LastCompletedRefreshVisualizer { get; private set; }
            public UIElement LastCompletedInfoProvider { get; private set; }

            public void InteractionTrackerAnimation(UIElement refreshVisualizer, UIElement infoProvider, InteractionTracker interactionTracker)
            {
                InteractionTrackerAnimationCalls++;
                LastRefreshVisualizer = refreshVisualizer;
                LastInfoProvider = infoProvider;
                Tracker = interactionTracker;
            }

            public void RefreshRequestedAnimation(UIElement refreshVisualizer, UIElement infoProvider, double executionRatio)
            {
                RefreshRequestedAnimationCalls++;
                LastRequestedRefreshVisualizer = refreshVisualizer;
                LastRequestedInfoProvider = infoProvider;
                LastExecutionRatio = executionRatio;
            }

            public void RefreshCompletedAnimation(UIElement refreshVisualizer, UIElement infoProvider)
            {
                RefreshCompletedAnimationCalls++;
                LastCompletedRefreshVisualizer = refreshVisualizer;
                LastCompletedInfoProvider = infoProvider;
            }
        }

        // An app-supplied adapter that records its calls and returns a fixed provider (or null).
        private partial class RecordingAdapter : IRefreshInfoProviderAdapter
        {
            private readonly IRefreshInfoProvider _result;

            public RecordingAdapter(IRefreshInfoProvider result)
            {
                _result = result;
            }

            public int AdaptFromTreeCalls { get; private set; }
            public UIElement LastRoot { get; private set; }
            public Size LastVisualizerSize { get; private set; } = Size.Empty;
            public int SetAnimationsCalls { get; private set; }
            public UIElement LastAnimatedContainer { get; private set; }

            public IRefreshInfoProvider AdaptFromTree(UIElement root, Size visualizerSize)
            {
                AdaptFromTreeCalls++;
                LastRoot = root;
                LastVisualizerSize = visualizerSize;
                return _result;
            }

            public void SetAnimations(UIElement refreshVisualizerAnimatableContainer)
            {
                SetAnimationsCalls++;
                LastAnimatedContainer = refreshVisualizerAnimatableContainer;
            }
        }

        // The info provider grid used by most tests (see RefreshContainerCoverageProviderGrid).
        private partial class ProviderGrid : RefreshContainerCoverageProviderGrid
        {
            public ProviderGrid(Compositor compositor) : base(compositor)
            {
            }
        }
    }

    // A UI element that is itself an info provider, as an app could place in RefreshContainer content or use as the
    // Root of a RefreshContainer template. It raises InteractionRatioChanged with args created by the product's
    // PullToRefreshHelperTestApi and counts subscribers. It is public, top-level and Bindable so that XamlReader can
    // create it from template markup.
    [Microsoft.UI.Xaml.Data.Bindable]
    public partial class RefreshContainerCoverageProviderGrid : Grid, IRefreshInfoProvider
    {
        private CompositionPropertySet _compositionProperties;
        private IRefreshInfoProviderRefreshInteractionRatioChangedHandler _interactionRatioChanged;

        public RefreshContainerCoverageProviderGrid() : this(null)
        {
        }

        public RefreshContainerCoverageProviderGrid(Compositor compositor)
        {
            if (compositor != null)
            {
                _compositionProperties = compositor.CreatePropertySet();
                _compositionProperties.InsertScalar(RefreshContainerCoverageTests.c_interactionRatioProperty, 0.0f);
            }
        }

        public int InteractionRatioChangedSubscriberCount { get; private set; }

        public void RaiseInteractionRatio(double ratio)
        {
            _compositionProperties?.InsertScalar(RefreshContainerCoverageTests.c_interactionRatioProperty, (float)ratio);
            _interactionRatioChanged?.Invoke(this, PullToRefreshHelperTestApi.CreateRefreshInteractionRatioChangedEventArgsInstance(ratio));
        }

        public double ExecutionRatio => RefreshContainerCoverageTests.c_nativeExecutionRatio;

        public CompositionPropertySet CompositionProperties
        {
            get
            {
                if (_compositionProperties == null)
                {
                    _compositionProperties = ElementCompositionPreview.GetElementVisual(this).Compositor.CreatePropertySet();
                    _compositionProperties.InsertScalar(RefreshContainerCoverageTests.c_interactionRatioProperty, 0.0f);
                }
                return _compositionProperties;
            }
        }

        public string InteractionRatioCompositionProperty => RefreshContainerCoverageTests.c_interactionRatioProperty;

        public bool IsInteractingForRefresh => false;

        public event IRefreshInfoProviderRefreshInteractionRatioChangedHandler InteractionRatioChanged
        {
            add
            {
                _interactionRatioChanged += value;
                InteractionRatioChangedSubscriberCount++;
            }
            remove
            {
                _interactionRatioChanged -= value;
                InteractionRatioChangedSubscriberCount--;
            }
        }

#pragma warning disable CS0067 // These events are part of the interface; this provider never raises them.
        public event IRefreshInfoProviderObjectHandler IsInteractingForRefreshChanged;
        public event IRefreshInfoProviderObjectHandler RefreshStarted;
        public event IRefreshInfoProviderObjectHandler RefreshCompleted;
#pragma warning restore CS0067

        public void OnRefreshStarted()
        {
        }

        public void OnRefreshCompleted()
        {
        }
    }
}
