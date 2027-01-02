// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using MUXControlsTestApp.Utilities;

using System;
using System.Numerics;
using System.Threading;

using Windows.Foundation;
using Windows.UI;
using Microsoft.UI.Composition;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Hosting;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Shapes;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    [TestClass]
    public class TwoPaneViewTests : ApiTestBase
    {
        [TestMethod]
        public void LifecycleRegression_PaneLayoutAfterReentry()
        {
            TwoPaneView view = null;
            Grid host = null;
            Grid pane1 = null;
            Grid pane2 = null;
            RunOnUIThread.Execute(() =>
            {
                pane1 = new Grid();
                pane2 = new Grid();
                view = new TwoPaneView
                {
                    Width = 400, Height = 200, MinWideModeWidth = 0,
                    Pane1 = pane1, Pane2 = pane2,
                    Pane1Length = new GridLength(1, GridUnitType.Star),
                    Pane2Length = new GridLength(1, GridUnitType.Star)
                };
                host = new Grid { Children = { view } };
                Content = host;
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                VerifyPaneSizes(200);
                host.Children.Remove(view);
                host.Children.Add(view);
                view.Width = 600;
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                VerifyPaneSizes(300);
                host.Children.Remove(view);
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                view.Width = 500;
                view.WideModeConfiguration = TwoPaneViewWideModeConfiguration.RightLeft;
                host.Children.Add(view);
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                VerifyPaneSizes(250);
                Verify.IsGreaterThan(pane1.TransformToVisual(view).TransformPoint(new Point()).X,
                    pane2.TransformToVisual(view).TransformPoint(new Point()).X);
            });

            void VerifyPaneSizes(double width)
            {
                Verify.AreEqual(TwoPaneViewMode.Wide, view.Mode);
                Verify.AreEqual(width, pane1.ActualWidth);
                Verify.AreEqual(width, pane2.ActualWidth);
                Verify.AreEqual(200.0, pane1.ActualHeight);
                Verify.AreEqual(200.0, pane2.ActualHeight);
            }
        }

        private const double c_defaultMinWideModeWidth = 641.0;
        private const double c_defaultMinTallModeHeight = 641.0;

        [TestMethod]
        [Description("Verifies the TwoPaneView default properties.")]
        public void VerifyDefaultsAndBasicSetting()
        {
            TwoPaneView twoPaneView = null;
            UIElement pane1 = null;
            UIElement pane2 = null;

            RunOnUIThread.Execute(() =>
            {
                pane1 = new Grid();
                pane2 = new Grid();

                twoPaneView = new TwoPaneView();
                Verify.IsNotNull(twoPaneView);

                // Verify Defaults
                Verify.IsNull(twoPaneView.Pane1);
                Verify.IsNull(twoPaneView.Pane2);
                Verify.AreEqual(TwoPaneViewPriority.Pane1, twoPaneView.PanePriority);
                Verify.AreEqual(TwoPaneViewMode.SinglePane, twoPaneView.Mode);
                Verify.AreEqual(TwoPaneViewWideModeConfiguration.LeftRight, twoPaneView.WideModeConfiguration);
                Verify.AreEqual(TwoPaneViewTallModeConfiguration.TopBottom, twoPaneView.TallModeConfiguration);
                Verify.AreEqual(c_defaultMinWideModeWidth, twoPaneView.MinWideModeWidth);
                Verify.AreEqual(c_defaultMinTallModeHeight, twoPaneView.MinTallModeHeight);

                // Verify basic setters
                twoPaneView.Pane1 = pane1;
                twoPaneView.Pane2 = pane2;
                twoPaneView.PanePriority = TwoPaneViewPriority.Pane2;
                twoPaneView.WideModeConfiguration = TwoPaneViewWideModeConfiguration.RightLeft;
                twoPaneView.TallModeConfiguration = TwoPaneViewTallModeConfiguration.BottomTop;
                twoPaneView.MinWideModeWidth = 500;
                twoPaneView.MinTallModeHeight = 700;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(pane1, twoPaneView.Pane1);
                Verify.AreEqual(pane2, twoPaneView.Pane2);
                Verify.AreEqual(TwoPaneViewPriority.Pane2, twoPaneView.PanePriority);
                Verify.AreEqual(TwoPaneViewWideModeConfiguration.RightLeft, twoPaneView.WideModeConfiguration);
                Verify.AreEqual(TwoPaneViewTallModeConfiguration.BottomTop, twoPaneView.TallModeConfiguration);
                Verify.AreEqual(500, twoPaneView.MinWideModeWidth);
                Verify.AreEqual(700, twoPaneView.MinTallModeHeight);

                // Verify nullable values
                twoPaneView.Pane1 = null;
                twoPaneView.Pane2 = null;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(twoPaneView.Pane1);
                Verify.IsNull(twoPaneView.Pane2);
            });
        }
    }
}
