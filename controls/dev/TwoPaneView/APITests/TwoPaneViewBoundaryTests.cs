// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections.Generic;
using System.Globalization;
using System.Runtime.ExceptionServices;
using System.Threading.Tasks;
using Microsoft.UI.Private.Controls;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using MUXControlsTestApp.Utilities;
using Windows.Foundation;
using Windows.Graphics;
using WEX.Logging.Interop;
using WEX.TestExecution;
using WEX.TestExecution.Markup;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    [TestClass]
    public class TwoPaneViewBoundaryTests : ApiTestBase
    {
        [TestMethod]
        public void NegativeThresholdsClampImmediatelyAndRecomputeLoadedMode()
        {
            var view = new LoadedView(this, 192, 128, 240, 200);
            RunWithCleanup(() =>
            {
                Verify.AreEqual(TwoPaneViewMode.SinglePane, view.Read().Mode);

                var limits = view.SetMinimum(false, -31);
                Verify.AreEqual(0.0, limits.Height, "Tall threshold must be clamped on return from its setter.");
                Verify.AreEqual(240.0, limits.Width, "Clamping height must not rewrite the wide threshold.");
                Verify.AreEqual(TwoPaneViewMode.Tall, view.Read().Mode, "The tall setter alone must recompute mode.");

                limits = view.SetMinimum(true, -7);
                Verify.AreEqual(0.0, limits.Width, "Wide threshold must be clamped on return from its setter.");
                Verify.AreEqual(0.0, limits.Height, "Clamping width must preserve the clamped tall threshold.");
                Verify.AreEqual(TwoPaneViewMode.Wide, view.Read().Mode);

                limits = view.SetMinimum(true, 240);
                Verify.AreEqual(240.0, limits.Width);
                Verify.AreEqual(0.0, limits.Height);
                Verify.AreEqual(TwoPaneViewMode.Tall, view.Read().Mode, "The clamped tall threshold must be effective.");

                limits = view.SetMinimum(false, 200);
                Verify.AreEqual(240.0, limits.Width);
                Verify.AreEqual(200.0, limits.Height);
                var result = view.Read();
                Verify.AreEqual(TwoPaneViewMode.SinglePane, result.Mode);
                CollectionAssertModes(result, TwoPaneViewMode.Tall, TwoPaneViewMode.Wide, TwoPaneViewMode.Tall, TwoPaneViewMode.SinglePane);
                Verify.IsTrue(result.EventSenderMatches, "Each ModeChanged sender must identify this control.");
            }, view.Dispose);
        }

        [TestMethod]
        public void ExactSizeThresholdsDoNotSplitAndWideTakesPrecedence()
        {
            var view = new LoadedView(this, 191, 127, 192, 128);
            RunWithCleanup(() =>
            {
                Verify.AreEqual(TwoPaneViewMode.SinglePane, view.Read().Mode);
                view.Resize(192, 128);
                var equal = view.Read();
                Verify.AreEqual(192.0, equal.Width);
                Verify.AreEqual(128.0, equal.Height);
                Verify.AreEqual(TwoPaneViewMode.SinglePane, equal.Mode, "Equality does not meet either threshold.");
                Verify.AreEqual(0, equal.Events.Length);

                view.Resize(192, 129);
                Verify.AreEqual(TwoPaneViewMode.Tall, view.Read().Mode, "Only height clears its threshold.");
                view.Resize(193, 129);
                Verify.AreEqual(TwoPaneViewMode.Wide, view.Read().Mode, "Wide takes precedence when both thresholds are exceeded.");

                view.Edit(DisableWide);
                Verify.AreEqual(TwoPaneViewMode.Tall, view.Read().Mode, "Disabling wide must not suppress the eligible tall split.");
                view.Resize(193, 128);
                var result = view.Read();
                Verify.AreEqual(128.0, result.Height);
                Verify.AreEqual(TwoPaneViewMode.SinglePane, result.Mode, "Tall does not split at equality while wide is disabled.");
                CollectionAssertModes(result, TwoPaneViewMode.Tall, TwoPaneViewMode.Wide, TwoPaneViewMode.Tall, TwoPaneViewMode.SinglePane);
                Verify.IsTrue(result.EventSenderMatches);
            }, view.Dispose);
        }

        [TestMethod]
        public void PaneReorderingAndLengthChangesRearrangeWithoutRaisingModeChanged()
        {
            var view = new LoadedView(this, 192, 128, 160, 96);
            RunWithCleanup(() =>
            {
                var original = view.Read();
                Verify.AreEqual(TwoPaneViewMode.Wide, original.Mode);
                Verify.AreEqual(new Rect(0, 0, 64, 128), original.Pane1);
                Verify.AreEqual(new Rect(64, 0, 128, 128), original.Pane2);

                view.Edit(ReverseWide);
                var reversed = view.Read();
                Verify.AreEqual(TwoPaneViewMode.Wide, reversed.Mode);
                Verify.AreEqual(new Rect(128, 0, 64, 128), reversed.Pane1);
                Verify.AreEqual(new Rect(0, 0, 128, 128), reversed.Pane2);
                Verify.AreEqual(0, reversed.Events.Length, "Reordering within Wide does not change Mode.");

                view.Edit(SetLongerPane1);
                var wide = view.Read();
                Verify.AreEqual(TwoPaneViewMode.Wide, wide.Mode);
                Verify.AreEqual(new Rect(112, 0, 80, 128), wide.Pane1);
                Verify.AreEqual(new Rect(0, 0, 112, 128), wide.Pane2);
                Verify.AreEqual(0, wide.Events.Length, "Changing lengths within Wide does not change Mode.");

                view.Edit(DisableWide);
                var tall = view.Read();
                Verify.AreEqual(TwoPaneViewMode.Tall, tall.Mode);
                Verify.AreEqual(new Rect(0, 0, 192, 80), tall.Pane1);
                Verify.AreEqual(new Rect(0, 80, 192, 48), tall.Pane2);

                view.Edit(ReverseTall);
                var reversedTall = view.Read();
                Verify.AreEqual(TwoPaneViewMode.Tall, reversedTall.Mode);
                Verify.AreEqual(new Rect(0, 48, 192, 80), reversedTall.Pane1);
                Verify.AreEqual(new Rect(0, 0, 192, 48), reversedTall.Pane2);
                Verify.AreEqual(1, reversedTall.Events.Length);

                view.Edit(ShortenPane1);
                var shorter = view.Read();
                Verify.AreEqual(TwoPaneViewMode.Tall, shorter.Mode);
                Verify.AreEqual(new Rect(0, 80, 192, 48), shorter.Pane1);
                Verify.AreEqual(new Rect(0, 0, 192, 80), shorter.Pane2);
                Verify.AreEqual(1, shorter.Events.Length, "Editing Pane1Length must not change the mode.");

                view.Edit(SetPane2PixelLength);
                var fixedLengths = view.Read();
                Verify.AreEqual(TwoPaneViewMode.Tall, fixedLengths.Mode);
                Verify.AreEqual(new Rect(0, 64, 192, 48), fixedLengths.Pane1);
                Verify.AreEqual(new Rect(0, 0, 192, 64), fixedLengths.Pane2);
                Verify.AreEqual(1, fixedLengths.Events.Length, "Editing Pane2Length must not change the mode.");
                CollectionAssertModes(fixedLengths, TwoPaneViewMode.Tall);
                Verify.IsTrue(fixedLengths.EventSenderMatches);
            }, view.Dispose);
        }

        [TestMethod]
        public void RootResizeReevaluatesSinglePaneConfigurationAcrossRegions()
        {
            const double viewSize = 336;
            Window window = null;
            TwoPaneView view = null;
            (bool Enabled, TwoPaneViewMode Mode)? priorSimulation = null;

            RunWithCleanup(RunScenario, CloseWindow);

            void RunScenario()
            {
                ExecuteOnUIThread(() =>
                {
                    priorSimulation = (DisplayRegionHelperTestApi.SimulateDisplayRegions, DisplayRegionHelperTestApi.SimulateMode);
                    DisplayRegionHelperTestApi.SimulateMode = TwoPaneViewMode.SinglePane;
                    DisplayRegionHelperTestApi.SimulateDisplayRegions = true;

                    // This size crosses either simulated hinge without resizing the control itself.
                    view = new TwoPaneView
                    {
                        Width = viewSize,
                        Height = viewSize,
                        UseLayoutRounding = false,
                        HorizontalAlignment = HorizontalAlignment.Left,
                        VerticalAlignment = VerticalAlignment.Top,
                        MinWideModeWidth = 200,
                        MinTallModeHeight = 200,
                        WideModeConfiguration = TwoPaneViewWideModeConfiguration.SinglePane,
                        Pane1 = new Border(),
                        Pane2 = new Border()
                    };
                    window = new Window();
                    window.Content = new Grid { Name = "SimulatedWindow", Children = { view } };
                    window.AppWindow.Resize(new SizeInt32(650, 600));
                    window.Activate();
                });
                IdleSynchronizer.Wait();
                VerifyMode(TwoPaneViewMode.Tall, "Within a single region, the eligible Tall split should win.");

                ResizeRoot(TwoPaneViewMode.Wide, 40);
                VerifyMode(TwoPaneViewMode.SinglePane, "Spanning wide regions must respect the disabled Wide split.");
                ResizeRoot(TwoPaneViewMode.SinglePane, -40);
                VerifyMode(TwoPaneViewMode.Tall, "Returning to one region must restore the Tall split.");

                ExecuteOnUIThread(() =>
                {
                    view.WideModeConfiguration = TwoPaneViewWideModeConfiguration.LeftRight;
                    view.TallModeConfiguration = TwoPaneViewTallModeConfiguration.SinglePane;
                });
                IdleSynchronizer.Wait();
                VerifyMode(TwoPaneViewMode.Wide, "The Wide split should be eligible before simulating tall regions.");

                ResizeRoot(TwoPaneViewMode.Tall, 40);
                VerifyMode(TwoPaneViewMode.SinglePane, "Spanning tall regions must respect the disabled Tall split.");
                ResizeRoot(TwoPaneViewMode.SinglePane, -40);
                VerifyMode(TwoPaneViewMode.Wide, "Returning to one region must restore the Wide split.");
            }
            void CloseWindow()
            {
                ExecuteOnUIThread(() =>
                {
                    try
                    {
                        window?.Close();
                    }
                    finally
                    {
                        if (priorSimulation is { } saved)
                        {
                            DisplayRegionHelperTestApi.SimulateMode = saved.Mode;
                            DisplayRegionHelperTestApi.SimulateDisplayRegions = saved.Enabled;
                        }
                        if (window != null)
                        {
                            MUXControlsTestApp.App.CurrentWindow.Activate();
                        }
                    }
                });
                IdleSynchronizer.Wait();
            }

            void VerifyMode(TwoPaneViewMode expected, string message)
            {
                (TwoPaneViewMode Mode, double Width, double Height) state = default;
                ExecuteOnUIThread(() => state = (view.Mode, view.ActualWidth, view.ActualHeight));
                Verify.AreEqual(viewSize, state.Width, "The control width must stay fixed during a host resize.");
                Verify.AreEqual(viewSize, state.Height, "The control height must stay fixed during a host resize.");
                Verify.AreEqual(expected, state.Mode, message);
            }

            void ResizeRoot(TwoPaneViewMode simulationMode, int delta)
            {
                var resized = new TaskCompletionSource<bool>(TaskCreationOptions.RunContinuationsAsynchronously);
                XamlRoot root = null;
                double rootWidth = 0;
                bool controlResized = false;
                SizeChangedEventHandler sizeChanged = (sender, args) => controlResized = true;
                TypedEventHandler<XamlRoot, XamlRootChangedEventArgs> rootChanged = (sender, args) =>
                {
                    try
                    {
                        if (sender.Size.Width != rootWidth)
                        {
                            resized.TrySetResult(true);
                        }
                    }
                    catch (Exception error)
                    {
                        resized.TrySetException(error);
                    }
                };
                RunWithCleanup(
                    () =>
                    {
                        ExecuteOnUIThread(() =>
                        {
                            root = view.XamlRoot;
                            rootWidth = root.Size.Width;
                            root.Changed += rootChanged;
                            view.SizeChanged += sizeChanged;

                            // The simulation setter only changes the display data; the resize must trigger recomputation.
                            DisplayRegionHelperTestApi.SimulateMode = simulationMode;
                            var size = window.AppWindow.Size;
                            window.AppWindow.Resize(new SizeInt32(size.Width + delta, size.Height));
                        });
                        Verify.IsTrue(resized.Task.Wait(DefaultWaitTimeInMS), "The host resize must change XamlRoot width.");
                        IdleSynchronizer.Wait();
                    },
                    () => ExecuteOnUIThread(() =>
                    {
                        if (root != null)
                        {
                            root.Changed -= rootChanged;
                            view.SizeChanged -= sizeChanged;
                        }
                    }));
                Verify.IsFalse(controlResized, "A control SizeChanged event would mask the XamlRoot recomputation.");
            }
        }

        [TestMethod]
        public void ContentSizedHeightSettlesOnOnePaneInsteadOfCycling()
        {
            VerifyContentSizedViewSettles(Orientation.Vertical, TwoPaneViewMode.Tall);
        }

        [TestMethod]
        public void ContentSizedWidthSettlesOnOnePaneInsteadOfCycling()
        {
            VerifyContentSizedViewSettles(Orientation.Horizontal, TwoPaneViewMode.Wide);
        }

        [TestMethod]
        public void ResizingAcrossTheThresholdInSuccessiveLayoutsKeepsSwitching()
        {
            ExecuteOnUIThread(() =>
            {
                var view = new TwoPaneView
                {
                    Width = 200,
                    Height = 200,
                    MinWideModeWidth = 300,
                    MinTallModeHeight = 300,
                    Pane1 = new Border(),
                    Pane2 = new Border()
                };
                Content = view;
                view.UpdateLayout();

                for (int i = 0; i < 3; i++)
                {
                    view.Width = 400;
                    view.UpdateLayout();
                    Verify.AreEqual(TwoPaneViewMode.Wide, view.Mode);

                    view.Width = 200;
                    view.UpdateLayout();
                    Verify.AreEqual(TwoPaneViewMode.SinglePane, view.Mode);
                }
            });
        }

        [TestMethod]
        public void ContentSizedViewWithPane2PrioritySettlesOnPane2()
        {
            VerifyContentSizedViewSettles(Orientation.Vertical, TwoPaneViewMode.Tall, TwoPaneViewPriority.Pane2);
        }

        [TestMethod]
        public void LayoutInAnotherWindowDuringModeChangedDoesNotReopenTheCycle()
        {
            Window window = null;
            Border other = null;
            int layoutUpdates = 0;
            int nestedLayoutUpdates = 0;

            RunWithCleanup(
                () =>
                {
                    ExecuteOnUIThread(() =>
                    {
                        other = new Border { Width = 10, Height = 10 };
                        other.LayoutUpdated += (sender, args) => layoutUpdates++;
                        window = new Window { Content = new Canvas { Children = { other } } };
                        window.Activate();
                    });
                    IdleSynchronizer.Wait();

                    VerifyContentSizedViewSettles(Orientation.Vertical, TwoPaneViewMode.Tall, modeChanged: view =>
                    {
                        int before = layoutUpdates;
                        other.Width++;
                        other.UpdateLayout();
                        nestedLayoutUpdates += layoutUpdates - before;
                    });
                    ExecuteOnUIThread(() => Verify.IsGreaterThan(nestedLayoutUpdates, 0, "The other window must raise LayoutUpdated during ModeChanged."));
                },
                () => ExecuteOnUIThread(() =>
                {
                    if (window != null)
                    {
                        window.Close();
                        MUXControlsTestApp.App.CurrentWindow.Activate();
                    }
                }));
        }

        [TestMethod]
        public void ResizingFromModeChangedWithinOneLayoutKeepsSwitching()
        {
            TwoPaneView view = null;
            ExecuteOnUIThread(() =>
            {
                view = new TwoPaneView
                {
                    Width = 200,
                    Height = 200,
                    MinWideModeWidth = 300,
                    MinTallModeHeight = 300,
                    Pane1 = new Border(),
                    Pane2 = new Border()
                };
                Content = view;
            });
            IdleSynchronizer.Wait();

            ExecuteOnUIThread(() =>
            {
                var widths = new Queue<double>(new double[] { 200, 400 });
                view.ModeChanged += (sender, args) =>
                {
                    if (widths.Count > 0)
                    {
                        view.Width = widths.Dequeue();
                    }
                };
                view.Width = 400;
                view.UpdateLayout();

                Verify.AreEqual(0, widths.Count);
                Verify.AreEqual(TwoPaneViewMode.Wide, view.Mode);
            });
            IdleSynchronizer.Wait();
            ExecuteOnUIThread(() => Verify.AreEqual(TwoPaneViewMode.Wide, view.Mode));
        }

        [TestMethod]
        public void HostResizingAcrossTheThresholdKeepsSwitching()
        {
            TwoPaneView view = null;
            Border host = null;
            ExecuteOnUIThread(() =>
            {
                view = new TwoPaneView
                {
                    MinWideModeWidth = 300,
                    MinTallModeHeight = 300,
                    Pane1 = new Border(),
                    Pane2 = new Border()
                };
                host = new Border { Width = 200, Height = 200, Child = view };
                Content = host;
            });
            IdleSynchronizer.Wait();

            for (int i = 0; i < 3; i++)
            {
                ResizeHost(400, TwoPaneViewMode.Wide);
                ResizeHost(200, TwoPaneViewMode.SinglePane);
            }

            // A resized host applies each switch right away, also several in one UI turn.
            ExecuteOnUIThread(() =>
            {
                foreach (var width in new[] { 400, 200, 400 })
                {
                    host.Width = width;
                    host.UpdateLayout();
                    Verify.AreEqual(width > 300 ? TwoPaneViewMode.Wide : TwoPaneViewMode.SinglePane, view.Mode);
                }
            });
            IdleSynchronizer.Wait();

            ResizeHost(200, TwoPaneViewMode.SinglePane);

            // Each width change uses one of the 8 count restarts, so the 11th switch is suppressed and
            // evaluated again once layout settles.
            ExecuteOnUIThread(() =>
            {
                for (int i = 0; i < 11; i++)
                {
                    host.Width = i % 2 == 0 ? 400 : 200;
                    host.UpdateLayout();
                    Verify.AreEqual(i % 2 == 0 && i < 10 ? TwoPaneViewMode.Wide : TwoPaneViewMode.SinglePane, view.Mode);
                }
            });
            IdleSynchronizer.Wait();
            ExecuteOnUIThread(() => Verify.AreEqual(TwoPaneViewMode.Wide, view.Mode));

            ResizeHost(200, TwoPaneViewMode.SinglePane);

            void ResizeHost(double width, TwoPaneViewMode expected)
            {
                ExecuteOnUIThread(() => host.Width = width);
                IdleSynchronizer.Wait();
                ExecuteOnUIThread(() => Verify.AreEqual(expected, view.Mode));
            }
        }

        [TestMethod]
        public void FixingTheHeightBeforeLoadedAppliesTheSplit()
        {
            bool loaded = false;
            VerifyContentSizedViewWithHandler(
                view => { },
                TwoPaneViewMode.Tall, 500,
                afterLayout: view =>
                {
                    Verify.IsFalse(loaded);
                    Verify.AreEqual(TwoPaneViewMode.SinglePane, view.Mode);
                    view.Height = 500;
                },
                beforeLayout: view => view.Loaded += (sender, args) => loaded = true);
        }

        [TestMethod]
        public void ConstrainingTheHostAfterTheClampAppliesTheSplit()
        {
            ExecuteOnUIThread(() =>
            {
                var view = new TwoPaneView
                {
                    Width = 200,
                    Pane1 = new Border { Height = 500 },
                    Pane2 = new Border { Height = 50 },
                    Pane1Length = new GridLength(60),
                    MinWideModeWidth = 300,
                    MinTallModeHeight = 300
                };
                var host = new Border { Child = view };
                Content = new StackPanel { Children = { host } };
                Content.UpdateLayout();
                Verify.AreEqual(TwoPaneViewMode.SinglePane, view.Mode);

                // The available height goes from infinite to finite.
                host.Height = 400;
                Content.UpdateLayout();
                Verify.AreEqual(TwoPaneViewMode.Tall, view.Mode);
            });
        }

        [TestMethod]
        public void ConstrainingTheHostToTheClampedHeightAppliesTheSplit()
        {
            TwoPaneView view = null;
            Border host = null;
            Border pane2 = null;
            ExecuteOnUIThread(() =>
            {
                pane2 = new Border { Height = 50 };
                view = new TwoPaneView
                {
                    Width = 200,
                    Pane1 = new Border { Height = 500 },
                    Pane2 = pane2,
                    Pane1Length = new GridLength(60),
                    MinWideModeWidth = 300,
                    MinTallModeHeight = 300
                };
                host = new Border { Child = view };
                Content = new StackPanel { Children = { host } };
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            // The view keeps its height, so no SizeChanged follows.
            ExecuteOnUIThread(() =>
            {
                Verify.AreEqual(TwoPaneViewMode.SinglePane, view.Mode);
                Verify.AreEqual(500, Math.Round(view.ActualHeight));
                host.Height = 500;
            });
            IdleSynchronizer.Wait();

            ExecuteOnUIThread(() =>
            {
                Verify.AreEqual(TwoPaneViewMode.Tall, view.Mode);
                Verify.AreEqual(500, Math.Round(view.ActualHeight));
                Verify.AreEqual(50, Math.Round(pane2.ActualHeight));
                Verify.IsGreaterThanOrEqual(Math.Round(pane2.TransformToVisual(view).TransformPoint(new Point()).Y), 60.0,
                    "Pane2 must be laid out in the row below Pane1.");
            });
        }

        [TestMethod]
        public void SizeChangedHandlerChangingMinTallModeHeightStillSettles()
        {
            int modeChanges = 0;
            VerifyContentSizedViewWithHandler(
                view => modeChanges++,
                TwoPaneViewMode.SinglePane, 500,
                beforeLayout: view => view.SizeChanged += (sender, args) =>
                    view.MinTallModeHeight = args.NewSize.Height > 300 ? 100 : 600);

            int settledModeChanges = 0;
            ExecuteOnUIThread(() => settledModeChanges = modeChanges);
            IdleSynchronizer.Wait();
            ExecuteOnUIThread(() => Verify.AreEqual(settledModeChanges, modeChanges, "The mode must not keep switching on later frames."));
        }

        [TestMethod]
        public void ReplacingTheHiddenPaneAfterTheClampAppliesTheSplit()
        {
            VerifyContentSizedViewWithHandler(
                view => { },
                TwoPaneViewMode.Tall, 460,
                view => view.Pane2 = new Border { Height = 400 });
        }

        [TestMethod]
        public void FixingTheHeightAboveTheMaximumAppliesTheSplit()
        {
            VerifyContentSizedViewWithHandler(
                view => { },
                TwoPaneViewMode.Tall, 500,
                view => view.Height = 600,
                view => view.MaxHeight = 500);
        }

        [TestMethod]
        public void SizeChangedHandlerChangingPane1LengthStillSettles()
        {
            VerifyContentSizedViewWithHandler(
                view => { },
                TwoPaneViewMode.SinglePane, 500,
                beforeLayout: view => view.SizeChanged += (sender, args) =>
                    view.Pane1Length = new GridLength(args.NewSize.Height > 300 ? 60 : 61));
        }

        [TestMethod]
        public void Pane1LengthSetAfterTheClampAppliesTheSplit()
        {
            int modeChanges = 0;
            VerifyContentSizedViewWithHandler(view =>
            {
                if (++modeChanges == 4)
                {
                    view.Pane1Length = new GridLength(400);
                }
            }, TwoPaneViewMode.Tall, 450);
        }

        [TestMethod]
        public void Pane1LengthChangedOnEveryModeChangeStillSettles()
        {
            int modeChanges = 0;
            VerifyContentSizedViewWithHandler(
                view =>
                {
                    modeChanges++;
                    view.Pane1Length = new GridLength(view.Pane1Length.Value == 60 ? 61 : 60);
                },
                TwoPaneViewMode.SinglePane, 500);

            int settledModeChanges = 0;
            ExecuteOnUIThread(() => settledModeChanges = modeChanges);
            IdleSynchronizer.Wait();
            IdleSynchronizer.Wait();
            ExecuteOnUIThread(() => Verify.AreEqual(settledModeChanges, modeChanges, "The mode must not keep switching on later frames."));
        }

        private void VerifyContentSizedViewWithHandler(
            Action<TwoPaneView> modeChanged,
            TwoPaneViewMode expectedMode,
            double expectedHeight,
            Action<TwoPaneView> afterLayout = null,
            Action<TwoPaneView> beforeLayout = null)
        {
            TwoPaneView view = null;
            ExecuteOnUIThread(() =>
            {
                view = new TwoPaneView
                {
                    Width = 200,
                    Pane1 = new Border { Height = 500 },
                    Pane2 = new Border { Height = 50 },
                    Pane1Length = new GridLength(60),
                    MinWideModeWidth = 300,
                    MinTallModeHeight = 300
                };
                view.ModeChanged += (sender, args) => modeChanged(sender);
                beforeLayout?.Invoke(view);
                Content = new StackPanel { Children = { view } };
                Content.UpdateLayout();
                afterLayout?.Invoke(view);
            });
            IdleSynchronizer.Wait();

            ExecuteOnUIThread(() =>
            {
                Verify.AreEqual(expectedMode, view.Mode);
                Verify.AreEqual(expectedHeight, Math.Round(view.ActualHeight));
            });
        }

        // Along the StackPanel's orientation the view takes the size of its panes. Alone, the priority pane passes
        // the threshold of 300, but split with its length at 60 the view is only 110 long, so no mode fits.
        private void VerifyContentSizedViewSettles(
            Orientation orientation,
            TwoPaneViewMode splitMode,
            TwoPaneViewPriority priority = TwoPaneViewPriority.Pane1,
            Action<TwoPaneView> modeChanged = null)
        {
            bool isVertical = orientation == Orientation.Vertical;
            bool isPane1Priority = priority == TwoPaneViewPriority.Pane1;
            TwoPaneView view = null;
            Border priorityPane = null;
            var events = new List<TwoPaneViewMode>();

            ExecuteOnUIThread(() =>
            {
                priorityPane = new Border();
                var otherPane = new Border();
                SetLength(priorityPane, 500);
                SetLength(otherPane, 50);

                view = new TwoPaneView
                {
                    Pane1 = isPane1Priority ? priorityPane : otherPane,
                    Pane2 = isPane1Priority ? otherPane : priorityPane,
                    PanePriority = priority,
                    MinWideModeWidth = 300,
                    MinTallModeHeight = 300
                };
                SetSplitLength(60);
                if (isVertical)
                {
                    view.Width = 200;
                }
                else
                {
                    view.Height = 200;
                }
                view.ModeChanged += (sender, args) =>
                {
                    events.Add(sender.Mode);
                    modeChanged?.Invoke(sender);
                };

                Content = new StackPanel { Orientation = orientation, Children = { view } };
                Content.UpdateLayout();

                Verify.AreEqual(4, events.Count, "The view must stop switching after the mode switch cap and settle on SinglePane.");
                Verify.AreEqual(splitMode, events[0]);
                Verify.AreEqual(TwoPaneViewMode.SinglePane, events[1]);
                Verify.AreEqual(splitMode, events[2]);
                Verify.AreEqual(TwoPaneViewMode.SinglePane, events[3]);
            });
            VerifySettled(TwoPaneViewMode.SinglePane, 500);

            // Fixing the view at its current length keeps its size, and the split is now stable.
            ExecuteOnUIThread(() => SetLength(view, 500));
            VerifySettled(splitMode, 500);

            ExecuteOnUIThread(() => SetLength(view, double.NaN));
            VerifySettled(TwoPaneViewMode.SinglePane, 500);

            ExecuteOnUIThread(() => SetLength(priorityPane, 600));
            VerifySettled(TwoPaneViewMode.SinglePane, 600);

            // A split that is long enough on its own must still apply.
            ExecuteOnUIThread(() => SetSplitLength(400));
            VerifySettled(splitMode, 450);

            ExecuteOnUIThread(() => SetSplitLength(60));
            VerifySettled(TwoPaneViewMode.SinglePane, 600);

            void SetLength(FrameworkElement element, double length)
            {
                if (isVertical)
                {
                    element.Height = length;
                }
                else
                {
                    element.Width = length;
                }
            }

            void SetSplitLength(double length)
            {
                if (isPane1Priority)
                {
                    view.Pane1Length = new GridLength(length);
                }
                else
                {
                    view.Pane2Length = new GridLength(length);
                }
            }

            void VerifySettled(TwoPaneViewMode mode, double length)
            {
                IdleSynchronizer.Wait();
                ExecuteOnUIThread(() =>
                {
                    Verify.AreEqual(mode, view.Mode);
                    Verify.AreEqual(length, Math.Round(isVertical ? view.ActualHeight : view.ActualWidth));
                });
            }
        }

        private static void RunWithCleanup(Action action, Action cleanup)
        {
            bool completed = false;
            try
            {
                action();
                completed = true;
            }
            finally
            {
                try
                {
                    cleanup();
                }
                catch (Exception error) when (!completed)
                {
                    Log.Warning("TwoPaneView cleanup also failed: " + error);
                }
            }
        }

        private static void ExecuteOnUIThread(Action action)
        {
            ExceptionDispatchInfo failure = null;
            RunOnUIThread.Execute(() =>
            {
                try
                {
                    action();
                }
                catch (Exception error)
                {
                    failure = ExceptionDispatchInfo.Capture(error);
                }
            });
            failure?.Throw();
        }

        private static void ReverseWide(TwoPaneView view) => view.WideModeConfiguration = TwoPaneViewWideModeConfiguration.RightLeft;
        private static void SetLongerPane1(TwoPaneView view) => view.Pane1Length = new GridLength(80);
        private static void DisableWide(TwoPaneView view) => view.WideModeConfiguration = TwoPaneViewWideModeConfiguration.SinglePane;

        private static void ReverseTall(TwoPaneView view) => view.TallModeConfiguration = TwoPaneViewTallModeConfiguration.BottomTop;
        private static void ShortenPane1(TwoPaneView view) => view.Pane1Length = new GridLength(48);
        private static void SetPane2PixelLength(TwoPaneView view) => view.Pane2Length = new GridLength(64);

        private static void CollectionAssertModes(Snapshot snapshot, params TwoPaneViewMode[] expected)
        {
            Verify.AreEqual(expected.Length, snapshot.Events.Length, "Only actual public mode transitions raise ModeChanged.");
            for (int i = 0; i < expected.Length; i++)
            {
                Verify.AreEqual(expected[i], snapshot.Events[i],
                    "Unexpected ModeChanged transition #" + (i + 1).ToString(CultureInfo.InvariantCulture) + ".");
            }
        }

        private sealed class Snapshot
        {
            public TwoPaneViewMode Mode;
            public double Width;
            public double Height;
            public Rect Pane1;
            public Rect Pane2;
            public TwoPaneViewMode[] Events;
            public bool EventSenderMatches;
        }

        private sealed class Limits
        {
            public double Width;
            public double Height;
        }

        private sealed class LoadedView : IDisposable
        {
            private readonly ApiTestBase _test;
            private readonly List<TwoPaneViewMode> _events = new List<TwoPaneViewMode>();
            private TwoPaneView _view;
            private Border _pane1;
            private Border _pane2;
            private bool _eventSenderMatches = true;

            public LoadedView(ApiTestBase test, double width, double height, double minWide, double minTall)
            {
                _test = test;
                try
                {
                    RunOnUIThread.Execute(() =>
                    {
                        _pane1 = new Border { UseLayoutRounding = false };
                        _pane2 = new Border { UseLayoutRounding = false };
                        _view = new TwoPaneView
                        {
                            UseLayoutRounding = false,
                            Width = width,
                            Height = height,
                            MinWideModeWidth = minWide,
                            MinTallModeHeight = minTall,
                            Pane1 = _pane1,
                            Pane2 = _pane2,
                            Pane1Length = new GridLength(64),
                            Pane2Length = new GridLength(1, GridUnitType.Star)
                        };
                        _test.Content = _view;
                    });
                    IdleSynchronizer.Wait();
                    RunOnUIThread.Execute(() => _view.ModeChanged += OnModeChanged);
                }
                catch
                {
                    // Best-effort cleanup must not replace the original setup failure.
                    try
                    {
                        Detach();
                    }
                    catch (Exception cleanupError)
                    {
                        Log.Warning("Could not detach the TwoPaneView fixture: " + cleanupError);
                    }
                    throw;
                }
            }

            public void Edit(Action<TwoPaneView> action)
            {
                RunOnUIThread.Execute(() => action(_view));
                IdleSynchronizer.Wait();
            }

            public void Resize(double width, double height)
            {
                Edit(view =>
                {
                    view.Width = width;
                    view.Height = height;
                });
            }

            public Limits SetMinimum(bool wide, double value)
            {
                var limits = new Limits();
                RunOnUIThread.Execute(() =>
                {
                    if (wide)
                    {
                        _view.MinWideModeWidth = value;
                    }
                    else
                    {
                        _view.MinTallModeHeight = value;
                    }

                    // Capture in the same dispatch as the setter, before waiting for layout.
                    limits.Width = _view.MinWideModeWidth;
                    limits.Height = _view.MinTallModeHeight;
                });
                IdleSynchronizer.Wait();
                return limits;
            }

            public Snapshot Read()
            {
                var result = new Snapshot();
                RunOnUIThread.Execute(() =>
                {
                    result.Mode = _view.Mode;
                    result.Width = _view.ActualWidth;
                    result.Height = _view.ActualHeight;
                    if (result.Mode != TwoPaneViewMode.SinglePane)
                    {
                        result.Pane1 = BoundsOf(_pane1);
                        result.Pane2 = BoundsOf(_pane2);
                    }
                    result.Events = _events.ToArray();
                    result.EventSenderMatches = _eventSenderMatches;
                });
                return result;
            }

            private Rect BoundsOf(FrameworkElement pane)
            {
                return pane.TransformToVisual(_view)
                    .TransformBounds(new Rect(0, 0, pane.ActualWidth, pane.ActualHeight));
            }

            private void OnModeChanged(TwoPaneView sender, object args)
            {
                _eventSenderMatches &= ReferenceEquals(_view, sender);
                _events.Add(_view.Mode);
            }

            public void Dispose()
            {
                Detach();
                IdleSynchronizer.Wait();
            }

            private void Detach()
            {
                ExecuteOnUIThread(() =>
                {
                    if (_view == null)
                    {
                        return;
                    }

                    try
                    {
                        _view.ModeChanged -= OnModeChanged;
                    }
                    finally
                    {
                        if (ReferenceEquals(_test.Content, _view))
                        {
                            _test.Content = null;
                        }
                    }
                });
            }
        }
    }
}
