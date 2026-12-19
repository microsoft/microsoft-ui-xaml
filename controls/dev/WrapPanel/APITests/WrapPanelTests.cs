// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using MUXControlsTestApp.Utilities;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml;
using System.Threading;
using System;
using Microsoft.UI.Xaml.Media;
using Windows.UI;
using Windows.Foundation;
using Common;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    [TestClass]
    public partial class WrapPanelTests : ApiTestBase
    {
        [ClassInitialize]
        [TestProperty("Classification", "Integration")]
        public static void ClassInitialize(TestContext context) { }

        [TestMethod]
        public void VerifyPaddingLayoutOffset()
        {
            RunOnUIThread.Execute(() =>
            {
                double width = 400;
                double height = 400;
                Thickness padding = new Thickness(10, 20, 30, 40);

                WrapPanel panel = new WrapPanel();
                panel.Width = width;
                panel.Height = height;
                panel.Padding = padding;
                panel.Orientation = Orientation.Horizontal;

                var button = new Button { Content = "Button", Width = 100, Height = 50 };
                var expectedButtonLayoutSlot = new Rect
                {
                    X = padding.Left, // 10
                    Y = padding.Top,  // 20
                    Width = 100,
                    Height = 50
                };
                panel.Children.Add(button);

                Content = panel;
                Content.UpdateLayout();

                Verify.AreEqual(expectedButtonLayoutSlot, LayoutInformation.GetLayoutSlot(button), "Verify LayoutSlot of single child Button with padding");
            });
        }

        [TestMethod]
        public void VerifyHorizontalWrapLayout()
        {
            RunOnUIThread.Execute(() =>
            {
                double width = 300;
                double height = 400;

                WrapPanel panel = new WrapPanel();
                panel.Width = width;
                panel.Height = height;
                panel.Orientation = Orientation.Horizontal;
                panel.ItemSpacing = 10;
                panel.LineSpacing = 5;

                // Add buttons that will wrap to next row
                var button1 = new Button { Content = "Button1", Width = 100, Height = 50 };
                var button2 = new Button { Content = "Button2", Width = 100, Height = 50 };
                var button3 = new Button { Content = "Button3", Width = 100, Height = 50 };
                var button4 = new Button { Content = "Button4", Width = 100, Height = 50 };

                // Button1 and Button2 fit on first row (100 + 10 + 100 = 210 ≤ 300)
                // Button3 wraps because (100 + 220 = 320 > 300)
                var expectedButton1LayoutSlot = new Rect { X = 0, Y = 0, Width = 100, Height = 50 };
                var expectedButton2LayoutSlot = new Rect { X = 110, Y = 0, Width = 100, Height = 50 }; // 100 + 10 spacing
                var expectedButton3LayoutSlot = new Rect { X = 0, Y = 55, Width = 100, Height = 50 }; // New row: 50 + 5 spacing
                var expectedButton4LayoutSlot = new Rect { X = 110, Y = 55, Width = 100, Height = 50 }; // Same row as button3

                panel.Children.Add(button1);
                panel.Children.Add(button2);
                panel.Children.Add(button3);
                panel.Children.Add(button4);

                Content = panel;
                Content.UpdateLayout();

                Verify.AreEqual(expectedButton1LayoutSlot, LayoutInformation.GetLayoutSlot(button1), "Verify LayoutSlot of button 1");
                Verify.AreEqual(expectedButton2LayoutSlot, LayoutInformation.GetLayoutSlot(button2), "Verify LayoutSlot of button 2");
                Verify.AreEqual(expectedButton3LayoutSlot, LayoutInformation.GetLayoutSlot(button3), "Verify LayoutSlot of button 3");
                Verify.AreEqual(expectedButton4LayoutSlot, LayoutInformation.GetLayoutSlot(button4), "Verify LayoutSlot of button 4 (wrapped to new row)");
            });
        }

        [TestMethod]
        public void VerifyVerticalWrapLayout()
        {
            RunOnUIThread.Execute(() =>
            {
                double width = 400;
                double height = 200;

                WrapPanel panel = new WrapPanel();
                panel.Width = width;
                panel.Height = height;
                panel.Orientation = Orientation.Vertical;
                panel.ItemSpacing = 5;
                panel.LineSpacing = 10;

                // Add buttons that will wrap to next column
                var button1 = new Button { Content = "Button1", Width = 100, Height = 50 };
                var button2 = new Button { Content = "Button2", Width = 100, Height = 50 };
                var button3 = new Button { Content = "Button3", Width = 100, Height = 50 };
                var button4 = new Button { Content = "Button4", Width = 100, Height = 50 };

                var expectedButton1LayoutSlot = new Rect { X = 0, Y = 0, Width = 100, Height = 50 };
                var expectedButton2LayoutSlot = new Rect { X = 0, Y = 55, Width = 100, Height = 50 }; // 50 + 5 spacing
                var expectedButton3LayoutSlot = new Rect { X = 0, Y = 110, Width = 100, Height = 50 }; // 105 + 5 spacing
                var expectedButton4LayoutSlot = new Rect { X = 110, Y = 0, Width = 100, Height = 50 }; // New column: 100 + 10 spacing

                panel.Children.Add(button1);
                panel.Children.Add(button2);
                panel.Children.Add(button3);
                panel.Children.Add(button4);

                Content = panel;
                Content.UpdateLayout();

                Verify.AreEqual(expectedButton1LayoutSlot, LayoutInformation.GetLayoutSlot(button1), "Verify LayoutSlot of button 1");
                Verify.AreEqual(expectedButton2LayoutSlot, LayoutInformation.GetLayoutSlot(button2), "Verify LayoutSlot of button 2");
                Verify.AreEqual(expectedButton3LayoutSlot, LayoutInformation.GetLayoutSlot(button3), "Verify LayoutSlot of button 3");
                Verify.AreEqual(expectedButton4LayoutSlot, LayoutInformation.GetLayoutSlot(button4), "Verify LayoutSlot of button 4 (wrapped to new column)");
            });
        }

        [TestMethod]
        public void VerifyItemsStretchLast()
        {
            RunOnUIThread.Execute(() =>
            {
                double width = 300;
                double height = 400;

                WrapPanel panel = new WrapPanel();
                panel.Width = width;
                panel.Height = height;
                panel.Orientation = Orientation.Horizontal;
                panel.ItemsStretch = WrapPanelItemsStretch.Last;

                var button1 = new Button { Content = "Button1", Width = 100, Height = 50 };
                var button2 = new Button { Content = "Button2", Width = 100, Height = 50 };

                // With WrapPanelItemsStretch.Last, the last button should stretch to fill remaining space
                var expectedButton1LayoutSlot = new Rect { X = 0, Y = 0, Width = 100, Height = 50 };
                var expectedButton2LayoutSlot = new Rect { X = 100, Y = 0, Width = 200, Height = 50 }; // Stretched to fill remaining 200 width

                panel.Children.Add(button1);
                panel.Children.Add(button2);

                Content = panel;
                Content.UpdateLayout();

                Verify.AreEqual(expectedButton1LayoutSlot, LayoutInformation.GetLayoutSlot(button1), "Verify LayoutSlot of button 1");
                Verify.AreEqual(expectedButton2LayoutSlot, LayoutInformation.GetLayoutSlot(button2), "Verify LayoutSlot of button 2 (stretched)");
            });
        }

        [TestMethod]
        public void VerifyItemsStretchLastWithInfinitePrimaryMeasure()
        {
            RunOnUIThread.Execute(() =>
            {
                foreach (var orientation in new[] { Orientation.Horizontal, Orientation.Vertical })
                {
                    Log.Comment("Verify finite DesiredSize for {0} orientation when measured with an infinite primary axis", orientation);
                    var panel = new WrapPanel
                    {
                        Orientation = orientation,
                        ItemsStretch = WrapPanelItemsStretch.Last
                    };
                    var child1 = new Border { Width = 40, Height = 20 };
                    var child2 = new Border { Width = 40, Height = 20 };

                    panel.Children.Add(child1);
                    panel.Children.Add(child2);

                    var availableSize = orientation == Orientation.Horizontal ?
                        new Size(float.PositiveInfinity, 100) :
                        new Size(100, float.PositiveInfinity);

                    panel.Measure(availableSize);

                    Verify.IsTrue(
                        !double.IsInfinity(panel.DesiredSize.Width) && !double.IsNaN(panel.DesiredSize.Width) &&
                        !double.IsInfinity(panel.DesiredSize.Height) && !double.IsNaN(panel.DesiredSize.Height),
                        "WrapPanel DesiredSize should remain finite.");

                    panel.Arrange(new Rect(0, 0, panel.DesiredSize.Width, panel.DesiredSize.Height));

                    var expectedLastChildLayoutSlot = orientation == Orientation.Horizontal ?
                        new Rect(40, 0, 40, 20) :
                        new Rect(0, 20, 40, 20);
                    Verify.AreEqual(
                        expectedLastChildLayoutSlot,
                        LayoutInformation.GetLayoutSlot(child2),
                        "The last child should retain its desired primary-axis size.");
                }
            });
        }

        [TestMethod]
        public void VerifyItemsStretchLastWithInfinitePrimaryMeasureAndLargerFiniteArrange()
        {
            RunOnUIThread.Execute(() =>
            {
                foreach (var orientation in new[] { Orientation.Horizontal, Orientation.Vertical })
                {
                    Log.Comment("Verify last child stretches for {0} orientation when infinite Measure is followed by larger finite Arrange", orientation);
                    var panel = new WrapPanel
                    {
                        Orientation = orientation,
                        ItemsStretch = WrapPanelItemsStretch.Last,
                        Padding = orientation == Orientation.Horizontal ?
                            new Thickness(0, 0, 10, 0) :
                            new Thickness(0, 0, 0, 10)
                    };
                    var child1 = new Border { Width = 40, Height = 20 };
                    var child2 = new Border { Width = 40, Height = 20 };

                    panel.Children.Add(child1);
                    panel.Children.Add(child2);

                    var availableSize = orientation == Orientation.Horizontal ?
                        new Size(float.PositiveInfinity, 100) :
                        new Size(100, float.PositiveInfinity);

                    panel.Measure(availableSize);

                    var arrangeRect = orientation == Orientation.Horizontal ?
                        new Rect(0, 0, 200, 100) :
                        new Rect(0, 0, 100, 200);
                    panel.Arrange(arrangeRect);

                    // Horizontal: 200 - 40 (child1) - 10 (right padding) = 150
                    // Vertical: 200 - 20 (child1) - 10 (bottom padding) = 170
                    var expectedLastChildLayoutSlot = orientation == Orientation.Horizontal ?
                        new Rect(40, 0, 150, 20) :
                        new Rect(0, 20, 40, 170);
                    Verify.AreEqual(
                        expectedLastChildLayoutSlot,
                        LayoutInformation.GetLayoutSlot(child2),
                        "The last child should stretch to fill the larger finite Arrange extent without overflowing end padding.");
                }
            });
        }

        [TestMethod]
        public void VerifyZeroSizedLastChildWrapsAndStretchesToFullLine()
        {
            RunOnUIThread.Execute(() =>
            {
                foreach (var orientation in new[] { Orientation.Horizontal, Orientation.Vertical })
                {
                    Log.Comment("Verify full-line wrapping for {0} orientation", orientation);

                    var panel = new WrapPanel
                    {
                        Orientation = orientation,
                        ItemsStretch = WrapPanelItemsStretch.Last,
                        Padding = orientation == Orientation.Horizontal ?
                            new Thickness(0, 0, 10, 0) :
                            new Thickness(0, 0, 0, 10)
                    };

                    for (int i = 0; i < 3; i++)
                    {
                        panel.Children.Add(new Border { Width = 44, Height = 44 });
                    }

                    var lastChild = orientation == Orientation.Horizontal ?
                        new Border { Height = 44 } :
                        new Border { Width = 44 };
                    panel.Children.Add(lastChild);

                    var panelSize = orientation == Orientation.Horizontal ?
                        new Size(142, 88) :
                        new Size(88, 142);

                    panel.Measure(panelSize);
                    Verify.AreEqual(
                        panelSize,
                        panel.DesiredSize,
                        "DesiredSize should not exceed availableSize when stretching the last child with end padding.");

                    panel.Arrange(new Rect(0, 0, panelSize.Width, panelSize.Height));

                    var expectedLastChildLayoutSlot = orientation == Orientation.Horizontal ?
                        new Rect(0, 44, 132, 44) :
                        new Rect(44, 0, 44, 132);
                    Verify.AreEqual(
                        expectedLastChildLayoutSlot,
                        LayoutInformation.GetLayoutSlot(lastChild),
                        "The zero-desired-size last child should wrap and stretch across the available content extent on the new line.");
                }
            });
        }

        [TestMethod]
        public void VerifyEmptyRowDoesNotWrapWhenPaddingOrZeroSizeExceedsAvailableSpace()
        {
            RunOnUIThread.Execute(() =>
            {
                foreach (var orientation in new[] { Orientation.Horizontal, Orientation.Vertical })
                {
                    Log.Comment("Verify zero primary available size does not add LineSpacing offset for {0} orientation", orientation);
                    var zeroPanel = new WrapPanel
                    {
                        Orientation = orientation,
                        LineSpacing = 12,
                        ItemsStretch = WrapPanelItemsStretch.Last
                    };
                    var zeroChild = new Border { Width = 40, Height = 20 };
                    zeroPanel.Children.Add(zeroChild);

                    var zeroSize = orientation == Orientation.Horizontal ?
                        new Size(0, 100) :
                        new Size(100, 0);
                    zeroPanel.Measure(zeroSize);
                    zeroPanel.Arrange(new Rect(0, 0, zeroSize.Width, zeroSize.Height));

                    var expectedZeroSlot = orientation == Orientation.Horizontal ?
                        new Rect(0, 0, 0, 20) :
                        new Rect(0, 0, 40, 0);
                    Verify.AreEqual(
                        expectedZeroSlot,
                        LayoutInformation.GetLayoutSlot(zeroChild),
                        "First child should stay at origin without a spurious LineSpacing offset or negative stretch.");

                    Log.Comment("Verify padding exceeding arrange size does not add LineSpacing offset or negative stretch for {0} orientation", orientation);
                    var padding = orientation == Orientation.Horizontal ?
                        new Thickness(20, 5, 20, 5) :
                        new Thickness(5, 20, 5, 20);
                    var paddedPanel = new WrapPanel
                    {
                        Orientation = orientation,
                        Padding = padding,
                        LineSpacing = 12,
                        ItemsStretch = WrapPanelItemsStretch.Last
                    };
                    var paddedChild = new Border { Width = 40, Height = 20 };
                    paddedPanel.Children.Add(paddedChild);

                    // Measure with 10px of content extent so DesiredSize is non-zero (10px primary),
                    // then arrange at 30px where paddingStart + paddingEnd (40px) exceeds finalSize.
                    var measureSize = orientation == Orientation.Horizontal ?
                        new Size(50, 100) :
                        new Size(100, 50);
                    var smallArrangeRect = orientation == Orientation.Horizontal ?
                        new Rect(0, 0, 30, 100) :
                        new Rect(0, 0, 100, 30);
                    paddedPanel.Measure(measureSize);
                    paddedPanel.Arrange(smallArrangeRect);

                    var expectedPaddedSlot = orientation == Orientation.Horizontal ?
                        new Rect(padding.Left, padding.Top, 10, 20) :
                        new Rect(padding.Left, padding.Top, 40, 10);
                    Verify.AreEqual(
                        expectedPaddedSlot,
                        LayoutInformation.GetLayoutSlot(paddedChild),
                        "First child should stay at padding start and clamp stretch to DesiredSize without a spurious LineSpacing offset.");

                    // Also verify direct Measure when padding exceeds availableSize does not throw or shift by LineSpacing.
                    var smallMeasureSize = orientation == Orientation.Horizontal ?
                        new Size(30, 100) :
                        new Size(100, 30);
                    paddedPanel.Measure(smallMeasureSize);
                    paddedPanel.Arrange(smallArrangeRect);

                    var expectedSmallMeasureSlot = orientation == Orientation.Horizontal ?
                        new Rect(padding.Left, padding.Top, 0, 20) :
                        new Rect(padding.Left, padding.Top, 40, 0);
                    Verify.AreEqual(
                        expectedSmallMeasureSlot,
                        LayoutInformation.GetLayoutSlot(paddedChild),
                        "Measuring with padding exceeding availableSize should keep the first child at padding start without negative dimensions.");
                }
            });
        }

        [TestMethod]
        public void VerifyItemsStretchNone()
        {
            RunOnUIThread.Execute(() =>
            {
                double width = 300;
                double height = 400;

                WrapPanel panel = new WrapPanel();
                panel.Width = width;
                panel.Height = height;
                panel.Orientation = Orientation.Horizontal;
                panel.ItemsStretch = WrapPanelItemsStretch.None;

                var button1 = new Button { Content = "Button1", Width = 100, Height = 50 };
                var button2 = new Button { Content = "Button2", Width = 100, Height = 50 };

                // With WrapPanelItemsStretch.None, buttons should maintain their original sizes
                var expectedButton1LayoutSlot = new Rect { X = 0, Y = 0, Width = 100, Height = 50 };
                var expectedButton2LayoutSlot = new Rect { X = 100, Y = 0, Width = 100, Height = 50 };

                panel.Children.Add(button1);
                panel.Children.Add(button2);

                Content = panel;
                Content.UpdateLayout();

                Verify.AreEqual(expectedButton1LayoutSlot, LayoutInformation.GetLayoutSlot(button1), "Verify LayoutSlot of button 1");
                Verify.AreEqual(expectedButton2LayoutSlot, LayoutInformation.GetLayoutSlot(button2), "Verify LayoutSlot of button 2 (not stretched)");
            });
        }

        [TestMethod]
        public void VerifyPaddingWithSpacing()
        {
            RunOnUIThread.Execute(() =>
            {
                double width = 400;
                double height = 400;
                Thickness padding = new Thickness(5, 10, 15, 20);

                WrapPanel panel = new WrapPanel();
                panel.Width = width;
                panel.Height = height;
                panel.Padding = padding;
                panel.Orientation = Orientation.Horizontal;
                panel.ItemSpacing = 8;
                panel.LineSpacing = 12;

                var button1 = new Button { Content = "Button1", Width = 100, Height = 50 };
                var button2 = new Button { Content = "Button2", Width = 100, Height = 50 };

                var expectedButton1LayoutSlot = new Rect
                {
                    X = padding.Left, // 5
                    Y = padding.Top,  // 10
                    Width = 100,
                    Height = 50
                };
                var expectedButton2LayoutSlot = new Rect
                {
                    X = padding.Left + 100 + 8, // 5 + 100 + 8 = 113
                    Y = padding.Top,             // 10
                    Width = 100,
                    Height = 50
                };

                panel.Children.Add(button1);
                panel.Children.Add(button2);

                Content = panel;
                Content.UpdateLayout();

                Verify.AreEqual(expectedButton1LayoutSlot, LayoutInformation.GetLayoutSlot(button1), "Verify LayoutSlot of button 1 with padding and spacing");
                Verify.AreEqual(expectedButton2LayoutSlot, LayoutInformation.GetLayoutSlot(button2), "Verify LayoutSlot of button 2 with padding and spacing");
            });
        }

        [TestMethod]
        public void VerifyCollapsedChildrenAreIgnored()
        {
            RunOnUIThread.Execute(() =>
            {
                double width = 300;
                double height = 400;

                WrapPanel panel = new WrapPanel();
                panel.Width = width;
                panel.Height = height;
                panel.Orientation = Orientation.Horizontal;
                panel.ItemSpacing = 10;

                var button1 = new Button { Content = "Button1", Width = 100, Height = 50 };
                var button2 = new Button { Content = "Button2", Width = 100, Height = 50, Visibility = Visibility.Collapsed };
                var button3 = new Button { Content = "Button3", Width = 100, Height = 50 };

                // Collapsed button2 should be ignored, so button3 should be positioned as if button2 doesn't exist
                var expectedButton1LayoutSlot = new Rect { X = 0, Y = 0, Width = 100, Height = 50 };
                var expectedButton3LayoutSlot = new Rect { X = 110, Y = 0, Width = 100, Height = 50 }; // 100 + 10 spacing

                panel.Children.Add(button1);
                panel.Children.Add(button2);
                panel.Children.Add(button3);

                Content = panel;
                Content.UpdateLayout();

                Verify.AreEqual(expectedButton1LayoutSlot, LayoutInformation.GetLayoutSlot(button1), "Verify LayoutSlot of button 1");
                Verify.AreEqual(expectedButton3LayoutSlot, LayoutInformation.GetLayoutSlot(button3), "Verify LayoutSlot of button 3 (collapsed button 2 ignored)");
            });
        }

        [TestMethod]
        public void VerifyDynamicOrientationChange()
        {
            WrapPanel panel = null;
            Button button1 = null;
            Button button2 = null;
            Button button3 = null;

            RunOnUIThread.Execute(() =>
            {
                Log.Comment("Create WrapPanel with Horizontal orientation");

                panel = new WrapPanel() { Width = 250, Height = 400 };
                panel.Orientation = Orientation.Horizontal;
                panel.ItemSpacing = 10;
                panel.LineSpacing = 5;

                button1 = new Button { Content = "1", Width = 100, Height = 50 };
                button2 = new Button { Content = "2", Width = 100, Height = 50 };
                button3 = new Button { Content = "3", Width = 100, Height = 50 };

                panel.Children.Add(button1);
                panel.Children.Add(button2);
                panel.Children.Add(button3);

                Content = panel;
                Content.UpdateLayout();

                Log.Comment("Verify layout for Horizontal orientation:");
                Verify.AreEqual(new Rect(0, 0, 100, 50), LayoutInformation.GetLayoutSlot(button1), "Verify LayoutSlot of button 1 (horizontal)");
                Verify.AreEqual(new Rect(110, 0, 100, 50), LayoutInformation.GetLayoutSlot(button2), "Verify LayoutSlot of button 2 (horizontal)");
                Verify.AreEqual(new Rect(0, 55, 100, 50), LayoutInformation.GetLayoutSlot(button3), "Verify LayoutSlot of button 3 (horizontal, wrapped)");
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Log.Comment("Switch WrapPanel to Vertical orientation");
                panel.Orientation = Orientation.Vertical;
                panel.Width = 400;
                panel.Height = 170; // Should be space for this without wrapping (50x3 + 10x2 spacing = 170)

                Content.UpdateLayout();

                // Remember we use ItemSpacing here still for vertical, not line spacing, so these are still 10 apart
                Log.Comment("Verify layout for Vertical orientation:");
                Verify.AreEqual(new Rect(0, 0, 100, 50), LayoutInformation.GetLayoutSlot(button1), "Verify LayoutSlot of button 1 (vertical)");
                Verify.AreEqual(new Rect(0, 60, 100, 50), LayoutInformation.GetLayoutSlot(button2), "Verify LayoutSlot of button 2 (vertical)");
                Verify.AreEqual(new Rect(0, 120, 100, 50), LayoutInformation.GetLayoutSlot(button3), "Verify LayoutSlot of button 3 (vertical)");
            });
        }

        [TestMethod]
        public void VerifyVariableSizedChildren()
        {
            RunOnUIThread.Execute(() =>
            {
                double width = 220; // Force wrapping with variable sizes
                double height = 400;

                WrapPanel panel = new WrapPanel();
                panel.Width = width;
                panel.Height = height;
                panel.Orientation = Orientation.Horizontal;
                panel.ItemSpacing = 5;
                panel.LineSpacing = 10;

                var button1 = new Button { Content = "Small", Width = 60, Height = 30 };
                var button2 = new Button { Content = "Large", Width = 120, Height = 80 };
                var button3 = new Button { Content = "Medium", Width = 90, Height = 50 };
                var button4 = new Button { Content = "Tiny", Width = 40, Height = 20 };

                // Row 1: button1 (60) + spacing (5) + button2 (120) = 185px ≤ 220px ✓
                // Row 2: button3 would need 185 + 5 + 90 = 280px > 220px ✗ → wraps
                // Row 2: button3 (90) + spacing (5) + button4 (40) = 135px ≤ 220px ✓

                var expectedButton1LayoutSlot = new Rect { X = 0, Y = 0, Width = 60, Height = 80 }; // Height matches button2 (tallest in row 1)
                var expectedButton2LayoutSlot = new Rect { X = 65, Y = 0, Width = 120, Height = 80 }; // 60 + 5 spacing
                var expectedButton3LayoutSlot = new Rect { X = 0, Y = 90, Width = 90, Height = 50 }; // New row: 80 + 10 spacing, height matches button3 (tallest in row 2)
                var expectedButton4LayoutSlot = new Rect { X = 95, Y = 90, Width = 40, Height = 50 }; // Same row as button3, gets row height

                panel.Children.Add(button1);
                panel.Children.Add(button2);
                panel.Children.Add(button3);
                panel.Children.Add(button4);

                Content = panel;
                Content.UpdateLayout();

                Verify.AreEqual(expectedButton1LayoutSlot, LayoutInformation.GetLayoutSlot(button1), "Verify LayoutSlot of small button (row 1)");
                Verify.AreEqual(expectedButton2LayoutSlot, LayoutInformation.GetLayoutSlot(button2), "Verify LayoutSlot of large button (row 1, sets row height)");
                Verify.AreEqual(expectedButton3LayoutSlot, LayoutInformation.GetLayoutSlot(button3), "Verify LayoutSlot of medium button (row 2, sets row height)");
                Verify.AreEqual(expectedButton4LayoutSlot, LayoutInformation.GetLayoutSlot(button4), "Verify LayoutSlot of tiny button (row 2, inherits row height)");
            });
        }

        [TestMethod]
        public void VerifyCollapsedChildFirst()
        {
            RunOnUIThread.Execute(() =>
            {
                double width = 400;
                double height = 200;

                WrapPanel panel = new WrapPanel();
                panel.Width = width;
                panel.Height = height;
                panel.Orientation = Orientation.Horizontal;

                var button1 = new Button { Content = "Button1", Width = 150, Height = 50, Visibility = Visibility.Collapsed };
                var button2 = new Button { Content = "Button2", Width = 100, Height = 50 };
                var button3 = new Button { Content = "Button3", Width = 125, Height = 50 };
                var button4 = new Button { Content = "Button4", Width = 50, Height = 50 };

                // Collapsed first button should not affect layout of visible buttons
                var expectedButton1LayoutSlot = new Rect { X = 0, Y = 0, Width = 0, Height = 0 }; // Collapsed
                var expectedButton2LayoutSlot = new Rect { X = 0, Y = 0, Width = 100, Height = 50 };
                var expectedButton3LayoutSlot = new Rect { X = 100, Y = 0, Width = 125, Height = 50 };
                var expectedButton4LayoutSlot = new Rect { X = 225, Y = 0, Width = 50, Height = 50 };

                panel.Children.Add(button1);
                panel.Children.Add(button2);
                panel.Children.Add(button3);
                panel.Children.Add(button4);

                Content = panel;
                Content.UpdateLayout();

                // Note: Collapsed elements may still have a layout slot but with zero size
                Verify.AreEqual(expectedButton2LayoutSlot, LayoutInformation.GetLayoutSlot(button2), "Verify LayoutSlot of button 2 (first visible)");
                Verify.AreEqual(expectedButton3LayoutSlot, LayoutInformation.GetLayoutSlot(button3), "Verify LayoutSlot of button 3");
                Verify.AreEqual(expectedButton4LayoutSlot, LayoutInformation.GetLayoutSlot(button4), "Verify LayoutSlot of button 4");
            });
        }

        [TestMethod]
        public void VerifyCollapsedChildMiddle()
        {
            RunOnUIThread.Execute(() =>
            {
                double width = 400;
                double height = 200;

                WrapPanel panel = new WrapPanel();
                panel.Width = width;
                panel.Height = height;
                panel.Orientation = Orientation.Horizontal;

                var button1 = new Button { Content = "Button1", Width = 150, Height = 50 };
                var button2 = new Button { Content = "Button2", Width = 100, Height = 50, Visibility = Visibility.Collapsed };
                var button3 = new Button { Content = "Button3", Width = 125, Height = 50 };
                var button4 = new Button { Content = "Button4", Width = 50, Height = 50 };

                // Collapsed middle button should not affect spacing of visible buttons
                var expectedButton1LayoutSlot = new Rect { X = 0, Y = 0, Width = 150, Height = 50 };
                var expectedButton3LayoutSlot = new Rect { X = 150, Y = 0, Width = 125, Height = 50 };
                var expectedButton4LayoutSlot = new Rect { X = 275, Y = 0, Width = 50, Height = 50 };

                panel.Children.Add(button1);
                panel.Children.Add(button2);
                panel.Children.Add(button3);
                panel.Children.Add(button4);

                Content = panel;
                Content.UpdateLayout();

                Verify.AreEqual(expectedButton1LayoutSlot, LayoutInformation.GetLayoutSlot(button1), "Verify LayoutSlot of button 1");
                Verify.AreEqual(expectedButton3LayoutSlot, LayoutInformation.GetLayoutSlot(button3), "Verify LayoutSlot of button 3 (after collapsed)");
                Verify.AreEqual(expectedButton4LayoutSlot, LayoutInformation.GetLayoutSlot(button4), "Verify LayoutSlot of button 4");
            });
        }

        [TestMethod]
        public void VerifyCollapsedChildLast()
        {
            RunOnUIThread.Execute(() =>
            {
                double width = 400;
                double height = 200;

                WrapPanel panel = new WrapPanel();
                panel.Width = width;
                panel.Height = height;
                panel.Orientation = Orientation.Horizontal;

                var button1 = new Button { Content = "Button1", Width = 150, Height = 50 };
                var button2 = new Button { Content = "Button2", Width = 100, Height = 50 };
                var button3 = new Button { Content = "Button3", Width = 125, Height = 50 };
                var button4 = new Button { Content = "Button4", Width = 50, Height = 50, Visibility = Visibility.Collapsed };

                // Collapsed last button should not affect layout of previous buttons
                var expectedButton1LayoutSlot = new Rect { X = 0, Y = 0, Width = 150, Height = 50 };
                var expectedButton2LayoutSlot = new Rect { X = 150, Y = 0, Width = 100, Height = 50 };
                var expectedButton3LayoutSlot = new Rect { X = 250, Y = 0, Width = 125, Height = 50 };

                panel.Children.Add(button1);
                panel.Children.Add(button2);
                panel.Children.Add(button3);
                panel.Children.Add(button4);

                Content = panel;
                Content.UpdateLayout();

                Verify.AreEqual(expectedButton1LayoutSlot, LayoutInformation.GetLayoutSlot(button1), "Verify LayoutSlot of button 1");
                Verify.AreEqual(expectedButton2LayoutSlot, LayoutInformation.GetLayoutSlot(button2), "Verify LayoutSlot of button 2");
                Verify.AreEqual(expectedButton3LayoutSlot, LayoutInformation.GetLayoutSlot(button3), "Verify LayoutSlot of button 3");
            });
        }

        [TestMethod]
        public void VerifyHorizontalLayoutWithUniformSpacing()
        {
            RunOnUIThread.Execute(() =>
            {
                double width = 400;
                double height = 200;

                WrapPanel panel = new WrapPanel();
                panel.Width = width;
                panel.Height = height;
                panel.Orientation = Orientation.Horizontal;
                panel.ItemSpacing = 10;

                var button1 = new Button { Content = "Button1", Width = 100, Height = 50 };
                var button2 = new Button { Content = "Button2", Width = 100, Height = 50 };
                var button3 = new Button { Content = "Button3", Width = 100, Height = 50 };

                // All buttons should fit on one row with spacing
                var expectedButton1LayoutSlot = new Rect { X = 0, Y = 0, Width = 100, Height = 50 };
                var expectedButton2LayoutSlot = new Rect { X = 110, Y = 0, Width = 100, Height = 50 }; // 100 + 10 spacing
                var expectedButton3LayoutSlot = new Rect { X = 220, Y = 0, Width = 100, Height = 50 }; // 210 + 10 spacing

                panel.Children.Add(button1);
                panel.Children.Add(button2);
                panel.Children.Add(button3);

                Content = panel;
                Content.UpdateLayout();

                Verify.AreEqual(expectedButton1LayoutSlot, LayoutInformation.GetLayoutSlot(button1), "Verify LayoutSlot of button 1");
                Verify.AreEqual(expectedButton2LayoutSlot, LayoutInformation.GetLayoutSlot(button2), "Verify LayoutSlot of button 2");
                Verify.AreEqual(expectedButton3LayoutSlot, LayoutInformation.GetLayoutSlot(button3), "Verify LayoutSlot of button 3");
            });
        }

        [TestMethod]
        public void VerifyVerticalLayoutWithUniformSpacing()
        {
            RunOnUIThread.Execute(() =>
            {
                double width = 200;
                double height = 400;

                WrapPanel panel = new WrapPanel();
                panel.Width = width;
                panel.Height = height;
                panel.Orientation = Orientation.Vertical;
                panel.ItemSpacing = 10;

                var button1 = new Button { Content = "Button1", Width = 100, Height = 50 };
                var button2 = new Button { Content = "Button2", Width = 100, Height = 50 };
                var button3 = new Button { Content = "Button3", Width = 100, Height = 50 };

                // All buttons should fit in one column with spacing
                var expectedButton1LayoutSlot = new Rect { X = 0, Y = 0, Width = 100, Height = 50 };
                var expectedButton2LayoutSlot = new Rect { X = 0, Y = 60, Width = 100, Height = 50 }; // 50 + 10 spacing
                var expectedButton3LayoutSlot = new Rect { X = 0, Y = 120, Width = 100, Height = 50 }; // 110 + 10 spacing

                panel.Children.Add(button1);
                panel.Children.Add(button2);
                panel.Children.Add(button3);

                Content = panel;
                Content.UpdateLayout();

                Verify.AreEqual(expectedButton1LayoutSlot, LayoutInformation.GetLayoutSlot(button1), "Verify LayoutSlot of button 1");
                Verify.AreEqual(expectedButton2LayoutSlot, LayoutInformation.GetLayoutSlot(button2), "Verify LayoutSlot of button 2");
                Verify.AreEqual(expectedButton3LayoutSlot, LayoutInformation.GetLayoutSlot(button3), "Verify LayoutSlot of button 3");
            });
        }

        [TestMethod]
        public void VerifyHorizontalLayoutWithSpacingAndPadding()
        {
            RunOnUIThread.Execute(() =>
            {
                double width = 400;
                double height = 200;
                Thickness padding = new Thickness(20);

                WrapPanel panel = new WrapPanel();
                panel.Width = width;
                panel.Height = height;
                panel.Orientation = Orientation.Horizontal;
                panel.ItemSpacing = 10;
                panel.Padding = padding;

                var button1 = new Button { Content = "Button1", Width = 100, Height = 50 };
                var button2 = new Button { Content = "Button2", Width = 100, Height = 50 };
                var button3 = new Button { Content = "Button3", Width = 100, Height = 50 };

                // Buttons should be positioned with padding offset and spacing between them
                var expectedButton1LayoutSlot = new Rect { X = 20, Y = 20, Width = 100, Height = 50 };
                var expectedButton2LayoutSlot = new Rect { X = 130, Y = 20, Width = 100, Height = 50 }; // 20 + 100 + 10 spacing
                var expectedButton3LayoutSlot = new Rect { X = 240, Y = 20, Width = 100, Height = 50 }; // 130 + 100 + 10 spacing

                panel.Children.Add(button1);
                panel.Children.Add(button2);
                panel.Children.Add(button3);

                Content = panel;
                Content.UpdateLayout();

                Verify.AreEqual(expectedButton1LayoutSlot, LayoutInformation.GetLayoutSlot(button1), "Verify LayoutSlot of button 1 with padding and spacing");
                Verify.AreEqual(expectedButton2LayoutSlot, LayoutInformation.GetLayoutSlot(button2), "Verify LayoutSlot of button 2 with padding and spacing");
                Verify.AreEqual(expectedButton3LayoutSlot, LayoutInformation.GetLayoutSlot(button3), "Verify LayoutSlot of button 3 with padding and spacing");
            });
        }

        [TestMethod]
        public void VerifyVerticalLayoutWithSpacingAndPadding()
        {
            RunOnUIThread.Execute(() =>
            {
                double width = 200;
                double height = 400;
                Thickness padding = new Thickness(20);

                WrapPanel panel = new WrapPanel();
                panel.Width = width;
                panel.Height = height;
                panel.Orientation = Orientation.Vertical;
                panel.ItemSpacing = 10;
                panel.Padding = padding;

                var button1 = new Button { Content = "Button1", Width = 100, Height = 50 };
                var button2 = new Button { Content = "Button2", Width = 100, Height = 50 };
                var button3 = new Button { Content = "Button3", Width = 100, Height = 50 };

                // Buttons should be positioned with padding offset and spacing between them
                var expectedButton1LayoutSlot = new Rect { X = 20, Y = 20, Width = 100, Height = 50 };
                var expectedButton2LayoutSlot = new Rect { X = 20, Y = 80, Width = 100, Height = 50 }; // 20 + 50 + 10 spacing
                var expectedButton3LayoutSlot = new Rect { X = 20, Y = 140, Width = 100, Height = 50 }; // 80 + 50 + 10 spacing

                panel.Children.Add(button1);
                panel.Children.Add(button2);
                panel.Children.Add(button3);

                Content = panel;
                Content.UpdateLayout();

                Verify.AreEqual(expectedButton1LayoutSlot, LayoutInformation.GetLayoutSlot(button1), "Verify LayoutSlot of button 1 with padding and spacing");
                Verify.AreEqual(expectedButton2LayoutSlot, LayoutInformation.GetLayoutSlot(button2), "Verify LayoutSlot of button 2 with padding and spacing");
                Verify.AreEqual(expectedButton3LayoutSlot, LayoutInformation.GetLayoutSlot(button3), "Verify LayoutSlot of button 3 with padding and spacing");
            });
        }

        [TestMethod]
        public void VerifyWrappingBehavior()
        {
            RunOnUIThread.Execute(() =>
            {
                double width = 250; // Force wrapping
                double height = 200;

                WrapPanel panel = new WrapPanel();
                panel.Width = width;
                panel.Height = height;
                panel.Orientation = Orientation.Horizontal;

                var button1 = new Button { Content = "Button1", Width = 150, Height = 50 };
                var button2 = new Button { Content = "Button2", Width = 150, Height = 50 };

                // Second button should wrap to new row since total width (300) > panel width (250)
                var expectedButton1LayoutSlot = new Rect { X = 0, Y = 0, Width = 150, Height = 50 };
                var expectedButton2LayoutSlot = new Rect { X = 0, Y = 50, Width = 150, Height = 50 };

                panel.Children.Add(button1);
                panel.Children.Add(button2);

                Content = panel;
                Content.UpdateLayout();

                Verify.AreEqual(expectedButton1LayoutSlot, LayoutInformation.GetLayoutSlot(button1), "Verify LayoutSlot of button 1");
                Verify.AreEqual(expectedButton2LayoutSlot, LayoutInformation.GetLayoutSlot(button2), "Verify LayoutSlot of button 2 (wrapped to new row)");
            });
        }

        [TestMethod]
        public void VerifyVerticalWrappingBehavior()
        {
            RunOnUIThread.Execute(() =>
            {
                double width = 200;
                double height = 120; // Force wrapping

                WrapPanel panel = new WrapPanel();
                panel.Width = width;
                panel.Height = height;
                panel.Orientation = Orientation.Vertical;

                var button1 = new Button { Content = "Button1", Width = 100, Height = 80 };
                var button2 = new Button { Content = "Button2", Width = 100, Height = 80 };

                // Second button should wrap to new column since total height (160) > panel height (120)
                var expectedButton1LayoutSlot = new Rect { X = 0, Y = 0, Width = 100, Height = 80 };
                var expectedButton2LayoutSlot = new Rect { X = 100, Y = 0, Width = 100, Height = 80 };

                panel.Children.Add(button1);
                panel.Children.Add(button2);

                Content = panel;
                Content.UpdateLayout();

                Verify.AreEqual(expectedButton1LayoutSlot, LayoutInformation.GetLayoutSlot(button1), "Verify LayoutSlot of button 1");
                Verify.AreEqual(expectedButton2LayoutSlot, LayoutInformation.GetLayoutSlot(button2), "Verify LayoutSlot of button 2 (wrapped to new column)");
            });
        }
    }
}
