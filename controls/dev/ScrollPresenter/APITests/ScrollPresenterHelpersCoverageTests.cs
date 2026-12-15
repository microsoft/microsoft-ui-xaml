// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using MUXControlsTestApp.Utilities;
using System;
using System.Collections.Generic;
using System.Globalization;
using System.Numerics;
using System.Threading;
using Windows.Foundation;
using Microsoft.UI.Composition;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Shapes;
using Microsoft.UI.Private.Controls;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
#if CSWINRT3_0
    using ScrollPresenterScrollingScrollAnimationStartingHandler = global::System.EventHandler<ScrollPresenter, ScrollingScrollAnimationStartingEventArgs>;
    using ScrollPresenterScrollingZoomAnimationStartingHandler = global::System.EventHandler<ScrollPresenter, ScrollingZoomAnimationStartingEventArgs>;
    using ScrollPresenterObjectHandler = global::System.EventHandler<ScrollPresenter, object>;
    using IScrollControllerObjectHandler = global::System.EventHandler<IScrollController, object>;
    using IScrollControllerScrollControllerAddScrollVelocityRequestedHandler = global::System.EventHandler<IScrollController, ScrollControllerAddScrollVelocityRequestedEventArgs>;
    using IScrollControllerScrollControllerScrollToRequestedHandler = global::System.EventHandler<IScrollController, ScrollControllerScrollToRequestedEventArgs>;
    using IScrollControllerScrollControllerScrollByRequestedHandler = global::System.EventHandler<IScrollController, ScrollControllerScrollByRequestedEventArgs>;
    using ScrollPresenterScrollingScrollCompletedHandler = global::System.EventHandler<ScrollPresenter, ScrollingScrollCompletedEventArgs>;
    using ScrollPresenterScrollingZoomCompletedHandler = global::System.EventHandler<ScrollPresenter, ScrollingZoomCompletedEventArgs>;
#else
    using ScrollPresenterScrollingScrollAnimationStartingHandler = global::Windows.Foundation.TypedEventHandler<ScrollPresenter, ScrollingScrollAnimationStartingEventArgs>;
    using ScrollPresenterScrollingZoomAnimationStartingHandler = global::Windows.Foundation.TypedEventHandler<ScrollPresenter, ScrollingZoomAnimationStartingEventArgs>;
    using ScrollPresenterObjectHandler = global::Windows.Foundation.TypedEventHandler<ScrollPresenter, object>;
    using IScrollControllerObjectHandler = global::Windows.Foundation.TypedEventHandler<IScrollController, object>;
    using IScrollControllerScrollControllerAddScrollVelocityRequestedHandler = global::Windows.Foundation.TypedEventHandler<IScrollController, ScrollControllerAddScrollVelocityRequestedEventArgs>;
    using IScrollControllerScrollControllerScrollToRequestedHandler = global::Windows.Foundation.TypedEventHandler<IScrollController, ScrollControllerScrollToRequestedEventArgs>;
    using IScrollControllerScrollControllerScrollByRequestedHandler = global::Windows.Foundation.TypedEventHandler<IScrollController, ScrollControllerScrollByRequestedEventArgs>;
    using ScrollPresenterScrollingScrollCompletedHandler = global::Windows.Foundation.TypedEventHandler<ScrollPresenter, ScrollingScrollCompletedEventArgs>;
    using ScrollPresenterScrollingZoomCompletedHandler = global::Windows.Foundation.TypedEventHandler<ScrollPresenter, ScrollingZoomCompletedEventArgs>;
#endif

    // Tests for the ScrollPresenter helper types: snap points, scrolling options, animation-starting event args,
    // scroll controller request event args, the IScrollAnchorProvider / IRepeaterScrollingSurface contracts and
    // element anchoring corner cases.
    [TestClass]
    public partial class ScrollPresenterHelpersCoverageTests : ApiTestBase
    {
        private const double c_viewportWidth = 300.0;
        private const double c_viewportHeight = 200.0;
        private const double c_contentWidth = 1200.0;
        private const double c_contentHeight = 600.0;
        private const float c_zoomInertiaDecayRate = 0.6675f;

        [TestMethod]
        [TestProperty("Description", "Verifies the read-only properties of ScrollSnapPoint, RepeatedScrollSnapPoint, ZoomSnapPoint and RepeatedZoomSnapPoint return their constructor arguments.")]
        public void SnapPointPropertiesRoundTrip()
        {
            RunOnUIThread.Execute(() =>
            {
                foreach (ScrollSnapPointsAlignment alignment in new ScrollSnapPointsAlignment[] { ScrollSnapPointsAlignment.Near, ScrollSnapPointsAlignment.Center, ScrollSnapPointsAlignment.Far })
                {
                    ScrollSnapPoint scrollSnapPoint = new ScrollSnapPoint(snapPointValue: -12.5, alignment: alignment);
                    Verify.AreEqual(-12.5, scrollSnapPoint.Value, "ScrollSnapPoint.Value for alignment " + alignment);
                    Verify.AreEqual(alignment, scrollSnapPoint.Alignment, "ScrollSnapPoint.Alignment");
                }

                // Distinct values for each argument so that a swapped field is detected.
                RepeatedScrollSnapPoint repeatedScrollSnapPoint = new RepeatedScrollSnapPoint(offset: 30.0, interval: 7.5, start: 15.25, end: 300.75, alignment: ScrollSnapPointsAlignment.Far);
                Verify.AreEqual(30.0, repeatedScrollSnapPoint.Offset, "RepeatedScrollSnapPoint.Offset");
                Verify.AreEqual(7.5, repeatedScrollSnapPoint.Interval, "RepeatedScrollSnapPoint.Interval");
                Verify.AreEqual(15.25, repeatedScrollSnapPoint.Start, "RepeatedScrollSnapPoint.Start");
                Verify.AreEqual(300.75, repeatedScrollSnapPoint.End, "RepeatedScrollSnapPoint.End");
                Verify.AreEqual(ScrollSnapPointsAlignment.Far, repeatedScrollSnapPoint.Alignment, "RepeatedScrollSnapPoint.Alignment");

                // Boundaries: offset equal to start, and offset equal to end, with negative values.
                RepeatedScrollSnapPoint offsetAtStart = VerifySucceeds(() => new RepeatedScrollSnapPoint(offset: -40.0, interval: 10.0, start: -40.0, end: 0.0, alignment: ScrollSnapPointsAlignment.Center), "RepeatedScrollSnapPoint with offset equal to start");
                if (offsetAtStart != null)
                {
                    Verify.AreEqual(-40.0, offsetAtStart.Offset, "Offset equal to Start");
                    Verify.AreEqual(-40.0, offsetAtStart.Start);
                    Verify.AreEqual(0.0, offsetAtStart.End);
                    Verify.AreEqual(10.0, offsetAtStart.Interval);
                    Verify.AreEqual(ScrollSnapPointsAlignment.Center, offsetAtStart.Alignment);
                }

                RepeatedScrollSnapPoint offsetAtEnd = VerifySucceeds(() => new RepeatedScrollSnapPoint(offset: 0.0, interval: 2.5, start: -40.0, end: 0.0, alignment: ScrollSnapPointsAlignment.Near), "RepeatedScrollSnapPoint with offset equal to end");
                if (offsetAtEnd != null)
                {
                    Verify.AreEqual(0.0, offsetAtEnd.Offset, "Offset equal to End");
                    Verify.AreEqual(0.0, offsetAtEnd.End);
                    Verify.AreEqual(-40.0, offsetAtEnd.Start);
                    Verify.AreEqual(2.5, offsetAtEnd.Interval);
                    Verify.AreEqual(ScrollSnapPointsAlignment.Near, offsetAtEnd.Alignment);
                }

                ZoomSnapPoint zoomSnapPoint = new ZoomSnapPoint(snapPointValue: 0.25);
                Verify.AreEqual(0.25, zoomSnapPoint.Value, "ZoomSnapPoint.Value");

                RepeatedZoomSnapPoint repeatedZoomSnapPoint = new RepeatedZoomSnapPoint(offset: 2.0, interval: 0.5, start: 1.25, end: 4.75);
                Verify.AreEqual(2.0, repeatedZoomSnapPoint.Offset, "RepeatedZoomSnapPoint.Offset");
                Verify.AreEqual(0.5, repeatedZoomSnapPoint.Interval, "RepeatedZoomSnapPoint.Interval");
                Verify.AreEqual(1.25, repeatedZoomSnapPoint.Start, "RepeatedZoomSnapPoint.Start");
                Verify.AreEqual(4.75, repeatedZoomSnapPoint.End, "RepeatedZoomSnapPoint.End");

                RepeatedZoomSnapPoint zoomOffsetAtEnd = VerifySucceeds(() => new RepeatedZoomSnapPoint(offset: 4.0, interval: 1.0, start: 1.0, end: 4.0), "RepeatedZoomSnapPoint with offset equal to end");
                if (zoomOffsetAtEnd != null)
                {
                    Verify.AreEqual(4.0, zoomOffsetAtEnd.Offset, "Zoom offset equal to End");
                    Verify.AreEqual(1.0, zoomOffsetAtEnd.Start);
                    Verify.AreEqual(4.0, zoomOffsetAtEnd.End);
                    Verify.AreEqual(1.0, zoomOffsetAtEnd.Interval);
                }
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the RepeatedScrollSnapPoint and RepeatedZoomSnapPoint constructors reject an offset outside [start, end], an empty range and a non-positive interval, and accept the inclusive boundaries.")]
        public void RepeatedSnapPointConstructorValidation()
        {
            RunOnUIThread.Execute(() =>
            {
                Log.Comment("RepeatedScrollSnapPoint: empty or inverted range.");
                Verify.Throws<ArgumentException>(() => { new RepeatedScrollSnapPoint(offset: 10, interval: 10, start: 10, end: 10, alignment: ScrollSnapPointsAlignment.Near); });
                Verify.Throws<ArgumentException>(() => { new RepeatedScrollSnapPoint(offset: 10, interval: 10, start: 20, end: 10, alignment: ScrollSnapPointsAlignment.Near); });
                Verify.AreEqual<double?>(10.001, VerifySucceeds(() => new RepeatedScrollSnapPoint(offset: 10, interval: 10, start: 10, end: 10.001, alignment: ScrollSnapPointsAlignment.Near), "RepeatedScrollSnapPoint end slightly greater than start")?.End, "end slightly greater than start is accepted");

                Log.Comment("RepeatedScrollSnapPoint: offset outside [start, end].");
                Verify.Throws<ArgumentException>(() => { new RepeatedScrollSnapPoint(offset: 9.999, interval: 10, start: 10, end: 100, alignment: ScrollSnapPointsAlignment.Near); });
                Verify.Throws<ArgumentException>(() => { new RepeatedScrollSnapPoint(offset: 100.001, interval: 10, start: 10, end: 100, alignment: ScrollSnapPointsAlignment.Near); });
                Verify.AreEqual<double?>(10.0, VerifySucceeds(() => new RepeatedScrollSnapPoint(offset: 10, interval: 10, start: 10, end: 100, alignment: ScrollSnapPointsAlignment.Near), "RepeatedScrollSnapPoint offset == start")?.Offset, "offset == start is accepted");
                Verify.AreEqual<double?>(100.0, VerifySucceeds(() => new RepeatedScrollSnapPoint(offset: 100, interval: 10, start: 10, end: 100, alignment: ScrollSnapPointsAlignment.Near), "RepeatedScrollSnapPoint offset == end")?.Offset, "offset == end is accepted");

                Log.Comment("RepeatedScrollSnapPoint: non-positive interval.");
                Verify.Throws<ArgumentException>(() => { new RepeatedScrollSnapPoint(offset: 20, interval: 0, start: 10, end: 100, alignment: ScrollSnapPointsAlignment.Near); });
                Verify.Throws<ArgumentException>(() => { new RepeatedScrollSnapPoint(offset: 20, interval: -0.001, start: 10, end: 100, alignment: ScrollSnapPointsAlignment.Near); });
                Verify.AreEqual<double?>(0.001, VerifySucceeds(() => new RepeatedScrollSnapPoint(offset: 20, interval: 0.001, start: 10, end: 100, alignment: ScrollSnapPointsAlignment.Near), "RepeatedScrollSnapPoint small positive interval")?.Interval, "small positive interval is accepted");

                Log.Comment("RepeatedZoomSnapPoint: empty or inverted range.");
                Verify.Throws<ArgumentException>(() => { new RepeatedZoomSnapPoint(offset: 1, interval: 1, start: 1, end: 1); });
                Verify.Throws<ArgumentException>(() => { new RepeatedZoomSnapPoint(offset: 1, interval: 1, start: 2, end: 1); });
                Verify.AreEqual<double?>(1.001, VerifySucceeds(() => new RepeatedZoomSnapPoint(offset: 1, interval: 1, start: 1, end: 1.001), "RepeatedZoomSnapPoint end slightly greater than start")?.End, "end slightly greater than start is accepted");

                Log.Comment("RepeatedZoomSnapPoint: offset outside [start, end].");
                Verify.Throws<ArgumentException>(() => { new RepeatedZoomSnapPoint(offset: 0.999, interval: 1, start: 1, end: 4); });
                Verify.Throws<ArgumentException>(() => { new RepeatedZoomSnapPoint(offset: 4.001, interval: 1, start: 1, end: 4); });
                Verify.AreEqual<double?>(1.0, VerifySucceeds(() => new RepeatedZoomSnapPoint(offset: 1, interval: 1, start: 1, end: 4), "RepeatedZoomSnapPoint offset == start")?.Offset, "offset == start is accepted");
                Verify.AreEqual<double?>(4.0, VerifySucceeds(() => new RepeatedZoomSnapPoint(offset: 4, interval: 1, start: 1, end: 4), "RepeatedZoomSnapPoint offset == end")?.Offset, "offset == end is accepted");

                Log.Comment("RepeatedZoomSnapPoint: non-positive interval.");
                Verify.Throws<ArgumentException>(() => { new RepeatedZoomSnapPoint(offset: 2, interval: 0, start: 1, end: 4); });
                Verify.Throws<ArgumentException>(() => { new RepeatedZoomSnapPoint(offset: 2, interval: -0.001, start: 1, end: 4); });
                Verify.AreEqual<double?>(0.001, VerifySucceeds(() => new RepeatedZoomSnapPoint(offset: 2, interval: 0.001, start: 1, end: 4), "RepeatedZoomSnapPoint small positive interval")?.Interval, "small positive interval is accepted");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies ScrollPresenter.ZoomSnapPoints accepts duplicate ZoomSnapPoints and irregular snap points at the edges of a RepeatedZoomSnapPoint range, and rejects duplicate repeated ranges and irregular snap points inside a repeated range.")]
        public void ZoomSnapPointsCollectionRules()
        {
            RunOnUIThread.Execute(() =>
            {
                Log.Comment("Duplicate irregular zoom snap points are combined, not rejected.");
                ScrollPresenter scrollPresenter = new ScrollPresenter();
                ZoomSnapPoint firstDuplicate = new ZoomSnapPoint(snapPointValue: 2.0);
                VerifySucceeds(() => scrollPresenter.ZoomSnapPoints.Add(firstDuplicate), "adding the first ZoomSnapPoint at 2");
                VerifySucceeds(() => scrollPresenter.ZoomSnapPoints.Add(new ZoomSnapPoint(snapPointValue: 2.0)), "adding a second ZoomSnapPoint at 2");
                VerifySucceeds(() => scrollPresenter.ZoomSnapPoints.Add(new ZoomSnapPoint(snapPointValue: 2.0)), "adding a third ZoomSnapPoint at 2");
                Verify.AreEqual(3, scrollPresenter.ZoomSnapPoints.Count);
                // Same test hook the existing ScrollPresenter snap point tests use (CanShareSnapPointsInMultipleCollections):
                // the two later duplicates are combined into the first one's consolidated entry.
                Verify.AreEqual(2, ScrollPresenterTestHooks.GetZoomSnapPointCombinationCount(scrollPresenter, firstDuplicate), "Two duplicates combined into the first ZoomSnapPoint");

                Log.Comment("A second repeated zoom snap point with the same [start, end] range is rejected, even with a different offset and interval.");
                scrollPresenter = new ScrollPresenter();
                scrollPresenter.ZoomSnapPoints.Add(new RepeatedZoomSnapPoint(offset: 2, interval: 1, start: 1, end: 4));
                Verify.Throws<ArgumentException>(() => { scrollPresenter.ZoomSnapPoints.Add(new RepeatedZoomSnapPoint(offset: 1.5, interval: 0.5, start: 1, end: 4)); });

                Log.Comment("Irregular zoom snap points exactly at the start and end of a repeated range, and outside of it, are accepted.");
                scrollPresenter = new ScrollPresenter();
                VerifySucceeds(() => scrollPresenter.ZoomSnapPoints.Add(new RepeatedZoomSnapPoint(offset: 2, interval: 1, start: 1, end: 4)), "adding the RepeatedZoomSnapPoint [1, 4]");
                VerifySucceeds(() => scrollPresenter.ZoomSnapPoints.Add(new ZoomSnapPoint(snapPointValue: 1.0)), "adding a ZoomSnapPoint at the repeated range start");
                VerifySucceeds(() => scrollPresenter.ZoomSnapPoints.Add(new ZoomSnapPoint(snapPointValue: 4.0)), "adding a ZoomSnapPoint at the repeated range end");
                VerifySucceeds(() => scrollPresenter.ZoomSnapPoints.Add(new ZoomSnapPoint(snapPointValue: 0.5)), "adding a ZoomSnapPoint below the repeated range");
                VerifySucceeds(() => scrollPresenter.ZoomSnapPoints.Add(new ZoomSnapPoint(snapPointValue: 6.0)), "adding a ZoomSnapPoint above the repeated range");
                Verify.AreEqual(5, scrollPresenter.ZoomSnapPoints.Count);

                Log.Comment("Irregular zoom snap points strictly inside a repeated range are rejected, close to either edge and regardless of insertion order.");
                foreach (double insideValue in new double[] { 1.01, 3.99 })
                {
                    scrollPresenter = new ScrollPresenter();
                    scrollPresenter.ZoomSnapPoints.Add(new RepeatedZoomSnapPoint(offset: 2, interval: 1, start: 1, end: 4));
                    Verify.Throws<ArgumentException>(() => { scrollPresenter.ZoomSnapPoints.Add(new ZoomSnapPoint(snapPointValue: insideValue)); });
                }

                scrollPresenter = new ScrollPresenter();
                scrollPresenter.ZoomSnapPoints.Add(new ZoomSnapPoint(snapPointValue: 2.5));
                Verify.Throws<ArgumentException>(() => { scrollPresenter.ZoomSnapPoints.Add(new RepeatedZoomSnapPoint(offset: 2, interval: 1, start: 1, end: 4)); });
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies ZoomTo with SnapPointsMode.Default snaps to the nearest repetition of a RepeatedZoomSnapPoint inside its range and to the irregular neighbors outside of it, and that SnapPointsMode.Ignore does not snap.")]
        public void ZoomToEvaluatesMixedZoomSnapPoints()
        {
            ScrollPresenter scrollPresenter = SetupLoadedScrollPresenter(CreateRectangleContent());

            RunOnUIThread.Execute(() =>
            {
                // Repetitions at 1, 2, 3 and 4 (first repetition computed from offset 2), plus irregular neighbors 0.5 and 6.
                scrollPresenter.ZoomSnapPoints.Add(new ZoomSnapPoint(snapPointValue: 0.5));
                scrollPresenter.ZoomSnapPoints.Add(new RepeatedZoomSnapPoint(offset: 2, interval: 1, start: 1, end: 4));
                scrollPresenter.ZoomSnapPoints.Add(new ZoomSnapPoint(snapPointValue: 6.0));
            });
            IdleSynchronizer.Wait();

            // Each requested value differs from the current zoom factor's snapped result so every request changes the view.
            ZoomToAndVerify(scrollPresenter, 0.8f, ScrollingSnapPointsMode.Default, 0.5f, "below the repeated range snaps to the irregular 0.5 snap point");
            ZoomToAndVerify(scrollPresenter, 1.2f, ScrollingSnapPointsMode.Default, 1.0f, "closer to the first repetition");
            ZoomToAndVerify(scrollPresenter, 1.75f, ScrollingSnapPointsMode.Default, 2.0f, "closer to the next repetition");
            ZoomToAndVerify(scrollPresenter, 3.5f, ScrollingSnapPointsMode.Default, 3.0f, "exact midpoint snaps to the previous repetition");
            ZoomToAndVerify(scrollPresenter, 1.5f, ScrollingSnapPointsMode.Default, 1.0f, "exact midpoint after the first repetition snaps to the first repetition");
            ZoomToAndVerify(scrollPresenter, 4.0f, ScrollingSnapPointsMode.Default, 4.0f, "the range end is the last repetition");
            ZoomToAndVerify(scrollPresenter, 4.25f, ScrollingSnapPointsMode.Default, 6.0f, "just past the repeated range snaps to the irregular 6 snap point");
            ZoomToAndVerify(scrollPresenter, 0.99f, ScrollingSnapPointsMode.Default, 0.5f, "just below the repeated range snaps to the irregular 0.5 snap point");
            ZoomToAndVerify(scrollPresenter, 2.6f, ScrollingSnapPointsMode.Default, 3.0f, "closer to the next repetition");
            ZoomToAndVerify(scrollPresenter, 2.3f, ScrollingSnapPointsMode.Ignore, 2.3f, "SnapPointsMode.Ignore keeps the requested value");

            RunOnUIThread.Execute(() =>
            {
                Log.Comment("Replacing the zoom snap points with a single fractional RepeatedZoomSnapPoint: repetitions 1.25, 1.75, 2.25 and 2.75 within [1.25, 3].");
                scrollPresenter.ZoomSnapPoints.Clear();
                scrollPresenter.ZoomSnapPoints.Add(new RepeatedZoomSnapPoint(offset: 1.75, interval: 0.5, start: 1.25, end: 3.0));
            });
            IdleSynchronizer.Wait();

            ZoomToAndVerify(scrollPresenter, 2.6f, ScrollingSnapPointsMode.Default, 2.75f, "closer to the last repetition");
            ZoomToAndVerify(scrollPresenter, 1.5f, ScrollingSnapPointsMode.Default, 1.25f, "exact midpoint snaps to the first repetition");
            ZoomToAndVerify(scrollPresenter, 3.0f, ScrollingSnapPointsMode.Default, 2.75f, "exact midpoint between 2.75 and 3.25 snaps to the previous repetition");
            ZoomToAndVerify(scrollPresenter, 1.2f, ScrollingSnapPointsMode.Default, 1.2f, "below the only repeated range no snap point applies");
            ZoomToAndVerify(scrollPresenter, 3.1f, ScrollingSnapPointsMode.Default, 3.1f, "above the only repeated range no snap point applies");

            RunOnUIThread.Execute(() =>
            {
                Log.Comment("Irregular 0.5, RepeatedZoomSnapPoint [1, 4], then an irregular snap point at the repeated range start 1.");
                scrollPresenter.ZoomSnapPoints.Clear();
                VerifySucceeds(() => scrollPresenter.ZoomSnapPoints.Add(new ZoomSnapPoint(snapPointValue: 0.5)), "adding the ZoomSnapPoint at 0.5");
                VerifySucceeds(() => scrollPresenter.ZoomSnapPoints.Add(new RepeatedZoomSnapPoint(offset: 2, interval: 1, start: 1, end: 4)), "adding the RepeatedZoomSnapPoint [1, 4]");
                VerifySucceeds(() => scrollPresenter.ZoomSnapPoints.Add(new ZoomSnapPoint(snapPointValue: 1.0)), "adding the ZoomSnapPoint at the repeated range start");
            });
            IdleSynchronizer.Wait();

            // The irregular snap point at 1 sorts between 0.5 and the repeated range, so it owns [0.75, 1].
            ZoomToAndVerify(scrollPresenter, 0.9f, ScrollingSnapPointsMode.Default, 1.0f, "between the midpoint 0.75 and the repeated range start snaps to the irregular snap point at 1");
            ZoomToAndVerify(scrollPresenter, 0.7f, ScrollingSnapPointsMode.Default, 0.5f, "below the midpoint 0.75 snaps to the irregular snap point at 0.5");
            ZoomToAndVerify(scrollPresenter, 2.4f, ScrollingSnapPointsMode.Default, 2.0f, "inside the repeated range snaps to its nearest repetition");

            ClearContent();
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that AddZoomVelocity inertia started while resting on a repetition of a RepeatedZoomSnapPoint or on an irregular neighbor rests on the snap point nearest to its natural end (regular inertia snapping around repeated zoom snap points).")]
        public void ZoomInertiaSnapsAroundRepeatedZoomSnapPoints()
        {
            ScrollPresenter scrollPresenter = SetupLoadedScrollPresenter(CreateRectangleContent());

            RunOnUIThread.Execute(() =>
            {
                scrollPresenter.ZoomSnapPoints.Add(new ZoomSnapPoint(snapPointValue: 0.5));
                scrollPresenter.ZoomSnapPoints.Add(new RepeatedZoomSnapPoint(offset: 2, interval: 1, start: 1, end: 4));
                scrollPresenter.ZoomSnapPoints.Add(new ZoomSnapPoint(snapPointValue: 6.0));
            });
            IdleSynchronizer.Wait();

            // Each velocity naturally moves the zoom factor past the midpoint toward the neighboring snap point (about 0.9 x velocity at
            // decay rate 0.6675), so the expected resting value is that neighbor. Only regular inertia snapping is verified: inertia
            // started through AddZoomVelocity is not impulse inertia, so the ignored-value (impulse) handling that resting on a snap
            // point sets up is reached but not observable through this public API.
            ZoomToAndVerify(scrollPresenter, 2.0f, ScrollingSnapPointsMode.Ignore, 2.0f, "rest on an inner repetition");
            AddZoomVelocityAndVerify(scrollPresenter, 0.9f, 3.0f, "inertia from the inner repetition 2 rests on the next repetition 3");

            ZoomToAndVerify(scrollPresenter, 4.0f, ScrollingSnapPointsMode.Ignore, 4.0f, "rest on the last repetition");
            AddZoomVelocityAndVerify(scrollPresenter, -0.9f, 3.0f, "backward inertia from the last repetition 4 rests on the previous repetition 3");

            ZoomToAndVerify(scrollPresenter, 1.0f, ScrollingSnapPointsMode.Ignore, 1.0f, "rest on the first repetition");
            AddZoomVelocityAndVerify(scrollPresenter, 0.9f, 2.0f, "inertia from the first repetition 1 rests on the next repetition 2");

            ZoomToAndVerify(scrollPresenter, 0.5f, ScrollingSnapPointsMode.Ignore, 0.5f, "rest on the irregular 0.5 snap point");
            // A smaller velocity here keeps the natural displacement (about 0.63) centered in the [0.25, 1.0] window that rests on 1.
            AddZoomVelocityAndVerify(scrollPresenter, 0.7f, 1.0f, "inertia from the irregular 0.5 snap point rests on the first repetition 1");

            // Resting on the irregular snap point that follows the repeated range, then regular (non-inertia) snapping.
            ZoomToAndVerify(scrollPresenter, 6.0f, ScrollingSnapPointsMode.Ignore, 6.0f, "rest on the irregular 6 snap point");
            ZoomToAndVerify(scrollPresenter, 2.2f, ScrollingSnapPointsMode.Default, 2.0f, "regular zones still apply after resting on the irregular 6 snap point");

            ClearContent();
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that zoom inertia ending inside a RepeatedZoomSnapPoint range, before its first repetition (offset not a whole number of intervals from start), rests on that first repetition.")]
        public void ZoomInertiaRestsOnFirstRepetitionDerivedFromOffset()
        {
            ScrollPresenter scrollPresenter = SetupLoadedScrollPresenter(CreateRectangleContent());

            // Calibration without snap points: natural zoom factor displacement per unit of zoom factor velocity from 2.9.
            const float calibrationVelocity = -1.0f;
            ZoomToAndVerify(scrollPresenter, 2.9f, ScrollingSnapPointsMode.Ignore, 2.9f, "calibration start");
            float naturalZoomFactor = AddZoomVelocityAndMeasure(scrollPresenter, calibrationVelocity, "calibration inertia without snap points");
            double displacementPerVelocityUnit = (naturalZoomFactor - 2.9) / calibrationVelocity;
            Log.Comment("Natural zoom factor displacement per velocity unit: " + displacementPerVelocityUnit.ToString(CultureInfo.InvariantCulture));
            Verify.IsGreaterThan(displacementPerVelocityUnit, 0.1, "Zoom inertia moves the zoom factor in the velocity direction");

            RunOnUIThread.Execute(() =>
            {
                // Start 1, offset 2.9, interval 2: repetitions 2.9, 4.9 and 6.9. The first repetition is 2.9, not 0.9, since 0.9 is before Start.
                VerifySucceeds(() => scrollPresenter.ZoomSnapPoints.Add(new RepeatedZoomSnapPoint(offset: 2.9, interval: 2, start: 1, end: 6.9)), "adding the RepeatedZoomSnapPoint [1, 6.9]");
            });
            IdleSynchronizer.Wait();

            // Natural end 1.45: inside [Start, first repetition - interval/2) = [1, 1.9), where the only snap point to rest on is the first repetition 2.9.
            ZoomToAndVerify(scrollPresenter, 2.9f, ScrollingSnapPointsMode.Ignore, 2.9f, "rest on the first repetition");
            float velocity = (float)((1.45 - 2.9) / displacementPerVelocityUnit);
            AddZoomVelocityAndVerify(scrollPresenter, velocity, 2.9f, "inertia ending at about 1.45, before the first repetition, rests on the first repetition 2.9");

            ClearContent();
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that AddScrollVelocity inertia started while resting on the first or last repetition of a RepeatedScrollSnapPoint surrounded by ScrollSnapPoints rests on the repetition nearest to its natural end (regular inertia snapping).")]
        public void ScrollInertiaSnapsAtRepeatedScrollSnapPointEdges()
        {
            ScrollPresenter scrollPresenter = SetupLoadedScrollPresenter(CreateRectangleContent());

            RunOnUIThread.Execute(() =>
            {
                // Repetitions at 100, 200, 300 and 400, with irregular neighbors at 0 and 600.
                scrollPresenter.HorizontalSnapPoints.Add(new ScrollSnapPoint(snapPointValue: 0, alignment: ScrollSnapPointsAlignment.Near));
                scrollPresenter.HorizontalSnapPoints.Add(new RepeatedScrollSnapPoint(offset: 100, interval: 100, start: 100, end: 400, alignment: ScrollSnapPointsAlignment.Near));
                scrollPresenter.HorizontalSnapPoints.Add(new ScrollSnapPoint(snapPointValue: 600, alignment: ScrollSnapPointsAlignment.Near));
            });
            IdleSynchronizer.Wait();

            // Each velocity naturally moves the offset by roughly 110 pixels (default decay rate), past the midpoint toward the
            // neighboring repetition, so the expected resting offset is that repetition. Only regular inertia snapping is verified:
            // AddScrollVelocity inertia is not impulse inertia, so the ignored-value (impulse) handling is reached but not observable here.
            ScrollToAndVerify(scrollPresenter, 100.0, 0.0, ScrollingSnapPointsMode.Ignore, 100.0, 0.0, "rest on the first repetition");
            AddScrollVelocityAndVerify(scrollPresenter, 400.0f, 200.0, "inertia from the first repetition 100 rests on the next repetition 200");

            ScrollToAndVerify(scrollPresenter, 400.0, 0.0, ScrollingSnapPointsMode.Ignore, 400.0, 0.0, "rest on the last repetition");
            AddScrollVelocityAndVerify(scrollPresenter, -400.0f, 300.0, "backward inertia from the last repetition 400 rests on the previous repetition 300");

            ClearContent();
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the ScrollingScrollOptions and ScrollingZoomOptions setters (and the one-argument ScrollingZoomOptions constructor) and that the updated settings drive ScrollTo and ZoomTo.")]
        public void ScrollingOptionsSettersDriveViewChanges()
        {
            RunOnUIThread.Execute(() =>
            {
                ScrollingZoomOptions zoomOptions = new ScrollingZoomOptions(ScrollingAnimationMode.Disabled);
                Verify.AreEqual(ScrollingAnimationMode.Disabled, zoomOptions.AnimationMode, "one-argument constructor AnimationMode");
                Verify.AreEqual(ScrollingSnapPointsMode.Default, zoomOptions.SnapPointsMode, "one-argument constructor defaults SnapPointsMode to Default");

                ScrollingScrollOptions scrollOptions = new ScrollingScrollOptions(ScrollingAnimationMode.Auto, ScrollingSnapPointsMode.Ignore);

                foreach (ScrollingAnimationMode animationMode in new ScrollingAnimationMode[] { ScrollingAnimationMode.Enabled, ScrollingAnimationMode.Auto, ScrollingAnimationMode.Disabled, ScrollingAnimationMode.Disabled })
                {
                    zoomOptions.AnimationMode = animationMode;
                    scrollOptions.AnimationMode = animationMode;
                    Verify.AreEqual(animationMode, zoomOptions.AnimationMode, "ScrollingZoomOptions.AnimationMode setter");
                    Verify.AreEqual(animationMode, scrollOptions.AnimationMode, "ScrollingScrollOptions.AnimationMode setter");
                    Verify.AreEqual(ScrollingSnapPointsMode.Default, zoomOptions.SnapPointsMode, "AnimationMode setter leaves ScrollingZoomOptions.SnapPointsMode unchanged");
                    Verify.AreEqual(ScrollingSnapPointsMode.Ignore, scrollOptions.SnapPointsMode, "AnimationMode setter leaves ScrollingScrollOptions.SnapPointsMode unchanged");
                }

                foreach (ScrollingSnapPointsMode snapPointsMode in new ScrollingSnapPointsMode[] { ScrollingSnapPointsMode.Ignore, ScrollingSnapPointsMode.Default, ScrollingSnapPointsMode.Default })
                {
                    zoomOptions.SnapPointsMode = snapPointsMode;
                    scrollOptions.SnapPointsMode = snapPointsMode;
                    Verify.AreEqual(snapPointsMode, zoomOptions.SnapPointsMode, "ScrollingZoomOptions.SnapPointsMode setter");
                    Verify.AreEqual(snapPointsMode, scrollOptions.SnapPointsMode, "ScrollingScrollOptions.SnapPointsMode setter");
                    Verify.AreEqual(ScrollingAnimationMode.Disabled, zoomOptions.AnimationMode, "SnapPointsMode setter leaves ScrollingZoomOptions.AnimationMode unchanged");
                    Verify.AreEqual(ScrollingAnimationMode.Disabled, scrollOptions.AnimationMode, "SnapPointsMode setter leaves ScrollingScrollOptions.AnimationMode unchanged");
                }
            });

            ScrollPresenter scrollPresenter = SetupLoadedScrollPresenter(CreateRectangleContent());
            int scrollAnimationStartingCount = 0;
            int zoomAnimationStartingCount = 0;
            ScrollPresenterScrollingScrollAnimationStartingHandler scrollAnimationStartingHandler = (sender, args) => { scrollAnimationStartingCount++; };
            ScrollPresenterScrollingZoomAnimationStartingHandler zoomAnimationStartingHandler = (sender, args) => { zoomAnimationStartingCount++; };
            ScrollingScrollOptions options = null;
            ScrollingZoomOptions zoomFactorOptions = null;

            RunOnUIThread.Execute(() =>
            {
                scrollPresenter.VerticalSnapPoints.Add(new ScrollSnapPoint(snapPointValue: 150, alignment: ScrollSnapPointsAlignment.Near));
                scrollPresenter.ZoomSnapPoints.Add(new ZoomSnapPoint(snapPointValue: 2.0));
                scrollPresenter.ScrollAnimationStarting += scrollAnimationStartingHandler;
                scrollPresenter.ZoomAnimationStarting += zoomAnimationStartingHandler;

                // Constructed with the opposite settings; the setters must win.
                options = new ScrollingScrollOptions(ScrollingAnimationMode.Enabled, ScrollingSnapPointsMode.Ignore);
                options.AnimationMode = ScrollingAnimationMode.Disabled;
                options.SnapPointsMode = ScrollingSnapPointsMode.Default;

                zoomFactorOptions = new ScrollingZoomOptions(ScrollingAnimationMode.Enabled);
                zoomFactorOptions.AnimationMode = ScrollingAnimationMode.Disabled;
            });
            IdleSynchronizer.Wait();

            ScrollToAndVerify(scrollPresenter, 0.0, 120.0, options, 0.0, 150.0, "SnapPointsMode set to Default snaps to the vertical snap point");
            RunOnUIThread.Execute(() => { options.SnapPointsMode = ScrollingSnapPointsMode.Ignore; });
            ScrollToAndVerify(scrollPresenter, 0.0, 120.0, options, 0.0, 120.0, "SnapPointsMode set to Ignore keeps the requested offset");
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(0, scrollAnimationStartingCount, "AnimationMode set to Disabled raises no ScrollAnimationStarting");
                options.AnimationMode = ScrollingAnimationMode.Enabled;
            });
            ScrollToAndVerify(scrollPresenter, 0.0, 60.0, options, 0.0, 60.0, "animated scroll with AnimationMode set to Enabled");
            RunOnUIThread.Execute(() => { Verify.AreEqual(1, scrollAnimationStartingCount, "AnimationMode set to Enabled raises ScrollAnimationStarting once"); });

            ZoomToAndVerify(scrollPresenter, 1.3f, null, zoomFactorOptions, 2.0f, "one-argument ScrollingZoomOptions snaps by default");
            RunOnUIThread.Execute(() => { zoomFactorOptions.SnapPointsMode = ScrollingSnapPointsMode.Ignore; });
            ZoomToAndVerify(scrollPresenter, 1.3f, null, zoomFactorOptions, 1.3f, "SnapPointsMode set to Ignore keeps the requested zoom factor");
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(0, zoomAnimationStartingCount, "AnimationMode set to Disabled raises no ZoomAnimationStarting");
                zoomFactorOptions.AnimationMode = ScrollingAnimationMode.Enabled;
            });
            ZoomToAndVerify(scrollPresenter, 1.6f, null, zoomFactorOptions, 1.6f, "animated zoom with AnimationMode set to Enabled");

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(1, zoomAnimationStartingCount, "AnimationMode set to Enabled raises ZoomAnimationStarting once");
                scrollPresenter.ScrollAnimationStarting -= scrollAnimationStartingHandler;
                scrollPresenter.ZoomAnimationStarting -= zoomAnimationStartingHandler;
            });

            ClearContent();
        }

        [TestMethod]
        [TestProperty("Description", "Verifies ScrollingZoomAnimationStartingEventArgs.CenterPoint for explicit and default center points, that Animation rejects null and that a replacement animation is used.")]
        public void ZoomAnimationStartingCenterPointAndCustomAnimation()
        {
            ScrollPresenter scrollPresenter = SetupLoadedScrollPresenter(CreateRectangleContent());
            List<Vector2> centerPoints = new List<Vector2>();
            List<float> startZoomFactors = new List<float>();
            List<float> endZoomFactors = new List<float>();
            bool nullAnimationRejected = false;
            bool stockAnimationKeptAfterNull = false;
            bool customAnimationReturned = false;
            bool replaceAnimation = false;

            ScrollPresenterScrollingZoomAnimationStartingHandler handler = (sender, args) =>
            {
                centerPoints.Add(args.CenterPoint);
                startZoomFactors.Add(args.StartZoomFactor);
                endZoomFactors.Add(args.EndZoomFactor);

                if (replaceAnimation)
                {
                    CompositionAnimation stockAnimation = args.Animation;
                    stockAnimation.Comment = "stockZoomAnimation";
                    try
                    {
                        args.Animation = null;
                    }
                    catch (ArgumentException)
                    {
                        nullAnimationRejected = true;
                    }
                    stockAnimationKeptAfterNull = args.Animation != null && args.Animation.Comment == "stockZoomAnimation";

                    ScalarKeyFrameAnimation customAnimation = stockAnimation.Compositor.CreateScalarKeyFrameAnimation();
                    customAnimation.Comment = "customZoomAnimation";
                    customAnimation.InsertKeyFrame(1.0f, 3.0f);
                    customAnimation.Duration = TimeSpan.FromMilliseconds(250);
                    args.Animation = customAnimation;
                    customAnimationReturned = args.Animation != null && args.Animation.Comment == "customZoomAnimation";
                }
            };

            RunOnUIThread.Execute(() => { scrollPresenter.ZoomAnimationStarting += handler; });

            ZoomToAndVerify(scrollPresenter, 1.5f, new Vector2(100.0f, 50.0f), new ScrollingZoomOptions(ScrollingAnimationMode.Enabled, ScrollingSnapPointsMode.Ignore), 1.5f, "animated zoom around an explicit center point");
            ZoomToAndVerify(scrollPresenter, 1.25f, null, new ScrollingZoomOptions(ScrollingAnimationMode.Enabled, ScrollingSnapPointsMode.Ignore), 1.25f, "animated zoom around the default center point");

            RunOnUIThread.Execute(() => { replaceAnimation = true; });
            ZoomToAndVerify(scrollPresenter, 2.0f, null, new ScrollingZoomOptions(ScrollingAnimationMode.Enabled, ScrollingSnapPointsMode.Ignore), 3.0f, "the replacement animation ends at zoom factor 3 instead of the requested 2");

            RunOnUIThread.Execute(() =>
            {
                scrollPresenter.ZoomAnimationStarting -= handler;

                Verify.AreEqual(3, centerPoints.Count, "ZoomAnimationStarting raised once per animated ZoomTo");
                Verify.AreEqual(new Vector2(100.0f, 50.0f), centerPoints[0], "CenterPoint is the explicit center point");
                Verify.AreEqual(new Vector2((float)(c_viewportWidth / 2.0), (float)(c_viewportHeight / 2.0)), centerPoints[1], "CenterPoint defaults to the viewport center");
                Verify.AreEqual(new Vector2((float)(c_viewportWidth / 2.0), (float)(c_viewportHeight / 2.0)), centerPoints[2], "CenterPoint defaults to the viewport center");
                Verify.AreEqual(1.0f, startZoomFactors[0]);
                Verify.AreEqual(1.5f, endZoomFactors[0]);
                Verify.AreEqual(1.5f, startZoomFactors[1]);
                Verify.AreEqual(1.25f, endZoomFactors[1]);
                Verify.AreEqual(1.25f, startZoomFactors[2]);
                Verify.AreEqual(2.0f, endZoomFactors[2]);
                Verify.IsTrue(nullAnimationRejected, "Setting Animation to null throws ArgumentException");
                Verify.IsTrue(stockAnimationKeptAfterNull, "A rejected null Animation leaves the stock animation in place");
                Verify.IsTrue(customAnimationReturned, "Animation returns the replacement animation");
            });

            ClearContent();
        }

        [TestMethod]
        [TestProperty("Description", "Verifies ScrollingScrollAnimationStartingEventArgs.Animation rejects null and that a replacement animation is used for the offsets change.")]
        public void ScrollAnimationStartingCustomAnimation()
        {
            ScrollPresenter scrollPresenter = SetupLoadedScrollPresenter(CreateRectangleContent());
            bool nullAnimationRejected = false;
            bool stockAnimationKeptAfterNull = false;
            bool customAnimationReturned = false;
            int animationStartingCount = 0;

            ScrollPresenterScrollingScrollAnimationStartingHandler handler = (sender, args) =>
            {
                animationStartingCount++;
                CompositionAnimation stockAnimation = args.Animation;
                stockAnimation.Comment = "stockScrollAnimation";
                try
                {
                    args.Animation = null;
                }
                catch (ArgumentException)
                {
                    nullAnimationRejected = true;
                }
                stockAnimationKeptAfterNull = args.Animation != null && args.Animation.Comment == "stockScrollAnimation";

                // Content larger than the viewport and zoom factor 1: positions equal offsets.
                Vector3KeyFrameAnimation customAnimation = stockAnimation.Compositor.CreateVector3KeyFrameAnimation();
                customAnimation.Comment = "customScrollAnimation";
                customAnimation.InsertKeyFrame(1.0f, new Vector3(200.0f, 80.0f, 0.0f));
                customAnimation.Duration = TimeSpan.FromMilliseconds(250);
                args.Animation = customAnimation;
                customAnimationReturned = args.Animation != null && args.Animation.Comment == "customScrollAnimation";
            };

            RunOnUIThread.Execute(() => { scrollPresenter.ScrollAnimationStarting += handler; });

            ScrollToAndVerify(scrollPresenter, 100.0, 50.0, new ScrollingScrollOptions(ScrollingAnimationMode.Enabled, ScrollingSnapPointsMode.Ignore), 200.0, 80.0, "the replacement animation ends at (200, 80) instead of the requested (100, 50)");

            RunOnUIThread.Execute(() =>
            {
                scrollPresenter.ScrollAnimationStarting -= handler;
                Verify.AreEqual(1, animationStartingCount, "ScrollAnimationStarting raised once");
                Verify.IsTrue(nullAnimationRejected, "Setting Animation to null throws ArgumentException");
                Verify.IsTrue(stockAnimationKeptAfterNull, "A rejected null Animation leaves the stock animation in place");
                Verify.IsTrue(customAnimationReturned, "Animation returns the replacement animation");
            });

            ClearContent();
        }

        [TestMethod]
        [TestProperty("Description", "Verifies ScrollTo/ScrollBy requests raised by the vertical and then the horizontal IScrollController in the same tick are coalesced into one view change with one correlation id.")]
        public void ScrollControllerRequestsCoalesceAcrossOrientations()
        {
            ScrollPresenter scrollPresenter = SetupLoadedScrollPresenter(CreateRectangleContent());
            RequestRaisingScrollController horizontalScrollController = null;
            RequestRaisingScrollController verticalScrollController = null;

            RunOnUIThread.Execute(() =>
            {
                horizontalScrollController = new RequestRaisingScrollController();
                verticalScrollController = new RequestRaisingScrollController();
                scrollPresenter.HorizontalScrollController = horizontalScrollController;
                scrollPresenter.VerticalScrollController = verticalScrollController;
            });
            IdleSynchronizer.Wait();

            Log.Comment("Vertical ScrollTo followed by horizontal ScrollTo in the same tick.");
            int scrollToCorrelationId = -1;
            WaitForViewChange(scrollPresenter, isForZoom: false, description: "coalesced ScrollTo requests", startViewChange: () =>
            {
                int verticalId = verticalScrollController.RaiseScrollTo(100.0, new ScrollingScrollOptions(ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Ignore));
                int horizontalId = horizontalScrollController.RaiseScrollTo(250.0, new ScrollingScrollOptions(ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Ignore));
                Verify.AreNotEqual(-1, verticalId, "The vertical ScrollTo request is accepted");
                Verify.AreEqual(verticalId, horizontalId, "The horizontal ScrollTo request is coalesced with the pending vertical one");
                scrollToCorrelationId = verticalId;
                return verticalId;
            });
            VerifyOffsets(scrollPresenter, 250.0, 100.0, "coalesced ScrollTo requests");

            Log.Comment("Vertical ScrollBy followed by two horizontal ScrollBy requests (+30 then -10) in the same tick.");
            ScrollControllerScrollByRequestedEventArgs firstHorizontalArgs = null;
            ScrollControllerScrollByRequestedEventArgs secondHorizontalArgs = null;
            WaitForViewChange(scrollPresenter, isForZoom: false, description: "coalesced ScrollBy requests", startViewChange: () =>
            {
                ScrollingScrollOptions horizontalOptions = new ScrollingScrollOptions(ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Ignore);
                ScrollControllerScrollByRequestedEventArgs verticalArgs = verticalScrollController.RaiseScrollBy(-40.0, new ScrollingScrollOptions(ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Ignore));
                firstHorizontalArgs = horizontalScrollController.RaiseScrollBy(30.0, horizontalOptions);
                secondHorizontalArgs = horizontalScrollController.RaiseScrollBy(-10.0, horizontalOptions);

                Verify.AreNotEqual(-1, verticalArgs.CorrelationId, "The vertical ScrollBy request is accepted");
                Verify.AreNotEqual(scrollToCorrelationId, verticalArgs.CorrelationId, "A request in a later tick gets a new correlation id");
                Verify.AreEqual(verticalArgs.CorrelationId, firstHorizontalArgs.CorrelationId, "The first horizontal ScrollBy is coalesced");
                Verify.AreEqual(verticalArgs.CorrelationId, secondHorizontalArgs.CorrelationId, "The second horizontal ScrollBy is coalesced");
                Verify.AreEqual(30.0, firstHorizontalArgs.OffsetDelta, "OffsetDelta is not altered by the ScrollPresenter");
                Verify.AreEqual(-10.0, secondHorizontalArgs.OffsetDelta, "OffsetDelta is not altered by the ScrollPresenter");
                return verticalArgs.CorrelationId;
            });
            VerifyOffsets(scrollPresenter, 270.0, 60.0, "horizontal deltas +30 and -10 accumulate to +20, vertical delta -40");

            RunOnUIThread.Execute(() =>
            {
                scrollPresenter.HorizontalScrollController = null;
                scrollPresenter.VerticalScrollController = null;
            });

            ClearContent();
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the data contract of ScrollControllerScrollByRequestedEventArgs created by an IScrollController implementation.")]
        public void ScrollControllerRequestEventArgsDataContract()
        {
            RunOnUIThread.Execute(() =>
            {
                ScrollingScrollOptions options = new ScrollingScrollOptions(ScrollingAnimationMode.Enabled, ScrollingSnapPointsMode.Default);

                ScrollControllerScrollByRequestedEventArgs negativeDeltaArgs = new ScrollControllerScrollByRequestedEventArgs(-0.5, options);
                Verify.AreEqual(-0.5, negativeDeltaArgs.OffsetDelta, "OffsetDelta");
                Verify.IsNotNull(negativeDeltaArgs.Options, "Options");
                Verify.AreEqual(ScrollingAnimationMode.Enabled, negativeDeltaArgs.Options.AnimationMode);
                Verify.AreEqual(ScrollingSnapPointsMode.Default, negativeDeltaArgs.Options.SnapPointsMode);
                Verify.AreEqual(-1, negativeDeltaArgs.CorrelationId, "CorrelationId defaults to -1");

                Log.Comment("Options is the provided instance, not a copy.");
                options.AnimationMode = ScrollingAnimationMode.Auto;
                Verify.AreEqual(ScrollingAnimationMode.Auto, negativeDeltaArgs.Options.AnimationMode, "Options reflects later changes to the provided instance");

                negativeDeltaArgs.CorrelationId = 7;
                Verify.AreEqual(7, negativeDeltaArgs.CorrelationId);
                negativeDeltaArgs.CorrelationId = int.MinValue;
                Verify.AreEqual(int.MinValue, negativeDeltaArgs.CorrelationId);
                negativeDeltaArgs.CorrelationId = int.MaxValue;
                Verify.AreEqual(int.MaxValue, negativeDeltaArgs.CorrelationId);

                ScrollControllerScrollByRequestedEventArgs largeDeltaArgs = new ScrollControllerScrollByRequestedEventArgs(1e9, null);
                Verify.AreEqual(1e9, largeDeltaArgs.OffsetDelta);
                Verify.IsNull(largeDeltaArgs.Options, "Null options are preserved");
                Verify.AreEqual(-1, largeDeltaArgs.CorrelationId, "Instances do not share their CorrelationId");

                ScrollControllerScrollByRequestedEventArgs zeroDeltaArgs = new ScrollControllerScrollByRequestedEventArgs(0.0, options);
                Verify.AreEqual(0.0, zeroDeltaArgs.OffsetDelta);
                Verify.AreEqual(-1, zeroDeltaArgs.CorrelationId);

                // ScrollControllerPanRequestedEventArgs needs a real PointerPoint: its constructor's verbose trace
                // (ScrollControllerPanRequestedEventArgs.cpp:15) formats the PointerPoint without a null check, and no public API returns a
                // PointerPoint without live pointer input in this test host. ScrollPresenterHelpersCoverageInteractionTests covers it with a mouse press.
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the IRepeaterScrollingSurface implementation of ScrollPresenter: scrollability per ContentOrientation, GetRelativeViewport at zoom factors 1 and 2, and that its ViewportChanged/PostArrange/ConfigurationChanged events accept handler registration and removal.")]
        public void RepeaterScrollingSurfaceContract()
        {
            RunOnUIThread.Execute(() =>
            {
                ScrollPresenter detachedScrollPresenter = new ScrollPresenter();
                IRepeaterScrollingSurface detachedSurface = (IRepeaterScrollingSurface)detachedScrollPresenter;

                Verify.IsTrue(detachedSurface.IsHorizontallyScrollable, "ContentOrientation=Both (default) is horizontally scrollable");
                Verify.IsTrue(detachedSurface.IsVerticallyScrollable, "ContentOrientation=Both (default) is vertically scrollable");

                detachedScrollPresenter.ContentOrientation = ScrollingContentOrientation.Vertical;
                Verify.IsFalse(detachedSurface.IsHorizontallyScrollable, "ContentOrientation=Vertical is not horizontally scrollable");
                Verify.IsTrue(detachedSurface.IsVerticallyScrollable, "ContentOrientation=Vertical is vertically scrollable");

                detachedScrollPresenter.ContentOrientation = ScrollingContentOrientation.Horizontal;
                Verify.IsTrue(detachedSurface.IsHorizontallyScrollable, "ContentOrientation=Horizontal is horizontally scrollable");
                Verify.IsFalse(detachedSurface.IsVerticallyScrollable, "ContentOrientation=Horizontal is not vertically scrollable");

                detachedScrollPresenter.ContentOrientation = ScrollingContentOrientation.None;
                Verify.IsTrue(detachedSurface.IsHorizontallyScrollable, "ContentOrientation=None is horizontally scrollable");
                Verify.IsTrue(detachedSurface.IsVerticallyScrollable, "ContentOrientation=None is vertically scrollable");

                detachedScrollPresenter.ContentOrientation = ScrollingContentOrientation.Both;
                Verify.IsTrue(detachedSurface.IsHorizontallyScrollable, "ContentOrientation=Both is horizontally scrollable");
                Verify.IsTrue(detachedSurface.IsVerticallyScrollable, "ContentOrientation=Both is vertically scrollable");
            });

            Canvas canvas = null;
            Border child = null;

            RunOnUIThread.Execute(() =>
            {
                canvas = new Canvas() { Width = c_contentWidth, Height = c_contentHeight, Background = new SolidColorBrush(Microsoft.UI.Colors.Beige) };
                child = new Border() { Width = 50, Height = 50, Background = new SolidColorBrush(Microsoft.UI.Colors.Chartreuse) };
                Canvas.SetLeft(child, 200.0);
                Canvas.SetTop(child, 100.0);
                canvas.Children.Add(child);
            });

            ScrollPresenter scrollPresenter = SetupLoadedScrollPresenter(canvas);
            IRepeaterScrollingSurface surface = null;
            // The IRepeaterScrollingSurface contract (RepeaterPrivate.idl) only declares these events; it does not state when a surface raises them,
            // and ScrollPresenter currently has no caller of its Raise* helpers. The handlers below only log, so this scenario verifies that
            // registration and removal are accepted, not whether or when notifications are delivered.
            ViewportChangedEventHandler viewportChangedHandler = (sender, isFinal) => { Log.Comment("IRepeaterScrollingSurface.ViewportChanged isFinal=" + isFinal); };
            PostArrangeEventHandler postArrangeHandler = (sender) => { Log.Comment("IRepeaterScrollingSurface.PostArrange"); };
            ConfigurationChangedEventHandler configurationChangedHandler = (sender) => { Log.Comment("IRepeaterScrollingSurface.ConfigurationChanged"); };

            RunOnUIThread.Execute(() =>
            {
                surface = (IRepeaterScrollingSurface)scrollPresenter;
                surface.ViewportChanged += viewportChangedHandler;
                surface.PostArrange += postArrangeHandler;
                surface.ConfigurationChanged += configurationChangedHandler;
            });

            ScrollToAndVerify(scrollPresenter, 120.0, 40.0, ScrollingSnapPointsMode.Ignore, 120.0, 40.0, "scroll at zoom factor 1");

            RunOnUIThread.Execute(() =>
            {
                Rect contentViewport = surface.GetRelativeViewport(canvas);
                Verify.AreEqual(new Rect(120.0f, 40.0f, (float)c_viewportWidth, (float)c_viewportHeight), contentViewport, "Viewport relative to the Content at zoom factor 1");

                Rect childViewport = surface.GetRelativeViewport(child);
                Verify.AreEqual(new Rect((float)(120.0 - 200.0), (float)(40.0 - 100.0), (float)c_viewportWidth, (float)c_viewportHeight), childViewport, "Viewport relative to a Content descendant at zoom factor 1");

                Log.Comment("Unregistering the IRepeaterScrollingSurface handlers.");
                surface.ViewportChanged -= viewportChangedHandler;
                surface.PostArrange -= postArrangeHandler;
                surface.ConfigurationChanged -= configurationChangedHandler;
            });

            ZoomToAndVerify(scrollPresenter, 2.0f, new Vector2(0.0f, 0.0f), new ScrollingZoomOptions(ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Ignore), 2.0f, "zoom around the top-left corner");
            ScrollToAndVerify(scrollPresenter, 300.0, 100.0, ScrollingSnapPointsMode.Ignore, 300.0, 100.0, "scroll at zoom factor 2");

            RunOnUIThread.Execute(() =>
            {
                Rect contentViewport = surface.GetRelativeViewport(canvas);
                Verify.AreEqual(new Rect(150.0f, 50.0f, (float)(c_viewportWidth / 2.0), (float)(c_viewportHeight / 2.0)), contentViewport, "Viewport relative to the Content at zoom factor 2 is in unzoomed content coordinates");
            });

            ClearContent();
        }

        [TestMethod]
        [TestProperty("Description", "Verifies IScrollAnchorProvider candidate registration edge cases: null arguments throw, unknown elements are ignored, and CurrentAnchor is null without Content and becomes the registered candidate once Content contains it.")]
        public void AnchorCandidateRegistrationEdgeCases()
        {
            RunOnUIThread.Execute(() =>
            {
                ScrollPresenter detachedScrollPresenter = new ScrollPresenter();
                Log.Comment("Null candidates are rejected with the default anchor ratios.");
                Verify.Throws<ArgumentException>(() => { detachedScrollPresenter.RegisterAnchorCandidate(null); });
                Verify.Throws<ArgumentException>(() => { detachedScrollPresenter.UnregisterAnchorCandidate(null); });

                detachedScrollPresenter.HorizontalAnchorRatio = double.NaN;
                detachedScrollPresenter.VerticalAnchorRatio = double.NaN;
                Log.Comment("Null candidates are rejected with anchoring disabled.");
                Verify.Throws<ArgumentException>(() => { detachedScrollPresenter.RegisterAnchorCandidate(null); });
                Verify.Throws<ArgumentException>(() => { detachedScrollPresenter.UnregisterAnchorCandidate(null); });

                Log.Comment("Unregistering an element that was never registered is a no-op.");
                detachedScrollPresenter.UnregisterAnchorCandidate(new Border());
            });

            ScrollPresenter scrollPresenter = SetupLoadedScrollPresenter(null);
            Border candidate = null;

            RunOnUIThread.Execute(() =>
            {
                candidate = new Border() { Width = 300, Height = 400, Background = new SolidColorBrush(Microsoft.UI.Colors.Beige) };
                scrollPresenter.VerticalAnchorRatio = 0.5;
                scrollPresenter.RegisterAnchorCandidate(candidate);

                Verify.IsNull(scrollPresenter.Content, "No Content");
                Verify.IsNull(scrollPresenter.CurrentAnchor, "No anchor can be selected without Content even though a candidate is registered");
                Verify.IsNull(((IRepeaterScrollingSurface)scrollPresenter).AnchorElement, "IRepeaterScrollingSurface.AnchorElement is null without Content");

                StackPanel stackPanel = new StackPanel();
                stackPanel.Children.Add(candidate);
                scrollPresenter.Content = stackPanel;
                scrollPresenter.UpdateLayout();

                Verify.AreEqual(candidate, scrollPresenter.CurrentAnchor, "The registered candidate becomes the anchor once it belongs to the Content");

                scrollPresenter.UnregisterAnchorCandidate(candidate);
                Verify.IsNull(scrollPresenter.CurrentAnchor, "CurrentAnchor no longer returns the candidate right after it is unregistered");
                scrollPresenter.InvalidateMeasure();
                scrollPresenter.UpdateLayout();
                Verify.IsNull(scrollPresenter.CurrentAnchor, "No anchor after the only candidate is unregistered");
            });

            ClearContent();
        }

        [TestMethod]
        [TestProperty("Description", "Verifies horizontal element anchoring (HorizontalAnchorRatio=0.5) keeps the anchor element in place when content is inserted before it while vertical anchoring is disabled (VerticalAnchorRatio=NaN).")]
        public void HorizontalElementAnchoringWithVerticalAnchoringDisabled()
        {
            const int childCount = 10;
            const double childWidth = 100.0;
            StackPanel stackPanel = null;

            RunOnUIThread.Execute(() =>
            {
                stackPanel = new StackPanel() { Orientation = Orientation.Horizontal };
                for (int i = 0; i < childCount; i++)
                {
                    stackPanel.Children.Add(new Border() { Width = childWidth, Height = 150, Background = new SolidColorBrush(Microsoft.UI.Colors.Beige), BorderThickness = new Thickness(1), BorderBrush = new SolidColorBrush(Microsoft.UI.Colors.Chartreuse) });
                }
            });

            ScrollPresenter scrollPresenter = SetupLoadedScrollPresenter(stackPanel, (sp) =>
            {
                sp.ContentOrientation = ScrollingContentOrientation.Horizontal;
                sp.HorizontalAnchorRatio = 0.5;
                sp.VerticalAnchorRatio = double.NaN;
            });

            UIElement expectedAnchor = null;

            RunOnUIThread.Execute(() =>
            {
                foreach (UIElement element in stackPanel.Children)
                {
                    scrollPresenter.RegisterAnchorCandidate(element);
                }
                // Viewport [400, 700]: its horizontal anchor point 550 is the center of the child at [500, 600].
                expectedAnchor = stackPanel.Children[5];
            });

            ScrollToAndVerify(scrollPresenter, 400.0, 0.0, ScrollingSnapPointsMode.Ignore, 400.0, 0.0, "scroll to the middle of the content");

            double anchorLeftBeforeInsertion = 0.0;

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(expectedAnchor, scrollPresenter.CurrentAnchor, "The child centered on the viewport anchor point is the anchor");
                anchorLeftBeforeInsertion = expectedAnchor.TransformToVisual(stackPanel).TransformPoint(new Point(0, 0)).X;
            });

            Log.Comment("Inserting a 50px wide child before the anchor.");
            AutoResetEvent viewChangedEvent = new AutoResetEvent(false);
            ScrollPresenterObjectHandler viewChangedHandler = (sender, args) => { viewChangedEvent.Set(); };
            Border inserted = null;

            RunOnUIThread.Execute(() =>
            {
                scrollPresenter.ViewChanged += viewChangedHandler;
                inserted = new Border() { Width = 50, Height = 150, Background = new SolidColorBrush(Microsoft.UI.Colors.Orange) };
                stackPanel.Children.Insert(0, inserted);
                scrollPresenter.RegisterAnchorCandidate(inserted);
            });

            Verify.IsTrue(viewChangedEvent.WaitOne(DefaultWaitTimeInMS), "Waiting for the ViewChanged event caused by the anchoring offset adjustment");
            IdleSynchronizer.Wait();

            double adjustedHorizontalOffset = 0.0;

            RunOnUIThread.Execute(() =>
            {
                scrollPresenter.ViewChanged -= viewChangedHandler;

                // Layout rounding snaps the inserted width to physical pixels (for example 62.5 -> 63 pixels, 50.4 DIPs, at 125% scale),
                // so the expected adjustment is the inserted child's arranged width, which is also how far the anchor moved.
                double insertedWidth = inserted.ActualWidth;
                double anchorLeft = expectedAnchor.TransformToVisual(stackPanel).TransformPoint(new Point(0, 0)).X;
                Log.Comment("Inserted child arranged width: {0}, anchor left in the Content: {1} -> {2}", insertedWidth.ToString(CultureInfo.InvariantCulture), anchorLeftBeforeInsertion.ToString(CultureInfo.InvariantCulture), anchorLeft.ToString(CultureInfo.InvariantCulture));
                VerifyIsClose(50.0, insertedWidth, 1.0, "The inserted child's arranged width is its Width up to layout rounding");
                VerifyIsClose(anchorLeftBeforeInsertion + insertedWidth, anchorLeft, 0.01, "The anchor moved right by the inserted child's arranged width");

                adjustedHorizontalOffset = scrollPresenter.HorizontalOffset;
                VerifyIsClose(400.0 + insertedWidth, adjustedHorizontalOffset, 0.01, "HorizontalOffset grows by the inserted child's arranged width to keep the anchor in place");
                Verify.AreEqual(0.0, scrollPresenter.VerticalOffset, "VerticalOffset is unaffected");
                Verify.AreEqual(expectedAnchor, scrollPresenter.CurrentAnchor, "The anchor element is unchanged");

                Log.Comment("Inserting a child after the anchor does not move the view.");
                stackPanel.Children.Insert(stackPanel.Children.Count, new Border() { Width = 50, Height = 150, Background = new SolidColorBrush(Microsoft.UI.Colors.Orange) });
                scrollPresenter.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(adjustedHorizontalOffset, scrollPresenter.HorizontalOffset, "HorizontalOffset is unchanged after inserting content after the anchor");
                Verify.AreEqual(0.0, scrollPresenter.VerticalOffset, "VerticalOffset is unchanged after inserting content after the anchor");
            });

            ClearContent();
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that with VerticalAnchorRatio=NaN the anchor candidate is chosen by its horizontal distance to the viewport anchor point only, even when another candidate is vertically closer to the viewport top.")]
        public void HorizontalAnchorSelectionIgnoresVerticalDistanceWhenVerticalAnchoringIsDisabled()
        {
            Canvas canvas = null;
            Border candidateA = null;
            Border candidateB = null;

            RunOnUIThread.Execute(() =>
            {
                canvas = new Canvas() { Width = c_contentWidth, Height = c_contentHeight, Background = new SolidColorBrush(Microsoft.UI.Colors.Beige) };
                candidateA = new Border() { Width = 100, Height = 40, Background = new SolidColorBrush(Microsoft.UI.Colors.Chartreuse) };
                Canvas.SetLeft(candidateA, 500.0);
                Canvas.SetTop(candidateA, 150.0);
                candidateB = new Border() { Width = 100, Height = 40, Background = new SolidColorBrush(Microsoft.UI.Colors.Orange) };
                Canvas.SetLeft(candidateB, 430.0);
                Canvas.SetTop(candidateB, 0.0);
                canvas.Children.Add(candidateA);
                canvas.Children.Add(candidateB);
            });

            ScrollPresenter scrollPresenter = SetupLoadedScrollPresenter(canvas, (sp) =>
            {
                sp.ContentOrientation = ScrollingContentOrientation.Both;
                sp.HorizontalAnchorRatio = 0.5;
                sp.VerticalAnchorRatio = double.NaN;
            });

            RunOnUIThread.Execute(() =>
            {
                scrollPresenter.RegisterAnchorCandidate(candidateA);
                scrollPresenter.RegisterAnchorCandidate(candidateB);
            });

            ScrollToAndVerify(scrollPresenter, 400.0, 0.0, ScrollingSnapPointsMode.Ignore, 400.0, 0.0, "scroll so that both candidates intersect the viewport");

            RunOnUIThread.Execute(() =>
            {
                scrollPresenter.InvalidateMeasure();
                VerifySucceeds(() => scrollPresenter.UpdateLayout(), "layout pass selecting the anchor");

                Verify.AreEqual(Visibility.Visible, candidateA.Visibility);
                Verify.AreEqual(Visibility.Visible, candidateB.Visibility);

                // Viewport [400, 700] x [0, 200]: horizontal anchor point 550, no vertical anchor point.
                // Squared horizontal distances to the candidate edges: A [500, 600] -> 50^2 + 50^2 = 5000; B [430, 530] -> 120^2 + 20^2 = 14800.
                // Candidate B is the one closer to the viewport top, so it would win if a vertical distance were added.
                Verify.AreEqual(candidateA, scrollPresenter.CurrentAnchor, "The candidate horizontally closest to the viewport anchor point is the anchor");
                Verify.AreEqual(400.0, scrollPresenter.HorizontalOffset, "Anchor selection does not move the view horizontally");
                Verify.AreEqual(0.0, scrollPresenter.VerticalOffset, "Anchor selection does not move the view vertically");
            });

            RunOnUIThread.Execute(() =>
            {
                scrollPresenter.UnregisterAnchorCandidate(candidateA);
                scrollPresenter.UnregisterAnchorCandidate(candidateB);
            });

            ClearContent();
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that when the anchor element is collapsed and unregistered while the Content arranges, the ScrollPresenter does not use it for an offset adjustment and selects a visible neighbor as the new anchor.")]
        public void AnchorCollapsedDuringContentArrangeIsNotUsedForAdjustment()
        {
            const int childCount = 10;
            const double childWidth = 100.0;
            CollapsingCanvas canvas = null;

            RunOnUIThread.Execute(() =>
            {
                canvas = new CollapsingCanvas() { Width = childCount * childWidth, Height = 150 };
                for (int i = 0; i < childCount; i++)
                {
                    Border border = new Border() { Width = childWidth, Height = 150, Background = new SolidColorBrush(Microsoft.UI.Colors.Beige), BorderThickness = new Thickness(1), BorderBrush = new SolidColorBrush(Microsoft.UI.Colors.Chartreuse) };
                    Canvas.SetLeft(border, i * childWidth);
                    canvas.Children.Add(border);
                }
            });

            ScrollPresenter scrollPresenter = SetupLoadedScrollPresenter(canvas, (sp) =>
            {
                sp.ContentOrientation = ScrollingContentOrientation.Horizontal;
                sp.HorizontalAnchorRatio = 0.5;
                sp.VerticalAnchorRatio = double.NaN;
            });

            RunOnUIThread.Execute(() =>
            {
                canvas.Owner = scrollPresenter;
                foreach (UIElement element in canvas.Children)
                {
                    scrollPresenter.RegisterAnchorCandidate(element);
                }
            });

            ScrollToAndVerify(scrollPresenter, 420.0, 0.0, ScrollingSnapPointsMode.Ignore, 420.0, 0.0, "scroll near the middle of the content");

            UIElement collapsedAnchor = null;

            RunOnUIThread.Execute(() =>
            {
                // Viewport [420, 720]: its horizontal anchor point 570 lies in the child at [500, 600], 20 pixels right of that child's center.
                collapsedAnchor = scrollPresenter.CurrentAnchor;
                Verify.AreEqual(canvas.Children[5], collapsedAnchor, "The child containing the viewport anchor point is the anchor");

                Log.Comment("Collapsing and unregistering the anchor during the next Content arrange pass.");
                canvas.ElementToCollapseOnArrange = collapsedAnchor;
                canvas.InvalidateArrange();
                scrollPresenter.InvalidateArrange();
                VerifySucceeds(() => scrollPresenter.UpdateLayout(), "layout pass collapsing the anchor");

                Verify.IsNull(canvas.ElementToCollapseOnArrange, "The Content arrange pass collapsed the anchor");
                Verify.AreEqual(Visibility.Collapsed, collapsedAnchor.Visibility);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(420.0, scrollPresenter.HorizontalOffset, "No offset adjustment: the other children did not move and the collapsed anchor is not used");
                Verify.AreEqual(0.0, scrollPresenter.VerticalOffset, "VerticalOffset is unaffected");

                UIElement newAnchor = scrollPresenter.CurrentAnchor;
                Verify.IsNotNull(newAnchor, "A new anchor is selected");
                Verify.AreNotEqual(collapsedAnchor, newAnchor, "The collapsed element is no longer the anchor");
                Verify.AreEqual(Visibility.Visible, newAnchor.Visibility, "The new anchor is visible");
                Verify.AreEqual(canvas.Children[6], newAnchor, "The new anchor is the visible child closest to the viewport anchor point 570");
            });

            ClearContent();
        }
        // Test double raising IScrollController requests synchronously, like a scrollbar would on user input.
        public sealed partial class RequestRaisingScrollController : IScrollController
        {
            // CanScroll and IsScrollingWithMouse never change and velocity requests are never raised.
            public event IScrollControllerObjectHandler CanScrollChanged { add { } remove { } }
            public event IScrollControllerObjectHandler IsScrollingWithMouseChanged { add { } remove { } }
            public event IScrollControllerScrollControllerAddScrollVelocityRequestedHandler AddScrollVelocityRequested { add { } remove { } }
            public event IScrollControllerScrollControllerScrollToRequestedHandler ScrollToRequested;
            public event IScrollControllerScrollControllerScrollByRequestedHandler ScrollByRequested;

            public IScrollControllerPanningInfo PanningInfo => null;

            public bool CanScroll => true;

            public bool IsScrollingWithMouse => false;

            public void SetIsScrollable(bool isScrollable)
            {
            }

            public void SetValues(double minOffset, double maxOffset, double offset, double viewportLength)
            {
            }

            public CompositionAnimation GetScrollAnimation(int correlationId, Vector2 startPosition, Vector2 endPosition, CompositionAnimation defaultAnimation)
            {
                return defaultAnimation;
            }

            public void NotifyRequestedScrollCompleted(int correlationId)
            {
            }

            public int RaiseScrollTo(double offset, ScrollingScrollOptions options)
            {
                ScrollControllerScrollToRequestedEventArgs args = new ScrollControllerScrollToRequestedEventArgs(offset, options);
                ScrollToRequested?.Invoke(this, args);
                return args.CorrelationId;
            }

            public ScrollControllerScrollByRequestedEventArgs RaiseScrollBy(double offsetDelta, ScrollingScrollOptions options)
            {
                ScrollControllerScrollByRequestedEventArgs args = new ScrollControllerScrollByRequestedEventArgs(offsetDelta, options);
                Verify.AreEqual(-1, args.CorrelationId, "CorrelationId is -1 before the request is handled");
                ScrollByRequested?.Invoke(this, args);
                return args;
            }
        }

        // Canvas collapsing and unregistering one child from within its own arrange pass, like a virtualizing
        // panel recycling an element. Canvas children are absolutely positioned, so collapsing one does not move the others.
        public sealed partial class CollapsingCanvas : Canvas
        {
            public ScrollPresenter Owner { get; set; }

            public UIElement ElementToCollapseOnArrange { get; set; }

            protected override Size ArrangeOverride(Size finalSize)
            {
                UIElement elementToCollapse = ElementToCollapseOnArrange;

                if (elementToCollapse != null)
                {
                    ElementToCollapseOnArrange = null;
                    elementToCollapse.Visibility = Visibility.Collapsed;
                    Owner?.UnregisterAnchorCandidate(elementToCollapse);
                }

                return base.ArrangeOverride(finalSize);
            }
        }

        private static Rectangle CreateRectangleContent()
        {
            Rectangle rectangle = null;

            RunOnUIThread.Execute(() =>
            {
                rectangle = new Rectangle()
                {
                    Width = c_contentWidth,
                    Height = c_contentHeight,
                    Fill = new SolidColorBrush(Microsoft.UI.Colors.Beige)
                };
            });

            return rectangle;
        }

        // Runs an operation the contract expects to succeed. An exception escaping RunOnUIThread would terminate the test host,
        // so it is reported as a test failure instead.
        private static T VerifySucceeds<T>(Func<T> operation, string description) where T : class
        {
            try
            {
                return operation();
            }
            catch (Exception e)
            {
                Verify.Fail(description + " unexpectedly threw " + e.GetType().Name + ": " + e.Message);
                return null;
            }
        }

        private static void VerifyIsClose(double expected, double actual, double tolerance, string message)
        {
            Verify.IsLessThanOrEqual(Math.Abs(expected - actual), tolerance,
                string.Format(CultureInfo.InvariantCulture, "{0}: expected {1} (+/- {2}), actual {3}", message, expected, tolerance, actual));
        }

        private static void VerifySucceeds(Action operation, string description)
        {
            try
            {
                operation();
            }
            catch (Exception e)
            {
                Verify.Fail(description + " unexpectedly threw " + e.GetType().Name + ": " + e.Message);
            }
        }

        private ScrollPresenter SetupLoadedScrollPresenter(UIElement content, Action<ScrollPresenter> configure = null)
        {
            ScrollPresenter scrollPresenter = null;
            ManualResetEvent loadedEvent = new ManualResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                scrollPresenter = new ScrollPresenter()
                {
                    Width = c_viewportWidth,
                    Height = c_viewportHeight,
                    Background = new SolidColorBrush(Microsoft.UI.Colors.AliceBlue)
                };
                configure?.Invoke(scrollPresenter);
                scrollPresenter.Content = content;
                scrollPresenter.Loaded += (sender, args) => { loadedEvent.Set(); };
                Content = scrollPresenter;
            });

            Verify.IsTrue(loadedEvent.WaitOne(DefaultWaitTimeInMS), "Waiting for the ScrollPresenter.Loaded event");
            IdleSynchronizer.Wait();
            return scrollPresenter;
        }

        private void ClearContent()
        {
            RunOnUIThread.Execute(() => { Content = null; });
            IdleSynchronizer.Wait();
        }

        // Starts a view change on the UI thread and waits for the ScrollCompleted/ZoomCompleted event with its correlation id.
        private void WaitForViewChange(ScrollPresenter scrollPresenter, bool isForZoom, string description, Func<int> startViewChange)
        {
            ManualResetEvent completedEvent = new ManualResetEvent(false);
            int correlationId = int.MinValue;
            ScrollPresenterScrollingScrollCompletedHandler scrollCompletedHandler = (sender, args) =>
            {
                if (args.CorrelationId == correlationId)
                {
                    completedEvent.Set();
                }
            };
            ScrollPresenterScrollingZoomCompletedHandler zoomCompletedHandler = (sender, args) =>
            {
                if (args.CorrelationId == correlationId)
                {
                    completedEvent.Set();
                }
            };

            RunOnUIThread.Execute(() =>
            {
                if (isForZoom)
                {
                    scrollPresenter.ZoomCompleted += zoomCompletedHandler;
                }
                else
                {
                    scrollPresenter.ScrollCompleted += scrollCompletedHandler;
                }

                correlationId = startViewChange();
                Log.Comment("{0}: started view change with CorrelationId={1}", description, correlationId.ToString(CultureInfo.InvariantCulture));
            });

            bool completed = completedEvent.WaitOne(DefaultWaitTimeInMS);

            RunOnUIThread.Execute(() =>
            {
                scrollPresenter.ScrollCompleted -= scrollCompletedHandler;
                scrollPresenter.ZoomCompleted -= zoomCompletedHandler;
            });

            Verify.IsTrue(completed, "Waiting for the completion of: " + description);
            IdleSynchronizer.Wait();
        }

        private void ScrollToAndVerify(ScrollPresenter scrollPresenter, double horizontalOffset, double verticalOffset, ScrollingSnapPointsMode snapPointsMode, double expectedHorizontalOffset, double expectedVerticalOffset, string description)
        {
            ScrollToAndVerify(scrollPresenter, horizontalOffset, verticalOffset, new ScrollingScrollOptions(ScrollingAnimationMode.Disabled, snapPointsMode), expectedHorizontalOffset, expectedVerticalOffset, description);
        }

        private void ScrollToAndVerify(ScrollPresenter scrollPresenter, double horizontalOffset, double verticalOffset, ScrollingScrollOptions options, double expectedHorizontalOffset, double expectedVerticalOffset, string description)
        {
            Log.Comment("ScrollTo({0}, {1}) - {2}", horizontalOffset.ToString(CultureInfo.InvariantCulture), verticalOffset.ToString(CultureInfo.InvariantCulture), description);
            WaitForViewChange(scrollPresenter, isForZoom: false, description: description, startViewChange: () => scrollPresenter.ScrollTo(horizontalOffset, verticalOffset, options));
            VerifyOffsets(scrollPresenter, expectedHorizontalOffset, expectedVerticalOffset, description);
        }

        private void VerifyOffsets(ScrollPresenter scrollPresenter, double expectedHorizontalOffset, double expectedVerticalOffset, string description)
        {
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(expectedHorizontalOffset, scrollPresenter.HorizontalOffset, "HorizontalOffset - " + description);
                Verify.AreEqual(expectedVerticalOffset, scrollPresenter.VerticalOffset, "VerticalOffset - " + description);
            });
        }

        private void ZoomToAndVerify(ScrollPresenter scrollPresenter, float zoomFactor, ScrollingSnapPointsMode snapPointsMode, float expectedZoomFactor, string description)
        {
            ZoomToAndVerify(scrollPresenter, zoomFactor, null, new ScrollingZoomOptions(ScrollingAnimationMode.Disabled, snapPointsMode), expectedZoomFactor, description);
        }

        private void ZoomToAndVerify(ScrollPresenter scrollPresenter, float zoomFactor, Vector2? centerPoint, ScrollingZoomOptions options, float expectedZoomFactor, string description)
        {
            Log.Comment("ZoomTo({0}) - {1}", zoomFactor.ToString(CultureInfo.InvariantCulture), description);
            WaitForViewChange(scrollPresenter, isForZoom: true, description: description, startViewChange: () => scrollPresenter.ZoomTo(zoomFactor, centerPoint, options));

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(expectedZoomFactor, scrollPresenter.ZoomFactor, "ZoomFactor - " + description);
            });
        }

        private void AddZoomVelocityAndVerify(ScrollPresenter scrollPresenter, float zoomFactorVelocity, float expectedZoomFactor, string description)
        {
            Log.Comment("AddZoomVelocity({0}) - {1}", zoomFactorVelocity.ToString(CultureInfo.InvariantCulture), description);
            WaitForViewChange(scrollPresenter, isForZoom: true, description: description, startViewChange: () => scrollPresenter.AddZoomVelocity(zoomFactorVelocity, null, c_zoomInertiaDecayRate));

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(expectedZoomFactor, scrollPresenter.ZoomFactor, "ZoomFactor - " + description);
            });
        }

        private float AddZoomVelocityAndMeasure(ScrollPresenter scrollPresenter, float zoomFactorVelocity, string description)
        {
            float zoomFactor = 0.0f;

            Log.Comment("AddZoomVelocity({0}) - {1}", zoomFactorVelocity.ToString(CultureInfo.InvariantCulture), description);
            WaitForViewChange(scrollPresenter, isForZoom: true, description: description, startViewChange: () => scrollPresenter.AddZoomVelocity(zoomFactorVelocity, null, c_zoomInertiaDecayRate));

            RunOnUIThread.Execute(() =>
            {
                zoomFactor = scrollPresenter.ZoomFactor;
                Log.Comment("Resting ZoomFactor: " + zoomFactor.ToString(CultureInfo.InvariantCulture));
            });

            return zoomFactor;
        }

        private void AddScrollVelocityAndVerify(ScrollPresenter scrollPresenter, float horizontalVelocity, double expectedHorizontalOffset, string description)
        {
            Log.Comment("AddScrollVelocity({0}) - {1}", horizontalVelocity.ToString(CultureInfo.InvariantCulture), description);
            WaitForViewChange(scrollPresenter, isForZoom: false, description: description, startViewChange: () => scrollPresenter.AddScrollVelocity(new Vector2(horizontalVelocity, 0.0f), null));
            VerifyOffsets(scrollPresenter, expectedHorizontalOffset, 0.0, description);
        }
    }
}
