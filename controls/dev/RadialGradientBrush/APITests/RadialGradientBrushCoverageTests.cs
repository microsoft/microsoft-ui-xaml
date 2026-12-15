// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using MUXControlsTestApp.Utilities;

using System;
using System.Globalization;
using System.Numerics;

using Windows.Foundation;
using Windows.UI;
using Microsoft.UI.Composition;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Shapes;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    // Exposes the protected XamlCompositionBrushBase.CompositionBrush that RadialGradientBrush produces.
    internal partial class RadialGradientBrushProbe : RadialGradientBrush
    {
        public CompositionBrush CurrentCompositionBrush => this.CompositionBrush;
    }

    [TestClass]
    public class RadialGradientBrushCoverageTests : ApiTestBase
    {
        private const uint c_maxConnectionTicks = 60;
        private const float c_tolerance = 0.0001f;

        [TestMethod]
        [Description("Changes SpreadMethod on a RadialGradientBrush in use and verifies the composition brush's ExtendMode follows (Pad=Clamp, Repeat=Wrap, Reflect=Mirror, unknown value=Clamp) while its other properties stay unchanged.")]
        public void VerifySpreadMethodChangesUpdateConnectedBrushExtendMode()
        {
            RadialGradientBrushProbe brush = null;

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    brush = CreateBrush();
                    var root = new StackPanel();
                    root.Children.Add(new Rectangle { Width = 100, Height = 80, Fill = brush });
                    Content = root;
                });
                IdleSynchronizer.Wait();

                if (!WaitForConnectionState(brush, true /*isConnected*/, "Brush used by a rendered Rectangle")) return;

                VerifyCompositionBrush(brush, GradientSpreadMethod.Pad, CompositionGradientExtendMode.Clamp, "Default Pad");

                // Every step changes the value, so each one goes through the SpreadMethod change notification.
                var steps = new[]
                {
                    new { SpreadMethod = GradientSpreadMethod.Repeat, ExtendMode = CompositionGradientExtendMode.Wrap },
                    new { SpreadMethod = GradientSpreadMethod.Reflect, ExtendMode = CompositionGradientExtendMode.Mirror },
                    new { SpreadMethod = GradientSpreadMethod.Pad, ExtendMode = CompositionGradientExtendMode.Clamp },
                    new { SpreadMethod = GradientSpreadMethod.Reflect, ExtendMode = CompositionGradientExtendMode.Mirror },
                    new { SpreadMethod = GradientSpreadMethod.Repeat, ExtendMode = CompositionGradientExtendMode.Wrap },
                    // A value outside the GradientSpreadMethod enumeration is rendered like Pad.
                    new { SpreadMethod = (GradientSpreadMethod)42, ExtendMode = CompositionGradientExtendMode.Clamp },
                };

                foreach (var step in steps)
                {
                    RunOnUIThread.Execute(() => brush.SpreadMethod = step.SpreadMethod);
                    VerifyCompositionBrush(brush, step.SpreadMethod, step.ExtendMode, "SpreadMethod=" + step.SpreadMethod);
                }
            }
            finally
            {
                RunOnUIThread.Execute(() => Content = null);
            }
        }

        [TestMethod]
        [Description("Sets SpreadMethod while the RadialGradientBrush is not in use and verifies no composition brush exists until it is used, that the latest value is applied when it is connected, and that a value set while disconnected is applied on reconnection.")]
        public void VerifySpreadMethodAppliedOnConnectAndAfterReconnect()
        {
            RadialGradientBrushProbe brush = null;
            Rectangle rectangle = null;
            StackPanel root = null;

            try
            {
                bool hasBrushBeforeUse = true;
                RunOnUIThread.Execute(() =>
                {
                    brush = CreateBrush();
                    brush.SpreadMethod = GradientSpreadMethod.Reflect;
                    brush.SpreadMethod = GradientSpreadMethod.Repeat;
                    Verify.AreEqual(GradientSpreadMethod.Repeat, brush.SpreadMethod, "SpreadMethod value before use");
                    hasBrushBeforeUse = brush.CurrentCompositionBrush != null;

                    rectangle = new Rectangle { Width = 100, Height = 80 };
                    root = new StackPanel();
                    Content = root;
                });
                Verify.IsFalse(hasBrushBeforeUse, "A RadialGradientBrush that is not in use has no composition brush");
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    rectangle.Fill = brush;
                    root.Children.Add(rectangle);
                });
                IdleSynchronizer.Wait();
                if (!WaitForConnectionState(brush, true /*isConnected*/, "First use")) return;
                VerifyCompositionBrush(brush, GradientSpreadMethod.Repeat, CompositionGradientExtendMode.Wrap, "Repeat set before the first use");

                RunOnUIThread.Execute(() => root.Children.Remove(rectangle));
                IdleSynchronizer.Wait();
                if (!WaitForConnectionState(brush, false /*isConnected*/, "Rectangle removed from the tree")) return;

                bool hasBrushWhileDisconnected = true;
                RunOnUIThread.Execute(() =>
                {
                    brush.SpreadMethod = GradientSpreadMethod.Reflect;
                    hasBrushWhileDisconnected = brush.CurrentCompositionBrush != null;
                });
                Verify.IsFalse(hasBrushWhileDisconnected, "Changing SpreadMethod while not in use does not create a composition brush");

                RunOnUIThread.Execute(() => root.Children.Add(rectangle));
                IdleSynchronizer.Wait();
                if (!WaitForConnectionState(brush, true /*isConnected*/, "Rectangle added back to the tree")) return;
                VerifyCompositionBrush(brush, GradientSpreadMethod.Reflect, CompositionGradientExtendMode.Mirror, "Reflect set while not in use");
            }
            finally
            {
                RunOnUIThread.Execute(() => Content = null);
            }
        }

        // A brush with non-default geometry and two stops, so that unrelated composition properties can be checked.
        private static RadialGradientBrushProbe CreateBrush()
        {
            var brush = new RadialGradientBrushProbe
            {
                Center = new Point(0.25f, 0.75f),
                GradientOrigin = new Point(0.25f, 0.75f),
                RadiusX = 0.3,
                RadiusY = 0.6,
            };
            brush.GradientStops.Add(new GradientStop { Color = Microsoft.UI.Colors.Red, Offset = 0.0 });
            brush.GradientStops.Add(new GradientStop { Color = Microsoft.UI.Colors.Blue, Offset = 1.0 });
            return brush;
        }

        // Ticks the UI thread until the brush has (or no longer has) a composition brush, bounded by c_maxConnectionTicks.
        private static bool WaitForConnectionState(RadialGradientBrushProbe brush, bool isConnected, string step)
        {
            bool reached = false;
            for (uint tick = 0; tick <= c_maxConnectionTicks && !reached; tick++)
            {
                RunOnUIThread.Execute(() => reached = (brush.CurrentCompositionBrush != null) == isConnected);
                if (!reached)
                {
                    CompositionPropertySpy.SynchronouslyTickUIThread(1);
                }
            }

            Verify.IsTrue(reached, step + ": the brush should " + (isConnected ? "have" : "no longer have") + " a composition brush");
            return reached;
        }

        private static void VerifyCompositionBrush(RadialGradientBrushProbe brush, GradientSpreadMethod expectedSpreadMethod, CompositionGradientExtendMode expectedExtendMode, string step)
        {
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(expectedSpreadMethod, brush.SpreadMethod, step + ": SpreadMethod value");

                var compositionBrush = brush.CurrentCompositionBrush as CompositionRadialGradientBrush;
                Verify.IsNotNull(compositionBrush, step + ": the composition brush is a CompositionRadialGradientBrush");
                if (compositionBrush == null)
                {
                    return;
                }

                Verify.AreEqual(expectedExtendMode, compositionBrush.ExtendMode, step + ": ExtendMode");

                // Properties unrelated to SpreadMethod keep the values derived from Center, GradientOrigin, RadiusX/Y and GradientStops.
                VerifyVector(new Vector2(0.25f, 0.75f), compositionBrush.EllipseCenter, step + ": EllipseCenter");
                VerifyVector(new Vector2(0.3f, 0.6f), compositionBrush.EllipseRadius, step + ": EllipseRadius");
                VerifyVector(Vector2.Zero, compositionBrush.GradientOriginOffset, step + ": GradientOriginOffset");
                Verify.AreEqual(CompositionMappingMode.Relative, compositionBrush.MappingMode, step + ": MappingMode");
                Verify.AreEqual(2, compositionBrush.ColorStops.Count, step + ": ColorStops count");
                if (compositionBrush.ColorStops.Count == 2)
                {
                    VerifyStop(compositionBrush.ColorStops[0], Microsoft.UI.Colors.Red, 0.0f, step + ": first stop");
                    VerifyStop(compositionBrush.ColorStops[1], Microsoft.UI.Colors.Blue, 1.0f, step + ": second stop");
                }
            });
        }

        private static void VerifyStop(CompositionColorGradientStop stop, Color expectedColor, float expectedOffset, string message)
        {
            Verify.AreEqual(expectedColor, stop.Color, message + " color");
            Verify.IsTrue(Math.Abs(expectedOffset - stop.Offset) < c_tolerance, message + " offset");
        }

        private static void VerifyVector(Vector2 expected, Vector2 actual, string message)
        {
            Verify.IsTrue(
                Math.Abs(expected.X - actual.X) < c_tolerance && Math.Abs(expected.Y - actual.Y) < c_tolerance,
                message + ": expected " + Format(expected) + ", actual " + Format(actual));
        }

        private static string Format(Vector2 value)
        {
            return "(" + value.X.ToString("0.####", CultureInfo.InvariantCulture) + ", " + value.Y.ToString("0.####", CultureInfo.InvariantCulture) + ")";
        }
    }
}
