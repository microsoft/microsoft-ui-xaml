// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Runtime.ExceptionServices;

using Microsoft.UI.Private.Controls;
using Microsoft.UI.Xaml.Controls;
using MUXControlsTestApp.Utilities;

using WEX.TestExecution;
using WEX.TestExecution.Markup;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    [TestClass]
    public class SliderInteractionCoverageTests : ApiTestBase
    {
        private const int InvalidArgument = unchecked((int)0x80070057);

        private static readonly SliderState Defaults = new SliderState(Orientation.Horizontal, 0, 100, 0, 1, 10);

        [TestMethod]
        public void NewInstancesHaveIndependentDefaults()
        {
            var observed = ObserveOnUIThread(ObserveInstanceDefaults);
            var expectedFirst = new SliderState(Orientation.Vertical, 12.5, 80, 12.5, 2, 16);

            Verify.AreEqual(Defaults, observed[0].State, "The first interaction must start with the API defaults.");
            Verify.AreEqual(expectedFirst, observed[1].State, "The first interaction must retain its own settings.");
            Verify.AreEqual(Defaults, observed[2].State, "A new interaction must not inherit another instance's settings.");
            Verify.AreEqual(Defaults.With(maximum: 30), observed[3].State, "The second interaction must accept its own settings.");
            Verify.AreEqual(expectedFirst, observed[4].State, "Writing to the second interaction must not affect the first.");
        }

        [TestMethod]
        public void OrientationChangesPreservePosition()
        {
            var observed = ObserveOnUIThread(ObserveOrientationChanges);
            var horizontal = Defaults.With(position: 12.5);
            var vertical = horizontal.With(orientation: Orientation.Vertical);

            Verify.AreEqual(horizontal, observed[0].State, "Start with Position 12.5 strictly inside [0, 100].");
            VerifyStep(vertical, observed[1], "Horizontal to Vertical", nameof(SliderInteraction.Orientation));
            VerifyStep(vertical, observed[2], "Repeat Vertical");
            VerifyStep(horizontal, observed[3], "Vertical to Horizontal", nameof(SliderInteraction.Orientation));
            VerifyStep(horizontal, observed[4], "Repeat Horizontal");
        }

        [TestMethod]
        public void BoundsClampPositionAndAllowEqualLimits()
        {
            var observed = ObserveOnUIThread(ObserveRangeChanges);
            Verify.AreEqual(Defaults, observed[0].State, "Start with the default range.");
            VerifyChanges(Defaults, observed[0].Changes, "Subscribing alone");

            var raised = Defaults.With(minimum: 40, position: 40);
            VerifyStep(raised, observed[1], "Raise Minimum past Position", nameof(SliderInteraction.Position), nameof(SliderInteraction.Minimum));
            var relaxed = raised.With(minimum: 0);
            VerifyStep(relaxed, observed[2], "Relax Minimum without moving Position", nameof(SliderInteraction.Minimum));
            var raisedBelowPosition = relaxed.With(minimum: 10);
            VerifyStep(raisedBelowPosition, observed[3], "Raise Minimum below Position without moving it", nameof(SliderInteraction.Minimum));
            var loweredAbovePosition = raisedBelowPosition.With(maximum: 70);
            VerifyStep(loweredAbovePosition, observed[4], "Lower Maximum above Position without moving it", nameof(SliderInteraction.Maximum));
            var lowered = loweredAbovePosition.With(maximum: 25, position: 25);
            VerifyStep(lowered, observed[5], "Lower Maximum past Position", nameof(SliderInteraction.Position), nameof(SliderInteraction.Maximum));

            var reopened = lowered.With(maximum: 50);
            VerifyStep(reopened, observed[6], "Expand Maximum without moving Position", nameof(SliderInteraction.Maximum));
            var minimumAtPosition = reopened.With(minimum: 25);
            VerifyStep(minimumAtPosition, observed[7], "Set Minimum equal to Position inside a nonempty range", nameof(SliderInteraction.Minimum));
            VerifyStep(minimumAtPosition, observed[8], "Repeat the same Minimum");
            var collapsedUp = minimumAtPosition.With(minimum: 50, position: 50);
            VerifyStep(collapsedUp, observed[9], "Set Minimum equal to Maximum and move Position", nameof(SliderInteraction.Position), nameof(SliderInteraction.Minimum));

            var negativeMinimum = collapsedUp.With(minimum: -12.5);
            VerifyStep(negativeMinimum, observed[10], "Allow a negative fractional Minimum without moving Position", nameof(SliderInteraction.Minimum));
            var negativeMaximum = negativeMinimum.With(maximum: -2.5, position: -2.5);
            VerifyStep(negativeMaximum, observed[11], "Clamp to a negative fractional Maximum", nameof(SliderInteraction.Position), nameof(SliderInteraction.Maximum));
            VerifyStep(negativeMaximum.With(maximum: 25), observed[12], "Reopen the upper range", nameof(SliderInteraction.Maximum));
            VerifyStep(negativeMaximum, observed[13], "Set Maximum equal to Position inside a nonempty range", nameof(SliderInteraction.Maximum));
            VerifyStep(negativeMaximum, observed[14], "Repeat the same Maximum");
            var collapsedDown = negativeMaximum.With(maximum: -12.5, position: -12.5);
            VerifyStep(collapsedDown, observed[15], "Set Maximum equal to Minimum and move Position", nameof(SliderInteraction.Position), nameof(SliderInteraction.Maximum));
        }

        [TestMethod]
        public void InvalidBoundsPreserveStateAndAllowRecovery()
        {
            var observed = ObserveOnUIThread(ObserveInvalidBounds);
            var before = Defaults.With(minimum: 0.5, maximum: 60, position: 15);
            Verify.AreEqual(before, observed[0].State, "Use an interior Position and two nondefault bounds.");
            VerifyChanges(before, observed[0].Changes, "Subscribing alone");

            Verify.AreEqual(InvalidArgument, observed[1].Error, "Minimum > Maximum must throw ArgumentException with E_INVALIDARG.");
            VerifyStep(before, observed[1], "Rejected Minimum must leave all state and notifications unchanged");
            var afterMinimum = before.With(minimum: 20, position: 20);
            VerifyStep(afterMinimum, observed[2], "A valid Minimum still clamps and notifies", nameof(SliderInteraction.Position), nameof(SliderInteraction.Minimum));

            Verify.AreEqual(InvalidArgument, observed[3].Error, "Maximum < Minimum must throw ArgumentException with E_INVALIDARG.");
            VerifyStep(afterMinimum, observed[3], "Rejected Maximum must leave all state and notifications unchanged");
            var afterMaximum = afterMinimum.With(maximum: 45);
            VerifyStep(afterMaximum, observed[4], "A valid Maximum still changes and notifies", nameof(SliderInteraction.Maximum));
        }

        [TestMethod]
        public void StepSizesAllowEqualityAndZero()
        {
            var observed = ObserveOnUIThread(ObserveStepSizes);
            var before = Defaults.With(position: 5, orientation: Orientation.Vertical);
            Verify.AreEqual(before, observed[0].State, "Use Position 5 strictly inside [0, 100] and nondefault Orientation.");
            VerifyChanges(before, observed[0].Changes, "Subscribing alone");

            var small = before.With(smallChange: 2.5);
            VerifyStep(small, observed[1], "Change SmallChange without moving Position", nameof(SliderInteraction.SmallChange));
            var equal = small.With(largeChange: 2.5);
            VerifyStep(equal, observed[2], "Allow LargeChange to equal SmallChange", nameof(SliderInteraction.LargeChange));
            VerifyStep(equal, observed[3], "Repeat the same LargeChange");
            var zeroSmall = equal.With(smallChange: 0);
            VerifyStep(zeroSmall, observed[4], "Allow zero SmallChange", nameof(SliderInteraction.SmallChange));
            var zeroBoth = zeroSmall.With(largeChange: 0);
            VerifyStep(zeroBoth, observed[5], "Allow equality at zero", nameof(SliderInteraction.LargeChange));
            var reopened = zeroBoth.With(largeChange: 4);
            VerifyStep(reopened, observed[6], "Increase LargeChange from zero", nameof(SliderInteraction.LargeChange));
            var equalAtLarge = reopened.With(smallChange: 4);
            VerifyStep(equalAtLarge, observed[7], "Allow SmallChange to equal LargeChange", nameof(SliderInteraction.SmallChange));
            VerifyStep(equalAtLarge, observed[8], "Repeat the same SmallChange");
        }

        [TestMethod]
        public void InvalidStepsPreserveStateAndAllowRecovery()
        {
            var observed = ObserveOnUIThread(ObserveInvalidSteps);
            var before = Defaults.With(position: 15, smallChange: 2.5, largeChange: 8);
            Verify.AreEqual(before, observed[0].State, "Use Position 15 strictly inside [0, 100] and distinct nondefault step sizes.");
            VerifyChanges(before, observed[0].Changes, "Subscribing alone");

            Verify.AreEqual(InvalidArgument, observed[1].Error, "SmallChange > LargeChange must throw ArgumentException with E_INVALIDARG.");
            VerifyStep(before, observed[1], "Rejected SmallChange changes neither state nor notifications");
            var afterSmall = before.With(smallChange: 3.5);
            VerifyStep(afterSmall, observed[2], "A valid SmallChange still applies", nameof(SliderInteraction.SmallChange));

            Verify.AreEqual(InvalidArgument, observed[3].Error, "LargeChange < SmallChange must throw ArgumentException with E_INVALIDARG.");
            VerifyStep(afterSmall, observed[3], "Rejected LargeChange changes neither state nor notifications");
            VerifyStep(afterSmall.With(largeChange: 6), observed[4], "A valid LargeChange still applies", nameof(SliderInteraction.LargeChange));
        }

        [TestMethod]
        public void NotificationsFollowSubscriptionsAndInstances()
        {
            var observed = ObserveOnUIThread(ObserveSubscriptionLifetime);
            var vertical = Defaults.With(orientation: Orientation.Vertical);
            VerifyStep(vertical, observed[0], "First observer receives the change", nameof(SliderInteraction.Orientation));
            VerifyStep(vertical, observed[1], "Second observer receives the same change", nameof(SliderInteraction.Orientation));
            VerifyStep(Defaults, observed[2], "The sibling is unaffected");

            var small = vertical.With(smallChange: 3);
            VerifyStep(small, observed[3], "Removed first observer stays silent");
            VerifyStep(small, observed[4], "Remaining observer receives the change", nameof(SliderInteraction.SmallChange));
            var sibling = Defaults.With(maximum: 70);
            VerifyStep(sibling, observed[5], "The sibling observes only its own change", nameof(SliderInteraction.Maximum));
            VerifyStep(small, observed[6], "The remaining observer stays silent for a sibling change");

            var final = small.With(largeChange: 9);
            Verify.AreEqual(final, observed[7].State, "The last write succeeds even after all observers are removed.");
            VerifyChanges(final, observed[7].Changes, "First observer after both detachments");
            VerifyStep(final, observed[8], "Second observer after both detachments");
            VerifyStep(sibling, observed[9], "The sibling remains unchanged and silent");

            VerifyStep(sibling.With(maximum: 60), observed[10], "The sibling observer still receives its own change", nameof(SliderInteraction.Maximum));
            VerifyStep(final, observed[11], "The first observer stays detached when the sibling changes");
            VerifyStep(final, observed[12], "The second observer stays detached when the sibling changes");
        }

        private static void ObserveInstanceDefaults(List<Step> steps)
        {
            var first = new SliderInteraction();
            steps.Add(new Step(ReadState(first)));
            first.Minimum = 12.5;
            first.Maximum = 80;
            first.Orientation = Orientation.Vertical;
            first.SmallChange = 2;
            first.LargeChange = 16;
            steps.Add(new Step(ReadState(first)));

            var second = new SliderInteraction();
            steps.Add(new Step(ReadState(second)));
            second.Maximum = 30;
            steps.Add(new Step(ReadState(second)));
            steps.Add(new Step(ReadState(first)));
        }

        private static void ObserveOrientationChanges(List<Step> steps)
        {
            var slider = CreateWithInteriorPosition(12.5);
            steps.Add(new Step(ReadState(slider)));
            using var notifications = new NotificationLog(slider);
            slider.Orientation = Orientation.Vertical;
            steps.Add(notifications.TakeStep());
            slider.Orientation = Orientation.Vertical;
            steps.Add(notifications.TakeStep());
            slider.Orientation = Orientation.Horizontal;
            steps.Add(notifications.TakeStep());
            slider.Orientation = Orientation.Horizontal;
            steps.Add(notifications.TakeStep());
        }

        private static void ObserveRangeChanges(List<Step> steps)
        {
            var slider = new SliderInteraction();
            using var notifications = new NotificationLog(slider);
            steps.Add(notifications.TakeStep());

            slider.Minimum = 40;
            steps.Add(notifications.TakeStep());
            slider.Minimum = 0;
            steps.Add(notifications.TakeStep());
            slider.Minimum = 10;
            steps.Add(notifications.TakeStep());
            slider.Maximum = 70;
            steps.Add(notifications.TakeStep());
            slider.Maximum = 25;
            steps.Add(notifications.TakeStep());
            slider.Maximum = 50;
            steps.Add(notifications.TakeStep());
            slider.Minimum = 25;
            steps.Add(notifications.TakeStep());
            slider.Minimum = 25;
            steps.Add(notifications.TakeStep());
            slider.Minimum = 50;
            steps.Add(notifications.TakeStep());
            slider.Minimum = -12.5;
            steps.Add(notifications.TakeStep());
            slider.Maximum = -2.5;
            steps.Add(notifications.TakeStep());
            slider.Maximum = 25;
            steps.Add(notifications.TakeStep());
            slider.Maximum = -2.5;
            steps.Add(notifications.TakeStep());
            slider.Maximum = -2.5;
            steps.Add(notifications.TakeStep());
            slider.Maximum = -12.5;
            steps.Add(notifications.TakeStep());
        }

        private static void ObserveInvalidBounds(List<Step> steps)
        {
            var slider = new SliderInteraction { Minimum = 15, Maximum = 60 };
            slider.Minimum = 0.5;
            using var notifications = new NotificationLog(slider);
            steps.Add(notifications.TakeStep());

            var minimumError = CaptureArgumentError(() => slider.Minimum = 61);
            steps.Add(notifications.TakeStep(minimumError));
            if (minimumError == 0)
            {
                // Do not run dependent setters against potentially corrupted state.
                return;
            }
            slider.Minimum = 20;
            steps.Add(notifications.TakeStep());

            var maximumError = CaptureArgumentError(() => slider.Maximum = 19);
            steps.Add(notifications.TakeStep(maximumError));
            if (maximumError == 0)
            {
                return;
            }
            slider.Maximum = 45;
            steps.Add(notifications.TakeStep());
        }

        private static void ObserveStepSizes(List<Step> steps)
        {
            var slider = CreateWithInteriorPosition(5);
            slider.Orientation = Orientation.Vertical;
            using var notifications = new NotificationLog(slider);
            steps.Add(notifications.TakeStep());

            slider.SmallChange = 2.5;
            steps.Add(notifications.TakeStep());
            slider.LargeChange = 2.5;
            steps.Add(notifications.TakeStep());
            slider.LargeChange = 2.5;
            steps.Add(notifications.TakeStep());
            slider.SmallChange = 0;
            steps.Add(notifications.TakeStep());
            slider.LargeChange = 0;
            steps.Add(notifications.TakeStep());
            slider.LargeChange = 4;
            steps.Add(notifications.TakeStep());
            slider.SmallChange = 4;
            steps.Add(notifications.TakeStep());
            slider.SmallChange = 4;
            steps.Add(notifications.TakeStep());
        }

        private static void ObserveInvalidSteps(List<Step> steps)
        {
            var slider = CreateWithInteriorPosition(15);
            slider.SmallChange = 2.5;
            slider.LargeChange = 8;
            using var notifications = new NotificationLog(slider);
            steps.Add(notifications.TakeStep());

            var smallError = CaptureArgumentError(() => slider.SmallChange = 9);
            steps.Add(notifications.TakeStep(smallError));
            if (smallError == 0)
            {
                return;
            }
            slider.SmallChange = 3.5;
            steps.Add(notifications.TakeStep());

            var largeError = CaptureArgumentError(() => slider.LargeChange = 3);
            steps.Add(notifications.TakeStep(largeError));
            if (largeError == 0)
            {
                return;
            }
            slider.LargeChange = 6;
            steps.Add(notifications.TakeStep());
        }

        private static void ObserveSubscriptionLifetime(List<Step> steps)
        {
            var slider = new SliderInteraction();
            var sibling = new SliderInteraction();
            using var first = new NotificationLog(slider);
            using var second = new NotificationLog(slider);
            using var siblingNotifications = new NotificationLog(sibling);

            slider.Orientation = Orientation.Vertical;
            steps.Add(first.TakeStep());
            steps.Add(second.TakeStep());
            steps.Add(siblingNotifications.TakeStep());

            first.Dispose();
            slider.SmallChange = 3;
            steps.Add(first.TakeStep());
            steps.Add(second.TakeStep());

            sibling.Maximum = 70;
            steps.Add(siblingNotifications.TakeStep());
            steps.Add(second.TakeStep());

            second.Dispose();
            slider.LargeChange = 9;
            steps.Add(first.TakeStep());
            steps.Add(second.TakeStep());
            steps.Add(siblingNotifications.TakeStep());

            sibling.Maximum = 60;
            steps.Add(siblingNotifications.TakeStep());
            steps.Add(first.TakeStep());
            steps.Add(second.TakeStep());
        }

        private static SliderInteraction CreateWithInteriorPosition(double position)
        {
            // Raise Minimum to move Position, then reopen the range before observing a setter.
            var slider = new SliderInteraction { Minimum = position };
            slider.Minimum = 0;
            return slider;
        }

        private static int CaptureArgumentError(Action setInvalidValue)
        {
            try
            {
                setInvalidValue();
                return 0; // No exception is an error in the test's invalid-input scenario.
            }
            catch (ArgumentException exception)
            {
                return exception.HResult;
            }
        }

        private static Step[] ObserveOnUIThread(Action<List<Step>> observe)
        {
            var steps = new List<Step>();
            ExceptionDispatchInfo observationFailure = null;
            RunOnUIThread.Execute(() =>
            {
                try
                {
                    observe(steps);
                }
                catch (Exception exception)
                {
                    // Projected HRESULTs can map to several managed exception types.
                    // Let the dispatcher callback return before failing the test.
                    observationFailure = ExceptionDispatchInfo.Capture(exception);
                }
            });
            observationFailure?.Throw();
            return steps.ToArray();
        }

        private static SliderState ReadState(SliderInteraction slider)
        {
            return new SliderState(slider.Orientation, slider.Minimum, slider.Maximum, slider.Position,
                slider.SmallChange, slider.LargeChange);
        }

        private static void VerifyStep(SliderState expected, Step actual, string action, params string[] expectedChanges)
        {
            Verify.AreEqual(expected, actual.State, action);
            VerifyChanges(expected, actual.Changes, action, expectedChanges);
        }

        private static void VerifyChanges(SliderState expected, Change[] actual, string action, params string[] expectedChanges)
        {
            Verify.AreEqual(expectedChanges.Length, actual.Length, action + ": expected notification count.");
            for (int index = 0; index < Math.Min(expectedChanges.Length, actual.Length); ++index)
            {
                var notification = action + ": notification " + index;
                Verify.AreEqual(expectedChanges[index], actual[index].Name, notification + " property name.");
                Verify.IsTrue(actual[index].FromSlider, notification + " must come from this interaction.");
                Verify.AreEqual(expected, actual[index].State, notification + " must observe the updated state.");
            }
        }

        private sealed class SliderState
        {
            private readonly Orientation _orientation;
            private readonly double _minimum;
            private readonly double _maximum;
            private readonly double _position;
            private readonly double _smallChange;
            private readonly double _largeChange;

            public SliderState(Orientation orientation, double minimum, double maximum, double position,
                double smallChange, double largeChange)
            {
                _orientation = orientation;
                _minimum = minimum;
                _maximum = maximum;
                _position = position;
                _smallChange = smallChange;
                _largeChange = largeChange;
            }

            public SliderState With(Orientation? orientation = null, double? minimum = null, double? maximum = null,
                double? position = null, double? smallChange = null, double? largeChange = null)
            {
                return new SliderState(orientation ?? _orientation, minimum ?? _minimum, maximum ?? _maximum,
                    position ?? _position, smallChange ?? _smallChange, largeChange ?? _largeChange);
            }

            private object Values => (_orientation, _minimum, _maximum, _position, _smallChange, _largeChange);

            public override bool Equals(object other)
            {
                return other is SliderState state && Values.Equals(state.Values);
            }

            public override int GetHashCode()
            {
                return Values.GetHashCode();
            }

            public override string ToString()
            {
                return "Orientation, Minimum, Maximum, Position, SmallChange, LargeChange = " + Values;
            }
        }

        private sealed class Change
        {
            public readonly string Name;
            public readonly bool FromSlider;
            public readonly SliderState State;

            public Change(string name, bool fromSlider, SliderState state)
            {
                Name = name;
                FromSlider = fromSlider;
                State = state;
            }
        }

        private sealed class Step
        {
            public readonly SliderState State;
            public readonly Change[] Changes;
            public readonly int Error;

            public Step(SliderState state, Change[] changes = null, int error = 0)
            {
                State = state;
                Changes = changes ?? Array.Empty<Change>();
                Error = error;
            }
        }

        private sealed class NotificationLog : IDisposable
        {
            private readonly SliderInteraction _slider;
            private readonly List<Change> _changes = new List<Change>();
            private bool _subscribed;

            public NotificationLog(SliderInteraction slider)
            {
                _slider = slider;
                _slider.PropertyChanged += OnPropertyChanged;
                _subscribed = true;
            }

            public Step TakeStep(int error = 0)
            {
                var step = new Step(ReadState(_slider), _changes.ToArray(), error);
                _changes.Clear();
                return step;
            }

            public void Dispose()
            {
                if (_subscribed)
                {
                    _slider.PropertyChanged -= OnPropertyChanged;
                    _subscribed = false;
                }
            }

            private void OnPropertyChanged(object sender, PropertyChangedEventArgs args)
            {
                _changes.Add(new Change(args.PropertyName, _slider.Equals(sender), ReadState(_slider)));
            }
        }
    }
}
