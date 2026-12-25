// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections.Generic;
using System.Threading;
using Common;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using MUXControlsTestApp.Utilities;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation.Provider;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Media.Animation;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Shapes;
using Microsoft.UI.Xaml.Markup;
using Windows.Foundation;
using Windows.UI.ViewManagement;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    public partial class DerivedExpander : Expander
    {
        public DerivedExpander()
        {
            DefaultStyleKey = typeof(ContentControl);
        }
    }

    public partial class ReentrantExpanderVisualStateManager : VisualStateManager
    {
        private bool _reentered;

        protected override bool GoToStateCore(Control control, FrameworkElement templateRoot, string stateName, VisualStateGroup group, VisualState state, bool useTransitions)
        {
            if (!_reentered && stateName == "ExpandDown" && control is Expander expander)
            {
                _reentered = true;
                expander.IsExpanded = false;
                expander.IsExpanded = true;
            }
            return base.GoToStateCore(control, templateRoot, stateName, group, state, useTransitions);
        }
    }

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

        private static VisualStateGroup FindVisualStateGroup(Expander expander, string groupName)
        {
            if (VisualTreeHelper.GetChild(expander, 0) is FrameworkElement templateRoot)
            {
                foreach (var group in VisualStateManager.GetVisualStateGroups(templateRoot))
                {
                    if (group.Name == groupName) return group;
                }
            }
            return null;
        }

        private static (Visibility visibility, double translateY) ReadContentState(Expander expander)
        {
            if (VisualTreeUtils.FindVisualChildByName(expander, "ExpanderContent") is Border b)
            {
                double ty = b.RenderTransform is CompositeTransform ct ? ct.TranslateY : double.NaN;
                return (b.Visibility, ty);
            }
            return (Visibility.Collapsed, double.NaN);
        }

        private static ControlTemplate CreateTransitionExpanderTemplate(string transitionsXaml, string expandDownStoryboardXaml = "", string targetType = "controls:Expander", string extraStatesXaml = "") =>
            (ControlTemplate)XamlReader.Load(
                $@"<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                                    xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                                    xmlns:controls='using:Microsoft.UI.Xaml.Controls'
                                    TargetType='{targetType}'>
                    <Grid>
                        <VisualStateManager.VisualStateGroups>
                            <VisualStateGroup x:Name='ExpandStates'>
                                {(string.IsNullOrEmpty(transitionsXaml) ? "" : $"<VisualStateGroup.Transitions>{transitionsXaml}</VisualStateGroup.Transitions>")}
                                {extraStatesXaml}
                                <VisualState x:Name='CollapseUp'>
                                    <VisualState.Setters><Setter Target='ExpanderContent.Visibility' Value='Collapsed' /></VisualState.Setters>
                                </VisualState>
                                <VisualState x:Name='ExpandDown'>
                                    <VisualState.Setters><Setter Target='ExpanderContent.Visibility' Value='Visible' /></VisualState.Setters>
                                    {expandDownStoryboardXaml}
                                </VisualState>
                            </VisualStateGroup>
                        </VisualStateManager.VisualStateGroups>
                        <Border x:Name='ExpanderContent' Visibility='Collapsed'>
                            <Border.RenderTransform><CompositeTransform TranslateY='-80' /></Border.RenderTransform>
                            <ContentPresenter Content='{{TemplateBinding Content}}' />
                        </Border>
                    </Grid>
                  </ControlTemplate>");

        private void CleanupExpanderAndSignal(Expander expander, ManualResetEvent signal = null, Action detach = null)
        {
            RunOnUIThread.Execute(() => { detach?.Invoke(); Content = null; });
            IdleSynchronizer.Wait();
            signal?.Dispose();
        }

        [TestMethod]
        public void ExpandedEventFiresAfterExpandTransitionForDownAndUp()
        {
            foreach (var direction in new[] { ExpandDirection.Down, ExpandDirection.Up })
            {
                Expander expander = null;
                var events = new List<string>();
                var expandedSignal = new ManualResetEvent(false);
                Visibility vis = Visibility.Collapsed;
                double ty = double.NaN;
                TypedEventHandler<Expander, ExpanderExpandingEventArgs> onExpanding = (s, e) => events.Add("Expanding");
                TypedEventHandler<Expander, ExpanderCollapsedEventArgs> onCollapsed = (s, e) => events.Add("Collapsed");
                TypedEventHandler<Expander, ExpanderExpandedEventArgs> onExpanded = (s, e) =>
                {
                    events.Add("Expanded");
                    (vis, ty) = ReadContentState(expander);
                    expandedSignal.Set();
                };

                try
                {
                    RunOnUIThread.Execute(() =>
                    {
                        expander = new Expander { Header = $"Header {direction}", Content = new Border { Height = 80, Width = 200 }, ExpandDirection = direction, IsExpanded = false };
                        expander.Expanding += onExpanding;
                        expander.Expanded += onExpanded;
                        expander.Collapsed += onCollapsed;
                        Content = expander;
                        Content.UpdateLayout();
                    });
                    IdleSynchronizer.Wait();

                    bool expandedSync = false;
                    RunOnUIThread.Execute(() =>
                    {
                        expander.IsExpanded = true;
                        Verify.AreEqual(1, events.Count >= 1 && events[0] == "Expanding" ? 1 : 0, "Expanding should fire synchronously");
                        expandedSync = events.Contains("Expanded");
                    });
                    Verify.IsFalse(expandedSync, $"Expanded should wait for expand storyboard ({direction})");
                    Verify.IsTrue(expandedSignal.WaitOne(TimeSpan.FromSeconds(5)), $"Expanded did not fire ({direction})");
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        Verify.AreEqual(2, events.Count);
                        Verify.AreEqual("Expanding", events[0]);
                        Verify.AreEqual("Expanded", events[1]);
                        Verify.AreEqual(Visibility.Visible, vis);
                        Verify.AreEqual(0.0, ty);
                        expander.IsExpanded = false;
                        Verify.AreEqual(3, events.Count);
                        Verify.AreEqual("Collapsed", events[2]);
                    });
                }
                finally
                {
                    CleanupExpanderAndSignal(expander, expandedSignal, () =>
                    {
                        if (expander != null) { expander.Expanding -= onExpanding; expander.Expanded -= onExpanded; expander.Collapsed -= onCollapsed; }
                    });
                }
            }
        }

        [TestMethod]
        public void ExpandedEventCancelledOnRapidToggleBeforeAnimationCompletes()
        {
            Expander expander = null;
            int expandingCount = 0, expandedCount = 0, collapsedCount = 0;
            var signal = new ManualResetEvent(false);
            TypedEventHandler<Expander, ExpanderExpandingEventArgs> onExpanding = (s, e) => expandingCount++;
            TypedEventHandler<Expander, ExpanderCollapsedEventArgs> onCollapsed = (s, e) => collapsedCount++;
            TypedEventHandler<Expander, ExpanderExpandedEventArgs> onExpanded = (s, e) => { expandedCount++; signal.Set(); };

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    expander = new Expander { Header = "Rapid toggle", Content = new Border { Height = 100, Width = 200 }, IsExpanded = false };
                    expander.Expanding += onExpanding;
                    expander.Expanded += onExpanded;
                    expander.Collapsed += onCollapsed;
                    Content = expander;
                    Content.UpdateLayout();
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() => { expander.IsExpanded = true; expander.IsExpanded = false; });
                Thread.Sleep(600);
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(1, expandingCount);
                    Verify.AreEqual(1, collapsedCount);
                    Verify.AreEqual(0, expandedCount, "Expanded must not fire when collapsed before animation completes");
                    signal.Reset();
                    expander.IsExpanded = true;
                });
                Verify.IsTrue(signal.WaitOne(TimeSpan.FromSeconds(5)), "Expanded should fire for subsequent expansion");
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() => { Verify.AreEqual(2, expandingCount); Verify.AreEqual(1, expandedCount); });
            }
            finally
            {
                CleanupExpanderAndSignal(expander, signal, () =>
                {
                    if (expander != null) { expander.Expanding -= onExpanding; expander.Expanded -= onExpanded; expander.Collapsed -= onCollapsed; }
                });
            }
        }

        [TestMethod]
        public void ExpandedEventFiresBeforeApplyTemplateAndNotDuplicatedOnLoad()
        {
            Expander expander = null;
            int expandingCount = 0, expandedCount = 0;
            RunOnUIThread.Execute(() =>
            {
                expander = new Expander { Header = "Pre-template", Content = new TextBlock { Text = "Body" } };
                expander.Expanding += (s, e) => expandingCount++;
                expander.Expanded += (s, e) => expandedCount++;
                expander.IsExpanded = true;
                Verify.AreEqual(1, expandingCount);
                Verify.AreEqual(1, expandedCount);
                Content = expander;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() => { Verify.AreEqual(1, expandingCount); Verify.AreEqual(1, expandedCount); Content = null; });
            IdleSynchronizer.Wait();
        }

        [TestMethod]
        public void ExpandedEventFiresWithCustomTemplateWithoutStoryboards()
        {
            Expander expander = null;
            int expandingCount = 0, expandedCount = 0, collapsedCount = 0;
            RunOnUIThread.Execute(() =>
            {
                expander = new Expander
                {
                    Header = "Custom",
                    Content = new TextBlock { Text = "Custom body" },
                    IsExpanded = false,
                    Template = (ControlTemplate)XamlReader.Load(
                        "<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:controls='using:Microsoft.UI.Xaml.Controls' TargetType='controls:Expander'><StackPanel><ContentPresenter Content='{TemplateBinding Header}'/><ContentPresenter Content='{TemplateBinding Content}'/></StackPanel></ControlTemplate>")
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
                Verify.AreEqual(1, expandingCount);
                Verify.AreEqual(1, expandedCount);
                expander.IsExpanded = false;
                Verify.AreEqual(1, collapsedCount);
                Content = null;
            });
            IdleSynchronizer.Wait();
        }

        [TestMethod]
        public void ExpandedEventNotRaisedWhenExpandingHandlerResetsIsExpanded()
        {
            Expander expander = null;
            int expandingCount = 0, expandedCount = 0, collapsedCount = 0;
            RunOnUIThread.Execute(() =>
            {
                expander = new Expander { Header = "Re-entrant", Content = new Border { Height = 80, Width = 200 }, IsExpanded = false };
                expander.Expanding += (s, e) => { expandingCount++; s.IsExpanded = false; };
                expander.Expanded += (s, e) => expandedCount++;
                expander.Collapsed += (s, e) => collapsedCount++;
                Content = expander;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() => { expander.IsExpanded = true; });
            Thread.Sleep(500);
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(expander.IsExpanded);
                Verify.AreEqual(1, expandingCount);
                Verify.AreEqual(1, collapsedCount);
                Verify.AreEqual(0, expandedCount);
                Content = null;
            });
            IdleSynchronizer.Wait();
        }

        [TestMethod]
        public void ExpandedEventNotDuplicatedWhenExpandingHandlerClosesThenReopens()
        {
            RunOnUIThread.Execute(() =>
            {
                var pre = new Expander { Header = "Pre-template", Content = new TextBlock { Text = "Body" } };
                int expanding = 0, collapsed = 0, expanded = 0;
                bool reentered = false;
                pre.Expanding += (s, e) => { expanding++; if (!reentered) { reentered = true; s.IsExpanded = false; s.IsExpanded = true; } };
                pre.Collapsed += (s, e) => collapsed++;
                pre.Expanded += (s, e) => expanded++;
                pre.IsExpanded = true;
                Verify.IsTrue(pre.IsExpanded);
                Verify.AreEqual(2, expanding);
                Verify.AreEqual(1, collapsed);
                Verify.AreEqual(1, expanded);
            });

            Expander live = null;
            int liveExpanding = 0, liveCollapsed = 0, liveExpanded = 0;
            bool liveReentered = false;
            var signal = new ManualResetEvent(false);
            TypedEventHandler<Expander, ExpanderExpandingEventArgs> onExpanding = (s, e) => { liveExpanding++; if (!liveReentered) { liveReentered = true; s.IsExpanded = false; s.IsExpanded = true; } };
            TypedEventHandler<Expander, ExpanderCollapsedEventArgs> onCollapsed = (s, e) => liveCollapsed++;
            TypedEventHandler<Expander, ExpanderExpandedEventArgs> onExpanded = (s, e) => { liveExpanded++; signal.Set(); };

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    live = new Expander { Header = "Live", Content = new Border { Height = 80, Width = 200 }, IsExpanded = false };
                    live.Expanding += onExpanding;
                    live.Collapsed += onCollapsed;
                    live.Expanded += onExpanded;
                    Content = live;
                    Content.UpdateLayout();
                });
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() => { live.IsExpanded = true; });
                Verify.IsTrue(signal.WaitOne(TimeSpan.FromSeconds(5)));
                Thread.Sleep(500);
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() => { Verify.IsTrue(live.IsExpanded); Verify.AreEqual(2, liveExpanding); Verify.AreEqual(1, liveCollapsed); Verify.AreEqual(1, liveExpanded); });
            }
            finally
            {
                CleanupExpanderAndSignal(live, signal, () =>
                {
                    if (live != null) { live.Expanding -= onExpanding; live.Collapsed -= onCollapsed; live.Expanded -= onExpanded; }
                });
            }
        }

        [TestMethod]
        public void ExpandedEventWaitsForVisualTransitionStoryboardWithoutStateStoryboard()
        {
            bool animationsEnabled = new UISettings().AnimationsEnabled;
            Expander expander = null;
            int expandedCount = 0;
            ClockState clockState = ClockState.Active;
            string currentState = null;
            Visibility vis = Visibility.Collapsed;
            var signal = new ManualResetEvent(false);
            TypedEventHandler<Expander, ExpanderExpandedEventArgs> onExpanded = (s, e) =>
            {
                expandedCount++;
                var group = FindVisualStateGroup(expander, "ExpandStates");
                currentState = group?.CurrentState?.Name;
                if (group != null && group.Transitions.Count > 0 && group.Transitions[0].Storyboard != null)
                    clockState = group.Transitions[0].Storyboard.GetCurrentState();
                (vis, _) = ReadContentState(expander);
                signal.Set();
            };

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    expander = new Expander
                    {
                        Header = "Transition-only",
                        Content = new Border { Height = 80, Width = 200 },
                        IsExpanded = false,
                        Template = CreateTransitionExpanderTemplate(
                            "<VisualTransition To='ExpandDown'><Storyboard><DoubleAnimation Storyboard.TargetName='ExpanderContent' Storyboard.TargetProperty='(UIElement.RenderTransform).(CompositeTransform.TranslateY)' From='-80' To='0' Duration='0:0:0.25' /></Storyboard></VisualTransition>")
                    };
                    expander.Expanded += onExpanded;
                    Content = expander;
                    Content.UpdateLayout();
                });
                IdleSynchronizer.Wait();

                int syncCount = -1;
                RunOnUIThread.Execute(() => { expander.IsExpanded = true; syncCount = expandedCount; });
                if (animationsEnabled) Verify.AreEqual(0, syncCount, "Expanded must wait for VisualTransition.Storyboard");
                Verify.IsTrue(signal.WaitOne(TimeSpan.FromSeconds(5)));
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(1, expandedCount);
                    Verify.AreNotEqual(ClockState.Active, clockState);
                    Verify.AreEqual("ExpandDown", currentState);
                    Verify.AreEqual(Visibility.Visible, vis);
                });
            }
            finally
            {
                CleanupExpanderAndSignal(expander, signal, () => { if (expander != null) expander.Expanded -= onExpanded; });
            }
        }

        [TestMethod]
        public void ExpandedEventWaitsForVisualTransitionOnCollapseAndReopenReversal()
        {
            bool animationsEnabled = new UISettings().AnimationsEnabled;
            Expander expander = null;
            int expandedCount = 0;
            ClockState clockState = ClockState.Active;
            string currentState = null;
            Visibility vis = Visibility.Collapsed;
            var signal = new ManualResetEvent(false);
            TypedEventHandler<Expander, ExpanderExpandedEventArgs> onExpanded = (s, e) =>
            {
                expandedCount++;
                var group = FindVisualStateGroup(expander, "ExpandStates");
                currentState = group?.CurrentState?.Name;
                if (group != null)
                {
                    foreach (var t in group.Transitions)
                        if (t.To == "ExpandDown" && t.Storyboard != null) { clockState = t.Storyboard.GetCurrentState(); break; }
                }
                (vis, _) = ReadContentState(expander);
                signal.Set();
            };

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    expander = new Expander
                    {
                        Header = "Transition reversal",
                        Content = new Border { Height = 80, Width = 200 },
                        IsExpanded = false,
                        Template = CreateTransitionExpanderTemplate(
                            "<VisualTransition To='ExpandDown'><Storyboard><DoubleAnimation Storyboard.TargetName='ExpanderContent' Storyboard.TargetProperty='(UIElement.RenderTransform).(CompositeTransform.TranslateY)' From='-80' To='0' Duration='0:0:0.25' /></Storyboard></VisualTransition>" +
                            "<VisualTransition To='CollapseUp'><Storyboard><DoubleAnimation Storyboard.TargetName='ExpanderContent' Storyboard.TargetProperty='(UIElement.RenderTransform).(CompositeTransform.TranslateY)' From='0' To='-80' Duration='0:0:0.25' /></Storyboard></VisualTransition>")
                    };
                    expander.Expanded += onExpanded;
                    Content = expander;
                    Content.UpdateLayout();
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() => { expander.IsExpanded = true; });
                Verify.IsTrue(signal.WaitOne(TimeSpan.FromSeconds(5)));
                IdleSynchronizer.Wait();

                int syncCount = -1;
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(1, expandedCount);
                    signal.Reset();
                    clockState = ClockState.Active;
                    currentState = null;
                    vis = Visibility.Collapsed;
                    expander.IsExpanded = false;
                    expander.IsExpanded = true;
                    syncCount = expandedCount;
                });
                if (animationsEnabled) Verify.AreEqual(1, syncCount, "Expanded must not fire synchronously during reversal");
                Verify.IsTrue(signal.WaitOne(TimeSpan.FromSeconds(5)));
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(2, expandedCount);
                    Verify.AreNotEqual(ClockState.Active, clockState);
                    Verify.AreEqual("ExpandDown", currentState);
                    Verify.AreEqual(Visibility.Visible, vis);
                });
            }
            finally
            {
                CleanupExpanderAndSignal(expander, signal, () => { if (expander != null) expander.Expanded -= onExpanded; });
            }
        }

        [TestMethod]
        public void ExpandedEventMatchesVisualTransitionCaseInsensitivelyAndWithUnknownFromState()
        {
            bool animationsEnabled = new UISettings().AnimationsEnabled;
            Expander expander = null;
            int expandedCount = 0;
            ClockState clockState = ClockState.Active;
            string currentState = null;
            var signal = new ManualResetEvent(false);
            TypedEventHandler<Expander, ExpanderExpandedEventArgs> onExpanded = (s, e) =>
            {
                expandedCount++;
                var group = FindVisualStateGroup(expander, "ExpandStates");
                currentState = group?.CurrentState?.Name;
                if (group != null && group.Transitions.Count > 0 && group.Transitions[0].Storyboard != null)
                    clockState = group.Transitions[0].Storyboard.GetCurrentState();
                signal.Set();
            };

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    expander = new Expander
                    {
                        Header = "Case-insensitive + unknown From",
                        Content = new Border { Height = 80, Width = 200 },
                        IsExpanded = false,
                        Template = CreateTransitionExpanderTemplate(
                            "<VisualTransition From='NonExistentState' To='expanddown'><Storyboard><DoubleAnimation Storyboard.TargetName='ExpanderContent' Storyboard.TargetProperty='(UIElement.RenderTransform).(CompositeTransform.TranslateY)' From='-80' To='0' Duration='0:0:0.25' /></Storyboard></VisualTransition>")
                    };
                    expander.Expanded += onExpanded;
                    Content = expander;
                    Content.UpdateLayout();
                });
                IdleSynchronizer.Wait();

                int syncCount = -1;
                RunOnUIThread.Execute(() => { expander.IsExpanded = true; syncCount = expandedCount; });
                if (animationsEnabled) Verify.AreEqual(0, syncCount, "Case-insensitive/unknown-From transition must be awaited");
                Verify.IsTrue(signal.WaitOne(TimeSpan.FromSeconds(5)));
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(1, expandedCount);
                    Verify.AreNotEqual(ClockState.Active, clockState);
                    Verify.AreEqual("ExpandDown", currentState);
                });
            }
            finally
            {
                CleanupExpanderAndSignal(expander, signal, () => { if (expander != null) expander.Expanded -= onExpanded; });
            }
        }

        [TestMethod]
        public void ExpandedEventWaitsForNonZeroVisualTransitionAndStateStoryboard()
        {
            Expander expander = null;
            int expandedCount = 0;
            double ty = double.NaN;
            var signal = new ManualResetEvent(false);
            TypedEventHandler<Expander, ExpanderExpandedEventArgs> onExpanded = (s, e) => { expandedCount++; (_, ty) = ReadContentState(expander); signal.Set(); };

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    expander = new Expander
                    {
                        Header = "Transition + state storyboard",
                        Content = new Border { Height = 80, Width = 200 },
                        IsExpanded = false,
                        Template = CreateTransitionExpanderTemplate(
                            "<VisualTransition To='ExpandDown' GeneratedDuration='0:0:0.15' />",
                            "<VisualState.Storyboard><Storyboard><DoubleAnimationUsingKeyFrames Storyboard.TargetName='ExpanderContent' Storyboard.TargetProperty='(UIElement.RenderTransform).(CompositeTransform.TranslateY)'><DiscreteDoubleKeyFrame KeyTime='0' Value='-80' /><LinearDoubleKeyFrame KeyTime='0:0:0.2' Value='0' /></DoubleAnimationUsingKeyFrames></Storyboard></VisualState.Storyboard>")
                    };
                    expander.Expanded += onExpanded;
                    Content = expander;
                    Content.UpdateLayout();
                });
                IdleSynchronizer.Wait();

                int syncCount = -1;
                RunOnUIThread.Execute(() => { expander.IsExpanded = true; syncCount = expandedCount; });
                Verify.AreEqual(0, syncCount, "Expanded must not fire synchronously while transition/storyboard pending");
                Verify.IsTrue(signal.WaitOne(TimeSpan.FromSeconds(5)));
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() => { Verify.AreEqual(1, expandedCount); Verify.AreEqual(0.0, ty); });
            }
            finally
            {
                CleanupExpanderAndSignal(expander, signal, () => { if (expander != null) expander.Expanded -= onExpanded; });
            }
        }

        [TestMethod]
        public void ExpandedEventWorksOnDerivedExpanderWithoutLifetimeCorruption()
        {
            DerivedExpander expander = null;
            int expandedCount = 0;
            var signal = new ManualResetEvent(false);
            TypedEventHandler<Expander, ExpanderExpandedEventArgs> onExpanded = (s, e) => { expandedCount++; signal.Set(); };

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    expander = new DerivedExpander
                    {
                        Header = "Derived",
                        Content = new Border { Height = 80, Width = 200 },
                        IsExpanded = false,
                        Template = CreateTransitionExpanderTemplate(
                            "",
                            "<VisualState.Storyboard><Storyboard><DoubleAnimationUsingKeyFrames Storyboard.TargetName='ExpanderContent' Storyboard.TargetProperty='(UIElement.RenderTransform).(CompositeTransform.TranslateY)'><DiscreteDoubleKeyFrame KeyTime='0' Value='-80' /><LinearDoubleKeyFrame KeyTime='0:0:0.15' Value='0' /></DoubleAnimationUsingKeyFrames></Storyboard></VisualState.Storyboard>",
                            "ContentControl")
                    };
                    expander.Expanded += onExpanded;
                    Content = expander;
                    Content.UpdateLayout();
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() => { expander.IsExpanded = true; });
                Verify.IsTrue(signal.WaitOne(TimeSpan.FromSeconds(5)));
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() => { Verify.AreEqual(1, expandedCount); signal.Reset(); expander.IsExpanded = false; expander.IsExpanded = true; });
                Verify.IsTrue(signal.WaitOne(TimeSpan.FromSeconds(5)));
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() => { Verify.AreEqual(2, expandedCount); });
            }
            finally
            {
                CleanupExpanderAndSignal(expander, signal, () => { if (expander != null) expander.Expanded -= onExpanded; });
            }
        }

        [TestMethod]
        public void ExpandedEventCompletesCleanlyWhenRetemplatedMidTransition()
        {
            Expander expander = null;
            int expandedCount = 0;
            Visibility vis = Visibility.Collapsed;
            double ty = double.NaN;
            var signal = new ManualResetEvent(false);
            TypedEventHandler<Expander, ExpanderExpandedEventArgs> onExpanded = (s, e) => { expandedCount++; (vis, ty) = ReadContentState(expander); signal.Set(); };

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    expander = new Expander { Header = "Retemplate", Content = new Border { Height = 80, Width = 200 }, IsExpanded = false };
                    expander.Expanded += onExpanded;
                    Content = expander;
                    Content.UpdateLayout();
                });
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    var tpl = expander.Template;
                    expander.IsExpanded = true;
                    expander.Template = null;
                    expander.Template = tpl;
                    expander.ApplyTemplate();
                });
                Verify.IsTrue(signal.WaitOne(TimeSpan.FromSeconds(5)));
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() => { Verify.AreEqual(1, expandedCount); Verify.AreEqual(Visibility.Visible, vis); Verify.AreEqual(0.0, ty); });
            }
            finally
            {
                CleanupExpanderAndSignal(expander, signal, () => { if (expander != null) expander.Expanded -= onExpanded; });
            }
        }

        [TestMethod]
        public void ExpandedEventAppliesDirectionBeforeRaisingWhenRetemplatedUpMidTransition()
        {
            Expander expander = null;
            int expandedCount = 0, headerRow = -1, clipRow = -1;
            string dirState = null;
            Visibility vis = Visibility.Collapsed;
            double ty = double.NaN;
            var signal = new ManualResetEvent(false);
            TypedEventHandler<Expander, ExpanderExpandedEventArgs> onExpanded = (s, e) =>
            {
                expandedCount++;
                dirState = FindVisualStateGroup(expander, "ExpandDirectionStates")?.CurrentState?.Name;
                if (VisualTreeUtils.FindVisualChildByName(expander, "ExpanderHeader") is FrameworkElement h) headerRow = Grid.GetRow(h);
                if (VisualTreeUtils.FindVisualChildByName(expander, "ExpanderContentClip") is FrameworkElement c) clipRow = Grid.GetRow(c);
                (vis, ty) = ReadContentState(expander);
                signal.Set();
            };

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    expander = new Expander { Header = "Retemplate Up", Content = new Border { Height = 80, Width = 200 }, ExpandDirection = ExpandDirection.Up, IsExpanded = false };
                    expander.Expanded += onExpanded;
                    Content = expander;
                    Content.UpdateLayout();
                });
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    var tpl = expander.Template;
                    expander.IsExpanded = true;
                    expander.Template = null;
                    expander.Template = tpl;
                    expander.ApplyTemplate();
                });
                Verify.IsTrue(signal.WaitOne(TimeSpan.FromSeconds(5)));
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(1, expandedCount);
                    Verify.AreEqual("Up", dirState);
                    Verify.AreEqual(1, headerRow);
                    Verify.AreEqual(0, clipRow);
                    Verify.AreEqual(Visibility.Visible, vis);
                    Verify.AreEqual(0.0, ty);
                });
            }
            finally
            {
                CleanupExpanderAndSignal(expander, signal, () => { if (expander != null) expander.Expanded -= onExpanded; });
            }
        }

        [TestMethod]
        public void ExpandedEventFiresImmediatelyWhenExpandedOffTreeWithVisualTransition()
        {
            Expander expander = null;
            int expandedCount = 0;
            TypedEventHandler<Expander, ExpanderExpandedEventArgs> onExpanded = (s, e) => expandedCount++;

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    expander = new Expander
                    {
                        Header = "Off-tree transition",
                        Content = new Border { Height = 80, Width = 200 },
                        IsExpanded = false,
                        Template = CreateTransitionExpanderTemplate(
                            "<VisualTransition To='ExpandDown'><Storyboard><DoubleAnimation Storyboard.TargetName='ExpanderContent' Storyboard.TargetProperty='(UIElement.RenderTransform).(CompositeTransform.TranslateY)' From='-80' To='0' Duration='0:0:0.25' /></Storyboard></VisualTransition>")
                    };
                    expander.Expanded += onExpanded;
                    expander.ApplyTemplate();
                    Verify.IsFalse(expander.IsLoaded);
                    expander.IsExpanded = true;
                    Verify.AreEqual(1, expandedCount, "Off-tree expand with VisualTransition must complete immediately");

                    // Loading and re-templating afterwards must not fire a duplicate/stale Expanded event.
                    Content = expander;
                    Content.UpdateLayout();
                });
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() => { Verify.AreEqual(1, expandedCount); });
            }
            finally
            {
                CleanupExpanderAndSignal(expander, null, () => { if (expander != null) expander.Expanded -= onExpanded; });
            }
        }

        [TestMethod]
        public void ExpandedEventNotCancelledWhenReparentedInSameTick()
        {
            Expander expander = null;
            int expandedCount = 0;
            var signal = new ManualResetEvent(false);
            TypedEventHandler<Expander, ExpanderExpandedEventArgs> onExpanded = (s, e) => { expandedCount++; signal.Set(); };

            try
            {
                StackPanel panel1 = null, panel2 = null;
                RunOnUIThread.Execute(() =>
                {
                    expander = new Expander { Header = "Reparent", Content = new Border { Height = 80, Width = 200 }, IsExpanded = false };
                    expander.Expanded += onExpanded;
                    panel1 = new StackPanel();
                    panel2 = new StackPanel();
                    panel1.Children.Add(expander);
                    var host = new StackPanel();
                    host.Children.Add(panel1);
                    host.Children.Add(panel2);
                    Content = host;
                    Content.UpdateLayout();
                });
                IdleSynchronizer.Wait();

                int countAfterBlock = -1;
                RunOnUIThread.Execute(() =>
                {
                    // Expand first so Unloaded is subscribed, then remove and re-add in the same tick;
                    // async Unloaded sees XamlRoot != null and must not cancel the pending expansion.
                    expander.IsExpanded = true;
                    panel1.Children.Remove(expander);
                    panel2.Children.Add(expander);
                    countAfterBlock = expandedCount;
                });
                Verify.AreEqual(0, countAfterBlock, "Expanded should still be pending immediately after same-tick reparent");
                Verify.IsTrue(signal.WaitOne(TimeSpan.FromSeconds(5)), "Same-tick reparent must not cancel Expanded");
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() => { Verify.AreEqual(1, expandedCount); });
            }
            finally
            {
                CleanupExpanderAndSignal(expander, signal, () => { if (expander != null) expander.Expanded -= onExpanded; });
            }
        }

        [TestMethod]
        public void ExpandedEventCancelledOnUnloadMidTransitionAndNotRaisedOnLaterRetemplate()
        {
            bool animationsEnabled = new UISettings().AnimationsEnabled;
            Expander expander = null;
            int expandedCount = 0;
            TypedEventHandler<Expander, ExpanderExpandedEventArgs> onExpanded = (s, e) => expandedCount++;

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    expander = new Expander { Header = "Unload mid-transition", Content = new Border { Height = 80, Width = 200 }, IsExpanded = false };
                    expander.Expanded += onExpanded;
                    Content = expander;
                    Content.UpdateLayout();
                });
                IdleSynchronizer.Wait();

                ControlTemplate originalTemplate = null;
                int countBeforeUnload = -1;
                RunOnUIThread.Execute(() =>
                {
                    originalTemplate = expander.Template;
                    expander.IsExpanded = true;
                    countBeforeUnload = expandedCount;
                    Content = null;
                });

                Thread.Sleep(500);
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    if (animationsEnabled)
                    {
                        Verify.AreEqual(0, countBeforeUnload, "Expand storyboard should still be pending before unload");
                        Verify.AreEqual(0, expandedCount, "Unloading mid-transition should cancel the pending Expanded event");
                    }
                    else
                    {
                        Verify.AreEqual(countBeforeUnload, expandedCount, "Unloading must not raise an additional Expanded event when animations are disabled");
                    }

                    expander.Template = null;
                    expander.Template = originalTemplate;
                    Content = expander;
                    Content.UpdateLayout();
                });

                Thread.Sleep(500);
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    if (animationsEnabled)
                    {
                        Verify.AreEqual(0, expandedCount, "Later re-template after unload must not raise a stale Expanded event");
                    }
                    else
                    {
                        Verify.AreEqual(countBeforeUnload, expandedCount, "Later re-template after unload must not raise a duplicate Expanded event when animations are disabled");
                    }
                });
            }
            finally
            {
                CleanupExpanderAndSignal(expander, null, () => { if (expander != null) expander.Expanded -= onExpanded; });
            }
        }

        [TestMethod]
        public void ExpandedEventWorksInsideOpenPopupBeforeLoaded()
        {
            Expander expander = null;
            Popup popup = null;
            int expandedCount = 0;
            var signal = new ManualResetEvent(false);
            TypedEventHandler<Expander, ExpanderExpandedEventArgs> onExpanded = (s, e) => { expandedCount++; signal.Set(); };

            try
            {
                int countBeforeLoaded = -1;
                RunOnUIThread.Execute(() =>
                {
                    var host = new Grid();
                    Content = host;
                    Content.UpdateLayout();

                    expander = new Expander { Header = "Popup Expander", Content = new Border { Height = 80, Width = 200 }, IsExpanded = false };
                    expander.Expanded += onExpanded;
                    popup = new Popup { XamlRoot = host.XamlRoot, Child = expander, IsOpen = true };
                    expander.ApplyTemplate();
                    Verify.IsFalse(expander.IsLoaded, "Expander in newly opened Popup should not have fired Loaded yet");
                    expander.IsExpanded = true;
                    countBeforeLoaded = expandedCount;
                });

                Verify.AreEqual(0, countBeforeLoaded, "Open-popup Expander must await expand transition even before Loaded fires");
                Verify.IsTrue(signal.WaitOne(TimeSpan.FromSeconds(5)), "Expanded did not fire for open-popup Expander");
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() => { Verify.AreEqual(1, expandedCount); });
            }
            finally
            {
                CleanupExpanderAndSignal(expander, signal, () =>
                {
                    if (expander != null) expander.Expanded -= onExpanded;
                    if (popup != null) { popup.IsOpen = false; popup.Child = null; }
                });
            }
        }

        [TestMethod]
        public void ExpandedEventReconcilesAdditionalCustomStateBeforeExpand()
        {
            bool animationsEnabled = new UISettings().AnimationsEnabled;
            Expander expander = null;
            int expandedCount = 0;
            string currentState = null;
            Visibility vis = Visibility.Collapsed;
            var signal = new ManualResetEvent(false);
            TypedEventHandler<Expander, ExpanderExpandedEventArgs> onExpanded = (s, e) =>
            {
                expandedCount++;
                currentState = FindVisualStateGroup(expander, "ExpandStates")?.CurrentState?.Name;
                (vis, _) = ReadContentState(expander);
                signal.Set();
            };

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    expander = new Expander
                    {
                        Header = "Custom state",
                        Content = new Border { Height = 80, Width = 200 },
                        IsExpanded = false,
                        Template = CreateTransitionExpanderTemplate(
                            "<VisualTransition From='CustomIdle' To='ExpandDown'><Storyboard><DoubleAnimation Storyboard.TargetName='ExpanderContent' Storyboard.TargetProperty='(UIElement.RenderTransform).(CompositeTransform.TranslateY)' From='-80' To='0' Duration='0:0:0.25' /></Storyboard></VisualTransition>",
                            "", "controls:Expander", "<VisualState x:Name='CustomIdle' />")
                    };
                    expander.Expanded += onExpanded;
                    Content = expander;
                    Content.UpdateLayout();
                });
                IdleSynchronizer.Wait();

                int syncCount = -1;
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(VisualStateManager.GoToState(expander, "CustomIdle", false), "Should move to CustomIdle");
                    expander.IsExpanded = true;
                    syncCount = expandedCount;
                });
                if (animationsEnabled) Verify.AreEqual(0, syncCount, "Must await CustomIdle -> ExpandDown VisualTransition");
                Verify.IsTrue(signal.WaitOne(TimeSpan.FromSeconds(5)), "Expanded did not fire after CustomIdle -> ExpandDown transition");
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(1, expandedCount);
                    Verify.AreEqual("ExpandDown", currentState);
                    Verify.AreEqual(Visibility.Visible, vis);
                });
            }
            finally
            {
                CleanupExpanderAndSignal(expander, signal, () => { if (expander != null) expander.Expanded -= onExpanded; });
            }
        }

        [TestMethod]
        public void ExpandedEventNotDuplicatedWhenCustomVisualStateManagerTogglesReentrantly()
        {
            Expander expander = null;
            int expandedCount = 0;
            TypedEventHandler<Expander, ExpanderExpandedEventArgs> onExpanded = (s, e) => expandedCount++;

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    expander = new Expander
                    {
                        Header = "Reentrant VSM",
                        Content = new TextBlock { Text = "Body" },
                        IsExpanded = false,
                        Template = (ControlTemplate)XamlReader.Load(
                            "<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:controls='using:Microsoft.UI.Xaml.Controls' TargetType='controls:Expander'><Grid><ContentPresenter Content='{TemplateBinding Content}'/></Grid></ControlTemplate>")
                    };
                    expander.Expanded += onExpanded;
                    Content = expander;
                    Content.UpdateLayout();

                    var templateRoot = (FrameworkElement)VisualTreeHelper.GetChild(expander, 0);
                    VisualStateManager.SetCustomVisualStateManager(templateRoot, new ReentrantExpanderVisualStateManager());
                    expander.IsExpanded = true;

                    Verify.IsTrue(expander.IsExpanded);
                    Verify.AreEqual(1, expandedCount, "Reentrant custom VisualStateManager toggle must raise Expanded only once");
                });
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() => { Verify.AreEqual(1, expandedCount); });
            }
            finally
            {
                CleanupExpanderAndSignal(expander, null, () => { if (expander != null) expander.Expanded -= onExpanded; });
            }
        }
    }
}