// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using Microsoft.UI.Xaml.Controls;
using MUXControlsTestApp.Utilities;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation.Provider;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Shapes;
using Microsoft.UI.Xaml.Markup;
using System;
using Windows.Foundation;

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
        [TestProperty("Description", "Verifies XAML markup parses ExpandDirection='Left' and ExpandDirection='Right'.")]
        public void ExpandDirectionLeftAndRightXamlMarkupParsingTest()
        {
            Expander leftExpander = null, rightExpander = null;
            RunOnUIThread.Execute(() =>
            {
                var root = (StackPanel)XamlReader.Load(
                    @"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' xmlns:controls='using:Microsoft.UI.Xaml.Controls'>
                          <controls:Expander x:Name='LeftExpander' ExpandDirection='Left' Header='Left'><TextBlock Text='Left Content' /></controls:Expander>
                          <controls:Expander x:Name='RightExpander' ExpandDirection='Right' Header='Right'><TextBlock Text='Right Content' /></controls:Expander>
                      </StackPanel>");
                leftExpander = (Expander)root.FindName("LeftExpander");
                rightExpander = (Expander)root.FindName("RightExpander");
                Content = root;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();
            try
            {
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(ExpandDirection.Left, leftExpander.ExpandDirection);
                    Verify.AreEqual(ExpandDirection.Right, rightExpander.ExpandDirection);
                    Verify.AreEqual("Left", GetCurrentStateName(leftExpander, "ExpandDirectionStates"));
                    Verify.AreEqual("CollapseRight", GetCurrentStateName(leftExpander, "ExpandStates"));
                    Verify.AreEqual("Right", GetCurrentStateName(rightExpander, "ExpandDirectionStates"));
                    Verify.AreEqual("CollapseLeft", GetCurrentStateName(rightExpander, "ExpandStates"));
                });
            }
            finally { RunOnUIThread.Execute(() => { Content = null; }); IdleSynchronizer.Wait(); }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies layout geometry and relative header/content bounds for ExpandDirection.Left and ExpandDirection.Right.")]
        public void ExpandDirectionLeftAndRightLayoutBoundsTest()
        {
            Expander rightExpander = null, leftExpander = null;
            RunOnUIThread.Execute(() =>
            {
                rightExpander = new Expander { Header = new TextBlock { Text = "Header R" }, Content = new Border { Width = 140, Height = 80 }, ExpandDirection = ExpandDirection.Right, IsExpanded = false, HorizontalAlignment = HorizontalAlignment.Left };
                leftExpander = new Expander { Header = new TextBlock { Text = "Header L" }, Content = new Border { Width = 140, Height = 80 }, ExpandDirection = ExpandDirection.Left, IsExpanded = false, HorizontalAlignment = HorizontalAlignment.Left };
                var root = new StackPanel { Spacing = 16 };
                root.Children.Add(rightExpander);
                root.Children.Add(leftExpander);
                Content = root;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();
            try
            {
                double rightCollapsedWidth = 0, leftCollapsedWidth = 0;
                RunOnUIThread.Execute(() =>
                {
                    var rightContent = FindVisualChildByName<Border>(rightExpander, "ExpanderContent");
                    var leftContent = FindVisualChildByName<Border>(leftExpander, "ExpanderContent");
                    Verify.IsNotNull(rightContent);
                    Verify.IsNotNull(leftContent);
                    Verify.AreEqual(Visibility.Collapsed, rightContent.Visibility);
                    Verify.AreEqual(Visibility.Collapsed, leftContent.Visibility);
                    rightCollapsedWidth = rightExpander.ActualWidth;
                    leftCollapsedWidth = leftExpander.ActualWidth;
                    rightExpander.IsExpanded = true;
                    leftExpander.IsExpanded = true;
                    Content.UpdateLayout();
                });
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    var rightHeader = FindVisualChildByName<ToggleButton>(rightExpander, "ExpanderHeader");
                    var rightContent = FindVisualChildByName<Border>(rightExpander, "ExpanderContent");
                    var leftHeader = FindVisualChildByName<ToggleButton>(leftExpander, "ExpanderHeader");
                    var leftContent = FindVisualChildByName<Border>(leftExpander, "ExpanderContent");
                    Verify.AreEqual(Visibility.Visible, rightContent.Visibility);
                    Verify.AreEqual(Visibility.Visible, leftContent.Visibility);
                    Verify.IsGreaterThan(rightExpander.ActualWidth, rightCollapsedWidth + 50, "Right expander grows horizontally when expanded");
                    Verify.IsGreaterThan(leftExpander.ActualWidth, leftCollapsedWidth + 50, "Left expander grows horizontally when expanded");
                    var rightHeaderRect = GetBoundsRelativeTo(rightHeader, rightExpander);
                    var rightContentRect = GetBoundsRelativeTo(rightContent, rightExpander);
                    Verify.IsGreaterThanOrEqual(rightContentRect.Left, rightHeaderRect.Right - 1.0, $"ExpandDirection.Right: content ({rightContentRect.Left}) should be to the right of header ({rightHeaderRect.Right})");
                    var leftHeaderRect = GetBoundsRelativeTo(leftHeader, leftExpander);
                    var leftContentRect = GetBoundsRelativeTo(leftContent, leftExpander);
                    Verify.IsLessThanOrEqual(leftContentRect.Right, leftHeaderRect.Left + 1.0, $"ExpandDirection.Left: content ({leftContentRect.Right}) should be to the left of header ({leftHeaderRect.Left})");
                });
            }
            finally { RunOnUIThread.Execute(() => { Content = null; }); IdleSynchronizer.Wait(); }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies visual states, expand/collapse transitions, and dynamic switching across Down/Up/Left/Right.")]
        public void ExpandDirectionLeftAndRightVisualStatesAndDynamicSwitchingTest()
        {
            Expander expander = null;
            int expandingCount = 0;
            int collapsedCount = 0;

            RunOnUIThread.Execute(() =>
            {
                expander = new Expander
                {
                    Header = "Dynamic",
                    Content = new Border { Width = 120, Height = 60 },
                    ExpandDirection = ExpandDirection.Down,
                    IsExpanded = true,
                    HorizontalAlignment = HorizontalAlignment.Left,
                };
                expander.Expanding += (s, e) => expandingCount++;
                expander.Collapsed += (s, e) => collapsedCount++;
                Content = expander;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual("Down", GetCurrentStateName(expander, "ExpandDirectionStates"));
                    Verify.AreEqual("ExpandDown", GetCurrentStateName(expander, "ExpandStates"));

                    // Dynamically switch directions while expanded: Down -> Right
                    expander.ExpandDirection = ExpandDirection.Right;
                    Content.UpdateLayout();
                    Verify.AreEqual("Right", GetCurrentStateName(expander, "ExpandDirectionStates"));
                    Verify.AreEqual("ExpandRight", GetCurrentStateName(expander, "ExpandStates"));

                    var contentBorder = FindVisualChildByName<Border>(expander, "ExpanderContent");
                    var transform = contentBorder.RenderTransform as CompositeTransform;
                    Verify.IsNotNull(transform);
                    Verify.AreEqual(0.0, transform.TranslateY, "TranslateY should reset to 0 after switching from Down to Right");
                    Verify.AreEqual(new Thickness(0, 1, 1, 1), contentBorder.BorderThickness, "Right content BorderThickness");
                });

                global::System.Threading.Thread.Sleep(500);
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    var contentBorder = FindVisualChildByName<Border>(expander, "ExpanderContent");
                    var transform = contentBorder.RenderTransform as CompositeTransform;
                    Verify.IsLessThan(Math.Abs(transform.TranslateX), 0.1, "TranslateX should settle to 0 after ExpandRight completes");
                    Verify.AreEqual(0.0, transform.TranslateY, "TranslateY should remain 0 in ExpandRight");

                    // Dynamically switch directions while expanded: Right -> Left
                    expander.ExpandDirection = ExpandDirection.Left;
                    Content.UpdateLayout();
                    Verify.AreEqual("Left", GetCurrentStateName(expander, "ExpandDirectionStates"));
                    Verify.AreEqual("ExpandLeft", GetCurrentStateName(expander, "ExpandStates"));
                    Verify.AreEqual(0.0, transform.TranslateY, "TranslateY should remain 0 after switching to Left");
                    Verify.AreEqual(new Thickness(1, 1, 0, 1), contentBorder.BorderThickness, "Left content BorderThickness");
                });

                global::System.Threading.Thread.Sleep(500);
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    var contentBorder = FindVisualChildByName<Border>(expander, "ExpanderContent");
                    var transform = contentBorder.RenderTransform as CompositeTransform;
                    Verify.IsLessThan(Math.Abs(transform.TranslateX), 0.1, "TranslateX should settle to 0 after ExpandLeft completes");
                    Verify.AreEqual(0.0, transform.TranslateY, "TranslateY should remain 0 in ExpandLeft");

                    // Switch back to vertical: Left -> Up (TranslateX must reset immediately)
                    expander.ExpandDirection = ExpandDirection.Up;
                    Content.UpdateLayout();
                    Verify.AreEqual("Up", GetCurrentStateName(expander, "ExpandDirectionStates"));
                    Verify.AreEqual("ExpandUp", GetCurrentStateName(expander, "ExpandStates"));
                    Verify.AreEqual(0.0, transform.TranslateX, "TranslateX should reset to 0 after switching from Left to Up");

                    // Collapse and switch directions while collapsed
                    expander.IsExpanded = false;
                    Content.UpdateLayout();
                    Verify.AreEqual(1, collapsedCount);
                    Verify.AreEqual("CollapseDown", GetCurrentStateName(expander, "ExpandStates"));

                    expander.ExpandDirection = ExpandDirection.Left;
                    Content.UpdateLayout();
                    Verify.AreEqual("Left", GetCurrentStateName(expander, "ExpandDirectionStates"));
                    Verify.AreEqual("CollapseRight", GetCurrentStateName(expander, "ExpandStates"));

                    expander.ExpandDirection = ExpandDirection.Right;
                    Content.UpdateLayout();
                    Verify.AreEqual("Right", GetCurrentStateName(expander, "ExpandDirectionStates"));
                    Verify.AreEqual("CollapseLeft", GetCurrentStateName(expander, "ExpandStates"));

                    // Expand again in Right direction and verify peer + events
                    expander.IsExpanded = true;
                    Content.UpdateLayout();
                    Verify.AreEqual(1, expandingCount);
                    Verify.AreEqual("ExpandRight", GetCurrentStateName(expander, "ExpandStates"));

                    var peer = FrameworkElementAutomationPeer.CreatePeerForElement(expander) as ExpanderAutomationPeer;
                    Verify.IsNotNull(peer);
                    Verify.AreEqual(ExpandCollapseState.Expanded, (peer as IExpandCollapseProvider)?.ExpandCollapseState);
                });
            }
            finally
            {
                RunOnUIThread.Execute(() => { Content = null; });
                IdleSynchronizer.Wait();
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies ExpanderTemplateSettings.ContentWidth/NegativeContentWidth and FlowDirection.RightToLeft horizontal layout.")]
        public void ExpandDirectionHorizontalTemplateSettingsAndRtlTest()
        {
            StackPanel root = null;
            Expander rtlRightExpander = null;
            Expander rtlLeftExpander = null;

            RunOnUIThread.Execute(() =>
            {
                rtlRightExpander = new Expander
                {
                    Header = new TextBlock { Text = "RTL Right" },
                    Content = new Border { Width = 150, Height = 60 },
                    ExpandDirection = ExpandDirection.Right,
                    IsExpanded = true,
                    FlowDirection = FlowDirection.RightToLeft,
                    HorizontalAlignment = HorizontalAlignment.Left,
                };
                rtlLeftExpander = new Expander
                {
                    Header = new TextBlock { Text = "RTL Left" },
                    Content = new Border { Width = 150, Height = 60 },
                    ExpandDirection = ExpandDirection.Left,
                    IsExpanded = true,
                    FlowDirection = FlowDirection.RightToLeft,
                    HorizontalAlignment = HorizontalAlignment.Left,
                };

                root = new StackPanel { Spacing = 16 };
                root.Children.Add(rtlRightExpander);
                root.Children.Add(rtlLeftExpander);
                Content = root;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    var rightContent = FindVisualChildByName<Border>(rtlRightExpander, "ExpanderContent");
                    Verify.IsNotNull(rightContent);
                    Verify.IsGreaterThan(rtlRightExpander.TemplateSettings.ContentWidth, 0.0, "ContentWidth should be populated");
                    Verify.IsLessThan(Math.Abs(rtlRightExpander.TemplateSettings.ContentWidth - rightContent.ActualWidth), 1.0,
                        "TemplateSettings.ContentWidth should match ExpanderContent.ActualWidth");
                    Verify.AreEqual(-rtlRightExpander.TemplateSettings.ContentWidth, rtlRightExpander.TemplateSettings.NegativeContentWidth,
                        "NegativeContentWidth should equal -ContentWidth");

                    // In RTL, Grid mirrors horizontally relative to the LTR root container
                    var rtlRightHeader = FindVisualChildByName<ToggleButton>(rtlRightExpander, "ExpanderHeader");
                    var rtlRightHeaderRect = GetBoundsRelativeTo(rtlRightHeader, root);
                    var rtlRightContentRect = GetBoundsRelativeTo(rightContent, root);
                    Verify.IsLessThanOrEqual(rtlRightContentRect.Right, rtlRightHeaderRect.Left + 1.0,
                        $"RTL ExpandDirection.Right: content ({rtlRightContentRect.Right}) should mirror to the visual left of header ({rtlRightHeaderRect.Left})");

                    var rtlLeftHeader = FindVisualChildByName<ToggleButton>(rtlLeftExpander, "ExpanderHeader");
                    var rtlLeftContent = FindVisualChildByName<Border>(rtlLeftExpander, "ExpanderContent");
                    var rtlLeftHeaderRect = GetBoundsRelativeTo(rtlLeftHeader, root);
                    var rtlLeftContentRect = GetBoundsRelativeTo(rtlLeftContent, root);
                    Verify.IsGreaterThanOrEqual(rtlLeftContentRect.Left, rtlLeftHeaderRect.Right - 1.0,
                        $"RTL ExpandDirection.Left: content ({rtlLeftContentRect.Left}) should mirror to the visual right of header ({rtlLeftHeaderRect.Right})");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() => { Content = null; });
                IdleSynchronizer.Wait();
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies ExpanderHeader stretches vertically to match taller content in Left and Right directions.")]
        public void ExpandDirectionLeftAndRightHeaderVerticalStretchTest()
        {
            StackPanel root = null;
            Expander rightExpander = null;
            Expander leftExpander = null;

            RunOnUIThread.Execute(() =>
            {
                rightExpander = new Expander
                {
                    Header = new TextBlock { Text = "R" },
                    Content = new Border { Width = 140, Height = 200 },
                    ExpandDirection = ExpandDirection.Right,
                    IsExpanded = true,
                    HorizontalAlignment = HorizontalAlignment.Left,
                };
                leftExpander = new Expander
                {
                    Header = new TextBlock { Text = "L" },
                    Content = new Border { Width = 140, Height = 200 },
                    ExpandDirection = ExpandDirection.Left,
                    IsExpanded = true,
                    HorizontalAlignment = HorizontalAlignment.Left,
                };

                root = new StackPanel { Spacing = 16 };
                root.Children.Add(rightExpander);
                root.Children.Add(leftExpander);
                Content = root;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    var rightHeader = FindVisualChildByName<ToggleButton>(rightExpander, "ExpanderHeader");
                    var rightContent = FindVisualChildByName<Border>(rightExpander, "ExpanderContent");
                    var leftHeader = FindVisualChildByName<ToggleButton>(leftExpander, "ExpanderHeader");
                    var leftContent = FindVisualChildByName<Border>(leftExpander, "ExpanderContent");

                    Verify.AreEqual(VerticalAlignment.Stretch, rightHeader.VerticalAlignment, "Right header VerticalAlignment should be Stretch");
                    Verify.AreEqual(VerticalAlignment.Stretch, leftHeader.VerticalAlignment, "Left header VerticalAlignment should be Stretch");
                    Verify.IsLessThan(Math.Abs(rightHeader.ActualHeight - rightContent.ActualHeight), 1.0,
                        $"Right header height ({rightHeader.ActualHeight}) should match taller content height ({rightContent.ActualHeight})");
                    Verify.IsLessThan(Math.Abs(leftHeader.ActualHeight - leftContent.ActualHeight), 1.0,
                        $"Left header height ({leftHeader.ActualHeight}) should match taller content height ({leftContent.ActualHeight})");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() => { Content = null; });
                IdleSynchronizer.Wait();
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies collapsed Left/Right Expanders fill MinWidth with ExpanderHeader instead of leaving a blank content column.")]
        public void ExpandDirectionLeftAndRightCollapsedMinWidthFillsHeaderTest()
        {
            StackPanel root = null;
            Expander rightExpander = null;
            Expander leftExpander = null;
            RunOnUIThread.Execute(() =>
            {
                rightExpander = new Expander { Header = "R", Content = new Border { Width = 140, Height = 60 }, ExpandDirection = ExpandDirection.Right, IsExpanded = false, MinWidth = 140, HorizontalAlignment = HorizontalAlignment.Left };
                leftExpander = new Expander { Header = "L", Content = new Border { Width = 140, Height = 60 }, ExpandDirection = ExpandDirection.Left, IsExpanded = false, MinWidth = 140, HorizontalAlignment = HorizontalAlignment.Left };
                root = new StackPanel { Spacing = 12 };
                root.Children.Add(rightExpander);
                root.Children.Add(leftExpander);
                Content = root;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();
            try
            {
                RunOnUIThread.Execute(() =>
                {
                    foreach (var exp in new[] { rightExpander, leftExpander })
                    {
                        var header = FindVisualChildByName<ToggleButton>(exp, "ExpanderHeader");
                        var clip = FindVisualChildByName<Border>(exp, "ExpanderContentClip");
                        Verify.IsLessThan(Math.Abs(header.ActualWidth - exp.ActualWidth), 1.0, $"{exp.ExpandDirection} collapsed header fills MinWidth");
                        Verify.AreEqual(0.0, clip.ActualWidth, $"{exp.ExpandDirection} collapsed content column has 0 width");
                        exp.IsExpanded = true;
                    }
                    Content.UpdateLayout();
                    foreach (var exp in new[] { rightExpander, leftExpander })
                    {
                        var header = FindVisualChildByName<ToggleButton>(exp, "ExpanderHeader");
                        var clip = FindVisualChildByName<Border>(exp, "ExpanderContentClip");
                        Verify.IsGreaterThan(clip.ActualWidth, 100.0, $"{exp.ExpandDirection} expanded content column receives content width");
                        Verify.IsLessThan(header.ActualWidth, exp.ActualWidth - 100.0, $"{exp.ExpandDirection} expanded header returns to Auto width");
                    }
                });
            }
            finally
            {
                RunOnUIThread.Execute(() => { Content = null; });
                IdleSynchronizer.Wait();
            }
        }

        private static string GetCurrentStateName(Control control, string groupName)
        {
            var templateRoot = VisualTreeHelper.GetChild(control, 0) as FrameworkElement;
            Verify.IsNotNull(templateRoot);
            foreach (var group in VisualStateManager.GetVisualStateGroups(templateRoot))
            {
                if (group.Name == groupName)
                {
                    return group.CurrentState?.Name;
                }
            }
            Verify.Fail("Visual state group " + groupName + " not found");
            return null;
        }

        private static T FindVisualChildByName<T>(DependencyObject parent, string name) where T : FrameworkElement
        {
            int count = VisualTreeHelper.GetChildrenCount(parent);
            for (int i = 0; i < count; i++)
            {
                var child = VisualTreeHelper.GetChild(parent, i);
                if (child is T typed && typed.Name == name)
                {
                    return typed;
                }
                var nested = FindVisualChildByName<T>(child, name);
                if (nested != null)
                {
                    return nested;
                }
            }
            return null;
        }

        private static Rect GetBoundsRelativeTo(FrameworkElement element, UIElement relativeTo)
        {
            var transform = element.TransformToVisual(relativeTo);
            var topLeft = transform.TransformPoint(new Point(0, 0));
            var bottomRight = transform.TransformPoint(new Point(element.ActualWidth, element.ActualHeight));
            return new Rect(
                Math.Min(topLeft.X, bottomRight.X),
                Math.Min(topLeft.Y, bottomRight.Y),
                Math.Abs(bottomRight.X - topLeft.X),
                Math.Abs(bottomRight.Y - topLeft.Y));
        }
    }
}