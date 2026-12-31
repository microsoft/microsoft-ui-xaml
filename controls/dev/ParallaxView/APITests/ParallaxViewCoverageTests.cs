// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using MUXControlsTestApp.Utilities;

using System;
using System.Globalization;
using System.Numerics;
using System.Text;
using System.Threading;

using Windows.Foundation;
using Microsoft.UI.Composition;
using Microsoft.UI.Text;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Hosting;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Shapes;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    // Parallax amounts used below follow the documented ParallaxView contract. With X the source offset (scroll offset
    // in zoomed pixels), S = HorizontalShift/VerticalShift, R = MaxHorizontalShiftRatio/MaxVerticalShiftRatio and the
    // effective source range [start, end]:
    //   clamped, S > 0:   X <= start: 0;  start < X < end: -Min(R, S / (end - start)) * (X - start);  X >= end: -Min(R * (end - start), S)
    //   clamped, S < 0:   X <= start: -Min(R * (end - start), -S);  start < X < end: Min(R, S / (start - end)) * (X - end);  X >= end: 0
    //   unclamped:        start == end: 0;  S > 0: -Min(R, S / (end - start)) * (X - start);  S < 0: Min(R, S / (start - end)) * (X - end)
    // Relative offsets with the target outside the source: start = SourceStartOffset * zoom - U,
    // end = Max(0, (content + SourceEndOffset) * zoom - viewport) + U, where U (the under/overpan allowance) is 10% of the
    // viewport for a ScrollViewer whose ZoomMode is Disabled and 100% of the viewport otherwise (and for a ScrollPresenter).
    [TestClass]
    public class ParallaxViewCoverageTests : ApiTestBase
    {
        private const int c_MaxWaitDuration = 5000;
        private const uint c_spyTicks = 10;
        private const double c_translationTolerance = 0.01;
        // Tolerates layout rounding at non-100% display scales; every expected value differs from its alternatives by >= 10px.
        private const double c_layoutTolerance = 0.5;
        private const string c_translationX = "Translation.X";
        private const string c_translationY = "Translation.Y";

        [TestMethod]
        [Description("Verifies the arrange rectangle ParallaxView gives its child for every alignment, with and without positive/negative shifts, including the stretch ratio applied to the other dimension.")]
        public void VerifyChildArrangeForAlignmentsAndShifts()
        {
            // Child = Border hosting a fixed 150x60 Rectangle (or 0x60 for the zero-width case); ParallaxView = 200x100.
            var cases = new[]
            {
                new ArrangeCase("Center/Center, no shift", 0, 0, HorizontalAlignment.Center, VerticalAlignment.Center, 150, new Rect(25, 20, 150, 60), new Size(150, 60)),
                new ArrangeCase("Right/Bottom, no shift", 0, 0, HorizontalAlignment.Right, VerticalAlignment.Bottom, 150, new Rect(50, 40, 150, 60), new Size(150, 60)),
                new ArrangeCase("Stretch/Stretch smaller child, no shift, fills the ParallaxView", 0, 0, HorizontalAlignment.Stretch, VerticalAlignment.Stretch, 150, new Rect(0, 0, 200, 100), new Size(200, 100)),
                new ArrangeCase("Stretch/Stretch, HorizontalShift=100 stretches the height by the width ratio", 100, 0, HorizontalAlignment.Stretch, VerticalAlignment.Stretch, 150, new Rect(0, 0, 300, 120), new Size(300, 120)),
                new ArrangeCase("Center/Center, HorizontalShift=100", 100, 0, HorizontalAlignment.Center, VerticalAlignment.Center, 150, new Rect(-50, 20, 300, 60), new Size(150, 60)),
                new ArrangeCase("Right/Top, HorizontalShift=-100", -100, 0, HorizontalAlignment.Right, VerticalAlignment.Top, 150, new Rect(-100, 0, 300, 60), new Size(150, 60)),
                new ArrangeCase("Right/Bottom, VerticalShift=50", 0, 50, HorizontalAlignment.Right, VerticalAlignment.Bottom, 150, new Rect(50, -50, 150, 150), new Size(150, 60)),
                new ArrangeCase("Stretch/Center, VerticalShift=-50 stretches the width by the height ratio", 0, -50, HorizontalAlignment.Stretch, VerticalAlignment.Center, 150, new Rect(0, -25, 375, 150), new Size(375, 60)),
                new ArrangeCase("Stretch/Stretch zero-width child, HorizontalShift=100 fills the height", 100, 0, HorizontalAlignment.Stretch, VerticalAlignment.Stretch, 0, new Rect(0, 0, 300, 100), new Size(300, 100)),
            };

            try
            {
                foreach (var arrangeCase in cases)
                {
                    Log.Comment("Case: " + arrangeCase.Name);

                    Rect slot = Rect.Empty;
                    Size actualSize = Size.Empty;
                    Rect clipRect = Rect.Empty;
                    Size parallaxViewSize = Size.Empty;
                    bool hasClip = false;

                    RunOnUIThread.Execute(() =>
                    {
                        // Layout rounding is turned off so that the expected sizes hold at any display scale: at 125% the
                        // rounded 150-DIP desired width is 150.4 DIPs, which the 2.5 stretch ratio would turn into 376 DIPs.
                        var child = new Border
                        {
                            HorizontalAlignment = arrangeCase.HorizontalAlignment,
                            VerticalAlignment = arrangeCase.VerticalAlignment,
                            UseLayoutRounding = false,
                            Child = new Rectangle { Width = arrangeCase.InnerWidth, Height = 60, UseLayoutRounding = false },
                        };
                        var parallaxView = new ParallaxView
                        {
                            Width = 200,
                            Height = 100,
                            HorizontalAlignment = HorizontalAlignment.Left,
                            VerticalAlignment = VerticalAlignment.Top,
                            UseLayoutRounding = false,
                            HorizontalShift = arrangeCase.HorizontalShift,
                            VerticalShift = arrangeCase.VerticalShift,
                            Child = child,
                        };

                        Content = parallaxView;
                        parallaxView.UpdateLayout();

                        slot = LayoutInformation.GetLayoutSlot(child);
                        actualSize = new Size(child.ActualWidth, child.ActualHeight);
                        parallaxViewSize = new Size(parallaxView.ActualWidth, parallaxView.ActualHeight);
                        if (parallaxView.Clip is RectangleGeometry clip)
                        {
                            hasClip = true;
                            clipRect = clip.Rect;
                        }
                    });

                    VerifyRect(arrangeCase.ExpectedSlot, slot, arrangeCase.Name + ": child layout slot");
                    VerifyClose(arrangeCase.ExpectedActualSize.Width, actualSize.Width, c_layoutTolerance, arrangeCase.Name + ": child ActualWidth");
                    VerifyClose(arrangeCase.ExpectedActualSize.Height, actualSize.Height, c_layoutTolerance, arrangeCase.Name + ": child ActualHeight");
                    VerifyClose(200, parallaxViewSize.Width, c_layoutTolerance, arrangeCase.Name + ": ParallaxView ActualWidth is not affected by the shift");
                    VerifyClose(100, parallaxViewSize.Height, c_layoutTolerance, arrangeCase.Name + ": ParallaxView ActualHeight is not affected by the shift");
                    Verify.IsTrue(hasClip, arrangeCase.Name + ": ParallaxView sets a RectangleGeometry clip");
                    if (hasClip)
                    {
                        VerifyRect(new Rect(0, 0, 200, 100), clipRect, arrangeCase.Name + ": ParallaxView clip matches its own arrange size");
                    }
                }
            }
            finally
            {
                RunOnUIThread.Execute(() => Content = null);
            }
        }

        [TestMethod]
        [Description("A Stretch child narrower than a vertically parallaxing ParallaxView fills its width, and keeps filling it without moving sideways when HorizontalShift goes back to 0.")]
        public void VerifyStretchChildFillsWidthWithoutHorizontalShift()
        {
            ParallaxView parallaxView = null;
            Border child = null;

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    child = CreateStretchChild(100, 250);
                    parallaxView = CreateParallaxView(600, 200, 0, 50, child);
                });

                VerifyArrange(parallaxView, child, new Rect(0, 0, 600, 250), "HorizontalShift=0");

                // HorizontalShift also scales the stretched height by the width ratio 720 / 100.
                RunOnUIThread.Execute(() => parallaxView.HorizontalShift = 120);
                VerifyArrange(parallaxView, child, new Rect(0, 0, 720, 1800), "HorizontalShift=120");

                RunOnUIThread.Execute(() => parallaxView.HorizontalShift = 0);
                VerifyArrange(parallaxView, child, new Rect(0, 0, 600, 250), "HorizontalShift back to 0");

                // Changing Child alignment at runtime without resizing ParallaxView must re-arrange the child.
                RunOnUIThread.Execute(() => child.HorizontalAlignment = HorizontalAlignment.Left);
                VerifyArrange(parallaxView, child, new Rect(0, 0, 100, 250), "Runtime HorizontalAlignment=Left");

                RunOnUIThread.Execute(() => child.HorizontalAlignment = HorizontalAlignment.Stretch);
                VerifyArrange(parallaxView, child, new Rect(0, 0, 600, 250), "Runtime HorizontalAlignment back to Stretch");
            }
            finally
            {
                RunOnUIThread.Execute(() => Content = null);
            }
        }

        [TestMethod]
        [Description("A Stretch child shorter than a horizontally parallaxing ParallaxView fills its height.")]
        public void VerifyStretchChildFillsHeightWithoutVerticalShift()
        {
            ParallaxView parallaxView = null;
            Border child = null;

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    child = CreateStretchChild(250, 100);
                    parallaxView = CreateParallaxView(200, 600, 50, 0, child);
                });

                VerifyArrange(parallaxView, child, new Rect(0, 0, 250, 600), "VerticalShift=0");

                // Changing Child alignment at runtime without resizing ParallaxView must re-arrange the child.
                RunOnUIThread.Execute(() => child.VerticalAlignment = VerticalAlignment.Top);
                VerifyArrange(parallaxView, child, new Rect(0, 0, 250, 100), "Runtime VerticalAlignment=Top");

                RunOnUIThread.Execute(() => child.VerticalAlignment = VerticalAlignment.Stretch);
                VerifyArrange(parallaxView, child, new Rect(0, 0, 250, 600), "Runtime VerticalAlignment back to Stretch");
            }
            finally
            {
                RunOnUIThread.Execute(() => Content = null);
            }
        }

        [TestMethod]
        [Description("A child that is not stretched keeps its size, and a stretched child respects Width/Height and MaxWidth/MaxHeight limits.")]
        public void VerifyAlignedOrSizeConstrainedChildIsNotStretched()
        {
            var cases = new (string Name, Action<Border> Setup, Rect ExpectedBounds)[]
            {
                ("Left/Top", child => { child.HorizontalAlignment = HorizontalAlignment.Left; child.VerticalAlignment = VerticalAlignment.Top; }, new Rect(0, 0, 100, 60)),
                ("Center/Center", child => { child.HorizontalAlignment = HorizontalAlignment.Center; child.VerticalAlignment = VerticalAlignment.Center; }, new Rect(250, 70, 100, 60)),
                ("Stretch with Width and Height", child => { child.Width = 150; child.Height = 80; }, new Rect(225, 60, 150, 80)),
                ("Stretch with MaxWidth and MaxHeight", child => { child.MaxWidth = 120; child.MaxHeight = 70; }, new Rect(240, 65, 120, 70)),
            };

            try
            {
                foreach (var testCase in cases)
                {
                    ParallaxView parallaxView = null;
                    Border child = null;

                    RunOnUIThread.Execute(() =>
                    {
                        child = CreateStretchChild(100, 60);
                        testCase.Setup(child);
                        parallaxView = CreateParallaxView(600, 200, 0, 0, child);
                    });

                    Rect bounds = Rect.Empty;
                    RunOnUIThread.Execute(() =>
                    {
                        Content = parallaxView;
                        parallaxView.UpdateLayout();
                        bounds = child.TransformToVisual(parallaxView).TransformBounds(new Rect(0, 0, child.ActualWidth, child.ActualHeight));
                    });
                    VerifyRect(testCase.ExpectedBounds, bounds, testCase.Name + ": child bounds");
                }
            }
            finally
            {
                RunOnUIThread.Execute(() => Content = null);
            }
        }

        [TestMethod]
        [Description("Replaces the child while HorizontalShift is non-zero and then resets VerticalShift to 0: the new child parallaxes and the horizontal parallax survives the vertical reset.")]
        public void VerifyChildReplacementAndVerticalShiftResetKeepHorizontalParallax()
        {
            ParallaxView parallaxView = null;
            ScrollViewer scrollViewer = null;
            Rectangle firstChild = null;
            Rectangle secondChild = null;

            try
            {
                StackPanel root = null;
                RunOnUIThread.Execute(() =>
                {
                    scrollViewer = CreateScrollViewer(new Rectangle { Width = 600, Height = 600 });
                    firstChild = new Rectangle();
                    parallaxView = new ParallaxView
                    {
                        Width = 200,
                        Height = 100,
                        Child = firstChild,
                        HorizontalSourceOffsetKind = ParallaxSourceOffsetKind.Absolute,
                        HorizontalSourceEndOffset = 100,
                        VerticalSourceOffsetKind = ParallaxSourceOffsetKind.Absolute,
                        VerticalSourceEndOffset = 100,
                        HorizontalShift = 100,
                        VerticalShift = 50,
                    };
                    root = CreateRoot(parallaxView, scrollViewer);
                });
                if (!SetContentAndWaitForLoaded(root)) return;

                RunOnUIThread.Execute(() => parallaxView.Source = scrollViewer);
                if (!ScrollViewerChangeView(scrollViewer, 50, 50, null)) return;

                // Absolute range [0, 100] in both directions; X = Y = 50: -Min(1, 100/100) * 50 and -Min(1, 50/100) * 50.
                VerifyTranslation(firstChild, -50, -25, "Initial child at offsets (50, 50)");

                Rect secondChildSlot = Rect.Empty;
                RunOnUIThread.Execute(() =>
                {
                    secondChild = new Rectangle();
                    parallaxView.Child = secondChild;
                    parallaxView.UpdateLayout();
                    secondChildSlot = LayoutInformation.GetLayoutSlot(secondChild);
                    Verify.AreEqual(secondChild, parallaxView.Child);
                });
                VerifyRect(new Rect(0, 0, 300, 150), secondChildSlot, "Replacement child is arranged with the 100/50 shifts");
                VerifyTranslation(secondChild, -50, -25, "Replacement child parallaxes in both directions");

                RunOnUIThread.Execute(() => parallaxView.VerticalShift = 0);
                VerifyTranslation(secondChild, -50, 0, "After VerticalShift=0 the vertical parallax stops while the horizontal one continues");

                RunOnUIThread.Execute(() => parallaxView.VerticalShift = 50);
                VerifyTranslation(secondChild, -50, -25, "After VerticalShift=50 the vertical parallax restarts");
            }
            finally
            {
                RunOnUIThread.Execute(() => Content = null);
            }
        }

        [TestMethod]
        [Description("Verifies negative HorizontalShift/VerticalShift values below, inside and beyond an Absolute source range, clamped and unclamped, with MaxHorizontalShiftRatio/MaxVerticalShiftRatio 1 and 0.5.")]
        public void VerifyNegativeShiftsClampedAndUnclamped()
        {
            // Horizontal: Absolute [40, 100], shift -100. Vertical: Absolute [10, 30], shift -50.
            // Columns: clamped ratio 1, unclamped ratio 1, clamped ratio 0.5, unclamped ratio 0.5.
            var positions = new[]
            {
                new { X = 25.0, Y = 5.0, ExpectedX = new[] { -60.0, -75.0, -30.0, -37.5 }, ExpectedY = new[] { -20.0, -25.0, -10.0, -12.5 } },
                new { X = 70.0, Y = 20.0, ExpectedX = new[] { -30.0, -30.0, -15.0, -15.0 }, ExpectedY = new[] { -10.0, -10.0, -5.0, -5.0 } },
                new { X = 150.0, Y = 150.0, ExpectedX = new[] { 0.0, 50.0, 0.0, 25.0 }, ExpectedY = new[] { 0.0, 120.0, 0.0, 60.0 } },
            };
            var configurations = new[]
            {
                new { Clamped = true, Ratio = 1.0 },
                new { Clamped = false, Ratio = 1.0 },
                new { Clamped = true, Ratio = 0.5 },
                new { Clamped = false, Ratio = 0.5 },
            };

            ParallaxView parallaxView = null;
            ScrollViewer scrollViewer = null;
            Rectangle child = null;

            try
            {
                StackPanel root = null;
                RunOnUIThread.Execute(() =>
                {
                    scrollViewer = CreateScrollViewer(new Rectangle { Width = 600, Height = 600 });
                    child = new Rectangle();
                    parallaxView = new ParallaxView
                    {
                        Width = 200,
                        Height = 100,
                        Child = child,
                        HorizontalSourceOffsetKind = ParallaxSourceOffsetKind.Absolute,
                        HorizontalSourceStartOffset = 40,
                        HorizontalSourceEndOffset = 100,
                        HorizontalShift = -100,
                        VerticalSourceOffsetKind = ParallaxSourceOffsetKind.Absolute,
                        VerticalSourceStartOffset = 10,
                        VerticalSourceEndOffset = 30,
                        VerticalShift = -50,
                    };
                    root = CreateRoot(parallaxView, scrollViewer);
                });
                if (!SetContentAndWaitForLoaded(root)) return;

                Rect childSlot = Rect.Empty;
                RunOnUIThread.Execute(() =>
                {
                    parallaxView.Source = scrollViewer;
                    childSlot = LayoutInformation.GetLayoutSlot(child);
                });
                VerifyRect(new Rect(0, 0, 300, 150), childSlot, "Child arrange size uses the absolute value of negative shifts");

                foreach (var position in positions)
                {
                    if (!ScrollViewerChangeView(scrollViewer, position.X, position.Y, null)) return;

                    for (int i = 0; i < configurations.Length; i++)
                    {
                        var configuration = configurations[i];
                        RunOnUIThread.Execute(() =>
                        {
                            parallaxView.IsHorizontalShiftClamped = configuration.Clamped;
                            parallaxView.IsVerticalShiftClamped = configuration.Clamped;
                            parallaxView.MaxHorizontalShiftRatio = configuration.Ratio;
                            parallaxView.MaxVerticalShiftRatio = configuration.Ratio;
                        });

                        VerifyTranslation(
                            child,
                            position.ExpectedX[i],
                            position.ExpectedY[i],
                            string.Format(CultureInfo.InvariantCulture, "Offsets ({0}, {1}), clamped={2}, max ratio={3}", position.X, position.Y, configuration.Clamped, configuration.Ratio));
                    }
                }
            }
            finally
            {
                RunOnUIThread.Execute(() => Content = null);
            }
        }

        [TestMethod]
        [Description("Equal Absolute source start and end offsets produce no parallax before or beyond that offset, clamped or unclamped, for a positive and a negative shift, while a sibling ParallaxView with a non-empty range parallaxes with the same source.")]
        public void VerifyEqualAbsoluteSourceStartAndEndOffsetsProduceNoParallax()
        {
            // Horizontal: Absolute [50, 50], shift 100. Vertical: Absolute [50, 50], shift -50.
            // The unclamped control ParallaxView uses the same shifts with the Absolute range [50, 150].
            var offsets = new[] { 25.0, 100.0 };

            ParallaxView parallaxView = null;
            ParallaxView controlParallaxView = null;
            ScrollViewer scrollViewer = null;
            Rectangle child = null;
            Rectangle controlChild = null;

            try
            {
                StackPanel root = null;
                RunOnUIThread.Execute(() =>
                {
                    scrollViewer = CreateScrollViewer(new Rectangle { Width = 600, Height = 600 });
                    child = new Rectangle();
                    parallaxView = new ParallaxView
                    {
                        Width = 200,
                        Height = 100,
                        Child = child,
                        HorizontalSourceOffsetKind = ParallaxSourceOffsetKind.Absolute,
                        HorizontalSourceStartOffset = 50,
                        HorizontalSourceEndOffset = 50,
                        HorizontalShift = 100,
                        VerticalSourceOffsetKind = ParallaxSourceOffsetKind.Absolute,
                        VerticalSourceStartOffset = 50,
                        VerticalSourceEndOffset = 50,
                        VerticalShift = -50,
                    };
                    controlChild = new Rectangle();
                    controlParallaxView = new ParallaxView
                    {
                        Width = 200,
                        Height = 100,
                        Child = controlChild,
                        IsHorizontalShiftClamped = false,
                        IsVerticalShiftClamped = false,
                        HorizontalSourceOffsetKind = ParallaxSourceOffsetKind.Absolute,
                        HorizontalSourceStartOffset = 50,
                        HorizontalSourceEndOffset = 150,
                        HorizontalShift = 100,
                        VerticalSourceOffsetKind = ParallaxSourceOffsetKind.Absolute,
                        VerticalSourceStartOffset = 50,
                        VerticalSourceEndOffset = 150,
                        VerticalShift = -50,
                    };
                    root = CreateRoot(parallaxView, controlParallaxView, scrollViewer);
                });
                if (!SetContentAndWaitForLoaded(root)) return;

                RunOnUIThread.Execute(() =>
                {
                    parallaxView.Source = scrollViewer;
                    controlParallaxView.Source = scrollViewer;
                });

                foreach (double offset in offsets)
                {
                    if (!ScrollViewerChangeView(scrollViewer, offset, offset, null)) return;

                    // At 25: 25 and Min(1, -50/(50 - 150)) * (25 - 150) = -62.5. At 100: -50 and -25.
                    VerifyTranslation(
                        controlChild,
                        ExpectedParallax(offset, 50, 150, 100, 1.0, false /*isClamped*/),
                        ExpectedParallax(offset, 50, 150, -50, 1.0, false /*isClamped*/),
                        string.Format(CultureInfo.InvariantCulture, "Control range [50, 150], source offsets ({0}, {0})", offset));

                    foreach (bool isClamped in new[] { true, false })
                    {
                        RunOnUIThread.Execute(() =>
                        {
                            parallaxView.IsHorizontalShiftClamped = isClamped;
                            parallaxView.IsVerticalShiftClamped = isClamped;
                        });

                        VerifyTranslation(
                            child,
                            ExpectedParallax(offset, 50, 50, 100, 1.0, isClamped),
                            ExpectedParallax(offset, 50, 50, -50, 1.0, isClamped),
                            string.Format(CultureInfo.InvariantCulture, "Equal start and end offsets, source offsets ({0}, {0}), clamped={1}", offset, isClamped));
                    }
                }
            }
            finally
            {
                RunOnUIThread.Execute(() => Content = null);
            }
        }

        [TestMethod]
        [Description("Absolute source end offsets for content that is not larger than the viewport (content == viewport with end 0, content < viewport with a negative end) only grow with the source zoom factor.")]
        public void VerifyAbsoluteEndOffsetWithNonScrollableContentUnderZoom()
        {
            ParallaxView parallaxView = null;
            ScrollViewer scrollViewer = null;
            Rectangle child = null;

            try
            {
                StackPanel root = null;
                RunOnUIThread.Execute(() =>
                {
                    // Content width == viewport width (200) and content height (80) < viewport height (100).
                    scrollViewer = CreateScrollViewer(new Rectangle { Width = 200, Height = 80 });
                    scrollViewer.ZoomMode = ZoomMode.Enabled;
                    child = new Rectangle();
                    parallaxView = new ParallaxView
                    {
                        Width = 200,
                        Height = 100,
                        Child = child,
                        HorizontalSourceOffsetKind = ParallaxSourceOffsetKind.Absolute,
                        HorizontalSourceStartOffset = 0,
                        HorizontalSourceEndOffset = 0,
                        HorizontalShift = 100,
                        VerticalSourceOffsetKind = ParallaxSourceOffsetKind.Absolute,
                        VerticalSourceStartOffset = 0,
                        VerticalSourceEndOffset = -20,
                        VerticalShift = 50,
                    };
                    root = CreateRoot(parallaxView, scrollViewer);
                });
                if (!SetContentAndWaitForLoaded(root)) return;

                RunOnUIThread.Execute(() => parallaxView.Source = scrollViewer);

                // At zoom 1 neither dimension can scroll, the effective end offsets are 0 and nothing parallaxes.
                VerifyTranslation(child, 0, 0, "Non-scrollable content at zoom factor 1");

                if (!ScrollViewerChangeView(scrollViewer, 300, 70, 4.0f)) return;

                double horizontalOffset = 0;
                double verticalOffset = 0;
                float zoomFactor = 0;
                RunOnUIThread.Execute(() =>
                {
                    horizontalOffset = scrollViewer.HorizontalOffset;
                    verticalOffset = scrollViewer.VerticalOffset;
                    zoomFactor = scrollViewer.ZoomFactor;
                });
                VerifyClose(4.0, zoomFactor, 0.001, "ScrollViewer zoom factor");
                VerifyClose(300, horizontalOffset, 0.5, "ScrollViewer horizontal offset");
                VerifyClose(70, verticalOffset, 0.5, "ScrollViewer vertical offset");

                // Horizontal: end = Max(0, (200 + 0) * 4 - 200) = 600 -> -Min(1, 100/600) * X.
                // Vertical: end = Max(0, (80 - 20) * 4 - 100) = 140 -> -Min(1, 50/140) * Y (-25 at Y = 70).
                double expectedX = -Math.Min(1.0, 100.0 / 600.0) * horizontalOffset;
                double expectedY = -Math.Min(1.0, 50.0 / 140.0) * verticalOffset;
                VerifyTranslation(child, expectedX, expectedY, "Zoom factor 4 at offsets (300, 70)");
            }
            finally
            {
                RunOnUIThread.Execute(() => Content = null);
            }
        }

        [TestMethod]
        [Description("Switches the Source from a ScrollPresenter to a container holding a nested ScrollPresenter and then to null, and replaces the first ScrollPresenter's content; the parallax always follows the current source only.")]
        public void VerifyScrollPresenterSourceSwitchingAndNestedDiscovery()
        {
            ParallaxView parallaxView = null;
            ScrollPresenter firstScrollPresenter = null;
            ScrollPresenter nestedScrollPresenter = null;
            Grid container = null;
            Rectangle child = null;

            try
            {
                StackPanel root = null;
                RunOnUIThread.Execute(() =>
                {
                    child = new Rectangle();
                    parallaxView = new ParallaxView { Width = 200, Height = 100, Child = child, HorizontalShift = 100, VerticalShift = 50 };
                    firstScrollPresenter = CreateScrollPresenter(1200, 600);
                    nestedScrollPresenter = CreateScrollPresenter(600, 300);

                    // The first child subtree has no scroller, the second one hosts the ScrollPresenter one level down, as the
                    // first of two children (the second one is a non-scrolling sibling), and the third one has no scroller either.
                    container = new Grid();
                    container.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });
                    container.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });
                    container.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });
                    container.Children.Add(new Border { Child = new Rectangle { Width = 10, Height = 10 } });
                    var nestedHost = new Grid();
                    nestedHost.Children.Add(nestedScrollPresenter);
                    nestedHost.Children.Add(new Rectangle { Width = 10, Height = 10 });
                    Grid.SetColumn(nestedHost, 1);
                    container.Children.Add(nestedHost);
                    var trailingSibling = new Border { Child = new Rectangle { Width = 10, Height = 10 } };
                    Grid.SetColumn(trailingSibling, 2);
                    container.Children.Add(trailingSibling);

                    root = CreateRoot(parallaxView, firstScrollPresenter);
                    root.Children.Add(container);
                });
                if (!SetContentAndWaitForLoaded(root)) return;

                RunOnUIThread.Execute(() => parallaxView.Source = firstScrollPresenter);

                // ScrollPresenter, U = viewport: horizontal [-200, 1000 + 200], vertical [-100, 500 + 100].
                VerifyTranslation(child, -100.0 / 1400.0 * 200.0, -50.0 / 700.0 * 100.0, "ScrollPresenter source with 1200x600 content");

                RunOnUIThread.Execute(() => firstScrollPresenter.Content = new Rectangle { Width = 2400, Height = 1200 });
                IdleSynchronizer.Wait();

                double extentWidth = 0;
                double extentHeight = 0;
                RunOnUIThread.Execute(() =>
                {
                    extentWidth = firstScrollPresenter.ExtentWidth;
                    extentHeight = firstScrollPresenter.ExtentHeight;
                });
                VerifyClose(2400, extentWidth, c_layoutTolerance, "ScrollPresenter extent width after replacing its content");
                VerifyClose(1200, extentHeight, c_layoutTolerance, "ScrollPresenter extent height after replacing its content");

                // Horizontal [-200, 2200 + 200], vertical [-100, 1100 + 100].
                VerifyTranslation(child, -100.0 / 2600.0 * 200.0, -50.0 / 1300.0 * 100.0, "ScrollPresenter source after replacing its content with 2400x1200");

                RunOnUIThread.Execute(() => parallaxView.Source = container);
                VerifyTranslation(child, -100.0 / 800.0 * 200.0, -50.0 / 400.0 * 100.0, "Container source resolved to its nested ScrollPresenter (600x300 content)");

                if (!ScrollPresenterScrollTo(nestedScrollPresenter, 100, 50)) return;
                VerifyTranslation(child, -100.0 / 800.0 * 300.0, -50.0 / 400.0 * 150.0, "Nested ScrollPresenter scrolled to (100, 50)");

                if (!ScrollPresenterScrollTo(firstScrollPresenter, 300, 100)) return;
                RunOnUIThread.Execute(() => firstScrollPresenter.Content = new Rectangle { Width = 300, Height = 150 });
                IdleSynchronizer.Wait();
                VerifyTranslation(child, -100.0 / 800.0 * 300.0, -50.0 / 400.0 * 150.0, "Scrolling and changing the previous ScrollPresenter has no effect");

                RunOnUIThread.Execute(() =>
                {
                    parallaxView.Source = null;
                    Verify.IsNull(parallaxView.Source);
                });
                VerifyTranslation(child, 0, 0, "No parallax without a source");

                if (!ScrollPresenterScrollTo(nestedScrollPresenter, 200, 100)) return;
                VerifyTranslation(child, 0, 0, "The previously nested ScrollPresenter no longer drives the parallax");
            }
            finally
            {
                RunOnUIThread.Execute(() => Content = null);
            }
        }

        [TestMethod]
        [Description("After the Source switches from a ScrollPresenter to a ScrollViewer, replacing the previous ScrollPresenter's content has no effect and the parallax keeps following size changes of the ScrollViewer's content.")]
        public void VerifyScrollViewerSourceIgnoresPreviousScrollPresenterContentChange()
        {
            ParallaxView parallaxView = null;
            ScrollPresenter scrollPresenter = null;
            ScrollViewer scrollViewer = null;
            Rectangle scrollViewerContent = null;
            Rectangle child = null;

            try
            {
                StackPanel root = null;
                RunOnUIThread.Execute(() =>
                {
                    child = new Rectangle();
                    parallaxView = new ParallaxView { Width = 200, Height = 100, Child = child, HorizontalShift = 100, VerticalShift = 50 };
                    scrollPresenter = CreateScrollPresenter(1200, 600);
                    scrollViewerContent = new Rectangle { Width = 1200, Height = 600 };
                    scrollViewer = CreateScrollViewer(scrollViewerContent);
                    root = CreateRoot(parallaxView, scrollPresenter, scrollViewer);
                });
                if (!SetContentAndWaitForLoaded(root)) return;

                RunOnUIThread.Execute(() => parallaxView.Source = scrollPresenter);

                // ScrollPresenter, U = viewport: horizontal [-200, 1000 + 200], vertical [-100, 500 + 100].
                VerifyTranslation(child, -100.0 / 1400.0 * 200.0, -50.0 / 700.0 * 100.0, "ScrollPresenter source");

                RunOnUIThread.Execute(() => parallaxView.Source = scrollViewer);

                // ScrollViewer with ZoomMode Disabled, U = 10% of the viewport: horizontal [-20, 1000 + 20], vertical [-10, 500 + 10].
                VerifyTranslation(child, -100.0 / 1040.0 * 20.0, -50.0 / 520.0 * 10.0, "ScrollViewer source after the ScrollPresenter source");

                RunOnUIThread.Execute(() => scrollPresenter.Content = new Rectangle { Width = 300, Height = 150 });
                IdleSynchronizer.Wait();
                VerifyTranslation(child, -100.0 / 1040.0 * 20.0, -50.0 / 520.0 * 10.0, "Replacing the previous ScrollPresenter's content has no effect");

                RunOnUIThread.Execute(() =>
                {
                    scrollViewerContent.Width = 2400;
                    scrollViewerContent.Height = 1200;
                });
                IdleSynchronizer.Wait();

                double extentWidth = 0;
                double extentHeight = 0;
                RunOnUIThread.Execute(() =>
                {
                    extentWidth = scrollViewer.ExtentWidth;
                    extentHeight = scrollViewer.ExtentHeight;
                });
                VerifyClose(2400, extentWidth, c_layoutTolerance, "ScrollViewer extent width after resizing its content");
                VerifyClose(1200, extentHeight, c_layoutTolerance, "ScrollViewer extent height after resizing its content");

                // Horizontal [-20, 2200 + 20], vertical [-10, 1100 + 10].
                VerifyTranslation(child, -100.0 / 2240.0 * 20.0, -50.0 / 1120.0 * 10.0, "ScrollViewer content resized to 2400x1200");

                if (!ScrollViewerChangeView(scrollViewer, 100, 50, null)) return;
                VerifyTranslation(child, -100.0 / 2240.0 * 120.0, -50.0 / 1120.0 * 60.0, "Resized ScrollViewer content scrolled to (100, 50)");
            }
            finally
            {
                RunOnUIThread.Execute(() => Content = null);
            }
        }

        [TestMethod]
        [Description("Verifies the at-rest parallax ignores the alignment of a ScrollViewer content smaller than the viewport (Left/Top, Right/Bottom, Center/Center), then follows a replaced, larger ScrollViewer content.")]
        public void VerifyScrollViewerContentAlignmentAndContentReplacement()
        {
            ParallaxView parallaxView = null;
            ScrollViewer scrollViewer = null;
            Rectangle smallContent = null;
            Rectangle child = null;

            try
            {
                StackPanel root = null;
                RunOnUIThread.Execute(() =>
                {
                    smallContent = new Rectangle
                    {
                        Width = 100,
                        Height = 50,
                        HorizontalAlignment = HorizontalAlignment.Left,
                        VerticalAlignment = VerticalAlignment.Top,
                    };
                    scrollViewer = CreateScrollViewer(smallContent);
                    child = new Rectangle();
                    parallaxView = new ParallaxView { Width = 200, Height = 100, Child = child, HorizontalShift = 100, VerticalShift = 50 };
                    root = CreateRoot(parallaxView, scrollViewer);
                });
                if (!SetContentAndWaitForLoaded(root)) return;

                RunOnUIThread.Execute(() => parallaxView.Source = scrollViewer);

                // Content smaller than the viewport: horizontal [-20, 0 + 20] -> -Min(1, 100/40) * 20,
                // vertical [-10, 0 + 10] -> -Min(1, 50/20) * 10.
                VerifyTranslation(child, -20, -10, "Left/Top content smaller than the viewport");

                RunOnUIThread.Execute(() => smallContent.HorizontalAlignment = HorizontalAlignment.Right);
                VerifyTranslation(child, -20, -10, "Right-aligned content");

                RunOnUIThread.Execute(() => smallContent.VerticalAlignment = VerticalAlignment.Bottom);
                VerifyTranslation(child, -20, -10, "Right/Bottom-aligned content");

                RunOnUIThread.Execute(() =>
                {
                    smallContent.HorizontalAlignment = HorizontalAlignment.Center;
                    smallContent.VerticalAlignment = VerticalAlignment.Center;
                });
                VerifyTranslation(child, -20, -10, "Center/Center-aligned content");

                RunOnUIThread.Execute(() => scrollViewer.Content = new Rectangle { Width = 1200, Height = 600 });
                IdleSynchronizer.Wait();

                double extentWidth = 0;
                double extentHeight = 0;
                RunOnUIThread.Execute(() =>
                {
                    extentWidth = scrollViewer.ExtentWidth;
                    extentHeight = scrollViewer.ExtentHeight;
                });
                VerifyClose(1200, extentWidth, c_layoutTolerance, "ScrollViewer extent width after replacing its content");
                VerifyClose(600, extentHeight, c_layoutTolerance, "ScrollViewer extent height after replacing its content");

                // Horizontal [-20, 1000 + 20], vertical [-10, 500 + 10].
                VerifyTranslation(child, -100.0 / 1040.0 * 20.0, -50.0 / 520.0 * 10.0, "Replaced 1200x600 content at rest");

                if (!ScrollViewerChangeView(scrollViewer, 100, 50, null)) return;
                VerifyTranslation(child, -100.0 / 1040.0 * 120.0, -50.0 / 520.0 * 60.0, "Replaced content scrolled to (100, 50)");
            }
            finally
            {
                RunOnUIThread.Execute(() => Content = null);
            }
        }

        [TestMethod]
        [Description("Replaces the ControlTemplate of a Control used as Source twice: once each new template's ScrollViewer scrolls, the ParallaxView follows it (offset and extent) instead of the previous one.")]
        public void VerifySourceControlTemplateChangeRetargetsInnerScrollViewer()
        {
            ParallaxView parallaxView = null;
            ContentControl templatedSource = null;
            Rectangle child = null;

            try
            {
                StackPanel root = null;
                RunOnUIThread.Execute(() =>
                {
                    child = new Rectangle();
                    parallaxView = new ParallaxView { Width = 200, Height = 100, Child = child, VerticalShift = 50 };
                    templatedSource = new ContentControl { Template = CreateScrollViewerTemplate(600) };
                    root = CreateRoot(parallaxView, templatedSource);
                });
                if (!SetContentAndWaitForLoaded(root)) return;

                ScrollViewer firstScrollViewer = null;
                RunOnUIThread.Execute(() =>
                {
                    parallaxView.Source = templatedSource;
                    firstScrollViewer = FindDescendant<ScrollViewer>(templatedSource);
                });
                Verify.IsNotNull(firstScrollViewer, "The first template's ScrollViewer is in the source's visual tree");
                if (firstScrollViewer == null) return;

                // First template: vertical [-10, 500 + 10].
                VerifyTranslation(child, 0, -50.0 / 520.0 * 10.0, "First template at rest");
                if (!ScrollViewerChangeView(firstScrollViewer, null, 100, null)) return;
                VerifyTranslation(child, 0, -50.0 / 520.0 * 110.0, "First template scrolled to 100");

                RunOnUIThread.Execute(() => templatedSource.Template = CreateScrollViewerTemplate(1200));
                IdleSynchronizer.Wait();
                CompositionPropertySpy.SynchronouslyTickUIThread(2);

                ScrollViewer secondScrollViewer = null;
                double secondExtentHeight = 0;
                double secondVerticalOffset = -1;
                RunOnUIThread.Execute(() =>
                {
                    secondScrollViewer = FindDescendant<ScrollViewer>(templatedSource);
                    if (secondScrollViewer != null)
                    {
                        secondExtentHeight = secondScrollViewer.ExtentHeight;
                        secondVerticalOffset = secondScrollViewer.VerticalOffset;
                    }
                });
                Verify.IsNotNull(secondScrollViewer, "The second template's ScrollViewer is in the source's visual tree");
                if (secondScrollViewer == null) return;
                Verify.AreNotEqual(firstScrollViewer, secondScrollViewer, "The template change created a new ScrollViewer");
                VerifyClose(1200, secondExtentHeight, c_layoutTolerance, "Second template content height");
                VerifyClose(0, secondVerticalOffset, c_layoutTolerance, "Second template ScrollViewer vertical offset at rest");

                // Scrolling the new ScrollViewer to 200 (an offset the first one never had) must drive the parallax with the
                // new ScrollViewer's offset and extent: vertical [-10, 1100 + 10]. Without the retarget, the parallax would
                // keep following the first ScrollViewer (offset 100, extent 600: -50/520 * 110).
                // The at-rest value right after the template change is not asserted: it keeps the first ScrollViewer's
                // offset until the new one scrolls (product concern PC-6).
                if (!ScrollViewerChangeView(secondScrollViewer, null, 200, null)) return;
                VerifyTranslation(child, 0, -50.0 / 1120.0 * 210.0, "Second template scrolled to 200");

                // A later template change must be processed the same way: the third template's ScrollViewer drives the
                // parallax with its own offset and extent (vertical [-10, 1700 + 10]). If the change were ignored, the
                // parallax would stay at the second ScrollViewer's value (-50/1120 * 210).
                RunOnUIThread.Execute(() => templatedSource.Template = CreateScrollViewerTemplate(1800));
                IdleSynchronizer.Wait();
                CompositionPropertySpy.SynchronouslyTickUIThread(2);

                ScrollViewer thirdScrollViewer = null;
                double thirdExtentHeight = 0;
                RunOnUIThread.Execute(() =>
                {
                    thirdScrollViewer = FindDescendant<ScrollViewer>(templatedSource);
                    if (thirdScrollViewer != null)
                    {
                        thirdExtentHeight = thirdScrollViewer.ExtentHeight;
                    }
                });
                Verify.IsNotNull(thirdScrollViewer, "The third template's ScrollViewer is in the source's visual tree");
                if (thirdScrollViewer == null) return;
                Verify.AreNotEqual(secondScrollViewer, thirdScrollViewer, "The second template change created a new ScrollViewer");
                VerifyClose(1800, thirdExtentHeight, c_layoutTolerance, "Third template content height");

                if (!ScrollViewerChangeView(thirdScrollViewer, null, 300, null)) return;
                VerifyTranslation(child, 0, -50.0 / 1720.0 * 310.0, "Third template scrolled to 300");
            }
            finally
            {
                RunOnUIThread.Execute(() => Content = null);
            }
        }

        [TestMethod]
        [Description("Uses a ListView with a horizontal VirtualizingStackPanel as Source and verifies the horizontal parallax uses the items' pixel extent (including the panel margins) rather than the item-based extent.")]
        public void VerifyHorizontalVirtualizingStackPanelListViewSource()
        {
            const int itemCount = 32;
            const double itemWidth = 100;
            const double panelHorizontalMargins = 10 + 20;
            const double horizontalShift = 1000;

            ParallaxView parallaxView = null;
            ListView listView = null;
            Rectangle child = null;

            try
            {
                StackPanel root = null;
                RunOnUIThread.Execute(() =>
                {
                    listView = new ListView
                    {
                        Width = 300,
                        Height = 100,
                        ItemsPanel = (ItemsPanelTemplate)XamlReader.Load(
                            "<ItemsPanelTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>" +
                            "<VirtualizingStackPanel Orientation='Horizontal' Margin='10,0,20,0'/>" +
                            "</ItemsPanelTemplate>"),
                    };
                    ScrollViewer.SetHorizontalScrollMode(listView, ScrollMode.Enabled);
                    ScrollViewer.SetHorizontalScrollBarVisibility(listView, ScrollBarVisibility.Hidden);
                    ScrollViewer.SetVerticalScrollMode(listView, ScrollMode.Disabled);
                    ScrollViewer.SetVerticalScrollBarVisibility(listView, ScrollBarVisibility.Disabled);
                    for (int i = 0; i < itemCount; i++)
                    {
                        listView.Items.Add(new ListViewItem
                        {
                            Width = itemWidth,
                            Height = 60,
                            MinWidth = 0,
                            Padding = new Thickness(0),
                            Margin = new Thickness(0),
                        });
                    }

                    child = new Rectangle();
                    parallaxView = new ParallaxView { Width = 200, Height = 100, Child = child, HorizontalShift = horizontalShift };
                    root = CreateRoot(parallaxView, listView);
                });
                if (!SetContentAndWaitForLoaded(root)) return;

                VirtualizingStackPanel panel = null;
                ItemsPresenter itemsPresenter = null;
                ScrollViewer scrollViewer = null;
                RunOnUIThread.Execute(() =>
                {
                    parallaxView.Source = listView;
                    panel = listView.ItemsPanelRoot as VirtualizingStackPanel;
                    itemsPresenter = FindDescendant<ItemsPresenter>(listView);
                    scrollViewer = FindDescendant<ScrollViewer>(listView);
                });
                Verify.IsNotNull(panel, "ListView uses the VirtualizingStackPanel items panel");
                Verify.IsNotNull(itemsPresenter, "ListView has an ItemsPresenter");
                Verify.IsNotNull(scrollViewer, "ListView has an inner ScrollViewer");
                if (panel == null || itemsPresenter == null || scrollViewer == null) return;

                double viewportWidth = 0;
                ZoomMode zoomMode = ZoomMode.Disabled;
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(Orientation.Horizontal, panel.Orientation);
                    viewportWidth = itemsPresenter.ActualWidth;
                    zoomMode = scrollViewer.ZoomMode;
                    Log.Comment(string.Format(
                        CultureInfo.InvariantCulture,
                        "VirtualizingStackPanel: ExtentWidth={0}, ViewportWidth={1}, ActualWidth={2}; ItemsPresenter.ActualWidth={3}",
                        panel.ExtentWidth, panel.ViewportWidth, panel.ActualWidth, viewportWidth));
                });
                Verify.IsTrue(viewportWidth > 0, "ItemsPresenter has a non-empty viewport width");

                double overpan = (zoomMode == ZoomMode.Disabled ? 0.1 : 1.0) * viewportWidth;
                double contentWidth = itemCount * itemWidth + panelHorizontalMargins;
                double expectedX = ExpectedParallax(0, -overpan, Math.Max(0, contentWidth - viewportWidth) + overpan, horizontalShift, 1.0, true);
                VerifyTranslation(child, expectedX, 0, "Horizontal VirtualizingStackPanel source at rest");
            }
            finally
            {
                RunOnUIThread.Execute(() => Content = null);
            }
        }

        [TestMethod]
        [Description("Uses a RichEditBox as Source and verifies the vertical parallax range follows the text extent after the text changes.")]
        public void VerifyRichEditBoxSourceTextChangeUpdatesParallax()
        {
            const double verticalShift = 50;

            ParallaxView parallaxView = null;
            RichEditBox richEditBox = null;
            Rectangle child = null;
            var textChanged = new AutoResetEvent(false);
            RoutedEventHandler textChangedHandler = (sender, args) => textChanged.Set();

            try
            {
                StackPanel root = null;
                RunOnUIThread.Execute(() =>
                {
                    richEditBox = new RichEditBox { Width = 200, Height = 100, AcceptsReturn = true, TextWrapping = TextWrapping.Wrap };
                    child = new Rectangle();
                    parallaxView = new ParallaxView { Width = 200, Height = 100, Child = child, VerticalShift = verticalShift };
                    root = CreateRoot(parallaxView, richEditBox);
                });
                if (!SetContentAndWaitForLoaded(root)) return;

                ScrollViewer innerScrollViewer = null;
                RunOnUIThread.Execute(() =>
                {
                    parallaxView.Source = richEditBox;
                    innerScrollViewer = FindDescendant<ScrollViewer>(richEditBox);
                });
                Verify.IsNotNull(innerScrollViewer, "RichEditBox has an inner ScrollViewer");
                if (innerScrollViewer == null) return;

                double initialExtent = ReadVerticalExtent(innerScrollViewer, out double viewport, out double overpanRatio);
                VerifyTranslation(child, 0, ExpectedRelativeOutside(0, initialExtent, viewport, overpanRatio, verticalShift), "Empty RichEditBox");

                RunOnUIThread.Execute(() =>
                {
                    richEditBox.TextChanged += textChangedHandler;
                    var text = new StringBuilder();
                    for (int line = 1; line <= 60; line++)
                    {
                        text.Append("Line ").Append(line.ToString(CultureInfo.InvariantCulture)).Append('\r');
                    }
                    richEditBox.Document.SetText(TextSetOptions.None, text.ToString());
                });
                Verify.IsTrue(textChanged.WaitOne(c_MaxWaitDuration), "RichEditBox.TextChanged is raised after Document.SetText");
                IdleSynchronizer.Wait();

                double extent = ReadVerticalExtent(innerScrollViewer, out viewport, out overpanRatio);
                Verify.IsTrue(extent > initialExtent + viewport, "The 60 lines of text make the RichEditBox content scrollable");
                VerifyTranslation(child, 0, ExpectedRelativeOutside(0, extent, viewport, overpanRatio, verticalShift), "RichEditBox with 60 lines at rest");

                if (!ScrollViewerChangeView(innerScrollViewer, null, 50, null)) return;
                double verticalOffset = 0;
                RunOnUIThread.Execute(() => verticalOffset = innerScrollViewer.VerticalOffset);
                VerifyClose(50, verticalOffset, 0.5, "RichEditBox vertical offset");
                VerifyTranslation(child, 0, ExpectedRelativeOutside(verticalOffset, extent, viewport, overpanRatio, verticalShift), "RichEditBox with 60 lines scrolled to 50");
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    if (richEditBox != null)
                    {
                        richEditBox.TextChanged -= textChangedHandler;
                    }
                    Content = null;
                });
            }
        }

        [TestMethod]
        [Description("Moves a horizontally parallaxing ParallaxView within the content of its ScrollViewer source and calls RefreshAutomaticHorizontalOffsets: the Relative source range follows the new ParallaxView position.")]
        public void VerifyRefreshAutomaticHorizontalOffsetsAfterParallaxViewMovesInsideScrollViewer()
        {
            const double horizontalShift = 100;
            const double parallaxViewWidth = 200;

            ParallaxView parallaxView = null;
            ScrollViewer scrollViewer = null;
            StackPanel scrollContent = null;
            Rectangle leadingSpacer = null;
            Rectangle child = null;

            try
            {
                StackPanel root = null;
                RunOnUIThread.Execute(() =>
                {
                    leadingSpacer = new Rectangle { Width = 150, Height = 100 };
                    child = new Rectangle();
                    parallaxView = new ParallaxView { Width = parallaxViewWidth, Height = 100, Child = child, HorizontalShift = horizontalShift };
                    scrollContent = new StackPanel { Orientation = Orientation.Horizontal };
                    scrollContent.Children.Add(leadingSpacer);
                    scrollContent.Children.Add(parallaxView);
                    scrollContent.Children.Add(new Rectangle { Width = 400, Height = 100 });
                    scrollViewer = CreateScrollViewer(scrollContent);
                    root = CreateRoot(scrollViewer);
                });
                if (!SetContentAndWaitForLoaded(root)) return;

                RunOnUIThread.Execute(() => parallaxView.Source = scrollViewer);
                if (!ScrollViewerChangeView(scrollViewer, 100, null, null)) return;

                ReadHorizontalPlacement(scrollViewer, scrollContent, parallaxView, out double horizontalOffset, out double parallaxViewOffset, out double viewport);
                VerifyClose(150, parallaxViewOffset, c_layoutTolerance, "Initial ParallaxView offset within the ScrollViewer content");
                // Inside the source: [150 - 200 - 20, 150 + 200 + 20] = [-70, 370]; X = 100.
                VerifyTranslation(child, ExpectedRelativeInside(horizontalOffset, parallaxViewOffset, parallaxViewWidth, viewport, 0.1, horizontalShift), 0, "ParallaxView at content offset 150, ScrollViewer at 100");

                RunOnUIThread.Execute(() =>
                {
                    leadingSpacer.Width = 250;
                    scrollViewer.UpdateLayout();
                    parallaxView.RefreshAutomaticHorizontalOffsets();
                });
                IdleSynchronizer.Wait();

                ReadHorizontalPlacement(scrollViewer, scrollContent, parallaxView, out horizontalOffset, out parallaxViewOffset, out viewport);
                VerifyClose(250, parallaxViewOffset, c_layoutTolerance, "ParallaxView offset within the ScrollViewer content after the move");
                double expectedAfterMove = ExpectedRelativeInside(horizontalOffset, parallaxViewOffset, parallaxViewWidth, viewport, 0.1, horizontalShift);
                double expectedForPreviousPosition = ExpectedRelativeInside(horizontalOffset, 150, parallaxViewWidth, viewport, 0.1, horizontalShift);
                Verify.IsTrue(
                    Math.Abs(expectedAfterMove - expectedForPreviousPosition) > 10 * c_translationTolerance,
                    "The parallax for the new position differs from the one for the previous position at ScrollViewer offset " + Format(horizontalOffset));
                VerifyTranslation(child, expectedAfterMove, 0, "ParallaxView moved to content offset 250 and RefreshAutomaticHorizontalOffsets called");

                if (!ScrollViewerChangeView(scrollViewer, 300, null, null)) return;
                ReadHorizontalPlacement(scrollViewer, scrollContent, parallaxView, out horizontalOffset, out parallaxViewOffset, out viewport);
                VerifyClose(300, horizontalOffset, 0.5, "ScrollViewer horizontal offset");
                // [250 - 220, 250 + 220] = [30, 470]; X = 300.
                VerifyTranslation(child, ExpectedRelativeInside(horizontalOffset, parallaxViewOffset, parallaxViewWidth, viewport, 0.1, horizontalShift), 0, "Moved ParallaxView with the ScrollViewer scrolled to 300");
            }
            finally
            {
                RunOnUIThread.Execute(() => Content = null);
            }
        }

        [TestMethod]
        [Description("Changes the child's HorizontalAlignment/VerticalAlignment in the same tick as the ParallaxView size: the child is arranged with its new alignments inside the new size.")]
        public void VerifyChildAlignmentChangesAppliedWithParallaxViewResize()
        {
            ParallaxView parallaxView = null;
            Border child = null;

            try
            {
                Rect slot = Rect.Empty;
                RunOnUIThread.Execute(() =>
                {
                    child = new Border
                    {
                        HorizontalAlignment = HorizontalAlignment.Left,
                        VerticalAlignment = VerticalAlignment.Top,
                        Child = new Rectangle { Width = 150, Height = 60 },
                    };
                    parallaxView = new ParallaxView
                    {
                        Width = 200,
                        Height = 100,
                        HorizontalAlignment = HorizontalAlignment.Left,
                        VerticalAlignment = VerticalAlignment.Top,
                        Child = child,
                    };
                    Content = parallaxView;
                    parallaxView.UpdateLayout();
                    slot = LayoutInformation.GetLayoutSlot(child);
                });
                VerifyRect(new Rect(0, 0, 150, 60), slot, "Left/Top child in a 200x100 ParallaxView");

                RunOnUIThread.Execute(() =>
                {
                    child.HorizontalAlignment = HorizontalAlignment.Right;
                    child.VerticalAlignment = VerticalAlignment.Bottom;
                    parallaxView.Width = 300;
                    parallaxView.Height = 120;
                    parallaxView.UpdateLayout();
                    slot = LayoutInformation.GetLayoutSlot(child);
                });
                VerifyRect(new Rect(150, 60, 150, 60), slot, "Right/Bottom child in a 300x120 ParallaxView");

                RunOnUIThread.Execute(() =>
                {
                    child.HorizontalAlignment = HorizontalAlignment.Center;
                    child.VerticalAlignment = VerticalAlignment.Center;
                    parallaxView.Width = 200;
                    parallaxView.Height = 100;
                    parallaxView.UpdateLayout();
                    slot = LayoutInformation.GetLayoutSlot(child);
                });
                VerifyRect(new Rect(25, 20, 150, 60), slot, "Center/Center child in a 200x100 ParallaxView");
            }
            finally
            {
                RunOnUIThread.Execute(() => Content = null);
            }
        }

        [TestMethod]
        [Description("Uses a ScrollViewer whose Content is a string presented by a ContentTemplate as Source of a ParallaxView generated at the origin of that template: at rest, before and after a VerticalShift change, the ParallaxView parallaxes as a ParallaxView at content offset 0.")]
        public void VerifyParallaxViewInScrollViewerContentTemplateAtContentOrigin()
        {
            const double verticalShift = 50;
            const double parallaxViewHeight = 100;

            ScrollViewer scrollViewer = null;

            try
            {
                StackPanel root = null;
                RunOnUIThread.Execute(() =>
                {
                    scrollViewer = CreateScrollViewer(null);
                    scrollViewer.ContentTemplate = (DataTemplate)XamlReader.Load(string.Format(
                        CultureInfo.InvariantCulture,
                        "<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:controls='using:Microsoft.UI.Xaml.Controls'>" +
                        "<StackPanel Width='200'>" +
                        "<controls:ParallaxView Width='200' Height='{0}' VerticalShift='{1}'><controls:ParallaxView.Child><Rectangle/></controls:ParallaxView.Child></controls:ParallaxView>" +
                        "<Rectangle Width='200' Height='500'/>" +
                        "</StackPanel>" +
                        "</DataTemplate>",
                        parallaxViewHeight,
                        verticalShift));
                    scrollViewer.Content = "Templated data content";
                    root = CreateRoot(scrollViewer);
                });
                if (!SetContentAndWaitForLoaded(root)) return;

                ParallaxView parallaxView = null;
                UIElement child = null;
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(scrollViewer.Content is string, "ScrollViewer.Content is not a UIElement");
                    parallaxView = FindDescendant<ParallaxView>(scrollViewer);
                    if (parallaxView != null)
                    {
                        child = parallaxView.Child;
                        parallaxView.Source = scrollViewer;
                    }
                });
                Verify.IsNotNull(parallaxView, "The ContentTemplate generated a ParallaxView");
                Verify.IsNotNull(child, "The generated ParallaxView has a child");
                if (parallaxView == null || child == null) return;
                IdleSynchronizer.Wait();

                double extent = ReadVerticalExtent(scrollViewer, out double viewport, out double overpanRatio);
                VerifyClose(600, extent, c_layoutTolerance, "Templated content extent");

                // Inside the source at content offset 0: [0 - 100 - 10, 0 + 100 + 10] = [-110, 110].
                VerifyTranslation(child, 0, ExpectedRelativeInside(0, 0, parallaxViewHeight, viewport, overpanRatio, verticalShift), "ScrollViewer at rest");

                RunOnUIThread.Execute(() => parallaxView.VerticalShift = 80);
                IdleSynchronizer.Wait();
                VerifyTranslation(child, 0, ExpectedRelativeInside(0, 0, parallaxViewHeight, viewport, overpanRatio, 80), "ScrollViewer at rest after VerticalShift=80");
            }
            finally
            {
                RunOnUIThread.Execute(() => Content = null);
            }
        }

        private sealed class ArrangeCase
        {
            public ArrangeCase(string name, double horizontalShift, double verticalShift, HorizontalAlignment horizontalAlignment, VerticalAlignment verticalAlignment, double innerWidth, Rect expectedSlot, Size expectedActualSize)
            {
                Name = name;
                HorizontalShift = horizontalShift;
                VerticalShift = verticalShift;
                HorizontalAlignment = horizontalAlignment;
                VerticalAlignment = verticalAlignment;
                InnerWidth = innerWidth;
                ExpectedSlot = expectedSlot;
                ExpectedActualSize = expectedActualSize;
            }

            public string Name { get; }
            public double HorizontalShift { get; }
            public double VerticalShift { get; }
            public HorizontalAlignment HorizontalAlignment { get; }
            public VerticalAlignment VerticalAlignment { get; }
            public double InnerWidth { get; }
            public Rect ExpectedSlot { get; }
            public Size ExpectedActualSize { get; }
        }

        // Layout rounding is turned off so that the expected sizes hold at any display scale.
        private static Border CreateStretchChild(double contentWidth, double contentHeight)
        {
            return new Border
            {
                UseLayoutRounding = false,
                Child = new Rectangle { Width = contentWidth, Height = contentHeight, UseLayoutRounding = false },
            };
        }

        private static ParallaxView CreateParallaxView(double width, double height, double horizontalShift, double verticalShift, UIElement child)
        {
            return new ParallaxView
            {
                Width = width,
                Height = height,
                HorizontalAlignment = HorizontalAlignment.Left,
                VerticalAlignment = VerticalAlignment.Top,
                UseLayoutRounding = false,
                HorizontalShift = horizontalShift,
                VerticalShift = verticalShift,
                Child = child,
            };
        }

        private void VerifyArrange(ParallaxView parallaxView, FrameworkElement child, Rect expectedSlot, string step)
        {
            Rect slot = Rect.Empty;
            Size actualSize = Size.Empty;
            RunOnUIThread.Execute(() =>
            {
                if (!object.ReferenceEquals(Content, parallaxView))
                {
                    Content = parallaxView;
                }
                parallaxView.UpdateLayout();
                slot = LayoutInformation.GetLayoutSlot(child);
                actualSize = new Size(child.ActualWidth, child.ActualHeight);
            });
            VerifyRect(expectedSlot, slot, step + ": child layout slot");
            VerifyClose(expectedSlot.Width, actualSize.Width, c_layoutTolerance, step + ": child ActualWidth");
            VerifyClose(expectedSlot.Height, actualSize.Height, c_layoutTolerance, step + ": child ActualHeight");
        }

        private static StackPanel CreateRoot(params UIElement[] children)
        {
            var root = new StackPanel { HorizontalAlignment = HorizontalAlignment.Left, VerticalAlignment = VerticalAlignment.Top };
            foreach (var element in children)
            {
                root.Children.Add(element);
            }
            return root;
        }

        private static ScrollViewer CreateScrollViewer(UIElement content)
        {
            return new ScrollViewer
            {
                Width = 200,
                Height = 100,
                HorizontalScrollBarVisibility = ScrollBarVisibility.Hidden,
                VerticalScrollBarVisibility = ScrollBarVisibility.Hidden,
                ZoomMode = ZoomMode.Disabled,
                Content = content,
            };
        }

        private static ScrollPresenter CreateScrollPresenter(double contentWidth, double contentHeight)
        {
            return new ScrollPresenter
            {
                Width = 200,
                Height = 100,
                ZoomMode = ScrollingZoomMode.Disabled,
                Content = new Rectangle { Width = contentWidth, Height = contentHeight },
            };
        }

        private static ControlTemplate CreateScrollViewerTemplate(int contentHeight)
        {
            return (ControlTemplate)XamlReader.Load(string.Format(
                CultureInfo.InvariantCulture,
                "<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' TargetType='ContentControl'>" +
                "<ScrollViewer Width='200' Height='100' ZoomMode='Disabled' HorizontalScrollBarVisibility='Hidden' VerticalScrollBarVisibility='Hidden'>" +
                "<Rectangle Width='200' Height='{0}'/>" +
                "</ScrollViewer>" +
                "</ControlTemplate>",
                contentHeight));
        }

        private bool SetContentAndWaitForLoaded(FrameworkElement root)
        {
            var loaded = new ManualResetEvent(false);
            RoutedEventHandler loadedHandler = (sender, args) => loaded.Set();
            RunOnUIThread.Execute(() =>
            {
                root.Loaded += loadedHandler;
                Content = root;
            });
            bool isLoaded = loaded.WaitOne(c_MaxWaitDuration);
            RunOnUIThread.Execute(() => root.Loaded -= loadedHandler);
            Verify.IsTrue(isLoaded, "The test content is loaded");
            IdleSynchronizer.Wait();
            return isLoaded;
        }

        // Non-animated ScrollViewer.ChangeView; waits for the final ViewChanged notification. The requested view must differ
        // from the current one.
        private static bool ScrollViewerChangeView(ScrollViewer scrollViewer, double? horizontalOffset, double? verticalOffset, float? zoomFactor)
        {
            var viewChanged = new ManualResetEvent(false);
            EventHandler<ScrollViewerViewChangedEventArgs> viewChangedHandler = (sender, args) =>
            {
                if (!args.IsIntermediate)
                {
                    viewChanged.Set();
                }
            };
            bool changeRequested = false;

            RunOnUIThread.Execute(() =>
            {
                scrollViewer.ViewChanged += viewChangedHandler;
                changeRequested = scrollViewer.ChangeView(horizontalOffset, verticalOffset, zoomFactor, true /*disableAnimation*/);
            });

            bool completed = changeRequested && viewChanged.WaitOne(c_MaxWaitDuration);
            RunOnUIThread.Execute(() => scrollViewer.ViewChanged -= viewChangedHandler);
            Verify.IsTrue(changeRequested, "ScrollViewer.ChangeView accepts the requested view");
            Verify.IsTrue(completed, "The final ScrollViewer.ViewChanged notification is received");
            IdleSynchronizer.Wait();
            return completed;
        }

        // Non-animated ScrollPresenter.ScrollTo; waits for the matching ScrollCompleted notification.
        private static bool ScrollPresenterScrollTo(ScrollPresenter scrollPresenter, double horizontalOffset, double verticalOffset)
        {
            var scrollCompleted = new ManualResetEvent(false);
            int correlationId = -1;
            TypedEventHandler<ScrollPresenter, ScrollingScrollCompletedEventArgs> scrollCompletedHandler = (sender, args) =>
            {
                if (args.CorrelationId == correlationId)
                {
                    scrollCompleted.Set();
                }
            };

            RunOnUIThread.Execute(() =>
            {
                scrollPresenter.ScrollCompleted += scrollCompletedHandler;
                correlationId = scrollPresenter.ScrollTo(
                    horizontalOffset,
                    verticalOffset,
                    new ScrollingScrollOptions(ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Ignore));
            });

            bool completed = scrollCompleted.WaitOne(c_MaxWaitDuration);
            double finalHorizontalOffset = 0;
            double finalVerticalOffset = 0;
            RunOnUIThread.Execute(() =>
            {
                scrollPresenter.ScrollCompleted -= scrollCompletedHandler;
                finalHorizontalOffset = scrollPresenter.HorizontalOffset;
                finalVerticalOffset = scrollPresenter.VerticalOffset;
            });
            Verify.IsTrue(completed, "ScrollPresenter.ScrollCompleted is raised for the ScrollTo request");
            VerifyClose(horizontalOffset, finalHorizontalOffset, 0.5, "ScrollPresenter horizontal offset");
            VerifyClose(verticalOffset, finalVerticalOffset, 0.5, "ScrollPresenter vertical offset");
            IdleSynchronizer.Wait();
            return completed;
        }

        // Reads the animated Translation.X/Y composition values of the element's visual.
        private static Vector2 ReadTranslation(UIElement element)
        {
            Visual visual = null;
            RunOnUIThread.Execute(() =>
            {
                visual = ElementCompositionPreview.GetElementVisual(element);
                CompositionPropertySpy.StartSpyingScalarProperty(visual, c_translationX);
                CompositionPropertySpy.StartSpyingScalarProperty(visual, c_translationY);
            });
            CompositionPropertySpy.SynchronouslyTickUIThread(c_spyTicks);
            RunOnUIThread.Execute(() =>
            {
                CompositionPropertySpy.StopSpyingProperty(visual, c_translationX);
                CompositionPropertySpy.StopSpyingProperty(visual, c_translationY);
            });
            CompositionPropertySpy.SynchronouslyTickUIThread(c_spyTicks);

            float x = 0;
            float y = 0;
            CompositionGetValueStatus statusX = CompositionGetValueStatus.NotFound;
            CompositionGetValueStatus statusY = CompositionGetValueStatus.NotFound;
            RunOnUIThread.Execute(() =>
            {
                statusX = CompositionPropertySpy.TryGetScalar(visual, c_translationX, out x);
                statusY = CompositionPropertySpy.TryGetScalar(visual, c_translationY, out y);
            });
            Verify.AreEqual(CompositionGetValueStatus.Succeeded, statusX, "Reading the spied Translation.X value");
            Verify.AreEqual(CompositionGetValueStatus.Succeeded, statusY, "Reading the spied Translation.Y value");
            return new Vector2(x, y);
        }

        private static void VerifyTranslation(UIElement element, double expectedX, double expectedY, string step)
        {
            Vector2 translation = ReadTranslation(element);
            Log.Comment(step + ": expected (" + Format(expectedX) + ", " + Format(expectedY) + "), actual " + Format(translation));
            VerifyClose(expectedX, translation.X, c_translationTolerance, step + ": Translation.X");
            VerifyClose(expectedY, translation.Y, c_translationTolerance, step + ": Translation.Y");
        }

        // Expected parallax amount for Relative source offsets (SourceStartOffset = SourceEndOffset = 0) with the
        // ParallaxView outside a source that is not zoomed.
        private static double ExpectedRelativeOutside(double sourceOffset, double content, double viewport, double overpanRatio, double shift)
        {
            double overpan = overpanRatio * viewport;
            return ExpectedParallax(sourceOffset, -overpan, Math.Max(0, content - viewport) + overpan, shift, 1.0, true);
        }

        // Expected parallax amount for Relative source offsets (SourceStartOffset = SourceEndOffset = 0) with the
        // ParallaxView inside the content of a source that is not zoomed:
        // start = parallaxViewOffset - viewport - U, end = parallaxViewOffset + parallaxViewSize + U.
        private static double ExpectedRelativeInside(double sourceOffset, double parallaxViewOffset, double parallaxViewSize, double viewport, double overpanRatio, double shift)
        {
            double overpan = overpanRatio * viewport;
            return ExpectedParallax(sourceOffset, parallaxViewOffset - viewport - overpan, parallaxViewOffset + parallaxViewSize + overpan, shift, 1.0, true);
        }

        private static void ReadHorizontalPlacement(ScrollViewer scrollViewer, UIElement scrollContent, ParallaxView parallaxView, out double horizontalOffset, out double parallaxViewOffset, out double viewport)
        {
            double offset = 0;
            double position = 0;
            double viewportWidth = 0;
            RunOnUIThread.Execute(() =>
            {
                offset = scrollViewer.HorizontalOffset;
                viewportWidth = scrollViewer.ViewportWidth;
                position = parallaxView.TransformToVisual(scrollContent).TransformPoint(new Point(0, 0)).X;
            });
            Log.Comment("ScrollViewer HorizontalOffset=" + Format(offset) + ", ViewportWidth=" + Format(viewportWidth) + ", ParallaxView content offset=" + Format(position));
            Verify.IsTrue(viewportWidth > 0, "ScrollViewer has a non-empty viewport");
            horizontalOffset = offset;
            parallaxViewOffset = position;
            viewport = viewportWidth;
        }

        // Documented ParallaxView piecewise parallax amount (see the class comment).
        private static double ExpectedParallax(double sourceOffset, double start, double end, double shift, double maxRatio, bool isClamped)
        {
            if (shift == 0)
            {
                return 0;
            }

            if (!isClamped)
            {
                if (start == end)
                {
                    return 0;
                }
                return shift > 0
                    ? -Math.Min(maxRatio, shift / (end - start)) * (sourceOffset - start)
                    : Math.Min(maxRatio, shift / (start - end)) * (sourceOffset - end);
            }

            if (shift > 0)
            {
                if (sourceOffset <= start)
                {
                    return 0;
                }
                if (sourceOffset < end)
                {
                    return -Math.Min(maxRatio, shift / (end - start)) * (sourceOffset - start);
                }
                return -Math.Min(maxRatio * Math.Max(0, end - start), shift);
            }

            if (sourceOffset <= start)
            {
                return -Math.Min(maxRatio * Math.Max(0, end - start), -shift);
            }
            if (sourceOffset < end)
            {
                return Math.Min(maxRatio, shift / (start - end)) * (sourceOffset - end);
            }
            return 0;
        }

        private static double ReadVerticalExtent(ScrollViewer scrollViewer, out double viewport, out double overpanRatio)
        {
            double extent = 0;
            double viewportHeight = 0;
            ZoomMode zoomMode = ZoomMode.Disabled;
            RunOnUIThread.Execute(() =>
            {
                extent = scrollViewer.ExtentHeight;
                viewportHeight = scrollViewer.ViewportHeight;
                zoomMode = scrollViewer.ZoomMode;
            });
            Log.Comment("Inner ScrollViewer: ExtentHeight=" + Format(extent) + ", ViewportHeight=" + Format(viewportHeight) + ", ZoomMode=" + zoomMode);
            Verify.IsTrue(viewportHeight > 0, "Inner ScrollViewer has a non-empty viewport");
            viewport = viewportHeight;
            overpanRatio = zoomMode == ZoomMode.Disabled ? 0.1 : 1.0;
            return extent;
        }

        private static T FindDescendant<T>(DependencyObject root) where T : DependencyObject
        {
            int count = VisualTreeHelper.GetChildrenCount(root);
            for (int i = 0; i < count; i++)
            {
                DependencyObject current = VisualTreeHelper.GetChild(root, i);
                if (current is T match)
                {
                    return match;
                }
                T nested = FindDescendant<T>(current);
                if (nested != null)
                {
                    return nested;
                }
            }
            return null;
        }

        private static void VerifyClose(double expected, double actual, double tolerance, string message)
        {
            Verify.IsTrue(
                Math.Abs(expected - actual) <= tolerance,
                message + ": expected " + Format(expected) + ", actual " + Format(actual));
        }

        private static void VerifyRect(Rect expected, Rect actual, string message)
        {
            bool matches =
                Math.Abs(expected.X - actual.X) <= c_layoutTolerance &&
                Math.Abs(expected.Y - actual.Y) <= c_layoutTolerance &&
                Math.Abs(expected.Width - actual.Width) <= c_layoutTolerance &&
                Math.Abs(expected.Height - actual.Height) <= c_layoutTolerance;
            Verify.IsTrue(matches, message + ": expected " + Format(expected) + ", actual " + Format(actual));
        }

        private static string Format(double value)
        {
            return value.ToString("0.####", CultureInfo.InvariantCulture);
        }

        private static string Format(Vector2 value)
        {
            return "(" + Format(value.X) + ", " + Format(value.Y) + ")";
        }

        private static string Format(Rect value)
        {
            return value.IsEmpty
                ? "Empty"
                : "(" + Format(value.X) + ", " + Format(value.Y) + ", " + Format(value.Width) + ", " + Format(value.Height) + ")";
        }
    }
}
