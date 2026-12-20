// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using MUXControlsTestApp.Utilities;
using System;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;
using Common;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    // Tests for the shape of TabView's tabs. Not in TabViewTests, which is disabled (#40853867).
    [TestClass]
    public class TabViewItemShapeTests : ApiTestBase
    {
        // The tab's shape (TabViewTemplateSettings.TabGeometry, the selected tab's background) is the outline of its size:
        // a 4px curve out at the bottom left, the top corners of OverlayCornerRadius, and a 4px curve out at the bottom
        // right. It follows the tab's size.
        [TestMethod]
        public void VerifyTabGeometryFollowsTabSize()
        {
            TabView tabView = null;
            RunOnUIThread.Execute(() =>
            {
                tabView = new TabView { Width = 800, HorizontalAlignment = HorizontalAlignment.Left };
                for (int index = 0; index < 3; index++)
                {
                    tabView.TabItems.Add(new TabViewItem { Header = "Tab " + index });
                }
                tabView.SelectedIndex = 1;
                Content = tabView;
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() => VerifyTabGeometries(tabView));

            RunOnUIThread.Execute(() => tabView.Width = 500);
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() => VerifyTabGeometries(tabView));
        }

        private static void VerifyTabGeometries(TabView tabView)
        {
            var radius = (CornerRadius)Application.Current.Resources["OverlayCornerRadius"];
            foreach (TabViewItem tab in tabView.TabItems)
            {
                var geometry = tab.TabViewTemplateSettings.TabGeometry as PathGeometry;
                Verify.IsNotNull(geometry, "The tab geometry is a PathGeometry");
                Verify.AreEqual(FillRule.Nonzero, geometry.FillRule);
                Verify.AreEqual(1, geometry.Figures.Count);
                var figure = geometry.Figures[0];
                Verify.IsTrue(figure.IsClosed, "The outline is closed");
                Verify.IsTrue(figure.IsFilled, "The outline is filled");

                double height = tab.ActualHeight, width = tab.ActualWidth, left = radius.TopLeft, right = radius.TopRight;
                Log.Comment($"{tab.Header}: {width}x{height}");
                VerifyPoint(figure.StartPoint, 0, height);
                Verify.AreEqual(7, figure.Segments.Count);
                VerifyArc(figure.Segments[0], 4, height - 4, 4, SweepDirection.Counterclockwise);
                VerifyLine(figure.Segments[1], 4, left);
                VerifyArc(figure.Segments[2], 4 + left, 0, left, SweepDirection.Clockwise);
                VerifyLine(figure.Segments[3], 4 + width - right, 0);
                VerifyArc(figure.Segments[4], 4 + width, right, right, SweepDirection.Clockwise);
                VerifyLine(figure.Segments[5], 4 + width, height - 4);
                VerifyArc(figure.Segments[6], 8 + width, height, 4, SweepDirection.Counterclockwise);
            }
        }

        private static void VerifyPoint(global::Windows.Foundation.Point point, double x, double y)
        {
            Verify.IsLessThan(Math.Abs(point.X - x), 0.01, $"X {point.X} is {x}");
            Verify.IsLessThan(Math.Abs(point.Y - y), 0.01, $"Y {point.Y} is {y}");
        }

        private static void VerifyLine(PathSegment segment, double x, double y)
        {
            var line = segment as LineSegment;
            Verify.IsNotNull(line, "The segment is a line");
            VerifyPoint(line.Point, x, y);
        }

        private static void VerifyArc(PathSegment segment, double x, double y, double radius, SweepDirection sweepDirection)
        {
            var arc = segment as ArcSegment;
            Verify.IsNotNull(arc, "The segment is an arc");
            VerifyPoint(arc.Point, x, y);
            Verify.IsLessThan(Math.Abs(arc.Size.Width - radius), 0.01, "Arc width");
            Verify.IsLessThan(Math.Abs(arc.Size.Height - radius), 0.01, "Arc height");
            Verify.AreEqual(0.0, arc.RotationAngle);
            Verify.IsFalse(arc.IsLargeArc);
            Verify.AreEqual(sweepDirection, arc.SweepDirection);
        }
    }
}
