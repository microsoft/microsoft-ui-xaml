// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections.Generic;
using System.Threading;
using Common;
using Microsoft.UI.Xaml.Controls;
using MUXControlsTestApp.Utilities;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation.Provider;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Shapes;
using Microsoft.UI.Xaml.Markup;
using Windows.UI.ViewManagement;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    [TestClass]
    public class ExpanderTests : ApiTestBase
    {
        [TestMethod]
        [TestProperty("BVT", "True")]
        public void ExpanderAutomationPeerTest()
        {
            RunOnUIThread.Execute(() =>
            {
                var root = (StackPanel)XamlReader.Load(
    @"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' 
                             xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                             xmlns:primitives='using:Microsoft.UI.Xaml.Controls.Primitives'
                             xmlns:controls='using:Microsoft.UI.Xaml.Controls'> 
                             <controls:Expander x:Name ='ExpandedExpander' AutomationProperties.Name='ExpandedExpander' IsExpanded='True' Margin='12' HorizontalAlignment='Left'>
                                <controls:Expander.Header>
                                    <Grid>
                                        <Grid.ColumnDefinitions>
                                            <ColumnDefinition />
                                            <ColumnDefinition Width='80'/>
                                        </Grid.ColumnDefinitions>
                                        <StackPanel Margin='0,14,0,16'>
                                            <TextBlock AutomationProperties.Name='test' Text='This expander is expanded by default.'  Margin='0,0,0,4' />
                                            <TextBlock Text='This is the second line of text.' />
                                        </StackPanel>
                                        <ToggleSwitch Grid.Column='1'/>
                                    </Grid>
                                </controls:Expander.Header>
                                <Button AutomationProperties.AutomationId = 'ExpandedExpanderContent'> Content </Button>
                             </controls:Expander>
                                    </StackPanel>");

                Content = root;
                Content.UpdateLayout();

                var expander = VisualTreeHelper.GetChild(root, 0) as Expander;

                expander.IsExpanded = true;
                Content.UpdateLayout();

                var grid = VisualTreeHelper.GetChild(expander, 0);
                var toggleButton = VisualTreeHelper.GetChild(grid, 0);
                var toggleButtonGrid = VisualTreeHelper.GetChild(toggleButton, 0);
                var contentPresenter = VisualTreeHelper.GetChild(toggleButtonGrid, 0);
                var grid2 = VisualTreeHelper.GetChild(contentPresenter, 0);
                var stackPanel = VisualTreeHelper.GetChild(grid2, 0);
                var textBlock1 = VisualTreeHelper.GetChild(stackPanel, 0) as TextBlock;
                var textBlock2 = VisualTreeHelper.GetChild(stackPanel, 1) as TextBlock;
                var toggleSwitch = VisualTreeHelper.GetChild(grid2, 1) as ToggleSwitch;

                var border = VisualTreeHelper.GetChild(grid, 1);
                var expanderContentBorder = VisualTreeHelper.GetChild(border, 0);
                var expanderContentContentPresenter = VisualTreeHelper.GetChild(expanderContentBorder, 0);
                var button = VisualTreeHelper.GetChild(expanderContentContentPresenter, 0) as Button;

                Verify.AreEqual("ExpandedExpander", AutomationProperties.GetName(expander));

                // Verify ExpandedExpander header content are included in the accessibility tree
                Verify.AreEqual(AutomationProperties.GetAccessibilityView(textBlock1), AccessibilityView.Content);
                Verify.AreEqual(AutomationProperties.GetAccessibilityView(textBlock2), AccessibilityView.Content);
                Verify.AreEqual(AutomationProperties.GetAccessibilityView(toggleSwitch), AccessibilityView.Content);

                // Verify ExpandedExpander content is included in the accessibility tree
                Verify.AreEqual(AutomationProperties.GetAccessibilityView(button), AccessibilityView.Content);

                expander.IsExpanded = false;
                Content.UpdateLayout();

                // Verify ExpandedExpander content is not included in the accessibility tree and not readable once collapsed
                Verify.AreNotEqual(AutomationProperties.GetAccessibilityView(button), AccessibilityView.Raw);
            });
        }

        [TestMethod]
        public void ExpandedEventFiresAfterExpandTransitionForDownAndUp()
        {
            bool animationsEnabled = new UISettings().AnimationsEnabled;

            foreach (var direction in new[] { ExpandDirection.Down, ExpandDirection.Up })
            {
                Log.Comment($"Testing Expanded event with ExpandDirection={direction}, AnimationsEnabled={animationsEnabled}");

                Expander expander = null;
                var events = new List<string>();
                using var expandedSignal = new ManualResetEvent(false);
                Visibility contentVisibilityAtExpanded = Visibility.Collapsed;
                double translateYAtExpanded = double.NaN;

                RunOnUIThread.Execute(() =>
                {
                    expander = new Expander
                    {
                        Header = $"Header {direction}",
                        Content = new Border { Height = 80, Width = 200 },
                        ExpandDirection = direction,
                        IsExpanded = false
                    };

                    expander.Expanding += (s, e) => events.Add("Expanding");
                    expander.Expanded += (s, e) =>
                    {
                        events.Add("Expanded");
                        if (VisualTreeUtils.FindVisualChildByName(expander, "ExpanderContent") is Border contentBorder)
                        {
                            contentVisibilityAtExpanded = contentBorder.Visibility;
                            if (contentBorder.RenderTransform is CompositeTransform transform)
                            {
                                translateYAtExpanded = transform.TranslateY;
                            }
                        }
                        expandedSignal.Set();
                    };
                    expander.Collapsed += (s, e) => events.Add("Collapsed");

                    Content = expander;
                    Content.UpdateLayout();
                });

                IdleSynchronizer.Wait();

                bool expandedFiredSynchronously = false;
                RunOnUIThread.Execute(() =>
                {
                    expander.IsExpanded = true;
                    Verify.AreEqual(1, events.Count >= 1 && events[0] == "Expanding" ? 1 : 0, "Expanding should fire synchronously");
                    expandedFiredSynchronously = events.Contains("Expanded");
                });

                if (animationsEnabled)
                {
                    Verify.IsFalse(expandedFiredSynchronously, $"Expanded should wait for the expand storyboard transition ({direction})");
                }
                else
                {
                    Verify.IsTrue(expandedFiredSynchronously, $"Expanded should fire immediately when animations are disabled ({direction})");
                }

                Verify.IsTrue(expandedSignal.WaitOne(TimeSpan.FromSeconds(5)), $"Expanded event did not fire within timeout ({direction})");
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(2, events.Count, $"Expected Expanding then Expanded ({direction})");
                    Verify.AreEqual("Expanding", events[0]);
                    Verify.AreEqual("Expanded", events[1]);
                    Verify.AreEqual(Visibility.Visible, contentVisibilityAtExpanded, $"ExpanderContent should be visible when Expanded fires ({direction})");
                    Verify.AreEqual(0.0, translateYAtExpanded, $"ExpanderContent TranslateY should reach 0 when Expanded fires ({direction})");

                    expander.IsExpanded = false;
                    Verify.AreEqual(3, events.Count, $"Collapsed should fire on collapse ({direction})");
                    Verify.AreEqual("Collapsed", events[2]);

                    Content = null;
                });

                IdleSynchronizer.Wait();
            }
        }

        [TestMethod]
        public void ExpandedEventCancelledOnRapidToggleBeforeAnimationCompletes()
        {
            bool animationsEnabled = new UISettings().AnimationsEnabled;
            Expander expander = null;
            int expandingCount = 0;
            int expandedCount = 0;
            int collapsedCount = 0;
            using var secondExpandedSignal = new ManualResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                expander = new Expander
                {
                    Header = "Rapid toggle",
                    Content = new Border { Height = 100, Width = 200 },
                    IsExpanded = false
                };
                expander.Expanding += (s, e) => expandingCount++;
                expander.Expanded += (s, e) =>
                {
                    expandedCount++;
                    secondExpandedSignal.Set();
                };
                expander.Collapsed += (s, e) => collapsedCount++;

                Content = expander;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                expander.IsExpanded = true;
                expander.IsExpanded = false;
            });

            // Wait past the 333ms expand storyboard duration to ensure cancelled expand never fires Expanded.
            Thread.Sleep(600);
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(1, expandingCount, "Expanding should have fired once");
                Verify.AreEqual(1, collapsedCount, "Collapsed should have fired once");
                if (animationsEnabled)
                {
                    Verify.AreEqual(0, expandedCount, "Expanded must not fire when collapsed before expand animation completes");
                }

                // Subsequent expand should still complete and raise Expanded once.
                secondExpandedSignal.Reset();
                expander.IsExpanded = true;
            });

            Verify.IsTrue(secondExpandedSignal.WaitOne(TimeSpan.FromSeconds(5)), "Expanded should fire for the subsequent completed expansion");
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(2, expandingCount);
                Verify.AreEqual(animationsEnabled ? 1 : 2, expandedCount);
                Content = null;
            });

            IdleSynchronizer.Wait();
        }

        [TestMethod]
        public void ExpandedEventFiresBeforeApplyTemplateAndNotDuplicatedOnLoad()
        {
            Expander expander = null;
            int expandingCount = 0;
            int expandedCount = 0;

            RunOnUIThread.Execute(() =>
            {
                expander = new Expander
                {
                    Header = "Pre-template",
                    Content = new TextBlock { Text = "Body" }
                };
                expander.Expanding += (s, e) => expandingCount++;
                expander.Expanded += (s, e) => expandedCount++;

                // Toggle before template application
                expander.IsExpanded = true;

                Verify.AreEqual(1, expandingCount, "Expanding should fire before OnApplyTemplate");
                Verify.AreEqual(1, expandedCount, "Expanded should fire immediately when no template/storyboard exists");

                Content = expander;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(1, expandingCount, "OnApplyTemplate must not re-raise Expanding");
                Verify.AreEqual(1, expandedCount, "OnApplyTemplate must not re-raise Expanded");
                Content = null;
            });

            IdleSynchronizer.Wait();
        }

        [TestMethod]
        public void ExpandedEventFiresWithCustomTemplateWithoutStoryboards()
        {
            Expander expander = null;
            int expandingCount = 0;
            int expandedCount = 0;
            int collapsedCount = 0;

            RunOnUIThread.Execute(() =>
            {
                expander = new Expander
                {
                    Header = "Custom",
                    Content = new TextBlock { Text = "Custom body" },
                    IsExpanded = false,
                    Template = (ControlTemplate)XamlReader.Load(
                        @"<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                                           xmlns:controls='using:Microsoft.UI.Xaml.Controls'
                                           TargetType='controls:Expander'>
                            <StackPanel>
                                <ContentPresenter Content='{TemplateBinding Header}'/>
                                <ContentPresenter Content='{TemplateBinding Content}'/>
                            </StackPanel>
                          </ControlTemplate>")
                };
                expander.Expanding += (s, e) => expandingCount++;
                expander.Expanded += (s, e) => expandedCount++;
                expander.Collapsed += (s, e) => collapsedCount++;

                Content = expander;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                expander.IsExpanded = true;
                Verify.AreEqual(1, expandingCount, "Expanding should fire for custom template");
                Verify.AreEqual(1, expandedCount, "Expanded should fire immediately when custom template has no ExpandStates storyboard");

                expander.IsExpanded = false;
                Verify.AreEqual(1, collapsedCount, "Collapsed should fire for custom template");

                Content = null;
            });

            IdleSynchronizer.Wait();
        }

        [TestMethod]
        public void ExpandedEventNotRaisedWhenExpandingHandlerResetsIsExpanded()
        {
            Expander expander = null;
            int expandingCount = 0;
            int expandedCount = 0;
            int collapsedCount = 0;

            RunOnUIThread.Execute(() =>
            {
                expander = new Expander
                {
                    Header = "Re-entrant",
                    Content = new Border { Height = 80, Width = 200 },
                    IsExpanded = false
                };
                expander.Expanding += (s, e) =>
                {
                    expandingCount++;
                    s.IsExpanded = false;
                };
                expander.Expanded += (s, e) => expandedCount++;
                expander.Collapsed += (s, e) => collapsedCount++;

                Content = expander;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                expander.IsExpanded = true;
            });

            Thread.Sleep(500);
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(expander.IsExpanded, "IsExpanded should remain false after Expanding handler reset it");
                Verify.AreEqual(1, expandingCount, "Expanding should have fired once");
                Verify.AreEqual(1, collapsedCount, "Collapsed should have fired once");
                Verify.AreEqual(0, expandedCount, "Expanded must not fire when Expanding handler resets IsExpanded to false");
                Content = null;
            });

            IdleSynchronizer.Wait();
        }
    }
}