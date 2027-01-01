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
using Microsoft.UI.Xaml.Input;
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
        [Description("Verifies that Tab visits the panes in their on-screen order, also when the panes are swapped.")]
        public void VerifyTabOrderFollowsPanePositions()
        {
            TwoPaneView twoPaneView = null;
            Button before = null;
            Button pane1Button = null;
            Button pane2Button = null;
            Button after = null;

            RunOnUIThread.Execute(() =>
            {
                before = new Button { Content = "Before" };
                pane1Button = new Button { Content = "Pane1" };
                pane2Button = new Button { Content = "Pane2" };
                after = new Button { Content = "After" };
                twoPaneView = new TwoPaneView
                {
                    Width = 300,
                    Height = 200,
                    MinWideModeWidth = 200,
                    MinTallModeHeight = 100,
                    Pane1 = pane1Button,
                    Pane2 = pane2Button
                };

                var panel = new StackPanel();
                panel.Children.Add(before);
                panel.Children.Add(twoPaneView);
                panel.Children.Add(after);
                Content = panel;
            });
            IdleSynchronizer.Wait();

            VerifyTabOrder(twoPaneView, TwoPaneViewMode.Wide, before, pane1Button, pane2Button, after);

            RunOnUIThread.Execute(() => twoPaneView.WideModeConfiguration = TwoPaneViewWideModeConfiguration.RightLeft);
            IdleSynchronizer.Wait();
            VerifyTabOrder(twoPaneView, TwoPaneViewMode.Wide, before, pane2Button, pane1Button, after);

            RunOnUIThread.Execute(() =>
            {
                twoPaneView.TallModeConfiguration = TwoPaneViewTallModeConfiguration.BottomTop;
                twoPaneView.WideModeConfiguration = TwoPaneViewWideModeConfiguration.SinglePane;
            });
            IdleSynchronizer.Wait();
            VerifyTabOrder(twoPaneView, TwoPaneViewMode.Tall, before, pane2Button, pane1Button, after);

            RunOnUIThread.Execute(() => twoPaneView.TallModeConfiguration = TwoPaneViewTallModeConfiguration.TopBottom);
            IdleSynchronizer.Wait();
            VerifyTabOrder(twoPaneView, TwoPaneViewMode.Tall, before, pane1Button, pane2Button, after);
        }

        [TestMethod]
        [Description("Verifies that shrinking a swapped layout moves focus from the hidden pane to the visible pane.")]
        public void VerifyFocusMovesToVisiblePaneWhenSwappedLayoutShrinks()
        {
            TwoPaneView twoPaneView = null;
            Button pane1Button = null;
            Button pane2Button = null;

            RunOnUIThread.Execute(() =>
            {
                pane1Button = new Button { Content = "Pane1" };
                pane2Button = new Button { Content = "Pane2" };
                twoPaneView = new TwoPaneView
                {
                    MinWideModeWidth = 200,
                    MinTallModeHeight = 100,
                    TallModeConfiguration = TwoPaneViewTallModeConfiguration.BottomTop,
                    Pane1 = pane1Button,
                    Pane2 = pane2Button
                };

                var panel = new StackPanel();
                panel.Children.Add(twoPaneView);
                panel.Children.Add(new Button { Content = "After" });
                Content = panel;
            });

            foreach (var mode in new[] { TwoPaneViewMode.Wide, TwoPaneViewMode.Tall })
            {
                foreach (var priority in new[] { TwoPaneViewPriority.Pane2, TwoPaneViewPriority.Pane1 })
                {
                    Button hidden = priority == TwoPaneViewPriority.Pane2 ? pane1Button : pane2Button;
                    Button visible = priority == TwoPaneViewPriority.Pane2 ? pane2Button : pane1Button;

                    RunOnUIThread.Execute(() =>
                    {
                        twoPaneView.PanePriority = priority;
                        twoPaneView.WideModeConfiguration = mode == TwoPaneViewMode.Wide
                            ? TwoPaneViewWideModeConfiguration.RightLeft
                            : TwoPaneViewWideModeConfiguration.SinglePane;
                        twoPaneView.Width = 300;
                        twoPaneView.Height = 200;
                    });
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        Verify.AreEqual(mode, twoPaneView.Mode);
                        Verify.IsTrue(hidden.Focus(FocusState.Keyboard));
                        twoPaneView.Width = 150;
                        twoPaneView.Height = 80;
                    });
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        Verify.AreEqual(TwoPaneViewMode.SinglePane, twoPaneView.Mode);
                        var focused = FocusManager.GetFocusedElement(twoPaneView.XamlRoot) as Button;
                        Verify.AreEqual(visible.Content, focused?.Content, $"Focus after shrinking from {mode} mode with {priority} priority.");
                    });
                }
            }
        }

        // Moves focus with Tab through the expected elements, then back with Shift+Tab.
        private void VerifyTabOrder(TwoPaneView twoPaneView, TwoPaneViewMode mode, params Button[] expected)
        {
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(mode, twoPaneView.Mode);
                var options = new FindNextElementOptions { SearchRoot = twoPaneView.XamlRoot.Content };
                Verify.IsTrue(expected[0].Focus(FocusState.Keyboard));

                for (int i = 1; i < expected.Length; i++)
                {
                    Verify.IsTrue(FocusManager.TryMoveFocus(FocusNavigationDirection.Next, options));
                    var focused = FocusManager.GetFocusedElement(twoPaneView.XamlRoot) as Button;
                    Verify.AreEqual(expected[i].Content, focused?.Content, $"Tab number {i} in {mode} mode.");
                }

                for (int i = expected.Length - 2; i >= 0; i--)
                {
                    Verify.IsTrue(FocusManager.TryMoveFocus(FocusNavigationDirection.Previous, options));
                    var focused = FocusManager.GetFocusedElement(twoPaneView.XamlRoot) as Button;
                    Verify.AreEqual(expected[i].Content, focused?.Content, $"Shift+Tab back to position {i} in {mode} mode.");
                }
            });
        }
    }
}
