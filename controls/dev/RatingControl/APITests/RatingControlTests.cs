// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Linq;
using System.Runtime.InteropServices;
using System.Threading;

using MUXControlsTestApp.Utilities;

using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation.Provider;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Media.Imaging;

using Windows.Foundation;
using Windows.Graphics;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    [TestClass]
    public class RatingControlTests : ApiTestBase
    {
        [TestMethod]
        public void VerifyCompositionSetupPreservesOpacityTransition()
        {
            RatingControl ratingControl = null;

            RunOnUIThread.Execute(() =>
            {
                ratingControl = new RatingControl();
                Content = ratingControl;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var transition = new ScalarTransition();
                ratingControl.OpacityTransition = transition;
                ratingControl.Value = 3;
                ratingControl.MaxRating = 7;
                Content.UpdateLayout();

                Verify.AreEqual(transition, ratingControl.OpacityTransition);
                Verify.AreEqual(3.0, ratingControl.Value);
                Verify.AreEqual(7, ratingControl.MaxRating);
            });
        }

        [TestMethod]
        public void VerifyDefaultsAndBasicSetting()
        {
            RatingControl ratingControl = null;
            RunOnUIThread.Execute(() =>
            {
                ratingControl = new RatingControl();
                Verify.IsNotNull(ratingControl);

                Verify.AreEqual(ratingControl.Caption, "");
                Verify.AreEqual(ratingControl.InitialSetValue, 1);
                Verify.AreEqual(ratingControl.IsClearEnabled, true);
                Verify.AreEqual(ratingControl.IsReadOnly, false);
                Verify.AreEqual(ratingControl.MaxRating, 5);
                Verify.AreEqual(ratingControl.PlaceholderValue, -1);
                Verify.AreEqual(ratingControl.Value, -1);

                // Disabled due to 12359255 reliability issue
                // Verify.IsTrue(ratingControl.ItemInfo is RatingItemFontInfo, "Verify default type of ItemInfo");
                // Verify.IsTrue((ratingControl.ItemInfo as RatingItemFontInfo).Glyph.Equals("\uE735"));

                // Now verify basic setting the value, and reaccessing it:

                ratingControl.Caption = "Rating API Test Caption";
                ratingControl.InitialSetValue = 2;
                ratingControl.IsClearEnabled = false;
                ratingControl.IsReadOnly = true;
                ratingControl.MaxRating = 10;
                ratingControl.PlaceholderValue = 3.0;
                ratingControl.Value = 2.0;

                var imageInfo = new RatingItemImageInfo();
                imageInfo.Image = new BitmapImage(new Uri("ms-appx:/Assets/rating_set.png"));
                ratingControl.ItemInfo = imageInfo;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(ratingControl.Caption, "Rating API Test Caption");
                Verify.AreEqual(ratingControl.InitialSetValue, 2);
                Verify.AreEqual(ratingControl.IsClearEnabled, false);
                Verify.AreEqual(ratingControl.IsReadOnly, true);
                Verify.AreEqual(ratingControl.MaxRating, 10);
                Verify.AreEqual(ratingControl.PlaceholderValue, 3.0);
                Verify.AreEqual(ratingControl.Value, 2.0);
                Verify.IsTrue(ratingControl.ItemInfo is RatingItemImageInfo, "Verify default type of ItemInfo [2]");
                Verify.IsTrue(((ratingControl.ItemInfo as RatingItemImageInfo).Image as BitmapImage).UriSource.Equals("ms-appx:/Assets/rating_set.png"));
            });
        }

        // Setting the value on a collapsed control can cause it to try and
        // interact with a non-existent AutomationPeer, causing a crash.
        [TestMethod]
        public void VerifyDontCrashWhenCollapsedAndValueSet()
        {
            RunOnUIThread.Execute(() =>
            {
                RatingControl ratingControl = new RatingControl();
                ratingControl.Visibility = Visibility.Collapsed;
                ratingControl.Value = 3.3;
            });
        }

        // Test just verifies the API contraaaact
        [TestMethod]
        public void VerifyValuesCoercion()
        {
            RunOnUIThread.Execute(() =>
            {
                RatingControl ratingControl = new RatingControl();
                Verify.IsNotNull(ratingControl);
                Verify.AreEqual(-1, ratingControl.PlaceholderValue);
                Verify.AreEqual(-1, ratingControl.Value);

                ratingControl.PlaceholderValue = 0.1;
                ratingControl.Value = 0.1;
                Verify.AreEqual(0.1, ratingControl.PlaceholderValue, "PlaceholderValue is just a display hint, so small fractional values should be preserved, not coerced to 1.0");
                Verify.AreEqual(1.0, ratingControl.Value, "Should coerce small Value values to 1.0");

                ratingControl.PlaceholderValue = 0.5;
                Verify.AreEqual(0.5, ratingControl.PlaceholderValue, "PlaceholderValue of 0.5 should be preserved, not coerced up to 1.0");

                ratingControl.PlaceholderValue = 0.0;
                Verify.AreEqual(0.0, ratingControl.PlaceholderValue, "PlaceholderValue of 0 should be preserved, not coerced up to 1.0");

                ratingControl.PlaceholderValue = -0.5;
                Verify.AreEqual(-1.0, ratingControl.PlaceholderValue, "Negative PlaceholderValue should be coerced to the 'unset' sentinel value");

                ratingControl.PlaceholderValue = 6.0;
                ratingControl.Value = 6.0;
                Verify.AreEqual(5.0, ratingControl.PlaceholderValue, "Should coerce PlaceholderValue above MaxRating back to MaxRating");
                Verify.AreEqual(5.0, ratingControl.Value, "Should coerce Value above MaxRating back to MaxRating");

                ratingControl.MaxRating = -2;
                Verify.AreEqual(1, ratingControl.MaxRating, "Should coerce MaxRating below 1 back up to 1.");

                Verify.AreEqual(1.0, ratingControl.PlaceholderValue, "Should auto-coerce now outdated PlaceholderValue above MaxRating back to MaxRating [2]");
                Verify.AreEqual(1.0, ratingControl.Value, "Should auto-coerce now outdated Value above MaxRating back to MaxRating [2]");

                ratingControl.PlaceholderValue = 6.0;
                ratingControl.Value = 6.0;
                Verify.AreEqual(1.0, ratingControl.PlaceholderValue, "Should coerce set PlaceholderValue above MaxRating back to MaxRating");
                Verify.AreEqual(1.0, ratingControl.Value, "Should coerce set Value above MaxRating back to MaxRating");
            });
        }

        // 0 stars divided by 0 votes is NaN. NaN is never equal to itself, so the control used to correct it
        // again and again, until the stack overflowed and the app ended.
        [TestMethod]
        public void VerifyNaNPlaceholderValueMeansNoRating()
        {
            VerifyNaNMeansNoRating(RatingControl.PlaceholderValueProperty);
        }

        [TestMethod]
        public void VerifyNaNValueMeansNoRating()
        {
            VerifyNaNMeansNoRating(RatingControl.ValueProperty);
        }

        private void VerifyNaNMeansNoRating(DependencyProperty property)
        {
            RatingControl ratingControl = null;

            void SetNaN(string when)
            {
                ratingControl.SetValue(property, double.NaN);
                Verify.AreEqual(-1.0, ratingControl.GetValue(property), "NaN should be coerced to the 'unset' sentinel value " + when);

                var peer = FrameworkElementAutomationPeer.CreatePeerForElement(ratingControl);
                Verify.AreEqual("Rating Unset", ((IValueProvider)peer.GetPattern(PatternInterface.Value)).Value, "The peer should report no rating " + when);
            }

            RunOnUIThread.Execute(() =>
            {
                ratingControl = new RatingControl();
                SetNaN("before loading");

                Content = ratingControl;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                ratingControl.SetValue(property, 3.0);
                SetNaN("after loading");
            });
        }

        // Regression test: setting MaxRating to an invalid value (e.g. below 1) while the
        // control is loaded used to be able to produce a transient invalid/negative width
        // during layout, because Value/PlaceholderValue were re-coerced against the
        // still-invalid MaxRating before it was normalized. This verifies that no exception
        // occurs and that MaxRating, Value, and PlaceholderValue all settle on the
        // corrected value of 1.
        [TestMethod]
        public void VerifyMaxRatingCoercionWhileLoadedDoesNotCrash()
        {
            ManualResetEvent loadedEvent = new(false);
            RatingControl ratingControl = null;

            RunOnUIThread.Execute(() =>
            {
                ratingControl = new RatingControl();
                ratingControl.Loaded += (sender, e) => loadedEvent.Set();
                Content = ratingControl;
            });

            loadedEvent.WaitOne();
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                ratingControl.Value = 6.0;
                ratingControl.PlaceholderValue = 6.0;
                ratingControl.UpdateLayout();

                ratingControl.MaxRating = -2;
                ratingControl.UpdateLayout();

                Verify.AreEqual(1, ratingControl.MaxRating, "Should coerce MaxRating below 1 back up to 1.");
                Verify.AreEqual(1.0, ratingControl.Value, "Should coerce Value down to the corrected MaxRating (1).");
                Verify.AreEqual(1.0, ratingControl.PlaceholderValue, "Should coerce PlaceholderValue down to the corrected MaxRating (1), not the unset sentinel.");
            });

            RunOnUIThread.Execute(() =>
            {
                Content = null;
            });

            IdleSynchronizer.Wait();
        }

        // A resting pointer previews the star under it. A rating set in code afterwards must be shown instead,
        // until the pointer moves again.
        [TestMethod]
        public void VerifyValueSetInCodeReplacesHoverPreview()
        {
            RatingControl rating = CreateCenteredRating(1);
            var originalCursor = RatingInput.CursorPosition();

            try
            {
                if (!HoverStar(rating, 3))
                {
                    return;
                }
                VerifyShownStars(rating, 3, "PointerOverSet", "Hovering star 3 previews 3");

                RunOnUIThread.Execute(() => rating.Value = 2);
                VerifyShownStars(rating, 2, "Set", "Value 2 set under a resting pointer");

                RunOnUIThread.Execute(() => rating.Value = 4);
                VerifyShownStars(rating, 4, "Set", "Value 4 set under a resting pointer");

                RatingInput.MoveTo(StarPoint(rating, 3));
                VerifyShownStars(rating, 4, "Set", "A move that does not change the pointer position");

                RunOnUIThread.Execute(() => rating.Value = -1);
                VerifyShownStars(rating, 0, null, "Value cleared under a resting pointer");

                RatingInput.MoveTo(StarPoint(rating, 5));
                VerifyShownStars(rating, 5, "PointerOverPlaceholder", "Moving to star 5 previews 5 again");

                RatingInput.LeftDown();
                RatingInput.LeftUp();
                RunOnUIThread.Execute(() => Verify.AreEqual(5.0, rating.Value, "Clicking star 5 sets 5"));
                VerifyShownStars(rating, 5, "PointerOverSet", "After the click the pointer keeps previewing");

                RunOnUIThread.Execute(() => rating.Value = 2);
                VerifyShownStars(rating, 2, "Set", "Value 2 set after the click");

                RatingInput.LeftDown();
                VerifyShownStars(rating, 5, "PointerOverSet", "Pressing without moving first previews again");
                RatingInput.LeftUp();
                RunOnUIThread.Execute(() => Verify.AreEqual(5.0, rating.Value, "Releasing sets the hovered star"));
                VerifyShownStars(rating, 5, "PointerOverSet", "After the second click");
            }
            finally
            {
                RatingInput.MoveTo(originalCursor);
            }
        }

        [TestMethod]
        public void VerifyValueSetFromValueChangedDuringClickReplacesHoverPreview()
        {
            RatingControl rating = CreateCenteredRating(1);
            var originalCursor = RatingInput.CursorPosition();
            RunOnUIThread.Execute(() => rating.ValueChanged += (sender, args) =>
            {
                if (sender.Value == 3)
                {
                    sender.Value = 1;
                }
            });

            try
            {
                if (!HoverStar(rating, 3))
                {
                    return;
                }
                VerifyShownStars(rating, 3, "PointerOverSet", "Hovering star 3 previews 3");

                RatingInput.LeftDown();
                RatingInput.LeftUp();
                RunOnUIThread.Execute(() => Verify.AreEqual(1.0, rating.Value, "The ValueChanged handler rejects the click"));
                VerifyShownStars(rating, 1, "Set", "The app's value shows under the resting pointer");
            }
            finally
            {
                RatingInput.MoveTo(originalCursor);
            }
        }

        [TestMethod]
        public void VerifyArrowKeysReplaceHoverPreview()
        {
            RatingControl rating = CreateCenteredRating(1);
            var originalCursor = RatingInput.CursorPosition();

            try
            {
                if (!HoverStar(rating, 3) || !FocusForKeys(rating))
                {
                    return;
                }
                VerifyShownStars(rating, 3, "PointerOverSet", "Hovering star 3 previews 3");

                RatingInput.PressKey(RatingInput.VkRight);
                RunOnUIThread.Execute(() => Verify.AreEqual(2.0, rating.Value, "Right raises the rating to 2"));
                VerifyShownStars(rating, 2, "Set", "Right under a resting pointer");

                RatingInput.PressKey(RatingInput.VkRight);
                RatingInput.PressKey(RatingInput.VkRight);
                RunOnUIThread.Execute(() => Verify.AreEqual(4.0, rating.Value, "Two more Right presses raise the rating to 4"));
                VerifyShownStars(rating, 4, "Set", "Right past the hovered star");

                RatingInput.PressKey(RatingInput.VkLeft);
                RatingInput.PressKey(RatingInput.VkLeft);
                RunOnUIThread.Execute(() => Verify.AreEqual(2.0, rating.Value, "Two Left presses lower the rating to 2"));
                VerifyShownStars(rating, 2, "Set", "Left under a resting pointer");

                RatingInput.MoveTo(StarPoint(rating, 4));
                VerifyShownStars(rating, 4, "PointerOverSet", "Moving to star 4 previews 4 again");

                RatingInput.PressKey(RatingInput.VkEnd);
                RunOnUIThread.Execute(() => Verify.AreEqual(5.0, rating.Value, "End sets the maximum"));
                VerifyShownStars(rating, 5, "Set", "End under a resting pointer");

                RatingInput.MoveTo(StarPoint(rating, 2));
                VerifyShownStars(rating, 2, "PointerOverSet", "Moving to star 2 previews 2");

                RatingInput.PressKey(RatingInput.VkRight);
                RunOnUIThread.Execute(() => Verify.AreEqual(5.0, rating.Value, "Right at the maximum keeps it"));
                VerifyShownStars(rating, 5, "Set", "Right at the maximum under a resting pointer");
            }
            finally
            {
                RatingInput.MoveTo(originalCursor);
            }
        }

        private RatingControl CreateCenteredRating(double value)
        {
            RatingControl rating = null;
            RunOnUIThread.Execute(() =>
            {
                rating = new RatingControl
                {
                    Value = value,
                    HorizontalAlignment = HorizontalAlignment.Center,
                    VerticalAlignment = VerticalAlignment.Center,
                };
                var host = new Grid();
                host.Children.Add(rating);
                Content = host;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();
            return rating;
        }

        // The middle of a star (1-based) as a screen pixel, optionally offset vertically.
        private static PointInt32 StarPoint(RatingControl rating, int star, double offsetY = 0)
        {
            PointInt32 point = default;
            RunOnUIThread.Execute(() =>
            {
                var panel = (FrameworkElement)VisualTreeUtils.FindVisualChildByName(rating, "RatingBackgroundStackPanel");
                var local = new Point((star - 0.5) / rating.MaxRating * rating.Width, (panel.ActualHeight / 2) + offsetY);
                point = rating.XamlRoot.CoordinateConverter.ConvertLocalToScreen(panel.TransformToVisual(null).TransformPoint(local));
            });
            return point;
        }

        // Moves the pointer onto the star. Some CI agents never deliver synthetic input to the test window; there
        // the test reports Skipped instead of failing on input that did not arrive.
        private static bool HoverStar(RatingControl rating, int star)
        {
            int moves = 0;
            var handler = new PointerEventHandler((s, e) => moves++);
            RunOnUIThread.Execute(() => rating.AddHandler(UIElement.PointerMovedEvent, handler, true));

            var point = StarPoint(rating, star);
            bool foreground = RatingInput.EnsureForeground(point);
            if (foreground)
            {
                RatingInput.MoveTo(StarPoint(rating, star, -40));
                RatingInput.MoveTo(point);
            }

            int seen = 0;
            RunOnUIThread.Execute(() =>
            {
                rating.RemoveHandler(UIElement.PointerMovedEvent, handler);
                seen = moves;
            });
            if (seen == 0)
            {
                Log.Result(TestResult.Skipped, "Synthetic input does not reach the test window on this machine.");
                return false;
            }
            return true;
        }

        private static bool FocusForKeys(RatingControl rating)
        {
            int keys = 0;
            var handler = new KeyEventHandler((s, e) => keys++);
            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(rating.Focus(FocusState.Keyboard), "The rating takes focus");
                rating.AddHandler(UIElement.KeyDownEvent, handler, true);
            });
            IdleSynchronizer.Wait();

            // Window activation can land late; wait until a key press reaches the rating.
            int seen = 0;
            for (int attempt = 0; attempt < 10 && seen == 0; attempt++)
            {
                RatingInput.PressKey(RatingInput.VkControl);
                RunOnUIThread.Execute(() => seen = keys);
                if (seen == 0)
                {
                    Thread.Sleep(200);
                }
            }
            RunOnUIThread.Execute(() => rating.RemoveHandler(UIElement.KeyDownEvent, handler));
            if (seen == 0)
            {
                Log.Result(TestResult.Skipped, "Key presses do not reach the test window on this machine.");
                return false;
            }
            return true;
        }

        // Verifies the number of filled stars and, unless null, the visual state.
        private static void VerifyShownStars(RatingControl rating, int stars, string state, string what)
        {
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                var panel = (Panel)VisualTreeUtils.FindVisualChildByName(rating, "RatingForegroundStackPanel");
                int filled = panel.Children.Count(item => ((RectangleGeometry)item.Clip).Rect.Width > 0);
                Verify.AreEqual(stars, filled, what + ": filled stars");

                if (state != null)
                {
                    var root = (FrameworkElement)VisualTreeHelper.GetChild(rating, 0);
                    var group = VisualStateManager.GetVisualStateGroups(root).Single(g => g.Name == "CommonStates");
                    Verify.AreEqual(state, group.CurrentState?.Name, what + ": visual state");
                }
            });
        }

        // Real input through SendInput: the hover preview only exists for a real pointer.
        private static class RatingInput
        {
            internal const ushort VkControl = 0x11;
            internal const ushort VkEnd = 0x23;
            internal const ushort VkLeft = 0x25;
            internal const ushort VkRight = 0x27;

            private const uint InputMouse = 0;
            private const uint InputKeyboard = 1;
            private const uint KeyEventExtendedKey = 0x1;
            private const uint KeyEventKeyUp = 0x2;
            private const uint MouseEventMove = 0x1;
            private const uint MouseEventLeftDown = 0x2;
            private const uint MouseEventLeftUp = 0x4;
            private const uint MouseEventVirtualDesk = 0x4000;
            private const uint MouseEventAbsolute = 0x8000;

            [StructLayout(LayoutKind.Sequential)]
            private struct KeyboardInput
            {
                public ushort Vk;
                public ushort Scan;
                public uint Flags;
                public uint Time;
                public IntPtr ExtraInfo;
            }

            [StructLayout(LayoutKind.Sequential)]
            private struct MouseInput
            {
                public int Dx;
                public int Dy;
                public uint MouseData;
                public uint Flags;
                public uint Time;
                public IntPtr ExtraInfo;
            }

            [StructLayout(LayoutKind.Explicit)]
            private struct InputUnion
            {
                [FieldOffset(0)] public MouseInput Mouse;
                [FieldOffset(0)] public KeyboardInput Keyboard;
            }

            [StructLayout(LayoutKind.Sequential)]
            private struct NativeInput
            {
                public uint Type;
                public InputUnion Data;
            }

            [DllImport("user32.dll", SetLastError = true)]
            private static extern uint SendInput(uint count, NativeInput[] inputs, int size);

            [DllImport("user32.dll")]
            private static extern int GetSystemMetrics(int index);

            [DllImport("user32.dll")]
            private static extern bool GetCursorPos(out PointInt32 point);

            [DllImport("user32.dll")]
            private static extern uint GetQueueStatus(uint flags);

            [DllImport("user32.dll")]
            private static extern IntPtr WindowFromPoint(PointInt32 point);

            [DllImport("user32.dll")]
            private static extern IntPtr GetAncestor(IntPtr window, uint flags);

            [DllImport("user32.dll")]
            private static extern IntPtr GetForegroundWindow();

            [DllImport("user32.dll")]
            private static extern bool SetForegroundWindow(IntPtr window);

            [DllImport("user32.dll")]
            private static extern uint GetWindowThreadProcessId(IntPtr window, out uint processId);

            internal static PointInt32 CursorPosition()
            {
                GetCursorPos(out var point);
                return point;
            }

            internal static bool EnsureForeground(PointInt32 point)
            {
                IntPtr window = GetAncestor(WindowFromPoint(point), 2 /* GA_ROOT */);
                GetWindowThreadProcessId(window, out uint processId);
                if (window == IntPtr.Zero || processId != (uint)global::System.Environment.ProcessId)
                {
                    return false;
                }
                if (GetForegroundWindow() != window)
                {
                    // A synthesized key press lets this process take the foreground.
                    PressKey(0x12 /* VK_MENU */);
                    SetForegroundWindow(window);
                    IdleSynchronizer.Wait();
                }
                return GetForegroundWindow() == window;
            }

            internal static void MoveTo(PointInt32 point)
            {
                int left = GetSystemMetrics(76 /* SM_XVIRTUALSCREEN */);
                int top = GetSystemMetrics(77 /* SM_YVIRTUALSCREEN */);
                int width = Math.Max(2, GetSystemMetrics(78 /* SM_CXVIRTUALSCREEN */));
                int height = Math.Max(2, GetSystemMetrics(79 /* SM_CYVIRTUALSCREEN */));
                Send(Mouse(MouseEventMove | MouseEventAbsolute | MouseEventVirtualDesk,
                    (int)((point.X - left) * 65535L / (width - 1)),
                    (int)((point.Y - top) * 65535L / (height - 1))));
            }

            internal static void LeftDown() => Send(Mouse(MouseEventLeftDown));

            internal static void LeftUp() => Send(Mouse(MouseEventLeftUp));

            internal static void PressKey(ushort vk)
            {
                uint extended = vk == VkEnd || vk == VkLeft || vk == VkRight ? KeyEventExtendedKey : 0;
                Send(Key(vk, extended), Key(vk, extended | KeyEventKeyUp));
            }

            private static NativeInput Key(ushort vk, uint flags) => new NativeInput
            {
                Type = InputKeyboard,
                Data = new InputUnion { Keyboard = new KeyboardInput { Vk = vk, Flags = flags } },
            };

            private static NativeInput Mouse(uint flags, int dx = 0, int dy = 0) => new NativeInput
            {
                Type = InputMouse,
                Data = new InputUnion { Mouse = new MouseInput { Dx = dx, Dy = dy, Flags = flags } },
            };

            // IdleSynchronizer alone can report idle while injected input is still queued, so this also waits
            // for the UI thread's input queue to drain. Blocked injection does not assert here, so that the tests
            // can report Skipped and restore the cursor.
            private static void Send(params NativeInput[] inputs)
            {
                if (SendInput((uint)inputs.Length, inputs, Marshal.SizeOf<NativeInput>()) != inputs.Length)
                {
                    Log.Warning("SendInput did not inject all of the input.");
                }
                Thread.Sleep(50);
                var timeout = global::System.Diagnostics.Stopwatch.StartNew();
                bool queued = true;
                while (queued && timeout.Elapsed < TimeSpan.FromSeconds(5))
                {
                    // QS_KEY | QS_MOUSEMOVE | QS_MOUSEBUTTON | QS_RAWINPUT | QS_TOUCH | QS_POINTER.
                    RunOnUIThread.Execute(() => queued = (GetQueueStatus(0x1C07) >> 16) != 0);
                }
                IdleSynchronizer.Wait();
            }
        }

        [TestMethod]
        [TestProperty("IsolationLevel", "Method")] // This test alters the application resources, so it's isolated from other tests.
        public void VerifySizeIsChangeableFromResource()
        {
            ManualResetEvent loadedEvent = new(false);
            ManualResetEvent unloadedEvent = new(false);
            double originalWidth = 0;
            double previousWidth = 0;

            RunOnUIThread.Execute(() =>
            {
                var ratingControl = new RatingControl();

                ratingControl.Loaded += (sender, e) =>
                {
                    originalWidth = ratingControl.ActualWidth;
                    previousWidth = originalWidth;
                    loadedEvent.Set();
                };

                ratingControl.Unloaded += (sender, e) => unloadedEvent.Set();

                Content = ratingControl;
            });

            loadedEvent.WaitOne();
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Content = null;
            });

            unloadedEvent.WaitOne();
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Application.Current.Resources["RatingControlFontSizeForRendering"] = 20.0;

                var ratingControl = new RatingControl();

                ratingControl.Loaded += (sender, e) =>
                {
                    Verify.IsLessThan(ratingControl.ActualWidth, previousWidth);
                    previousWidth = ratingControl.ActualWidth;
                    loadedEvent.Set();
                };

                ratingControl.Unloaded += (sender, e) => unloadedEvent.Set();

                Content = ratingControl;
            });

            loadedEvent.WaitOne();
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Content = null;
            });

            unloadedEvent.WaitOne();
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Application.Current.Resources["RatingControlItemSpacing"] = 20.0;

                var ratingControl = new RatingControl();

                ratingControl.Loaded += (sender, e) =>
                {
                    Verify.IsGreaterThan(ratingControl.ActualWidth, previousWidth);
                    previousWidth = ratingControl.ActualWidth;
                    loadedEvent.Set();
                };

                ratingControl.Unloaded += (sender, e) => unloadedEvent.Set();

                Content = ratingControl;
            });

            loadedEvent.WaitOne();
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Content = null;
            });

            unloadedEvent.WaitOne();
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Application.Current.Resources["RatingControlFontSizeForRendering"] = 48.0;
                Application.Current.Resources.Remove("RatingControlItemSpacing");

                var ratingControl = new RatingControl();

                ratingControl.Loaded += (sender, e) =>
                {
                    Verify.IsGreaterThan(ratingControl.ActualWidth, originalWidth);
                    Verify.IsGreaterThan(ratingControl.ActualWidth, previousWidth);
                    previousWidth = ratingControl.ActualWidth;
                    loadedEvent.Set();
                };

                ratingControl.Unloaded += (sender, e) => unloadedEvent.Set();

                Content = ratingControl;
            });

            loadedEvent.WaitOne();
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Content = null;
            });

            unloadedEvent.WaitOne();
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Application.Current.Resources["RatingControlItemSpacing"] = 2.0;

                var ratingControl = new RatingControl();

                ratingControl.Loaded += (sender, e) =>
                {
                    Verify.IsLessThan(ratingControl.ActualWidth, previousWidth);
                    loadedEvent.Set();
                };

                ratingControl.Unloaded += (sender, e) => unloadedEvent.Set();

                Content = ratingControl;
            });

            loadedEvent.WaitOne();
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Content = null;
            });

            unloadedEvent.WaitOne();
            IdleSynchronizer.Wait();
        }
    }
}
