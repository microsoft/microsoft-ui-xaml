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
using Microsoft.UI.Xaml.Markup;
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

        [TestMethod]
        [Description("Verifies that a TwoPaneView that gets another template shows both panes in it, although the test holds the Borders of the old one.")]
        public void VerifyNewTemplateShowsBothPanes()
        {
            TwoPaneView twoPaneView = null;
            Button pane1 = null;
            Button pane2 = null;

            RunOnUIThread.Execute(() =>
            {
                pane1 = new Button() { Content = "Pane 1" };
                pane2 = new Button() { Content = "Pane 2" };
                twoPaneView = new TwoPaneView() { Pane1 = pane1, Pane2 = pane2 };
                Content = twoPaneView;
            });

            IdleSynchronizer.Wait();

            Border oldHost1 = null;
            Border oldHost2 = null;
            Exception layoutException = null;
            RunOnUIThread.Execute(() =>
            {
                oldHost1 = VisualTreeHelper.GetParent(pane1) as Border;
                oldHost2 = VisualTreeHelper.GetParent(pane2) as Border;
                Verify.AreSame(pane1, oldHost1?.Child, "A Border of the default template should have Pane1 as its child.");
                Verify.AreSame(pane2, oldHost2?.Child, "A Border of the default template should have Pane2 as its child.");

                twoPaneView.Template = (ControlTemplate)XamlReader.Load(
                    @"<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                                       xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                                       xmlns:controls='using:Microsoft.UI.Xaml.Controls'
                                       TargetType='controls:TwoPaneView'>
                        <StackPanel>
                            <Border x:Name='Pane1Host' Child='{TemplateBinding Pane1}'/>
                            <Border x:Name='Pane2Host' Child='{TemplateBinding Pane2}'/>
                        </StackPanel>
                      </ControlTemplate>");

                try
                {
                    twoPaneView.UpdateLayout();
                }
                catch (Exception e)
                {
                    // A regular layout pass that fails ends the process, so don't let the next one try again.
                    layoutException = e;
                    Content = null;
                }
            });

            Verify.IsNull(layoutException, "The layout pass that applies the new template should not fail: " + layoutException?.Message);
            if (layoutException != null)
            {
                return;
            }

            RunOnUIThread.Execute(() =>
            {
                VerifyMoved(pane1, oldHost1, "Pane1Host");
                VerifyMoved(pane2, oldHost2, "Pane2Host");
            });

            void VerifyMoved(Button pane, Border oldHost, string newHostName)
            {
                Verify.IsNull(oldHost?.Child, "The Border of the old template should have given the pane back.");
                var newHost = VisualTreeHelper.GetParent(pane) as Border;
                Verify.AreEqual(newHostName, newHost?.Name, "The new template should show the pane.");
                Verify.IsTrue(pane.ActualHeight > 0, newHostName + " should show its pane with a height.");
            }
        }
    }
}
