// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using System;
using System.Threading;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

using Microsoft.Windows.Apps.Test.Automation;
using Microsoft.Windows.Apps.Test.Foundation;
using Microsoft.Windows.Apps.Test.Foundation.Controls;
using Microsoft.Windows.Apps.Test.Foundation.Patterns;
using Microsoft.Windows.Apps.Test.Foundation.Waiters;
using Point = System.Drawing.Point;

namespace Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.Common
{
    public enum Direction
    {
        North,
        NorthEast,
        East,
        SouthEast,
        South,
        SouthWest,
        West,
        NorthWest
    }

    // Helper class to abstract some of Microsoft.Windows.Apps.Test's input methods.
    public static class InputHelper
    {
        public const uint DefaultPanHoldDuration = 100;
        public const float DefaultPanAcceleration = 0.1f;
        public const uint DefaultDragDuration = 100;

        private enum InputEvent
        {
            LeftClick,
            RightClick,
            Tap,
            Pan,
            Flick,
            Pinch,
            Stretch,
            Drag,
            MouseDown,
            MouseUp,
            MouseMove,
        }

        public static void LeftClick(UIObject obj, bool skipWait = false)
        {
            Log.Comment("Left-click on {0}.", obj.GetIdentifier());
            using (var waiter = GetWaiterForInputEvent(obj, InputEvent.LeftClick))
            {
                obj.Click(PointerButtons.Primary);
            }
            if (!skipWait)
            {
                Wait.ForIdle();
            }
        }

        // Clicks a fixed point, for an element whose bounding rectangle changes while it is clicked.
        public static void LeftClick(Point point)
        {
            Log.Comment("Left-click at ({0}, {1}).", point.X, point.Y);
            PointerInput.Move(point);
            PointerInput.Click(PointerButtons.Primary, 1);
            Wait.ForIdle();
        }

        public static void Click(UIObject obj, PointerButtons pointerButton, bool skipWait = false)
        {
            Log.Comment("Click on {0} with pointer button '{1}'.", obj.GetIdentifier(), pointerButton);
            obj.Click(pointerButton);
            if (!skipWait)
            {
                Wait.ForIdle();
            }
        }

        public static void LeftClick(UIObject obj, double offsetX, double offsetY, bool skipWait = false)
        {
            Log.Comment("Left-click on {0}, at ({1}, {2}).", obj.GetIdentifier(), offsetX, offsetY);
            using (var waiter = GetWaiterForInputEvent(obj, InputEvent.LeftClick))
            {
                obj.Click(PointerButtons.Primary, offsetX, offsetY);
            }
            if (!skipWait)
            {
                Wait.ForIdle();
            }        
        }

        public static void LeftDoubleClick(UIObject obj)
        {
            Log.Comment("Left double-click on {0}.", obj.GetIdentifier());
            obj.DoubleClick(PointerButtons.Primary);
            Wait.ForIdle();
        }

        public static void LeftDoubleClick(UIObject obj, double offsetX, double offsetY)
        {
            Log.Comment("Left double-click on {0}, at ({1}, {2}).", obj.GetIdentifier(), offsetX, offsetY);
            obj.DoubleClick(PointerButtons.Primary, offsetX, offsetY);
            Wait.ForIdle();
        }

        public static void RightClick(UIObject obj, int offsetX = 0, int offsetY = 0)
        {
            if (offsetX == 0 && offsetY == 0)
            {
                Log.Comment("Right-click on {0}.", obj.GetIdentifier());
            }
            else
            {
                Log.Comment("Right-click on {0} at offset ({1}, {2}).", obj.GetIdentifier(), offsetX, offsetY);
            }

            using (var waiter = GetWaiterForInputEvent(obj, InputEvent.RightClick))
            {
                obj.Click(PointerButtons.Secondary, offsetX, offsetY);
            }

            Wait.ForIdle();
        }

        public static void RotateWheel(UIObject obj, int mouseWheelDelta)
        {
            Log.Comment("RotateWheel on {0} with mouseWheelDelta: {1}.", obj.GetIdentifier(), mouseWheelDelta);
            MouseWheelInput.RotateWheel(obj, mouseWheelDelta);
            Wait.ForIdle();
        }

        public static void LeftMouseButtonDown(UIObject obj, int offsetX = 0, int offsetY = 0)
        {
            if (offsetX == 0 && offsetY == 0)
            {
                Log.Comment("Left mouse button down on {0}.", obj.GetIdentifier());
            }
            else
            {
                Log.Comment("Left mouse button down on {0} at offset ({1}, {2}).", 
                    obj.GetIdentifier(), offsetX, offsetY);
            }

            using (var waiter = GetWaiterForInputEvent(obj, InputEvent.MouseDown))
            {
                var point = obj.GetClickablePoint();

                point.X += offsetX;
                point.Y += offsetY;

                PointerInput.Move(point);
                PointerInput.Press(PointerButtons.Primary);
            }
            Wait.ForIdle();
        }

        public static void LeftMouseButtonUp(UIObject obj = null, int offsetX = 0, int offsetY = 0)
        {
            if (obj == null)
            {
                Log.Comment("Left mouse button up.");
            }
            else if (offsetX == 0 && offsetY == 0)
            {
                Log.Comment("Left mouse button up on {0}.", obj.GetIdentifier());
            }
            else
            {
                Log.Comment("Left mouse button up on {0} at offset ({1}, {2}).",
                    obj.GetIdentifier(), offsetX, offsetY);
            }

            if (obj != null)
            {
                using (var waiter = GetWaiterForInputEvent(obj, InputEvent.MouseUp))
                {
                    var point = obj.GetClickablePoint();

                    point.X += offsetX;
                    point.Y += offsetY;

                    PointerInput.Move(point);
                    PointerInput.Release(PointerButtons.Primary);
                }
            }
            else
            {
                PointerInput.Release(PointerButtons.Primary);
            }

            Wait.ForIdle();
        }

        public static void MoveMouse(UIObject obj, int offsetX, int offsetY)
        {
            Log.Comment("Move mouse on {0} to offset ({1}, {2}).", obj.GetIdentifier(), offsetX, offsetY);
            using (var waiter = GetWaiterForInputEvent(obj, InputEvent.MouseMove))
            {
                var point = obj.GetClickablePoint();

                point.X += offsetX;
                point.Y += offsetY;

                PointerInput.Move(point);
            }
            Wait.ForIdle();
        }

        public static void MoveMouse(Point point)
        {
            Log.Comment("Move mouse to point ({0}, {1}).", point.X, point.Y);
            PointerInput.Move(point);
            Wait.ForIdle();
        }

        public static void TapAndHold(UIObject obj, double offsetX, double offsetY, uint durationMs)
        {
            Log.Comment("Tap and hold on {0} at ({1}, {2}) for {3} ms.", obj.GetIdentifier(), offsetX, offsetY, durationMs);
            using (var waiter = GetWaiterForInputEvent(obj, InputEvent.Tap))
            {
                TouchInjection.Run("TapAndHold", () => obj.TapAndHold(offsetX, offsetY, durationMs));
            }
            Wait.ForIdle();
        }

        public static void Tap(UIObject obj)
        {
            // Allowing three attempts to work around occasional failure on Phone builds.
            int retries = 3;
            while (retries > 0)
            {
                try
                {
                    Log.Comment("Tap on {0}.", obj.GetIdentifier());
                    using (var waiter = GetWaiterForInputEvent(obj, InputEvent.Tap))
                    {
                        TouchInjection.Run("Tap", () => obj.Tap());
                    }

                    retries = 0;
                }
                catch (Exception e)
                {
                    Log.Warning("Exception while tapping: " + e.Message);
                    retries--;
                }
            }

            Wait.ForIdle();
        }

        /// <summary>
        /// 
        /// </summary>
        /// <param name="obj"></param>
        /// <param name="offsetX">value from top left</param>
        /// <param name="offsetY">value from top left</param>
        public static void Tap(UIObject obj, double offsetX, double offsetY)
        {
            // Allowing three attempts to work around occasional failure on Phone builds.
            int retries = 3;
            while (retries > 0)
            {
                try
                {
                    Log.Comment("Tap on {0} at ({1}, {2}).", obj.GetIdentifier(), offsetX, offsetY);
                    Log.Comment("Bounding rectangle is: " + obj.BoundingRectangle.ToString());

                    if (offsetX > obj.BoundingRectangle.Width)
                    {
                        Log.Warning("Warning, the tap offsetX is higher than the bounding rectangle width");
                    }

                    if (offsetY > obj.BoundingRectangle.Height)
                    {
                        Log.Warning("Warning, the tap offsetY is higher than the bounding rectangle height");
                    }

                    using (var waiter = GetWaiterForInputEvent(obj, InputEvent.Tap))
                    {
                        TouchInjection.Run("Tap", () => obj.Tap(offsetX, offsetY));

                        waiter?.Wait();
                    }

                    retries = 0;
                }
                catch (Exception e)
                {
                    Log.Warning("Exception while tapping: " + e.Message);
                    retries--;
                }
            }

            Wait.ForIdle();
        }

        public static void TapAndHold(UIObject obj, uint durationMs)
        {
            Log.Comment("Tap and hold on {0} for {1} ms.", obj.GetIdentifier(), durationMs);
            using (var waiter = GetWaiterForInputEvent(obj, InputEvent.Tap))
            {
                TouchInjection.Run("TapAndHold", () => obj.TapAndHold(durationMs));
            }
            Wait.ForIdle();
        }

        public static void DoubleTap(UIObject obj)
        {
            try
            {
                Log.Comment("Double-tap on {0}.", obj.GetIdentifier());
                using (var waiter = GetWaiterForInputEvent(obj, InputEvent.Tap))
                {
                    TouchInjection.Run("DoubleTap", () => obj.DoubleTap());
                }
            }
            catch (Exception e)
            {
                Log.Warning("Exception while double-tapping: " + e.Message);
            }

            Wait.ForIdle();
        }

        public static void DoubleTap(UIObject obj, double offsetX, double offsetY)
        {
            try
            {
                Log.Comment("Double-tap on {0} at ({1}, {2}).", obj.GetIdentifier(), offsetX, offsetY);
                using (var waiter = GetWaiterForInputEvent(obj, InputEvent.Tap))
                {
                    TouchInjection.Run("DoubleTap", () => obj.DoubleTap(offsetX, offsetY));
                }
            }
            catch (Exception e)
            {
                Log.Warning("Exception while double-tapping: " + e.Message);
            }

            Wait.ForIdle();
        }

        public static void Pan(UIObject obj, int distance, Direction direction, uint holdDuration = DefaultPanHoldDuration, float panAcceleration = DefaultPanAcceleration, uint dragDuration = DefaultDragDuration, bool waitForIdle = true)
        {
            Log.Comment("Pan on {0} for {1} pixels in the {2} direction, after holding {3} ms.", 
                obj.GetIdentifier(), distance, direction, holdDuration);
            Log.Comment("Clickable point of pan object is {0}", obj.GetClickablePoint());
            Log.Comment("Bounding rectangle of object is {0}", obj.BoundingRectangle);

            Pan(obj, obj.GetClickablePoint(), distance, direction, holdDuration, panAcceleration, dragDuration, waitForIdle);
        }

        public static void Pan(UIObject obj, Point start, int distance, Direction direction, uint holdDuration = DefaultPanHoldDuration, float panAcceleration = DefaultPanAcceleration, uint dragDuration = DefaultDragDuration, bool waitForIdle = true)
        {
            Log.Comment("Pan on {0}, starting at ({1}, {2}), for {3} pixels in the {4} direction, after holding {5} ms.",
                obj.GetIdentifier(), start.X, start.Y, distance, direction, holdDuration);
            double directionRadians = DirectionToAngle(direction) * Math.PI / 180d;
            Point end = new Point()
            {
                X = start.X + (int)Math.Round(distance * Math.Cos(directionRadians)),
                Y = start.Y - (int)Math.Round(distance * Math.Sin(directionRadians))
            };

            Pan(obj, start, end, holdDuration, panAcceleration, dragDuration, waitForIdle);
        }

        public static void Pan(UIObject obj, Point start, Point end, uint holdDuration = DefaultPanHoldDuration, float panAcceleration = DefaultPanAcceleration, uint dragDuration = DefaultDragDuration, bool waitForIdle = true)
        {
            Log.Comment("Pan on {0}, starting at ({1}, {2}), ending at ({3}, {4}), after holding {5} ms, with acceleration {6}.",
                obj.GetIdentifier(), start.X, start.Y, end.X, end.Y, holdDuration, panAcceleration);

            if (panAcceleration == 0.0f)
            {
                using (var waiter = GetWaiterForInputEvent(obj, InputEvent.Drag))
                {
                    SinglePointGesture.Current.Move(start);
                    TouchInjection.Run("Pan", () => SinglePointGesture.Current.PressAndDrag(end, dragDuration, holdDuration));
                }
            }
            else
            {
                using (var waiter = GetWaiterForInputEvent(obj, InputEvent.Pan))
                {
                    SinglePointGesture.Current.Move(start);
                    TouchInjection.Run("Pan", () => SinglePointGesture.Current.Pan(end, holdDuration, panAcceleration));
                }
            }

            if (waitForIdle)
            {
                Wait.ForIdle();
            }
        }

        // Kept until the test process ends. When each drag created and destroyed its own device, Windows 10 1809 sometimes lost
        // all pen and touch input after a few drags, until it was restarted.
        private static SyntheticTouch _dragTouch;

        // Drags an element to another one with touch, and drops it there.
        // Touch starts a drag only if the finger moves after the app has raised Holding. A press with a fixed length
        // doesn't ensure that: when the app handles the press late, the finger moves too early and no drag starts.
        public static void DragToTarget(UIObject obj, UIObject obj2, int xOffset = 0, int yOffset = 0)
        {
            if (TryFindElement.ById("__TouchHoldCount") == null)
            {
                DragToTargetHelper(obj, obj2, xOffset, yOffset, useMouse: false);
                return;
            }

            Point end = obj2.GetClickablePoint();
            end.Offset(xOffset, yOffset);
            TouchDrag(obj, end, (touch, start) =>
            {
                const int steps = 100;
                for (int step = 1; step <= steps; step++)
                {
                    touch.Move(0, new Point(start.X + (end.X - start.X) * step / steps, start.Y + (end.Y - start.Y) * step / steps));
                    Thread.Sleep(20);
                }
            });
        }

        // Drags an element to another one with touch, without touching what is between them, and drops it there when canDrop is
        // true. Use this when a drop on the way isn't harmless: Windows lifts a contact that isn't reported for about half a
        // second, for example because the test process didn't get to run, and that drops the element where the finger is.
        // canDrop tells when the app has accepted a drop on the target, in DragOver. A drop before that does nothing.
        public static void DragDirectlyToTarget(UIObject obj, UIObject target, Func<bool> canDrop)
        {
            Point end = target.GetClickablePoint();
            TouchDrag(obj, end, (touch, start) =>
            {
                // The app raises DragOver only while the finger moves, so move a little on the target.
                for (int step = 0; step <= 10; step++)
                {
                    touch.Move(0, new Point(end.X + step, end.Y));
                    Thread.Sleep(20);
                }
                touch.HoldUntil(canDrop, "the app to accept a drop on the target");
            });
        }

        // Holds the element until the app has raised Holding, runs the move, and lifts the finger.
        private static void TouchDrag(UIObject obj, Point end, Action<SyntheticTouch, Point> move)
        {
            UIObject holdCount = FindElement.ById("__TouchHoldCount");
            Point start = obj.GetClickablePoint();
            Log.Comment("Hold {0} at ({1}, {2}), then drag it to ({3}, {4}).", obj.GetIdentifier(), start.X, start.Y, end.X, end.Y);

            TouchInjection.Run("Drag", () =>
            {
                string before = holdCount.GetText();
                SyntheticTouch touch = _dragTouch ??= new SyntheticTouch(maxContacts: 1);
                try
                {
                    touch.Press(0, start, waitForIdle: false);
                    touch.HoldUntil(() => holdCount.GetText() != before, "the app to raise Holding");
                    move(touch, start);
                }
                finally
                {
                    touch.Release(0);
                }
            });
            Wait.ForIdle();
        }

        public static void MouseDragToTarget(UIObject obj, UIObject obj2, int xOffset = 0, int yOffset = 0)
        {
            DragToTargetHelper(obj, obj2, xOffset, yOffset, useMouse: true);
        }

        public static void RunPointerGesture(string gesture, Action inject)
        {
            RunPointerGesture(gesture, inject, InputController.ActiveInputType);
        }

        public static void RunPointerGesture(string gesture, Action inject, PointerInputType activeInputType)
        {
            if (activeInputType == PointerInputType.Pen)
            {
                // MITA injects pen ClickDrag via RIMPointerInput, which can hit transient Windows error 87 rejections.
                TouchInjection.Run(gesture, inject);
            }
            else
            {
                inject();
            }
        }

        public static void DragToTargetHelper(UIObject obj, UIObject obj2, int xOffset, int yOffset, bool useMouse)
        {
            Point startPoint = obj.GetClickablePoint();
            Log.Comment("Start Point X:{0} Y:{1}", startPoint.X, startPoint.Y);

            Point end = obj2.GetClickablePoint();
            end.X += xOffset;
            end.Y += yOffset;
            Log.Comment("End Point X:{0} Y:{1}", end.X, end.Y);

            uint dragDuration = 2000;

            using (var waiter = GetWaiterForInputEvent(obj, InputEvent.Drag))
            {
                Log.Comment("Move input to Start Point.");

                if (useMouse)
                {
                    // Retry transient Windows error 87 rejections only when callers have activated pen input.
                    RunPointerGesture("PenDrag", () =>
                    {
                        PointerInput.Move(startPoint);
                        Log.Comment("Begin Drag.");
                        PointerInput.ClickDrag(end, PointerButtons.Primary, dragDuration);
                    });
                }
                else
                {
                    SinglePointGesture.Current.Move(startPoint);
                    Log.Comment("Begin Drag.");
                    TouchInjection.Run("Drag", () => SinglePointGesture.Current.PressAndDrag(end, dragDuration, 500));
                }

                Log.Comment("Drag Complete.");
            }
            Wait.ForIdle();
        }

        public static void DragDistance(UIObject obj, int distance, Direction direction, uint duration = 4000)
        {
            DragDistanceHelper(obj, distance, direction, duration, useMouse: false);
        }

        public static void MouseDragDistance(UIObject obj, int distance, Direction direction, uint duration = 4000)
        {
            DragDistanceHelper(obj, distance, direction, duration, useMouse: true);
        }

        private static void DragDistanceHelper(UIObject obj, int distance, Direction direction, uint duration, bool useMouse)
        {
            Log.Comment("Drag {0} {1} pixels in the {2} direction.", obj.GetIdentifier(), distance, direction);

            Point startPoint = obj.GetClickablePoint();
            double directionRadians = DirectionToAngle(direction) * Math.PI / 180d;

            Log.Comment("Start Point X:{0} Y:{1}", startPoint.X, startPoint.Y);

            Point end = new Point() {
                X = startPoint.X + (int)Math.Round(distance * Math.Cos(directionRadians)),
                Y = startPoint.Y - (int)Math.Round(distance * Math.Sin(directionRadians))
            };
            Log.Comment("End Point X:{0} Y:{1}", end.X, end.Y);

            using (var waiter = GetWaiterForInputEvent(obj, InputEvent.Drag))
            {
                Log.Comment("Move input to Start Point.");

                if (useMouse)
                {
                    RunPointerGesture("PenDrag", () =>
                    {
                        PointerInput.Move(startPoint);
                        Log.Comment("Begin Drag.");
                        PointerInput.ClickDrag(end, PointerButtons.Primary, duration);
                    });
                }
                else
                {
                    SinglePointGesture.Current.Move(startPoint);
                    Log.Comment("Begin Drag.");
                    TouchInjection.Run("Drag", () => SinglePointGesture.Current.ClickDrag(end, PointerButtons.Primary, duration));
                }

                Log.Comment("Drag Complete.");
            }
            Wait.ForIdle();
        }

        public static void Flick(UIObject obj, int distance, Direction direction)
        {
            Log.Comment("Flick on {0} over {1} pixels in the {2} direction.", obj.GetIdentifier(), distance, direction);
            using (var waiter = GetWaiterForInputEvent(obj, InputEvent.Flick))
            {
                TouchInjection.Run("Flick", () => obj.Flick(distance, DirectionToAngle(direction)));
            }
            Wait.ForIdle();
        }

        // TODO_WebView2Input - Task 30555367 - Stack Overflow in WebView2 pointer tests when (MUXC) test infra calls WV2.GetClickablePoint()
        //                      Workaround to avoid any calls to WebView2.GetClickablePoint
        // This helper can be removed when the other Flick works again on WebView2
        public static void Flick(UIObject obj, Point startPoint, int distance, Direction direction)
        {
            Log.Comment("Flick on {0} over {1} pixels in the {2} direction.", obj.GetIdentifier(), distance, direction);
            using (var waiter = GetWaiterForInputEvent(obj, InputEvent.Flick))
            {
                TouchInjection.Run("Flick", () => obj.Flick(startPoint, distance, DirectionToAngle(direction)));
            }
            Wait.ForIdle();
        }

        public static void Pinch(UIObject obj)
        {
            Log.Comment("Pinch on {0}.", obj.GetIdentifier());
            using (var waiter = GetWaiterForInputEvent(obj, InputEvent.Pinch))
            {
                TouchInjection.Run("Pinch", () => MultiPointGesture.Pinch(obj));
            }
            Wait.ForIdle();
        }

        public static void Pinch(UIObject obj, uint distance, Direction direction, bool pivot)
        {
            string id = obj.GetIdentifier();
            string pivotMode;
            if (pivot)
            {
                pivotMode = "one finger stationary";
            }
            else
            {
                pivotMode = "both fingers moving";
            }
            Log.Comment("Pinch with {0} on {1}, in the {2} direction, over a distance of {3} pixels.",
                pivotMode, id, direction, distance);

            using (var waiter = GetWaiterForInputEvent(obj, InputEvent.Pinch))
            {
                TouchInjection.Run("Pinch", () => MultiPointGesture.Pinch(obj, distance, DirectionToAngle(direction), pivot));
            }
            Wait.ForIdle();
        }

        public static void Stretch(UIObject obj)
        {
            Log.Comment("Stretch on {0}.", obj.GetIdentifier());
            using (var waiter = GetWaiterForInputEvent(obj, InputEvent.Pinch))
            {
                try
                {
                    TouchInjection.Run("Stretch", () => MultiPointGesture.Stretch(obj));
                }
                catch (Exception e)
                {
                    Log.Error("Exception: {0} \n{1}", e.Message, e.StackTrace);
                }
            }
            Wait.ForIdle();
        }

        public static void Stretch(UIObject obj, uint distance, Direction direction, bool pivot)
        {
            string id = obj.GetIdentifier();
            string pivotMode;
            if (pivot)
            {
                pivotMode = "one finger stationary";
            }
            else
            {
                pivotMode = "both fingers moving";
            }
            Log.Comment("Stretch with {0} on {1}, in the {2} direction, over a distance of {3} pixels.",
                pivotMode, id, direction, distance);

            using (var waiter = GetWaiterForInputEvent(obj, InputEvent.Pinch))
            {
                try
                {
                    TouchInjection.Run("Stretch", () => MultiPointGesture.Stretch(obj, distance, DirectionToAngle(direction), pivot));
                } 
                catch (Exception e)
                {
                    Log.Error("Exception: {0} \n{1}", e.Message, e.StackTrace);
                }
            }
            Wait.ForIdle();
        }

        // Microsoft.Windows.Apps.Test's Pan input methods use angles to determine direction
        // with 0 corresponding to the positive x-axis and proceeding
        // counter-clockwise (up is 90, left is 180, and down is 270).
        private static float DirectionToAngle(Direction direction)
        {
            float angle = 0f;

            switch (direction)
            {
                default:
                case Direction.North:
                    angle = 90f;
                    break;
                case Direction.NorthEast:
                    angle = 45f;
                    break;
                case Direction.East:
                    angle = 0f;
                    break;
                case Direction.SouthEast:
                    angle = 315f;
                    break;
                case Direction.South:
                    angle = 270f;
                    break;
                case Direction.SouthWest:
                    angle = 225f;
                    break;
                case Direction.West:
                    angle = 180f;
                    break;
                case Direction.NorthWest:
                    angle = 135f;
                    break;
            }

            return angle;
        }

        private static Waiter GetWaiterForInputEvent(UIObject obj, InputEvent inputEvent)
        {
            Waiter waiter = null;

            if (obj is Button)
            {
                var button = obj as Button;
                if (inputEvent == InputEvent.LeftClick || inputEvent == InputEvent.Tap)
                {
                    waiter = button.GetInvokedWaiter();
                }
            }
            else if (obj is ToggleButton)
            {
                var toggleButton = obj as ToggleButton;
                if (inputEvent == InputEvent.LeftClick || inputEvent == InputEvent.Tap)
                {
                    waiter = toggleButton.GetToggledWaiter();
                }
            }
            else if (obj is ComboBox)
            {
                var comboBox = obj as ComboBox;
                if (comboBox.ExpandCollapseState == ExpandCollapseState.Collapsed &&
                    (inputEvent == InputEvent.LeftClick || inputEvent == InputEvent.Tap))
                {
                    waiter = comboBox.GetExpandedWaiter();
                }
            }
            #if COLORPICKER_INCLUDED
            else if (obj is ColorSpectrum)
            {
                var colorSpectrum = obj as ColorSpectrum;
                waiter = colorSpectrum.GetColorChangedWaiter();
            }
            else if (obj is ColorPickerSlider)
            {
                var colorPickerSlider = obj as ColorPickerSlider;
                waiter = colorPickerSlider.GetColorChangedWaiter();
            }
            #endif
            
            return waiter;
        }

        // Tests should scroll to their bottom most element to ensure the entire 
        // test UI is onscreen otherwise the fake input injection will fail. 
        //
        // Potentially has side effects depending on if a scroll item implementation can be retrieved
        public static void ScrollToElement(UIObject uiObject)
        {
            Log.Comment("ScrollToElement: " + uiObject.ToString());
            bool successfullyScrolled = false;
            ScrollItemImplementation scrollItem = new ScrollItemImplementation(uiObject);
            if (scrollItem.IsAvailable)
            {
                Log.Comment("Using ScrollItemImplementation to scroll");
                scrollItem.ScrollIntoView();
                successfullyScrolled = true;
            }
            
            if (!successfullyScrolled)
            {
                Log.Comment("Using ScrollItem UIA pattern to scroll");
                var previouslyFocusedElement = AutomationElement.FocusedElement;
                uiObject.SetFocus();
                Wait.ForIdle();
                var newFocusedElement = AutomationElement.FocusedElement;
                object scrollItemPatternAsObject;
                newFocusedElement.TryGetCurrentPattern(ScrollItemPattern.Pattern, out scrollItemPatternAsObject);
                if (scrollItemPatternAsObject != null)
                {
                    var scrollItemPattern = (ScrollItemPattern)scrollItemPatternAsObject;
                    scrollItemPattern.ScrollIntoView();
                }

                if (previouslyFocusedElement != null)
                {
                    previouslyFocusedElement.SetFocus();
                }
            }
            Wait.ForIdle();
        }
    }
}
