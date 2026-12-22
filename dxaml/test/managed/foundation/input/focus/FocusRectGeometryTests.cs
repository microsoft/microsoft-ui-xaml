// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Linq;
using System.Threading.Tasks;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Media.Imaging;
using Microsoft.UI.Xaml.Tests.Common;
using Private.Infrastructure;
using WEX.TestExecution;
using WEX.TestExecution.Markup;
using Windows.Foundation;
using Windows.Storage.Streams;

namespace Microsoft.UI.Xaml.Tests.Focus
{
    public partial class FocusRectTests
    {
        [TestMethod]
        public void TransformToVisualPreservesPerspectiveAndSingularReverseMapping()
        {
            using (new TestCleanupWrapper())
            {
                Canvas parent = null;
                Border child = null;
                UIExecutor.Execute(() =>
                {
                    parent = new Canvas();
                    child = new Border { Width = 80, Height = 40 };
                    parent.Children.Add(child);
                    TestServices.WindowHelper.WindowContent = parent;
                });
                TestServices.WindowHelper.WaitForIdle();
                UIExecutor.Execute(() =>
                {
                    var point = new Point(10, 8);
                    child.Projection = new PlaneProjection { RotationY = 37 };
                    var projection = child.TransformToVisual(parent);
                    Verify.IsFalse(projection is MatrixTransform);
                    var projected = projection.TransformPoint(point);
                    Verify.IsTrue(Math.Abs(projected.X - point.X) > 1);
                    var restored = parent.TransformToVisual(child).TransformPoint(projected);
                    Verify.IsTrue(Math.Abs(restored.X - point.X) < 0.01 && Math.Abs(restored.Y - point.Y) < 0.01);

                    child.Projection = null;
                    child.RenderTransform = new ScaleTransform { ScaleX = 0 };
                    var reverse = parent.TransformToVisual(child);
                    Verify.IsTrue(reverse is MatrixTransform);
                    Verify.AreEqual(point, reverse.TransformPoint(point));
                });
            }
        }

        [TestMethod]
        public async Task KeyboardFocusBorderTracksTransformedAndClippedContent()
        {
            using (new TestCleanupWrapper())
            {
                TestServices.WindowHelper.SetWindowSizeOverrideWithScale(new Size(300, 240), 1.0f);
                Grid root = null;
                Button first = null, second = null;
                ScrollViewer viewer = null;
                Canvas content = null;
                UIExecutor.Execute(() =>
                {
                    root = (Grid)XamlReader.Load(@"
                        <Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                              xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                              Width='240' Height='180' Background='Black'>
                          <Grid.Resources>
                            <Style TargetType='Button'>
                              <Setter Property='UseSystemFocusVisuals' Value='True'/>
                              <Setter Property='FocusVisualMargin' Value='0'/>
                              <Setter Property='FocusVisualPrimaryBrush' Value='Red'/>
                              <Setter Property='FocusVisualPrimaryThickness' Value='3'/>
                              <Setter Property='FocusVisualSecondaryThickness' Value='0'/>
                              <Setter Property='Template'>
                                <Setter.Value><ControlTemplate TargetType='Button'><Border Background='Blue'/></ControlTemplate></Setter.Value>
                              </Setter>
                            </Style>
                          </Grid.Resources>
                          <ScrollViewer x:Name='Viewer' HorizontalScrollBarVisibility='Disabled' VerticalScrollBarVisibility='Hidden'>
                            <Canvas x:Name='ContentCanvas' Width='240' Height='480'>
                              <Button x:Name='First' Canvas.Left='30' Canvas.Top='50' Width='80' Height='40' RenderTransformOrigin='0,0'/>
                              <Button x:Name='Second' Canvas.Left='15' Canvas.Top='120' Width='60' Height='36'/>
                            </Canvas>
                          </ScrollViewer>
                        </Grid>");
                    first = (Button)root.FindName("First");
                    second = (Button)root.FindName("Second");
                    viewer = (ScrollViewer)root.FindName("Viewer");
                    content = (Canvas)root.FindName("ContentCanvas");
                    TestServices.WindowHelper.WindowContent = root;
                });
                TestServices.WindowHelper.WaitForIdle();
                UIExecutor.Execute(() => Verify.IsTrue(first.Focus(FocusState.Keyboard)));
                await VerifyFocusBorder(root, first, 30, 50, 80, 40);
                await VerifyFocusBorder(root, first, 30, 50, 80, 40);

                UIExecutor.Execute(() =>
                {
                    Canvas.SetLeft(first, 80);
                    Canvas.SetTop(first, 60);
                    first.RenderTransform = new RotateTransform { Angle = 30 };
                });
                await VerifyFocusBorder(root, first, 0, 0, 80, 40, boundsInElementSpace: true);

                UIExecutor.Execute(() =>
                {
                    first.RenderTransform = null;
                    // The Y tilt introduces perspective; the Z rotation makes the four-corner bounds observable.
                    content.Projection = new PlaneProjection
                    {
                        CenterOfRotationY = 0.2, RotationY = 35, RotationZ = 20
                    };
                    Verify.IsFalse(first.TransformToVisual(root) is MatrixTransform, "Projected content needs the general transform");
                });
                await VerifyFocusBorder(root, first, 0, 0, 80, 40, boundsInElementSpace: true);

                UIExecutor.Execute(() =>
                {
                    content.Projection = null;
                    Canvas.SetLeft(first, 54);
                    Canvas.SetTop(first, 62);
                    first.RenderTransform = new ScaleTransform { ScaleX = 1.5, ScaleY = 1.25 };
                });
                await VerifyFocusBorder(root, first, 54, 62, 120, 50);

                UIExecutor.Execute(() => viewer.ChangeView(null, 24, null, disableAnimation: true));
                await VerifyFocusBorder(root, first, 54, 38, 120, 50);

                UIExecutor.Execute(() => content.Clip = new RectangleGeometry { Rect = new Rect(0, 0, 144, 480) });
                await VerifyFocusBorder(root, first, 54, 38, 90, 50);
                TestServices.WindowHelper.SetWindowSizeOverrideWithScale(new Size(300, 240), 1.25f);
                await VerifyFocusBorder(root, first, 54, 38, 90, 50);
                UIExecutor.Execute(() => Verify.AreEqual(1.25, root.XamlRoot.RasterizationScale));
                UIExecutor.Execute(() => Verify.IsTrue(second.Focus(FocusState.Keyboard)));
                await VerifyFocusBorder(root, second, 15, 96, 60, 36);
                UIExecutor.Execute(() => Verify.IsFalse(FrameworkElementAutomationPeer.CreatePeerForElement(first).HasKeyboardFocus()));
            }
        }

        private static Rect BoundsOfCorners(GeneralTransform transform, Rect rect)
        {
            var points = new[]
            {
                transform.TransformPoint(new Point(rect.Left, rect.Top)),
                transform.TransformPoint(new Point(rect.Right, rect.Top)),
                transform.TransformPoint(new Point(rect.Left, rect.Bottom)),
                transform.TransformPoint(new Point(rect.Right, rect.Bottom))
            };
            return new Rect(new Point(points.Min(p => p.X), points.Min(p => p.Y)),
                new Point(points.Max(p => p.X), points.Max(p => p.Y)));
        }

        private static async Task VerifyFocusBorder(Grid root, Button focused, int x, int y, int width, int height, bool boundsInElementSpace = false)
        {
            TestServices.WindowHelper.WaitForIdle();
            TestServices.WindowHelper.SynchronouslyTickUIThread(2);
            await UIExecutor.ExecuteAsync(async () =>
            {
                Verify.AreEqual(focused, FocusManager.GetFocusedElement(root.XamlRoot));
                Verify.IsTrue(FrameworkElementAutomationPeer.CreatePeerForElement(focused).HasKeyboardFocus());
                Rect expected = new Rect(x, y, width, height);
                GeneralTransform toRoot = null;
                if (boundsInElementSpace)
                {
                    // Bound the four points in root space, then bound that rectangle's four points in element space.
                    toRoot = focused.TransformToVisual(root);
                    Rect inRoot = BoundsOfCorners(toRoot, expected);
                    expected = BoundsOfCorners(root.TransformToVisual(focused), inRoot);
                }
                var bitmap = new RenderTargetBitmap();
                await bitmap.RenderAsync(root);
                var buffer = await bitmap.GetPixelsAsync();
                var pixels = new byte[buffer.Length];
                using (var reader = DataReader.FromBuffer(buffer))
                {
                    reader.ReadBytes(pixels);
                }

                bool IsBorder(double column, double row)
                {
                    var point = new Point(column + 0.5, row + 0.5);
                    point = toRoot?.TransformPoint(point) ?? point;
                    int px = (int)(point.X * bitmap.PixelWidth / root.ActualWidth);
                    int py = (int)(point.Y * bitmap.PixelHeight / root.ActualHeight);
                    int i = 4 * (py * bitmap.PixelWidth + px);
                    return pixels[i] < 32 && pixels[i + 1] < 32 && pixels[i + 2] > 223;
                }

                Verify.IsTrue(bitmap.PixelWidth > 0 && bitmap.PixelHeight > 0);
                double cx = expected.X + expected.Width / 2, cy = expected.Y + expected.Height / 2;
                // In particular, a clipped right edge must be nudged inward, not just cut off.
                Verify.IsTrue(IsBorder(expected.Left + 1, cy) && IsBorder(expected.Right - 2, cy), "Left and right focus strokes");
                Verify.IsTrue(IsBorder(cx, expected.Top + 1) && IsBorder(cx, expected.Bottom - 2), "Top and bottom focus strokes");
                Verify.IsFalse(IsBorder(expected.Left - 1, cy) || IsBorder(expected.Right, cy) ||
                    IsBorder(cx, expected.Top - 1) || IsBorder(cx, expected.Bottom) || IsBorder(cx, cy), "Outside and inside the focus strokes");
            });
        }
    }
}
