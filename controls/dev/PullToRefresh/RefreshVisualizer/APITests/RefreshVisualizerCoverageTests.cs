// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections.Generic;
using System.Linq;
using System.Numerics;
using System.Threading;

using MUXControlsTestApp.Utilities;

using Microsoft.UI.Composition;
using Microsoft.UI.Private.Controls;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Hosting;
using Microsoft.UI.Xaml.Media;
using Windows.Foundation;
using Common;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
#if CSWINRT3_0
    using RefreshVisualizerRefreshStateChangedHandler = global::System.EventHandler<RefreshVisualizer, RefreshStateChangedEventArgs>;
    using RefreshVisualizerRefreshRequestedHandler = global::System.EventHandler<RefreshVisualizer, RefreshRequestedEventArgs>;
    using IRefreshInfoProviderRefreshInteractionRatioChangedHandler = global::System.EventHandler<IRefreshInfoProvider, RefreshInteractionRatioChangedEventArgs>;
    using IRefreshInfoProviderObjectHandler = global::System.EventHandler<IRefreshInfoProvider, object>;
#else
    using RefreshVisualizerRefreshStateChangedHandler = global::Windows.Foundation.TypedEventHandler<RefreshVisualizer, RefreshStateChangedEventArgs>;
    using RefreshVisualizerRefreshRequestedHandler = global::Windows.Foundation.TypedEventHandler<RefreshVisualizer, RefreshRequestedEventArgs>;
    using IRefreshInfoProviderRefreshInteractionRatioChangedHandler = global::Windows.Foundation.TypedEventHandler<IRefreshInfoProvider, RefreshInteractionRatioChangedEventArgs>;
    using IRefreshInfoProviderObjectHandler = global::Windows.Foundation.TypedEventHandler<IRefreshInfoProvider, object>;
#endif

    // Covers RefreshVisualizer's indicator hosting, orientation, state machine and refresh-translation logic, driven
    // through the info provider that the visualizer subscribes to (the RefreshInfoProviderImpl test double of
    // RefreshVisualizerTests.cs). Observations are captured on the UI thread and verified on the test thread so that a
    // failed check does not end a UI-thread callback early.
    [TestClass]
    public partial class RefreshVisualizerCoverageTests : ApiTestBase
    {
        private static readonly TimeSpan c_timeout = TimeSpan.FromMilliseconds(5000);

        // Deliberately not square, so that width and height cannot be confused.
        private const double c_visualizerWidth = 200.0;
        private const double c_visualizerHeight = 100.0;

        // Differs from the 0.8 default so that an execution ratio read from the provider cannot be mistaken for it, and is
        // exactly representable as a float so that the boundary can be reported exactly.
        private const double c_providerExecutionRatio = 0.75;

        // Opacity of the indicator while it is not highlighted (Idle and Interacting), and while it is (the other states).
        private const float c_dimmedOpacity = 0.4f;
        private const float c_highlightedOpacity = 1.0f;

        private const float c_halfPi = (float)(Math.PI / 2.0);
        private const float c_tolerance = 0.0001f;

        // Half of c_providerExecutionRatio. Animated values are read back from the compositor in single precision.
        private const float c_halfExecutionRatio = 0.375f;
        private const float c_animationTolerance = 0.01f;

        private static readonly RefreshPullDirection[] c_allPullDirections =
        {
            RefreshPullDirection.TopToBottom,
            RefreshPullDirection.BottomToTop,
            RefreshPullDirection.LeftToRight,
            RefreshPullDirection.RightToLeft,
        };

        [TestMethod]
        [TestProperty("Description", "Orientation selects the indicator's rotation; Auto follows the pull direction and the explicit orientations ignore it.")]
        public void OrientationSelectsIndicatorRotation()
        {
            var visualizer = LoadVisualizer();

            var observations = new List<(RefreshPullDirection Direction, RefreshVisualizerOrientation Orientation, float Angle, RefreshVisualizerOrientation Readback)>();

            RunOnUIThread.Execute(() =>
            {
                foreach (var direction in c_allPullDirections)
                {
                    ((IRefreshVisualizerPrivate)visualizer).SetInternalPullDirection(direction);
                    foreach (var orientation in new[]
                    {
                        RefreshVisualizerOrientation.Auto,
                        RefreshVisualizerOrientation.Normal,
                        RefreshVisualizerOrientation.Rotate90DegreesCounterclockwise,
                        RefreshVisualizerOrientation.Rotate270DegreesCounterclockwise,
                    })
                    {
                        visualizer.Orientation = orientation;
                        observations.Add((direction, orientation, ElementCompositionPreview.GetElementVisual((UIElement)visualizer.Content).RotationAngle, visualizer.Orientation));
                    }
                }
            });

            float AngleOf(RefreshPullDirection direction, RefreshVisualizerOrientation orientation)
            {
                var match = observations.Single(o => o.Direction == direction && o.Orientation == orientation);
                Verify.AreEqual(orientation, match.Readback, "The Orientation property returns the value that was set.");
                return match.Angle;
            }

            float rotate90 = AngleOf(RefreshPullDirection.TopToBottom, RefreshVisualizerOrientation.Rotate90DegreesCounterclockwise);
            float rotate270 = AngleOf(RefreshPullDirection.TopToBottom, RefreshVisualizerOrientation.Rotate270DegreesCounterclockwise);
            VerifyAngle(c_halfPi, rotate90, "The 90 degree orientation rotates the indicator by +pi/2.");
            VerifyAngle(-c_halfPi, rotate270, "The 270 degree orientation rotates the indicator by -pi/2.");

            foreach (var direction in c_allPullDirections)
            {
                VerifyAngle(0.0f, AngleOf(direction, RefreshVisualizerOrientation.Normal), Inv($"Normal orientation does not rotate the indicator, pull direction {direction}."));
                VerifyAngle(rotate90, AngleOf(direction, RefreshVisualizerOrientation.Rotate90DegreesCounterclockwise), Inv($"The 90 degree orientation does not depend on the pull direction {direction}."));
                VerifyAngle(rotate270, AngleOf(direction, RefreshVisualizerOrientation.Rotate270DegreesCounterclockwise), Inv($"The 270 degree orientation does not depend on the pull direction {direction}."));
            }

            VerifyAngle(0.0f, AngleOf(RefreshPullDirection.TopToBottom, RefreshVisualizerOrientation.Auto), "Auto does not rotate the indicator for a top-to-bottom pull.");
            VerifyAngle(0.0f, AngleOf(RefreshPullDirection.BottomToTop, RefreshVisualizerOrientation.Auto), "Auto does not rotate the indicator for a bottom-to-top pull.");
            VerifyAngle(rotate270, AngleOf(RefreshPullDirection.LeftToRight, RefreshVisualizerOrientation.Auto), "Auto rotates the indicator like the 270 degree orientation for a left-to-right pull.");
            VerifyAngle(rotate90, AngleOf(RefreshPullDirection.RightToLeft, RefreshVisualizerOrientation.Auto), "Auto rotates the indicator like the 90 degree orientation for a right-to-left pull.");
        }

        [TestMethod]
        [TestProperty("Description", "Content supplied before the template is applied is kept, hosted centered in the template root and replaceable; clearing it restores the default refresh icon.")]
        public void ContentIsHostedCenteredAndFallsBackToDefaultIndicator()
        {
            Border initialContent = null;
            var visualizer = LoadVisualizer(v =>
            {
                initialContent = new Border { Width = 20, Height = 20 };
                v.Content = initialContent;
            });

            ContentHosting initial = null;
            RunOnUIThread.Execute(() => { initial = ObserveHosting(visualizer, initialContent); });

            Border replacement = null;
            ContentHosting replaced = null;
            RunOnUIThread.Execute(() =>
            {
                replacement = new Border { Width = 10, Height = 10 };
                visualizer.Content = replacement;
                replaced = ObserveHosting(visualizer, replacement);
            });

            ContentHosting oldContentAfterReplace = null;
            DefaultIndicator cleared = null;
            RunOnUIThread.Execute(() =>
            {
                oldContentAfterReplace = ObserveHosting(visualizer, initialContent);
                visualizer.Content = null;
                cleared = ObserveDefaultIndicator(visualizer);
            });

            Verify.IsTrue(initial.IsContent, "Content that was set before the template was applied is still the Content.");
            Verify.IsTrue(initial.ParentIsRoot, "Content set before the template was applied is hosted by the template root.");
            Verify.AreEqual(0, initial.IndexInRoot, "The indicator is the first child of the template root.");
            Verify.AreEqual(1, initial.RootChildCount, "The template root hosts only the indicator.");
            Verify.AreEqual(HorizontalAlignment.Center, initial.HorizontalAlignment, "The indicator is centered horizontally.");
            Verify.AreEqual(VerticalAlignment.Center, initial.VerticalAlignment, "The indicator is centered vertically.");

            Verify.IsTrue(replaced.IsContent, "The replacement is the Content.");
            Verify.IsTrue(replaced.ParentIsRoot, "The replacement is hosted by the template root.");
            Verify.AreEqual(1, replaced.RootChildCount, "Replacing the Content leaves a single indicator in the template root.");
            Verify.AreEqual(HorizontalAlignment.Center, replaced.HorizontalAlignment, "The replacement is centered horizontally.");
            Verify.AreEqual(VerticalAlignment.Center, replaced.VerticalAlignment, "The replacement is centered vertically.");
            Verify.IsFalse(oldContentAfterReplace.ParentIsRoot, "The replaced content is no longer hosted by the template root.");

            Verify.IsTrue(cleared.ContentIsNull, "Clearing the Content leaves Content null.");
            Verify.AreEqual(1, cleared.RootChildCount, "Clearing the Content leaves a single indicator in the template root.");
            Verify.IsTrue(cleared.IsSymbolIcon, "Without Content the visualizer hosts a default SymbolIcon.");
            Verify.AreEqual(Symbol.Refresh, cleared.Symbol, "The default indicator is the Refresh symbol.");
            Verify.AreEqual(30.0, cleared.Width, "The default indicator is 30 DIPs wide.");
            Verify.AreEqual(30.0, cleared.Height, "The default indicator is 30 DIPs tall.");
            Verify.AreEqual(HorizontalAlignment.Center, cleared.HorizontalAlignment, "The default indicator is centered horizontally.");
            Verify.AreEqual(VerticalAlignment.Center, cleared.VerticalAlignment, "The default indicator is centered vertically.");
        }

        [TestMethod]
        [TestProperty("Description", "Interaction ratio and interaction state reported by the info provider move the visualizer through Idle, Interacting, Pending and Peeking, with the indicator highlighted only in Peeking and Pending.")]
        public void InteractionRatioDrivesStateAndIndicatorOpacity()
        {
            var visualizer = LoadVisualizer();
            var provider = AttachProvider(visualizer);

            var stateChanges = new List<(RefreshVisualizerState Old, RefreshVisualizerState New)>();
            var steps = new List<Step>();
            RefreshVisualizerRefreshStateChangedHandler stateHandler = (s, e) => stateChanges.Add((e.OldState, e.NewState));

            RunOnUIThread.Execute(() =>
            {
                visualizer.RefreshStateChanged += stateHandler;
                try
                {
                    Record(steps, visualizer, "initial", RefreshVisualizerState.Idle);

                    // Interacting at ratio 0 does not change the state until the ratio moves.
                    SetInteracting(provider, true);
                    Record(steps, visualizer, "interaction starts", RefreshVisualizerState.Idle);
                    RaiseRatio(provider, 0.0f);
                    Record(steps, visualizer, "ratio zero from zero", RefreshVisualizerState.Idle);

                    // From zero, the execution ratio itself is below Pending: only a ratio above it jumps there.
                    RaiseRatio(provider, (float)c_providerExecutionRatio);
                    Record(steps, visualizer, "exactly the execution ratio from zero", RefreshVisualizerState.Interacting);
                    RaiseRatio(provider, 0.0f);
                    Record(steps, visualizer, "back to zero from the execution ratio", RefreshVisualizerState.Idle);

                    RaiseRatio(provider, 0.3f);
                    Record(steps, visualizer, "0.3 from zero", RefreshVisualizerState.Interacting);
                    RaiseRatio(provider, 0.9f);
                    Record(steps, visualizer, "0.9 beyond the execution ratio", RefreshVisualizerState.Pending);
                    RaiseRatio(provider, 0.5f);
                    Record(steps, visualizer, "back to 0.5", RefreshVisualizerState.Interacting);

                    // The execution ratio itself is not enough to become Pending, anything above it is.
                    RaiseRatio(provider, (float)c_providerExecutionRatio);
                    Record(steps, visualizer, "exactly the execution ratio from Interacting", RefreshVisualizerState.Interacting);
                    RaiseRatio(provider, 0.76f);
                    Record(steps, visualizer, "just above the execution ratio", RefreshVisualizerState.Pending);
                    RaiseRatio(provider, (float)c_providerExecutionRatio);
                    Record(steps, visualizer, "exactly the execution ratio from Pending", RefreshVisualizerState.Interacting);

                    RaiseRatio(provider, 0.0f);
                    Record(steps, visualizer, "back to zero", RefreshVisualizerState.Idle);

                    // A jump past the execution ratio on the first change goes straight to Pending.
                    RaiseRatio(provider, 0.8f);
                    Record(steps, visualizer, "0.8 from zero", RefreshVisualizerState.Pending);
                    RaiseRatio(provider, 0.2f);
                    Record(steps, visualizer, "Pending back to 0.2", RefreshVisualizerState.Interacting);

                    // The user lets go at 0.2: the visualizer goes back to Idle but remembers the ratio, so a new
                    // interaction that continues from a non-zero ratio peeks instead of interacting, except that a ratio
                    // of exactly zero stays Idle.
                    SetInteracting(provider, false);
                    Record(steps, visualizer, "released while Interacting", RefreshVisualizerState.Idle);
                    SetInteracting(provider, true);
                    RaiseRatio(provider, 0.0f);
                    Record(steps, visualizer, "ratio zero after a non-zero ratio while interacting from Idle", RefreshVisualizerState.Idle);
                    RaiseRatio(provider, 0.3f);
                    Record(steps, visualizer, "0.3 from zero again", RefreshVisualizerState.Interacting);
                    SetInteracting(provider, false);
                    Record(steps, visualizer, "released again while Interacting", RefreshVisualizerState.Idle);
                    SetInteracting(provider, true);
                    RaiseRatio(provider, 0.4f);
                    Record(steps, visualizer, "non-zero ratio while interacting from Idle", RefreshVisualizerState.Peeking);
                    RaiseRatio(provider, 0.9f);
                    Record(steps, visualizer, "Peeking stays Peeking beyond the execution ratio", RefreshVisualizerState.Peeking);
                    SetInteracting(provider, false);
                    Record(steps, visualizer, "released while Peeking", RefreshVisualizerState.Idle);

                    // Without an interaction the visualizer only distinguishes Peeking from Idle.
                    RaiseRatio(provider, 0.5f);
                    Record(steps, visualizer, "ratio above zero without interaction", RefreshVisualizerState.Peeking);
                    RaiseRatio(provider, 0.9f);
                    Record(steps, visualizer, "ratio beyond the execution ratio without interaction", RefreshVisualizerState.Peeking);
                    RaiseRatio(provider, 0.0f);
                    Record(steps, visualizer, "ratio zero without interaction", RefreshVisualizerState.Idle);
                }
                finally
                {
                    visualizer.RefreshStateChanged -= stateHandler;
                }
            });

            VerifySteps(steps);

            var expectedTransitions = new List<(RefreshVisualizerState Old, RefreshVisualizerState New)>();
            for (int i = 1; i < steps.Count; i++)
            {
                if (steps[i].Expected != steps[i - 1].Expected)
                {
                    expectedTransitions.Add((steps[i - 1].Expected, steps[i].Expected));
                }
            }

            Verify.AreEqual(expectedTransitions.Count, stateChanges.Count, "RefreshStateChanged is raised once per state change.");
            for (int i = 0; i < Math.Min(expectedTransitions.Count, stateChanges.Count); i++)
            {
                VerifyStateChange(stateChanges[i], expectedTransitions[i].Old, expectedTransitions[i].New, Inv($"transition {i}"));
            }
        }

        [TestMethod]
        [TestProperty("Description", "Pulling past the execution ratio and letting go requests a refresh in every pull direction: the provider is notified, RefreshRequested is raised, and completing the deferral returns to Idle.")]
        public void ReleasingAPendingPullRefreshesInEveryPullDirection()
        {
            var visualizer = LoadVisualizer();

            var results = new List<CycleResult>();
            var stateChanges = new List<(RefreshVisualizerState Old, RefreshVisualizerState New)>();
            RefreshVisualizerRefreshStateChangedHandler stateHandler = (s, e) => stateChanges.Add((e.OldState, e.NewState));

            foreach (var direction in c_allPullDirections)
            {
                var provider = AttachProvider(visualizer, direction);
                var result = new CycleResult { Direction = direction };
                results.Add(result);
                stateChanges.Clear();

                Deferral deferral = null;
                object sender = null;
                RefreshVisualizerRefreshRequestedHandler requestedHandler = (s, e) =>
                {
                    result.RefreshRequestedCount++;
                    sender = s;
                    deferral = e.GetDeferral();
                };

                RunOnUIThread.Execute(() =>
                {
                    visualizer.RefreshStateChanged += stateHandler;
                    visualizer.RefreshRequested += requestedHandler;
                    try
                    {
                        // The visualizer remembers the previous direction's last ratio: start from zero.
                        RaiseRatio(provider, 0.0f);
                        SetInteracting(provider, true);
                        RaiseRatio(provider, 0.3f);
                        result.AfterPull = visualizer.State;
                        RaiseRatio(provider, 0.9f);
                        result.AfterPullPastExecutionRatio = visualizer.State;
                        result.StartedCallsBeforeRelease = provider.OnRefreshStartedCalls;

                        SetInteracting(provider, false);
                        result.AfterRelease = visualizer.State;
                        result.StartedCallsAfterRelease = provider.OnRefreshStartedCalls;
                        result.CompletedCallsAfterRelease = provider.OnRefreshCompletedCalls;
                        result.SenderIsVisualizer = ReferenceEquals(visualizer, sender);

                        deferral?.Complete();
                        result.AfterComplete = visualizer.State;
                        result.CompletedCallsAfterComplete = provider.OnRefreshCompletedCalls;
                        result.Transitions = stateChanges.ToList();
                    }
                    finally
                    {
                        visualizer.RefreshStateChanged -= stateHandler;
                        visualizer.RefreshRequested -= requestedHandler;
                    }
                });
            }

            foreach (var result in results)
            {
                string when = Inv($"pull direction {result.Direction}");
                Verify.AreEqual(RefreshVisualizerState.Interacting, result.AfterPull, "Pulling below the execution ratio is Interacting, " + when);
                Verify.AreEqual(RefreshVisualizerState.Pending, result.AfterPullPastExecutionRatio, "Pulling past the execution ratio is Pending, " + when);
                Verify.AreEqual(0, result.StartedCallsBeforeRelease, "The provider is not told about a refresh before the user lets go, " + when);
                Verify.AreEqual(RefreshVisualizerState.Refreshing, result.AfterRelease, "Letting go while Pending starts the refresh, " + when);
                Verify.AreEqual(1, result.StartedCallsAfterRelease, "The provider is notified once that the refresh started, " + when);
                Verify.AreEqual(0, result.CompletedCallsAfterRelease, "The refresh does not complete while its deferral is pending, " + when);
                Verify.AreEqual(1, result.RefreshRequestedCount, "RefreshRequested is raised once, " + when);
                Verify.IsTrue(result.SenderIsVisualizer, "RefreshRequested is raised by the visualizer, " + when);
                Verify.AreEqual(RefreshVisualizerState.Idle, result.AfterComplete, "Completing the deferral returns to Idle, " + when);
                Verify.AreEqual(1, result.CompletedCallsAfterComplete, "The provider is notified once that the refresh completed, " + when);

                Verify.AreEqual(4, result.Transitions.Count, "Exactly four state changes happened, " + when);
                if (result.Transitions.Count == 4)
                {
                    VerifyStateChange(result.Transitions[0], RefreshVisualizerState.Idle, RefreshVisualizerState.Interacting, "first transition, " + when);
                    VerifyStateChange(result.Transitions[1], RefreshVisualizerState.Interacting, RefreshVisualizerState.Pending, "second transition, " + when);
                    VerifyStateChange(result.Transitions[2], RefreshVisualizerState.Pending, RefreshVisualizerState.Refreshing, "third transition, " + when);
                    VerifyStateChange(result.Transitions[3], RefreshVisualizerState.Refreshing, RefreshVisualizerState.Idle, "fourth transition, " + when);
                }
            }
        }

        [TestMethod]
        [TestProperty("Description", "Letting go while Interacting or Peeking returns to Idle without refreshing, and a running refresh is not interrupted by interaction or ratio changes.")]
        public void ReleaseOutcomesDependOnState()
        {
            var visualizer = LoadVisualizer();
            var provider = AttachProvider(visualizer);

            var steps = new List<Step>();
            Deferral deferral = null;
            int refreshRequestedCount = 0;
            RefreshVisualizerRefreshRequestedHandler requestedHandler = (s, e) =>
            {
                refreshRequestedCount++;
                deferral = e.GetDeferral();
            };

            int startedAfterInteractingRelease = -1;
            int requestedAfterInteractingRelease = -1;
            int startedAfterPeekingRelease = -1;
            int requestedAfterPeekingRelease = -1;
            int startedWhileRefreshing = -1;
            int completedWhileRefreshing = -1;
            int completedAfterDeferral = -1;

            RunOnUIThread.Execute(() =>
            {
                visualizer.RefreshRequested += requestedHandler;
                try
                {
                    // Interacting -> release -> Idle.
                    SetInteracting(provider, true);
                    RaiseRatio(provider, 0.3f);
                    Record(steps, visualizer, "interacting", RefreshVisualizerState.Interacting);
                    SetInteracting(provider, false);
                    Record(steps, visualizer, "released while Interacting", RefreshVisualizerState.Idle);
                    startedAfterInteractingRelease = provider.OnRefreshStartedCalls;
                    requestedAfterInteractingRelease = refreshRequestedCount;

                    // Peeking -> release -> Idle.
                    SetInteracting(provider, true);
                    RaiseRatio(provider, 0.4f);
                    Record(steps, visualizer, "peeking", RefreshVisualizerState.Peeking);
                    SetInteracting(provider, false);
                    Record(steps, visualizer, "released while Peeking", RefreshVisualizerState.Idle);
                    startedAfterPeekingRelease = provider.OnRefreshStartedCalls;
                    requestedAfterPeekingRelease = refreshRequestedCount;

                    // Start a refresh explicitly and keep it running.
                    RaiseRatio(provider, 0.0f);
                    visualizer.RequestRefresh();
                    Record(steps, visualizer, "refresh requested", RefreshVisualizerState.Refreshing);

                    // Ratio changes and interaction changes do not interrupt it, whether or not the user is interacting.
                    RaiseRatio(provider, 0.5f);
                    Record(steps, visualizer, "ratio while Refreshing", RefreshVisualizerState.Refreshing);
                    SetInteracting(provider, false);
                    Record(steps, visualizer, "no interaction while Refreshing", RefreshVisualizerState.Refreshing);
                    SetInteracting(provider, true);
                    RaiseRatio(provider, 0.9f);
                    Record(steps, visualizer, "ratio while interacting and Refreshing", RefreshVisualizerState.Refreshing);
                    RaiseRatio(provider, 0.0f);
                    Record(steps, visualizer, "ratio zero while interacting and Refreshing", RefreshVisualizerState.Refreshing);
                    SetInteracting(provider, false);
                    Record(steps, visualizer, "interaction ends while Refreshing", RefreshVisualizerState.Refreshing);
                    startedWhileRefreshing = provider.OnRefreshStartedCalls;
                    completedWhileRefreshing = provider.OnRefreshCompletedCalls;

                    deferral?.Complete();
                    Record(steps, visualizer, "deferral completed", RefreshVisualizerState.Idle);
                    completedAfterDeferral = provider.OnRefreshCompletedCalls;
                }
                finally
                {
                    visualizer.RefreshRequested -= requestedHandler;
                }
            });

            VerifySteps(steps);
            Verify.AreEqual(0, startedAfterInteractingRelease, "Letting go while Interacting does not start a refresh.");
            Verify.AreEqual(0, requestedAfterInteractingRelease, "Letting go while Interacting does not raise RefreshRequested.");
            Verify.AreEqual(0, startedAfterPeekingRelease, "Letting go while Peeking does not start a refresh.");
            Verify.AreEqual(0, requestedAfterPeekingRelease, "Letting go while Peeking does not raise RefreshRequested.");
            Verify.AreEqual(1, startedWhileRefreshing, "Only the explicit request started a refresh.");
            Verify.AreEqual(0, completedWhileRefreshing, "The refresh did not complete before its deferral did.");
            Verify.AreEqual(1, refreshRequestedCount, "RefreshRequested was raised once, for the explicit request.");
            Verify.AreEqual(1, completedAfterDeferral, "Completing the deferral notified the provider once.");
        }

        [TestMethod]
        [TestProperty("Description", "While Refreshing the indicator is offset away from the edge it was pulled from, by half of the part of the visualizer that the execution ratio leaves, or by the whole size without a provider.")]
        public void RefreshingIndicatorOffsetFollowsPullDirectionAndExecutionRatio()
        {
            var visualizer = LoadVisualizer();

            var observations = new List<(RefreshPullDirection Direction, bool WithProvider, IndicatorObservation Refreshing, IndicatorObservation AfterRefresh)>();
            double rootWidth = double.NaN;
            double rootHeight = double.NaN;

            Deferral deferral = null;
            RefreshVisualizerRefreshRequestedHandler requestedHandler = (s, e) => deferral = e.GetDeferral();
            RunOnUIThread.Execute(() => { visualizer.RefreshRequested += requestedHandler; });

            try
            {
                foreach (bool withProvider in new[] { true, false })
                {
                    foreach (var direction in c_allPullDirections)
                    {
                        if (withProvider)
                        {
                            AttachProvider(visualizer, direction);
                        }
                        else
                        {
                            RunOnUIThread.Execute(() =>
                            {
                                ((IRefreshVisualizerPrivate)visualizer).InfoProvider = null;
                                ((IRefreshVisualizerPrivate)visualizer).SetInternalPullDirection(direction);
                            });
                        }

                        IndicatorObservation refreshing = null;
                        IndicatorObservation afterRefresh = null;
                        RunOnUIThread.Execute(() =>
                        {
                            var root = (FrameworkElement)VisualTreeHelper.GetChild(visualizer, 0);
                            rootWidth = root.ActualWidth;
                            rootHeight = root.ActualHeight;

                            deferral = null;
                            visualizer.RequestRefresh();
                            refreshing = Observe(visualizer);
                            deferral?.Complete();
                            afterRefresh = Observe(visualizer);
                        });
                        observations.Add((direction, withProvider, refreshing, afterRefresh));
                    }
                }
            }
            finally
            {
                RunOnUIThread.Execute(() => { visualizer.RefreshRequested -= requestedHandler; });
            }

            Verify.AreEqual(c_visualizerWidth, rootWidth, "The template root fills the visualizer's width.");
            Verify.AreEqual(c_visualizerHeight, rootHeight, "The template root fills the visualizer's height.");

            // Half of the part of the visualizer that the execution ratio leaves, or all of it without a provider.
            float providerRatio = (float)((1.0 - c_providerExecutionRatio) * 0.5);
            foreach (var (direction, withProvider, refreshing, afterRefresh) in observations)
            {
                string when = Inv($"pull direction {direction}, provider: {withProvider}");
                float ratio = withProvider ? providerRatio : 1.0f;
                bool far = direction == RefreshPullDirection.BottomToTop || direction == RefreshPullDirection.RightToLeft;
                bool vertical = direction == RefreshPullDirection.TopToBottom || direction == RefreshPullDirection.BottomToTop;
                float distance = ratio * (float)(vertical ? rootHeight : rootWidth) * (far ? -1.0f : 1.0f);
                Vector3 expected = vertical ? new Vector3(0.0f, distance, 0.0f) : new Vector3(distance, 0.0f, 0.0f);

                Verify.AreEqual(RefreshVisualizerState.Refreshing, refreshing.State, "The visualizer is Refreshing while the deferral is pending, " + when);
                Verify.IsTrue(refreshing.HasTranslation, "The indicator has an offset while Refreshing, " + when);
                VerifyVector(expected, refreshing.Translation, "The indicator is offset while Refreshing, " + when);
                Verify.AreEqual(c_highlightedOpacity, refreshing.Opacity, "The indicator is highlighted while Refreshing, " + when);

                Verify.AreEqual(RefreshVisualizerState.Idle, afterRefresh.State, "The visualizer is Idle after the deferral completed, " + when);
                VerifyVector(Vector3.Zero, afterRefresh.Translation, "The indicator offset is cleared when the visualizer is Idle, " + when);
                Verify.AreEqual(c_dimmedOpacity, afterRefresh.Opacity, "The indicator is dimmed when the visualizer is Idle, " + when);
            }
        }

        [TestMethod]
        [TestProperty("Description", "The indicator sits at the orientation's starting angle in every state except Interacting, where it follows the interaction ratio, and Refreshing, where it keeps turning from that angle, and it returns to the starting angle afterwards.")]
        public void IndicatorRotationFollowsTheVisualizerState()
        {
            var results = new List<RotationResult>();
            foreach (var direction in c_allPullDirections)
            {
                // A fresh visualizer per direction: the animations of an earlier direction would otherwise keep running.
                var visualizer = LoadVisualizer();
                var provider = AttachProvider(visualizer, direction);
                var result = new RotationResult { Direction = direction };
                results.Add(result);

                UIElement indicator = null;
                Deferral deferral = null;
                RefreshVisualizerRefreshRequestedHandler requestedHandler = (s, e) => deferral = e.GetDeferral();
                RunOnUIThread.Execute(() =>
                {
                    indicator = (UIElement)visualizer.Content;
                    visualizer.RefreshRequested += requestedHandler;
                });

                try
                {
                    result.Idle = ReadAnimatedRotation(indicator);

                    // Pending: beyond the execution ratio.
                    RunOnUIThread.Execute(() =>
                    {
                        SetInteracting(provider, true);
                        RaiseRatio(provider, c_halfExecutionRatio);
                        result.StateWhileInteracting = visualizer.State;
                        RaiseRatio(provider, 0.9f);
                        result.StateWhilePending = visualizer.State;
                    });
                    result.Pending = ReadAnimatedRotation(indicator);

                    // Back to Idle after having followed the interaction ratio.
                    RunOnUIThread.Execute(() =>
                    {
                        RaiseRatio(provider, c_halfExecutionRatio);
                        RaiseRatio(provider, 0.0f);
                        result.StateAfterInteracting = visualizer.State;
                    });
                    result.IdleAfterInteracting = ReadAnimatedRotation(indicator);

                    // Peeking: the interaction continues from a non-zero ratio.
                    RunOnUIThread.Execute(() =>
                    {
                        RaiseRatio(provider, 0.3f);
                        SetInteracting(provider, false);
                        SetInteracting(provider, true);
                        RaiseRatio(provider, 0.4f);
                        result.StateWhilePeeking = visualizer.State;
                    });
                    result.Peeking = ReadAnimatedRotation(indicator);

                    // Refreshing: the indicator keeps turning. Reading takes a while, so the readings are far enough
                    // apart (and not a multiple of the turn's duration apart) to catch it at different angles.
                    RunOnUIThread.Execute(() =>
                    {
                        SetInteracting(provider, false);
                        RaiseRatio(provider, 0.0f);
                        deferral = null;
                        visualizer.RequestRefresh();
                        result.StateWhileRefreshing = visualizer.State;
                    });
                    result.Spin.Add(ReadAnimatedRotation(indicator));
                    CompositionPropertySpy.SynchronouslyTickUIThread(7);
                    result.Spin.Add(ReadAnimatedRotation(indicator));
                    CompositionPropertySpy.SynchronouslyTickUIThread(3);
                    result.Spin.Add(ReadAnimatedRotation(indicator));

                    RunOnUIThread.Execute(() =>
                    {
                        deferral?.Complete();
                        result.StateAfterRefresh = visualizer.State;
                    });
                    result.IdleAfterRefresh = ReadAnimatedRotation(indicator);
                }
                finally
                {
                    RunOnUIThread.Execute(() => { visualizer.RefreshRequested -= requestedHandler; });
                }
            }

            foreach (var result in results)
            {
                string when = Inv($"pull direction {result.Direction}");
                float startingAngle = result.Direction == RefreshPullDirection.LeftToRight ? -c_halfPi
                    : result.Direction == RefreshPullDirection.RightToLeft ? c_halfPi
                    : 0.0f;

                Verify.AreEqual(RefreshVisualizerState.Interacting, result.StateWhileInteracting, "Setup: Interacting, " + when);
                Verify.AreEqual(RefreshVisualizerState.Pending, result.StateWhilePending, "Setup: Pending, " + when);
                Verify.AreEqual(RefreshVisualizerState.Idle, result.StateAfterInteracting, "Setup: Idle after Interacting, " + when);
                Verify.AreEqual(RefreshVisualizerState.Peeking, result.StateWhilePeeking, "Setup: Peeking, " + when);
                Verify.AreEqual(RefreshVisualizerState.Refreshing, result.StateWhileRefreshing, "Setup: Refreshing, " + when);
                Verify.AreEqual(RefreshVisualizerState.Idle, result.StateAfterRefresh, "Setup: Idle after Refreshing, " + when);

                VerifyAnimatedAngle(startingAngle, result.Idle, "The indicator starts at the starting angle, " + when);
                VerifyAnimatedAngle(startingAngle, result.Pending, "The indicator is back at the starting angle when Pending, " + when);
                VerifyAnimatedAngle(startingAngle, result.IdleAfterInteracting, "The indicator is back at the starting angle when Idle after Interacting, " + when);
                VerifyAnimatedAngle(startingAngle, result.Peeking, "The indicator is at the starting angle when Peeking, " + when);

                // The spin goes through the angles from the starting angle to a full turn beyond it, and it moves.
                foreach (float angle in result.Spin)
                {
                    Verify.IsTrue(angle >= startingAngle - c_animationTolerance && angle <= startingAngle + 2.0f * (float)Math.PI + c_animationTolerance,
                        Inv($"The spinning indicator stays within one turn from the starting angle, {when} (angle {angle}, starting angle {startingAngle})"));
                }
                Verify.IsTrue(result.Spin.Max() - result.Spin.Min() > 0.1f, Inv($"The indicator keeps turning while Refreshing, {when} (angles {string.Join(", ", result.Spin)})"));

                VerifyAnimatedAngle(startingAngle, result.IdleAfterRefresh, "The indicator stops turning and returns to the starting angle when the refresh is done, " + when);
            }
        }

        [TestMethod]
        [TestProperty("Description", "While Interacting, the indicator turns once per execution ratio and drifts along the pull axis by half of the part of the visualizer that the execution ratio leaves, in the direction of the pull.")]
        public void InteractingIndicatorFollowsThePublishedInteractionRatio()
        {
            var results = new List<InteractingResult>();
            foreach (var direction in c_allPullDirections)
            {
                // A fresh visualizer per direction: the animation that an earlier direction started on the other axis
                // would otherwise keep running.
                var visualizer = LoadVisualizer();
                var provider = AttachProvider(visualizer, direction);
                var result = new InteractingResult { Direction = direction };
                results.Add(result);

                UIElement indicator = null;
                RunOnUIThread.Execute(() =>
                {
                    indicator = (UIElement)visualizer.Content;
                    var root = (FrameworkElement)VisualTreeHelper.GetChild(visualizer, 0);
                    result.RootWidth = root.ActualWidth;
                    result.RootHeight = root.ActualHeight;

                    SetInteracting(provider, true);
                    RaiseRatio(provider, c_halfExecutionRatio);
                    result.State = visualizer.State;
                });

                result.Translation = ReadAnimatedTranslation(indicator);
                result.Rotation = ReadAnimatedRotation(indicator);
            }

            // The pull is half way to the execution ratio: the indicator has made half of its full turn and has drifted by
            // half of the maximal drift, which is half of the part of the visualizer that the execution ratio leaves.
            const float progress = (float)(c_halfExecutionRatio / c_providerExecutionRatio);
            const float maximalDrift = (float)((1.0 - c_providerExecutionRatio) * 0.5);
            foreach (var result in results)
            {
                Log.Comment(Inv($"Observed pull direction {result.Direction}: state {result.State}, translation {result.Translation}, rotation {result.Rotation}, root {result.RootWidth}x{result.RootHeight}"));
            }

            foreach (var result in results)
            {
                string when = Inv($"pull direction {result.Direction}");
                bool far = result.Direction == RefreshPullDirection.BottomToTop || result.Direction == RefreshPullDirection.RightToLeft;
                bool vertical = result.Direction == RefreshPullDirection.TopToBottom || result.Direction == RefreshPullDirection.BottomToTop;
                float distance = maximalDrift * progress * (float)(vertical ? result.RootHeight : result.RootWidth) * (far ? -1.0f : 1.0f);
                Vector3 expectedTranslation = vertical ? new Vector3(0.0f, distance, 0.0f) : new Vector3(distance, 0.0f, 0.0f);

                float startingAngle = result.Direction == RefreshPullDirection.LeftToRight ? -c_halfPi
                    : result.Direction == RefreshPullDirection.RightToLeft ? c_halfPi
                    : 0.0f;
                float expectedRotation = startingAngle + 2.0f * (float)Math.PI * progress;

                Verify.AreEqual(RefreshVisualizerState.Interacting, result.State, "A ratio below the execution ratio is Interacting, " + when);
                VerifyAnimated(expectedTranslation, result.Translation, "The indicator drifts along the pull axis, " + when);
                Verify.IsTrue(Math.Abs(expectedRotation - result.Rotation) < c_animationTolerance, Inv($"The indicator has turned in proportion to the interaction ratio, {when} (expected {expectedRotation}, actual {result.Rotation})"));
            }
        }

        [TestMethod]
        [TestProperty("Description", "Only the current info provider drives the visualizer: a replaced or removed provider is unsubscribed and no longer notified, and the execution ratio comes from the current provider.")]
        public void ReplacedOrRemovedInfoProviderStopsDrivingTheVisualizer()
        {
            var visualizer = LoadVisualizer();
            var first = AttachProvider(visualizer);

            var steps = new List<Step>();
            RefreshInfoProviderImpl second = null;
            int firstStartedAfterRemoval = -1;
            int secondStartedAfterRemoval = -1;
            int secondStartedBeforeRemoval = -1;
            int requestedCount = 0;
            RefreshVisualizerRefreshRequestedHandler requestedHandler = (s, e) => requestedCount++;

            RunOnUIThread.Execute(() =>
            {
                visualizer.RefreshRequested += requestedHandler;
                try
                {
                    SetInteracting(first, true);
                    RaiseRatio(first, 0.3f);
                    Record(steps, visualizer, "first provider interacting", RefreshVisualizerState.Interacting);

                    second = new RefreshInfoProviderImpl(ElementCompositionPreview.GetElementVisual(visualizer).Compositor);
                    second.ExecutionRatio = 0.4;
                    ((IRefreshVisualizerPrivate)visualizer).InfoProvider = second;

                    // The first provider no longer reaches the visualizer.
                    RaiseRatio(first, 0.0f);
                    Record(steps, visualizer, "first provider ratio after replacement", RefreshVisualizerState.Interacting);
                    SetInteracting(first, false);
                    Record(steps, visualizer, "first provider interaction ends after replacement", RefreshVisualizerState.Interacting);

                    // The second provider does, with its own execution ratio: 0.5 is Pending for 0.4 but Interacting for 0.75.
                    SetInteracting(second, true);
                    RaiseRatio(second, 0.0f);
                    Record(steps, visualizer, "second provider back to zero", RefreshVisualizerState.Idle);
                    RaiseRatio(second, 0.5f);
                    Record(steps, visualizer, "second provider 0.5 with execution ratio 0.4", RefreshVisualizerState.Pending);

                    // Removing the provider stops the notifications to it and from it.
                    secondStartedBeforeRemoval = second.OnRefreshStartedCalls;
                    ((IRefreshVisualizerPrivate)visualizer).InfoProvider = null;
                    RaiseRatio(second, 0.0f);
                    Record(steps, visualizer, "removed provider ratio", RefreshVisualizerState.Pending);
                    SetInteracting(second, false);
                    Record(steps, visualizer, "removed provider interaction ends", RefreshVisualizerState.Pending);

                    visualizer.RequestRefresh();
                    Record(steps, visualizer, "refresh without a provider", RefreshVisualizerState.Idle);
                    firstStartedAfterRemoval = first.OnRefreshStartedCalls;
                    secondStartedAfterRemoval = second.OnRefreshStartedCalls;
                }
                finally
                {
                    visualizer.RefreshRequested -= requestedHandler;
                }
            });

            VerifySteps(steps);
            Verify.AreEqual(0, secondStartedBeforeRemoval, "No refresh was started before the second provider was removed.");
            Verify.AreEqual(0, firstStartedAfterRemoval, "A replaced provider is not told about refreshes.");
            Verify.AreEqual(0, secondStartedAfterRemoval, "A removed provider is not told about refreshes.");
            Verify.AreEqual(1, requestedCount, "RefreshRequested is still raised without a provider.");
        }

        [TestMethod]
        [TestProperty("Description", "The product's test factory creates state-changed and refresh-requested event args that carry the supplied values.")]
        public void TestApiCreatesEventArgs()
        {
            int deferralCompletions = 0;
            RefreshVisualizerState oldState = RefreshVisualizerState.Idle;
            RefreshVisualizerState newState = RefreshVisualizerState.Idle;
            bool requestedArgsCreated = false;
            bool deferralReturned = false;
            int completionsBeforeComplete = -1;

            RunOnUIThread.Execute(() =>
            {
                var stateArgs = PullToRefreshHelperTestApi.CreateRefreshStateChangedEventArgsInstance(RefreshVisualizerState.Pending, RefreshVisualizerState.Refreshing);
                oldState = stateArgs.OldState;
                newState = stateArgs.NewState;

                var requestedArgs = PullToRefreshHelperTestApi.CreateRefreshRequestedEventArgsInstance(new Deferral(() => deferralCompletions++));
                requestedArgsCreated = requestedArgs != null;
                var deferral = requestedArgs.GetDeferral();
                deferralReturned = deferral != null;
                completionsBeforeComplete = deferralCompletions;
                deferral.Complete();
            });

            Verify.AreEqual(RefreshVisualizerState.Pending, oldState, "OldState is the supplied old state.");
            Verify.AreEqual(RefreshVisualizerState.Refreshing, newState, "NewState is the supplied new state.");
            Verify.IsTrue(requestedArgsCreated, "Refresh-requested args are created.");
            Verify.IsTrue(deferralReturned, "GetDeferral returns a deferral.");
            Verify.AreEqual(0, completionsBeforeComplete, "The deferral handler does not run before the deferral is completed.");
            Verify.AreEqual(1, deferralCompletions, "Completing the deferral runs the supplied handler once.");
        }

        [TestMethod]
        [TestProperty("Description", "A visualizer without a template (so without a root panel) still follows its info provider: a first ratio beyond the execution ratio goes straight to Pending, and while Interacting the indicator turns with the ratio but does not drift, since there is no root to drift within.")]
        public void VisualizerWithoutTemplateFollowsTheInfoProvider()
        {
            RefreshVisualizer visualizer = null;
            UIElement indicator = null;
            RunOnUIThread.Execute(() =>
            {
                indicator = new Border { Width = 20, Height = 20 };

                // A local null Template wins over the default style: OnApplyTemplate never runs.
                visualizer = new RefreshVisualizer
                {
                    Template = null,
                    Content = indicator,
                    Width = c_visualizerWidth,
                    Height = c_visualizerHeight,
                    HorizontalAlignment = HorizontalAlignment.Left,
                    VerticalAlignment = VerticalAlignment.Top,
                };
                Content = visualizer;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            var provider = AttachProvider(visualizer);
            var steps = new List<Step>();
            int templateChildren = -1;
            RunOnUIThread.Execute(() =>
            {
                templateChildren = VisualTreeHelper.GetChildrenCount(visualizer);
                Record(steps, visualizer, "initial", RefreshVisualizerState.Idle);
                SetInteracting(provider, true);

                // The first change already passes the execution ratio.
                RaiseRatio(provider, 0.9f);
                Record(steps, visualizer, "0.9 from zero", RefreshVisualizerState.Pending);
                RaiseRatio(provider, c_halfExecutionRatio);
                Record(steps, visualizer, "back to half of the execution ratio", RefreshVisualizerState.Interacting);
            });

            Vector3 translation = ReadAnimatedTranslation(indicator);
            float rotation = ReadAnimatedRotation(indicator);
            RunOnUIThread.Execute(() => SetInteracting(provider, false));

            Verify.AreEqual(0, templateChildren, "A visualizer without a template has no root panel.");
            VerifySteps(steps);

            // Top-to-bottom pull: the indicator starts at angle 0 and makes a full turn per execution ratio.
            const float progress = (float)(c_halfExecutionRatio / c_providerExecutionRatio);
            VerifyAnimated(Vector3.Zero, translation, "Without a root the indicator does not drift along the pull axis");
            VerifyAnimatedAngle(2.0f * (float)Math.PI * progress, rotation, "The indicator has turned in proportion to the interaction ratio");
        }

        [TestMethod]
        [TestProperty("Description", "A visualizer that is destroyed while its info provider lives on unsubscribes from the provider's notifications.")]
        public void DestroyedVisualizerUnsubscribesFromItsInfoProvider()
        {
            SubscriptionCountingProvider provider = null;
            RunOnUIThread.Execute(() =>
            {
                var element = new Border();
                Content = element;
                provider = new SubscriptionCountingProvider(ElementCompositionPreview.GetElementVisual(element).Compositor);
            });

            WeakReference visualizerReference = CreateVisualizerSubscribedTo(provider, out int subscriptionsWhileAlive);

            // The test keeps the provider alive, so that only the visualizer goes away.
            bool collected = WaitUntilCollected(visualizerReference, () => provider.Subscriptions == 0);
            Log.Comment(Inv($"Visualizer collected: {collected}, subscriptions left: {provider.Subscriptions}"));

            Verify.AreEqual(2, subscriptionsWhileAlive, "The visualizer subscribes to the provider's interaction ratio and interaction state.");
            Verify.IsTrue(collected, "The released visualizer was collected.");
            Verify.AreEqual(0, provider.Subscriptions, "The destroyed visualizer unsubscribed from its info provider.");
            GC.KeepAlive(provider);
        }

        // Not inlined, so that no local of the test method keeps the visualizer alive.
        [global::System.Runtime.CompilerServices.MethodImpl(global::System.Runtime.CompilerServices.MethodImplOptions.NoInlining)]
        private static WeakReference CreateVisualizerSubscribedTo(SubscriptionCountingProvider provider, out int subscriptions)
        {
            WeakReference reference = null;
            int count = -1;
            RunOnUIThread.Execute(() =>
            {
                var visualizer = new RefreshVisualizer();
                ((IRefreshVisualizerPrivate)visualizer).InfoProvider = provider;
                count = provider.Subscriptions;
                reference = new WeakReference(visualizer);
                GC.KeepAlive(visualizer);
            });
            subscriptions = count;
            return reference;
        }

        // Collects garbage until the object is gone and the condition (its destructor's effect, which may run later on
        // the UI thread) holds, or the attempts are used up.
        private static bool WaitUntilCollected(WeakReference reference, Func<bool> destroyed)
        {
            for (int attempt = 0; attempt < 20; attempt++)
            {
                GC.Collect();
                GC.WaitForPendingFinalizers();
                GC.Collect();
                IdleSynchronizer.Wait();
                if (!reference.IsAlive && destroyed())
                {
                    return true;
                }
            }
            return !reference.IsAlive;
        }

        private RefreshVisualizer LoadVisualizer(Action<RefreshVisualizer> beforeLoad = null)
        {
            RefreshVisualizer visualizer = null;
            var loaded = new ManualResetEvent(false);
            RoutedEventHandler loadedHandler = (s, e) => loaded.Set();

            RunOnUIThread.Execute(() =>
            {
                visualizer = new RefreshVisualizer
                {
                    Width = c_visualizerWidth,
                    Height = c_visualizerHeight,
                    HorizontalAlignment = HorizontalAlignment.Left,
                    VerticalAlignment = VerticalAlignment.Top,
                };
                beforeLoad?.Invoke(visualizer);
                visualizer.Loaded += loadedHandler;
                Content = visualizer;
                Content.UpdateLayout();
            });

            Verify.IsTrue(loaded.WaitOne(c_timeout), "Waiting for RefreshVisualizer.Loaded.");
            bool hasIndicator = false;
            RunOnUIThread.Execute(() =>
            {
                visualizer.Loaded -= loadedHandler;
                hasIndicator = visualizer.Content != null;
            });
            // Callers use the indicator inside UI-thread callbacks: fail here instead of ending them early.
            Verify.IsTrue(hasIndicator, "A loaded RefreshVisualizer has applied its template and has an indicator.");
            IdleSynchronizer.Wait();
            return visualizer;
        }

        // Attaches a fresh provider double (with a non-default execution ratio) after setting the pull direction, and
        // returns it.
        private static RefreshInfoProviderImpl AttachProvider(RefreshVisualizer visualizer, RefreshPullDirection direction = RefreshPullDirection.TopToBottom)
        {
            RefreshInfoProviderImpl provider = null;
            RunOnUIThread.Execute(() =>
            {
                provider = new RefreshInfoProviderImpl(ElementCompositionPreview.GetElementVisual(visualizer).Compositor);
                provider.ExecutionRatio = c_providerExecutionRatio;
                ((IRefreshVisualizerPrivate)visualizer).SetInternalPullDirection(direction);
                ((IRefreshVisualizerPrivate)visualizer).InfoProvider = provider;
            });
            return provider;
        }

        private static void SetInteracting(RefreshInfoProviderImpl provider, bool interacting)
        {
            provider.SetCustomIsInteractingForRefresh(interacting);
            provider.RaiseIsInteractionForRefreshChangedEvent();
        }

        private static void RaiseRatio(RefreshInfoProviderImpl provider, float ratio)
        {
            provider.SetCustomInteractionRatio(ratio);
            provider.RaiseInteractionRatioChangedEvent(ratio);
        }

        // Must be called on the UI thread.
        private static IndicatorObservation Observe(RefreshVisualizer visualizer)
        {
            var visual = ElementCompositionPreview.GetElementVisual((UIElement)visualizer.Content);
            var status = visual.Properties.TryGetVector3("Translation", out Vector3 translation);
            return new IndicatorObservation
            {
                State = visualizer.State,
                Opacity = visual.Opacity,
                Translation = translation,
                HasTranslation = status == CompositionGetValueStatus.Succeeded,
            };
        }

        // Must be called on the UI thread.
        private static void Record(List<Step> steps, RefreshVisualizer visualizer, string label, RefreshVisualizerState expected)
        {
            var observation = Observe(visualizer);
            steps.Add(new Step { Label = label, Expected = expected, Actual = observation.State, Opacity = observation.Opacity });
        }

        private static void VerifySteps(List<Step> steps)
        {
            foreach (var step in steps)
            {
                Verify.AreEqual(step.Expected, step.Actual, "State after: " + step.Label);

                float expectedOpacity = step.Expected == RefreshVisualizerState.Peeking || step.Expected == RefreshVisualizerState.Pending || step.Expected == RefreshVisualizerState.Refreshing
                    ? c_highlightedOpacity
                    : c_dimmedOpacity;
                Verify.AreEqual(expectedOpacity, step.Opacity, "Indicator opacity after: " + step.Label);
            }
        }

        // Must be called on the UI thread.
        private static ContentHosting ObserveHosting(RefreshVisualizer visualizer, FrameworkElement element)
        {
            var root = (Panel)VisualTreeHelper.GetChild(visualizer, 0);
            return new ContentHosting
            {
                IsContent = ReferenceEquals(visualizer.Content, element),
                ParentIsRoot = ReferenceEquals(VisualTreeHelper.GetParent(element), root),
                IndexInRoot = root.Children.IndexOf(element),
                RootChildCount = root.Children.Count,
                HorizontalAlignment = element.HorizontalAlignment,
                VerticalAlignment = element.VerticalAlignment,
            };
        }

        // Must be called on the UI thread.
        private static DefaultIndicator ObserveDefaultIndicator(RefreshVisualizer visualizer)
        {
            var root = (Panel)VisualTreeHelper.GetChild(visualizer, 0);
            var icon = root.Children.OfType<SymbolIcon>().FirstOrDefault();
            return new DefaultIndicator
            {
                ContentIsNull = visualizer.Content == null,
                RootChildCount = root.Children.Count,
                IsSymbolIcon = icon != null,
                Symbol = icon?.Symbol ?? default,
                Width = icon?.Width ?? double.NaN,
                Height = icon?.Height ?? double.NaN,
                HorizontalAlignment = icon?.HorizontalAlignment ?? HorizontalAlignment.Stretch,
                VerticalAlignment = icon?.VerticalAlignment ?? VerticalAlignment.Stretch,
            };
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

        private static void VerifyAngle(float expected, float actual, string message)
        {
            Verify.IsTrue(Math.Abs(expected - actual) < c_tolerance, Inv($"{message} (expected {expected}, actual {actual})"));
        }

        // Reads scalar properties of the element's visual (such as "Translation.Y") as the compositor currently applies
        // them, including running animations.
        private static float[] ReadAnimatedScalars(UIElement element, params string[] propertyNames)
        {
            Visual visual = null;
            RunOnUIThread.Execute(() =>
            {
                visual = ElementCompositionPreview.GetElementVisual(element);
                foreach (string name in propertyNames)
                {
                    CompositionPropertySpy.StartSpyingScalarProperty(visual, name, float.NaN);
                }
            });
            CompositionPropertySpy.SynchronouslyTickUIThread(10);
            RunOnUIThread.Execute(() =>
            {
                foreach (string name in propertyNames)
                {
                    CompositionPropertySpy.StopSpyingProperty(visual, name);
                }
            });
            CompositionPropertySpy.SynchronouslyTickUIThread(10);

            var values = new float[propertyNames.Length];
            var statuses = new CompositionGetValueStatus[propertyNames.Length];
            RunOnUIThread.Execute(() =>
            {
                for (int i = 0; i < propertyNames.Length; i++)
                {
                    statuses[i] = CompositionPropertySpy.TryGetScalar(visual, propertyNames[i], out values[i]);
                }
            });
            for (int i = 0; i < propertyNames.Length; i++)
            {
                Verify.AreEqual(CompositionGetValueStatus.Succeeded, statuses[i], "Reading the animated " + propertyNames[i]);
            }
            return values;
        }

        private static Vector3 ReadAnimatedTranslation(UIElement element)
        {
            float[] values = ReadAnimatedScalars(element, "Translation.X", "Translation.Y", "Translation.Z");
            return new Vector3(values[0], values[1], values[2]);
        }

        private static float ReadAnimatedRotation(UIElement element)
        {
            return ReadAnimatedScalars(element, "RotationAngle")[0];
        }

        private static void VerifyAnimatedAngle(float expected, float actual, string message)
        {
            Verify.IsTrue(Math.Abs(expected - actual) < c_animationTolerance, Inv($"{message} (expected {expected}, actual {actual})"));
        }

        private static void VerifyAnimated(Vector3 expected, Vector3 actual, string message)
        {
            Verify.IsTrue(Vector3.Distance(expected, actual) < c_animationTolerance, Inv($"{message} (expected {expected}, actual {actual})"));
        }

        private static void VerifyVector(Vector3 expected, Vector3 actual, string message)
        {
            Verify.IsTrue(Vector3.Distance(expected, actual) < c_tolerance, Inv($"{message} (expected {expected}, actual {actual})"));
        }

        private sealed class IndicatorObservation
        {
            public RefreshVisualizerState State;
            public float Opacity;
            public Vector3 Translation;
            public bool HasTranslation;
        }

        // An info provider that counts the handlers subscribed to the two notifications that drive a visualizer.
        private sealed partial class SubscriptionCountingProvider : IRefreshInfoProvider
        {
            private int subscriptions;
            private IRefreshInfoProviderRefreshInteractionRatioChangedHandler interactionRatioChanged;
            private IRefreshInfoProviderObjectHandler isInteractingForRefreshChanged;

            public SubscriptionCountingProvider(Compositor compositor)
            {
                CompositionProperties = compositor.CreatePropertySet();
                CompositionProperties.InsertScalar(InteractionRatioCompositionProperty, 0.0f);
            }

            public int Subscriptions => Volatile.Read(ref subscriptions);

            public bool IsInteractingForRefresh => false;

            public CompositionPropertySet CompositionProperties { get; }

            public string InteractionRatioCompositionProperty => "InteractionRatio";

            public double ExecutionRatio => c_providerExecutionRatio;

            public event IRefreshInfoProviderObjectHandler IsInteractingForRefreshChanged
            {
                add
                {
                    isInteractingForRefreshChanged += value;
                    Interlocked.Increment(ref subscriptions);
                }
                remove
                {
                    isInteractingForRefreshChanged -= value;
                    Interlocked.Decrement(ref subscriptions);
                }
            }

            public event IRefreshInfoProviderRefreshInteractionRatioChangedHandler InteractionRatioChanged
            {
                add
                {
                    interactionRatioChanged += value;
                    Interlocked.Increment(ref subscriptions);
                }
                remove
                {
                    interactionRatioChanged -= value;
                    Interlocked.Decrement(ref subscriptions);
                }
            }

            public event IRefreshInfoProviderObjectHandler RefreshStarted;

            public event IRefreshInfoProviderObjectHandler RefreshCompleted;

            public void OnRefreshStarted()
            {
                RefreshStarted?.Invoke(this, null);
            }

            public void OnRefreshCompleted()
            {
                RefreshCompleted?.Invoke(this, null);
            }
        }

        private sealed class RotationResult
        {
            public RefreshPullDirection Direction;
            public RefreshVisualizerState StateWhileInteracting;
            public RefreshVisualizerState StateWhilePending;
            public RefreshVisualizerState StateAfterInteracting;
            public RefreshVisualizerState StateWhilePeeking;
            public RefreshVisualizerState StateWhileRefreshing;
            public RefreshVisualizerState StateAfterRefresh;
            public float Idle;
            public float Pending;
            public float IdleAfterInteracting;
            public float Peeking;
            public List<float> Spin = new List<float>();
            public float IdleAfterRefresh;
        }

        private sealed class InteractingResult
        {
            public RefreshPullDirection Direction;
            public RefreshVisualizerState State;
            public double RootWidth;
            public double RootHeight;
            public Vector3 Translation;
            public float Rotation;
        }

        private sealed class Step
        {
            public string Label;
            public RefreshVisualizerState Expected;
            public RefreshVisualizerState Actual;
            public float Opacity;
        }

        private sealed class CycleResult
        {
            public RefreshPullDirection Direction;
            public RefreshVisualizerState AfterPull;
            public RefreshVisualizerState AfterPullPastExecutionRatio;
            public RefreshVisualizerState AfterRelease;
            public RefreshVisualizerState AfterComplete;
            public int StartedCallsBeforeRelease;
            public int StartedCallsAfterRelease;
            public int CompletedCallsAfterRelease;
            public int CompletedCallsAfterComplete;
            public int RefreshRequestedCount;
            public bool SenderIsVisualizer;
            public List<(RefreshVisualizerState Old, RefreshVisualizerState New)> Transitions = new List<(RefreshVisualizerState, RefreshVisualizerState)>();
        }

        private sealed class ContentHosting
        {
            public bool IsContent;
            public bool ParentIsRoot;
            public int IndexInRoot;
            public int RootChildCount;
            public HorizontalAlignment HorizontalAlignment;
            public VerticalAlignment VerticalAlignment;
        }

        private sealed class DefaultIndicator
        {
            public bool ContentIsNull;
            public int RootChildCount;
            public bool IsSymbolIcon;
            public Symbol Symbol;
            public double Width;
            public double Height;
            public HorizontalAlignment HorizontalAlignment;
            public VerticalAlignment VerticalAlignment;
        }
    }
}
