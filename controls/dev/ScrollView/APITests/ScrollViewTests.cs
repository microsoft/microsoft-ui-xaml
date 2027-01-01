// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using Microsoft.UI.Private.Controls;
using MUXControlsTestApp.Utilities;
using System;
using System.Collections.Generic;
using System.Threading;
using Windows.Foundation;
using Windows.UI.ViewManagement;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Hosting;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Shapes;
using Microsoft.UI.Xaml.Media;

using System.Runtime.InteropServices;
using System.Diagnostics;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

using ScrollView = Microsoft.UI.Xaml.Controls.ScrollView;
using ScrollBarVisibility = Microsoft.UI.Xaml.Controls.ScrollingScrollBarVisibility;
using ScrollPresenter = Microsoft.UI.Xaml.Controls.Primitives.ScrollPresenter;
using ScrollingContentOrientation = Microsoft.UI.Xaml.Controls.ScrollingContentOrientation;
using ScrollingScrollMode = Microsoft.UI.Xaml.Controls.ScrollingScrollMode;
using ScrollingInputKinds = Microsoft.UI.Xaml.Controls.ScrollingInputKinds;
using ScrollingChainMode = Microsoft.UI.Xaml.Controls.ScrollingChainMode;
using ScrollingRailMode = Microsoft.UI.Xaml.Controls.ScrollingRailMode;
using ScrollingZoomMode = Microsoft.UI.Xaml.Controls.ScrollingZoomMode;
using ScrollingAnchorRequestedEventArgs = Microsoft.UI.Xaml.Controls.ScrollingAnchorRequestedEventArgs;
using MUXControlsTestHooksLoggingMessageEventArgs = Microsoft.UI.Private.Controls.MUXControlsTestHooksLoggingMessageEventArgs;
using ScrollViewTestHooks = Microsoft.UI.Private.Controls.ScrollViewTestHooks;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    [TestClass]
    public class ScrollViewTests : ApiTestBase
    {
        private const int c_MaxWaitDuration = 5000;
        private const double c_epsilon = 0.0000001;

        private const ScrollingInputKinds c_defaultIgnoredInputKinds = ScrollingInputKinds.None;
        private const ScrollingChainMode c_defaultHorizontalScrollChainMode = ScrollingChainMode.Auto;
        private const ScrollingChainMode c_defaultVerticalScrollChainMode = ScrollingChainMode.Auto;
        private const ScrollingRailMode c_defaultHorizontalScrollRailMode = ScrollingRailMode.Enabled;
        private const ScrollingRailMode c_defaultVerticalScrollRailMode = ScrollingRailMode.Enabled;
        private const ScrollingScrollMode c_defaultComputedHorizontalScrollMode = ScrollingScrollMode.Disabled;
        private const ScrollingScrollMode c_defaultComputedVerticalScrollMode = ScrollingScrollMode.Disabled;
        private const ScrollingScrollMode c_defaultHorizontalScrollMode = ScrollingScrollMode.Auto;
        private const ScrollingScrollMode c_defaultVerticalScrollMode = ScrollingScrollMode.Auto;
        private const ScrollingChainMode c_defaultZoomChainMode = ScrollingChainMode.Auto;
        private const ScrollingZoomMode c_defaultZoomMode = ScrollingZoomMode.Disabled;
        private const ScrollingContentOrientation c_defaultContentOrientation = ScrollingContentOrientation.Vertical;
        private const bool c_defaultCanContentRenderOutsideBounds = false;
        private const double c_defaultMinZoomFactor = 0.1;
        private const double c_defaultMaxZoomFactor = 10.0;
        private const double c_defaultAnchorRatio = 0.0;

        private const double c_defaultUIScrollViewContentWidth = 1200.0;
        private const double c_defaultUIScrollViewContentHeight = 600.0;
        private const double c_defaultUIScrollViewWidth = 300.0;
        private const double c_defaultUIScrollViewHeight = 200.0;

        private bool m_trackScrollViewStateChanges = false;
        private ScrollViewVisualStateCounts m_scrollViewVisualStateCounts;

        [TestMethod]
        [TestProperty("Description", "Verifies the ScrollView default properties.")]
        public void VerifyDefaultPropertyValues()
        {
            RunOnUIThread.Execute(() =>
            {
                ScrollView scrollView = new ScrollView();
                Verify.IsNotNull(scrollView);

                Log.Comment("Verifying ScrollView default property values");
                Verify.IsNull(scrollView.Content);
                Verify.IsNull(scrollView.CurrentAnchor);
                Verify.IsNull(scrollView.ScrollPresenter);
                Verify.AreEqual(c_defaultComputedHorizontalScrollMode, scrollView.ComputedHorizontalScrollMode);
                Verify.AreEqual(c_defaultComputedVerticalScrollMode, scrollView.ComputedVerticalScrollMode);
                Verify.AreEqual(c_defaultIgnoredInputKinds, scrollView.IgnoredInputKinds);
                Verify.AreEqual(c_defaultCanContentRenderOutsideBounds, scrollView.CanContentRenderOutsideBounds);
                Verify.AreEqual(c_defaultContentOrientation, scrollView.ContentOrientation);
                Verify.AreEqual(c_defaultHorizontalScrollChainMode, scrollView.HorizontalScrollChainMode);
                Verify.AreEqual(c_defaultVerticalScrollChainMode, scrollView.VerticalScrollChainMode);
                Verify.AreEqual(c_defaultHorizontalScrollRailMode, scrollView.HorizontalScrollRailMode);
                Verify.AreEqual(c_defaultVerticalScrollRailMode, scrollView.VerticalScrollRailMode);
                Verify.AreEqual(c_defaultHorizontalScrollMode, scrollView.HorizontalScrollMode);
                Verify.AreEqual(c_defaultVerticalScrollMode, scrollView.VerticalScrollMode);
                Verify.AreEqual(c_defaultZoomMode, scrollView.ZoomMode);
                Verify.AreEqual(c_defaultZoomChainMode, scrollView.ZoomChainMode);
                Verify.IsGreaterThan(scrollView.MinZoomFactor, c_defaultMinZoomFactor - c_epsilon);
                Verify.IsLessThan(scrollView.MinZoomFactor, c_defaultMinZoomFactor + c_epsilon);
                Verify.IsGreaterThan(scrollView.MaxZoomFactor, c_defaultMaxZoomFactor - c_epsilon);
                Verify.IsLessThan(scrollView.MaxZoomFactor, c_defaultMaxZoomFactor + c_epsilon);
                Verify.AreEqual(c_defaultAnchorRatio, scrollView.HorizontalAnchorRatio);
                Verify.AreEqual(c_defaultAnchorRatio, scrollView.VerticalAnchorRatio);
                Verify.AreEqual(0.0, scrollView.ExtentWidth);
                Verify.AreEqual(0.0, scrollView.ExtentHeight);
                Verify.AreEqual(0.0, scrollView.ViewportWidth);
                Verify.AreEqual(0.0, scrollView.ViewportHeight);
                Verify.AreEqual(0.0, scrollView.ScrollableWidth);
                Verify.AreEqual(0.0, scrollView.ScrollableHeight);
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the ScrollView properties after template application.")]
        public void VerifyScrollPresenterAttachedProperties()
        {
            using (PrivateLoggingHelper privateSVLoggingHelper = new PrivateLoggingHelper("ScrollView", "ScrollPresenter"))
            {
                ScrollView scrollView = null;
                Rectangle rectangleScrollViewContent = null;
                AutoResetEvent scrollViewLoadedEvent = new AutoResetEvent(false);
                AutoResetEvent scrollViewUnloadedEvent = new AutoResetEvent(false);

                RunOnUIThread.Execute(() =>
                {
                    rectangleScrollViewContent = new Rectangle();
                    scrollView = new ScrollView();

                    SetupDefaultUI(scrollView, rectangleScrollViewContent, scrollViewLoadedEvent, scrollViewUnloadedEvent);
                });

                WaitForEvent("Waiting for Loaded event", scrollViewLoadedEvent);

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Setting ScrollPresenter-cloned properties to non-default values");
                    scrollView.CanContentRenderOutsideBounds = true;
                    scrollView.IgnoredInputKinds = ScrollingInputKinds.MouseWheel | ScrollingInputKinds.Pen;
                    scrollView.ContentOrientation = ScrollingContentOrientation.Horizontal;
                    scrollView.HorizontalScrollChainMode = ScrollingChainMode.Always;
                    scrollView.VerticalScrollChainMode = ScrollingChainMode.Never;
                    scrollView.HorizontalScrollRailMode = ScrollingRailMode.Disabled;
                    scrollView.VerticalScrollRailMode = ScrollingRailMode.Disabled;
                    scrollView.HorizontalScrollMode = ScrollingScrollMode.Enabled;
                    scrollView.VerticalScrollMode = ScrollingScrollMode.Disabled;
                    scrollView.ZoomMode = ScrollingZoomMode.Enabled;
                    scrollView.ZoomChainMode = ScrollingChainMode.Never;
                    scrollView.MinZoomFactor = 2.0;
                    scrollView.MaxZoomFactor = 8.0;

                    Log.Comment("Verifying ScrollPresenter-cloned non-default properties");
                    Verify.IsTrue(scrollView.CanContentRenderOutsideBounds);
                    Verify.IsTrue(scrollView.ScrollPresenter.CanContentRenderOutsideBounds);
                    Verify.AreEqual(ScrollingInputKinds.MouseWheel | ScrollingInputKinds.Pen, scrollView.IgnoredInputKinds);
                    Verify.AreEqual(ScrollingContentOrientation.Horizontal, scrollView.ContentOrientation);
                    Verify.AreEqual(ScrollingChainMode.Always, scrollView.HorizontalScrollChainMode);
                    Verify.AreEqual(ScrollingChainMode.Never, scrollView.VerticalScrollChainMode);
                    Verify.AreEqual(ScrollingRailMode.Disabled, scrollView.HorizontalScrollRailMode);
                    Verify.AreEqual(ScrollingRailMode.Disabled, scrollView.VerticalScrollRailMode);
                    Verify.AreEqual(ScrollingScrollMode.Enabled, scrollView.HorizontalScrollMode);
                    Verify.AreEqual(ScrollingScrollMode.Disabled, scrollView.VerticalScrollMode);
                    Verify.AreEqual(ScrollingScrollMode.Enabled, scrollView.ComputedHorizontalScrollMode);
                    Verify.AreEqual(ScrollingScrollMode.Disabled, scrollView.ComputedVerticalScrollMode);
                    Verify.AreEqual(ScrollingZoomMode.Enabled, scrollView.ZoomMode);
                    Verify.AreEqual(ScrollingChainMode.Never, scrollView.ZoomChainMode);
                    Verify.IsGreaterThan(scrollView.MinZoomFactor, 2.0 - c_epsilon);
                    Verify.IsLessThan(scrollView.MinZoomFactor, 2.0 + c_epsilon);
                    Verify.IsGreaterThan(scrollView.MaxZoomFactor, 8.0 - c_epsilon);
                    Verify.IsLessThan(scrollView.MaxZoomFactor, 8.0 + c_epsilon);

                    Log.Comment("Resetting window content and ScrollView");
                    Content = null;
                    scrollView = null;
                });

                WaitForEvent("Waiting for Unloaded event", scrollViewUnloadedEvent);

                IdleSynchronizer.Wait();
                Log.Comment("Garbage collecting...");
                GC.Collect();
                GC.WaitForPendingFinalizers();
                GC.Collect();
                Log.Comment("Done");
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies default-template clipping follows CanContentRenderOutsideBounds.")]
        public void VerifyContentClippingVisualState()
        {
            ScrollView scrollView = null;
            Rectangle rectangleScrollViewContent = null;
            AutoResetEvent scrollViewLoadedEvent = new AutoResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                rectangleScrollViewContent = new Rectangle();
                Style scrollViewStyle = new Style
                {
                    TargetType = typeof(ScrollView),
                };
                Setter cornerRadiusSetter = new Setter
                {
                    Property = Control.CornerRadiusProperty,
                    Value = new CornerRadius(12),
                };
                scrollViewStyle.Setters.Add(cornerRadiusSetter);

                scrollView = new ScrollView
                {
                    CanContentRenderOutsideBounds = true,
                    Style = scrollViewStyle,
                    Template = (ControlTemplate)XamlReader.Load(TestUtilities.ProcessTestXamlForRepo(
                        @"<ControlTemplate
                            xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                            xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                            xmlns:controls='using:Microsoft.UI.Xaml.Controls'
                            xmlns:primitives='using:Microsoft.UI.Xaml.Controls.Primitives'
                            TargetType='controls:ScrollView'>
                            <Grid x:Name='PART_Root' CornerRadius='{TemplateBinding CornerRadius}'>
                                <VisualStateManager.VisualStateGroups>
                                    <VisualStateGroup x:Name='ContentClippingStates'>
                                        <VisualState x:Name='ContentClipped' />
                                        <VisualState x:Name='ContentNotClipped'>
                                            <VisualState.Setters>
                                                <Setter Target='PART_Root.CornerRadius' Value='0' />
                                            </VisualState.Setters>
                                        </VisualState>
                                    </VisualStateGroup>
                                </VisualStateManager.VisualStateGroups>
                                <primitives:ScrollPresenter
                                    x:Name='PART_ScrollPresenter'
                                    CanContentRenderOutsideBounds='{TemplateBinding CanContentRenderOutsideBounds}'
                                    Content='{TemplateBinding Content}' />
                            </Grid>
                        </ControlTemplate>")),
                };

                SetupDefaultUI(scrollView, rectangleScrollViewContent, scrollViewLoadedEvent);
            });

            WaitForEvent("Waiting for Loaded event", scrollViewLoadedEvent);
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Grid root = VisualTreeHelper.GetChild(scrollView, 0) as Grid;
                Verify.IsNotNull(root);
                Verify.AreEqual("PART_Root", root.Name);
                Verify.IsTrue(scrollView.CanContentRenderOutsideBounds);
                Verify.IsTrue(scrollView.ScrollPresenter.CanContentRenderOutsideBounds);
                Verify.AreEqual(new CornerRadius(12), scrollView.CornerRadius);

                Verify.AreEqual(new CornerRadius(0), root.CornerRadius);
                Verify.IsNull(scrollView.ScrollPresenter.Clip);

                Log.Comment("Setting a local CornerRadius while content clipping is disabled.");
                scrollView.CornerRadius = new CornerRadius(20);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Grid root = VisualTreeHelper.GetChild(scrollView, 0) as Grid;
                Verify.AreEqual(new CornerRadius(20), root.CornerRadius);

                Log.Comment("Clearing the local CornerRadius.");
                scrollView.ClearValue(Control.CornerRadiusProperty);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Grid root = VisualTreeHelper.GetChild(scrollView, 0) as Grid;
                Verify.AreEqual(new CornerRadius(12), scrollView.CornerRadius);
                Verify.AreEqual(new CornerRadius(0), root.CornerRadius);

                Log.Comment("Restoring content clipping.");
                scrollView.CanContentRenderOutsideBounds = false;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Grid root = VisualTreeHelper.GetChild(scrollView, 0) as Grid;
                Verify.AreEqual(new CornerRadius(12), root.CornerRadius);
                Verify.IsNotNull(scrollView.ScrollPresenter.Clip);

                Content = null;
            });
        }

        // Scenario: a ScrollView whose template has a vertical ScrollBar part and a PART_ScrollBarsSeparator, but no
        //           PART_HorizontalScrollBar, with both HorizontalScrollBarVisibility and VerticalScrollBarVisibility set to Visible,
        //           auto-hiding scroll controllers (test hook) and no mouse over the control. It is loaded, disabled and enabled again.
        // Expected: both computed scroll bar visibilities are Visible, so the separator part is made Visible; the vertical ScrollBar
        //           part is driven by the ScrollView (Maximum = ScrollableHeight, ViewportSize = ViewportHeight); the
        //           ScrollBarsSeparatorStates group is ScrollBarsSeparatorCollapsed while enabled and
        //           ScrollBarsSeparatorCollapsedDisabled while disabled (ScrollBarsSeparatorCollapsedWithoutAnimation /
        //           ScrollBarsSeparatorCollapsed when OS animations are off), i.e. the auto-hiding separator is not expanded.
        // A failure means: ScrollView::UpdateScrollControllersSeparatorVisualState (with AreBothScrollControllersVisible and
        //           SharedHelpers::IsAncestor) mishandles a template that lacks one scroll controller, or the remaining
        //           ScrollBar part is no longer driven.
        [TestMethod]
        [TestProperty("Description", "Verifies a ScrollView template without a horizontal scroll bar part drives its vertical ScrollBar and keeps the auto-hiding scroll bars separator collapsed.")]
        public void VerifyScrollBarsSeparatorStaysCollapsedWithoutHorizontalScrollBarPart()
        {
            if (!PlatformConfiguration.IsDebugBuildConfiguration())
            {
                // ScrollViewTestHooks, which forces the auto-hiding scroll controllers, is only available in debug product builds.
                Log.Warning("Test is disabled on non-debug builds.");
                return;
            }

            ScrollView scrollView = null;
            Rectangle rectangleScrollViewContent = null;
            AutoResetEvent scrollViewLoadedEvent = new AutoResetEvent(false);
            bool animationsEnabled = new UISettings().AnimationsEnabled;
            Exception uiException = null;

            // The ScrollView updates its visual states when IsEnabledChanged is raised. That event is raised asynchronously, sometimes after
            // IdleSynchronizer.Wait() has returned, so it needs to be awaited before the states are read.
            AutoResetEvent isEnabledChangedEvent = new AutoResetEvent(false);
            DependencyPropertyChangedEventHandler isEnabledChangedHandler = (object sender, DependencyPropertyChangedEventArgs args) =>
            {
                Log.Comment($"ScrollView.IsEnabledChanged event handler - NewValue={args.NewValue}");
                isEnabledChangedEvent.Set();
            };

            string GetSeparatorState()
            {
                Grid root = VisualTreeHelper.GetChild(scrollView, 0) as Grid;
                Verify.IsNotNull(root, "Template root");
                foreach (VisualStateGroup group in VisualStateManager.GetVisualStateGroups(root))
                {
                    if (group.Name == "ScrollBarsSeparatorStates")
                    {
                        return group.CurrentState?.Name;
                    }
                }
                return null;
            }

            RunOnUIThread.Execute(() =>
            {
                rectangleScrollViewContent = new Rectangle();
                scrollView = new ScrollView
                {
                    HorizontalScrollBarVisibility = ScrollBarVisibility.Visible,
                    VerticalScrollBarVisibility = ScrollBarVisibility.Visible,
                    Template = (ControlTemplate)XamlReader.Load(TestUtilities.ProcessTestXamlForRepo(
                        @"<ControlTemplate
                            xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                            xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                            xmlns:controls='using:Microsoft.UI.Xaml.Controls'
                            xmlns:primitives='using:Microsoft.UI.Xaml.Controls.Primitives'
                            TargetType='controls:ScrollView'>
                            <Grid x:Name='PART_Root'>
                                <VisualStateManager.VisualStateGroups>
                                    <VisualStateGroup x:Name='ScrollBarsSeparatorStates'>
                                        <VisualState x:Name='ScrollBarsSeparatorCollapsed' />
                                        <VisualState x:Name='ScrollBarsSeparatorCollapsedDisabled' />
                                        <VisualState x:Name='ScrollBarsSeparatorExpanded' />
                                        <VisualState x:Name='ScrollBarsSeparatorDisplayedWithoutAnimation' />
                                        <VisualState x:Name='ScrollBarsSeparatorExpandedWithoutAnimation' />
                                        <VisualState x:Name='ScrollBarsSeparatorCollapsedWithoutAnimation' />
                                    </VisualStateGroup>
                                </VisualStateManager.VisualStateGroups>
                                <Grid.ColumnDefinitions>
                                    <ColumnDefinition Width='*' />
                                    <ColumnDefinition Width='Auto' />
                                </Grid.ColumnDefinitions>
                                <primitives:ScrollPresenter
                                    x:Name='PART_ScrollPresenter'
                                    Content='{TemplateBinding Content}' />
                                <primitives:ScrollBar
                                    x:Name='PART_VerticalScrollBar'
                                    Grid.Column='1'
                                    Orientation='Vertical' />
                                <Border
                                    x:Name='PART_ScrollBarsSeparator'
                                    Grid.Column='1'
                                    Width='12'
                                    Height='12'
                                    VerticalAlignment='Bottom' />
                            </Grid>
                        </ControlTemplate>")),
                };
            });

            using (ScrollViewTestHooksHelper scrollViewTestHooksHelper = new ScrollViewTestHooksHelper(scrollView, autoHideScrollControllers: true))
            {
                RunOnUIThread.Execute(() =>
                {
                    SetupDefaultUI(scrollView, rectangleScrollViewContent, scrollViewLoadedEvent);
                });

                WaitForEvent("Waiting for Loaded event", scrollViewLoadedEvent);
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    try
                    {
                        scrollView.IsEnabledChanged += isEnabledChangedHandler;

                        Log.Comment($"OS animations enabled: {animationsEnabled}");
                        var verticalScrollBar = VisualTreeUtils.FindVisualChildByName(scrollView, "PART_VerticalScrollBar") as Microsoft.UI.Xaml.Controls.Primitives.ScrollBar;
                        Verify.IsNotNull(verticalScrollBar, "PART_VerticalScrollBar");
                        Verify.IsNull(VisualTreeUtils.FindVisualChildByName(scrollView, "PART_HorizontalScrollBar"), "The template has no PART_HorizontalScrollBar");
                        Verify.AreEqual(Visibility.Visible, scrollView.ComputedHorizontalScrollBarVisibility, "HorizontalScrollBarVisibility=Visible");
                        Verify.AreEqual(Visibility.Visible, scrollView.ComputedVerticalScrollBarVisibility, "VerticalScrollBarVisibility=Visible");
                        var separator = VisualTreeUtils.FindVisualChildByName(scrollView, "PART_ScrollBarsSeparator") as UIElement;
                        Verify.IsNotNull(separator, "PART_ScrollBarsSeparator");
                        Verify.AreEqual(Visibility.Visible, separator.Visibility, "Both computed scroll bar visibilities are Visible, so the separator part is made Visible");
                        Verify.IsTrue(scrollView.ScrollableHeight > 0, $"Precondition: the content is taller than the viewport (ScrollableHeight={scrollView.ScrollableHeight})");
                        Verify.AreEqual(scrollView.ScrollableHeight, verticalScrollBar.Maximum, "The vertical ScrollBar part's Maximum is the ScrollView's ScrollableHeight");
                        Verify.AreEqual(scrollView.ViewportHeight, verticalScrollBar.ViewportSize, "The vertical ScrollBar part's ViewportSize is the ScrollView's ViewportHeight");

                        Verify.AreEqual(animationsEnabled ? "ScrollBarsSeparatorCollapsed" : "ScrollBarsSeparatorCollapsedWithoutAnimation", GetSeparatorState(),
                            "Enabled: the separator stays collapsed");

                        Log.Comment("Disabling the ScrollView.");
                        scrollView.IsEnabled = false;
                        scrollView.UpdateLayout();
                    }
                    catch (Exception e)
                    {
                        uiException = e;
                    }
                });
                Verify.IsNull(uiException, "Loading a ScrollView without a horizontal scroll bar part must not throw: " + uiException);
                WaitForEvent("Waiting for IsEnabledChanged event after disabling the ScrollView", isEnabledChangedEvent);
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    try
                    {
                        Verify.AreEqual(animationsEnabled ? "ScrollBarsSeparatorCollapsedDisabled" : "ScrollBarsSeparatorCollapsed", GetSeparatorState(),
                            "Disabled: the separator stays collapsed");

                        Log.Comment("Enabling the ScrollView.");
                        scrollView.IsEnabled = true;
                        scrollView.UpdateLayout();
                    }
                    catch (Exception e)
                    {
                        uiException = e;
                    }
                });
                Verify.IsNull(uiException, "Disabling the ScrollView must not throw: " + uiException);
                WaitForEvent("Waiting for IsEnabledChanged event after enabling the ScrollView", isEnabledChangedEvent);
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    try
                    {
                        Verify.AreEqual(animationsEnabled ? "ScrollBarsSeparatorCollapsed" : "ScrollBarsSeparatorCollapsedWithoutAnimation", GetSeparatorState(),
                            "Enabled again: the separator stays collapsed");
                    }
                    catch (Exception e)
                    {
                        uiException = e;
                    }
                    finally
                    {
                        scrollView.IsEnabledChanged -= isEnabledChangedHandler;
                        Content = null;
                    }
                });
                IdleSynchronizer.Wait();
                Verify.IsNull(uiException, "Re-enabling the ScrollView must not throw: " + uiException);
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the ScrollPresenter attached properties.")]
        public void VerifyPropertyValuesAfterTemplateApplication()
        {
            using (PrivateLoggingHelper privateSVLoggingHelper = new PrivateLoggingHelper("ScrollView", "ScrollPresenter"))
            {
                ScrollView scrollView = null;
                Rectangle rectangleScrollViewContent = null;
                AutoResetEvent scrollViewLoadedEvent = new AutoResetEvent(false);
                AutoResetEvent scrollViewUnloadedEvent = new AutoResetEvent(false);

                RunOnUIThread.Execute(() =>
                {
                    rectangleScrollViewContent = new Rectangle();
                    scrollView = new ScrollView();

                    SetupDefaultUI(scrollView, rectangleScrollViewContent, scrollViewLoadedEvent, scrollViewUnloadedEvent);
                });

                WaitForEvent("Waiting for Loaded event", scrollViewLoadedEvent);

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Verifying ScrollView property values after Loaded event");
                    Verify.AreEqual(rectangleScrollViewContent, scrollView.Content);
                    Verify.IsNull(scrollView.CurrentAnchor);
                    Verify.IsNotNull(scrollView.ScrollPresenter);
                    Verify.AreEqual(rectangleScrollViewContent, scrollView.ScrollPresenter.Content);
                    Verify.AreEqual(c_defaultUIScrollViewContentWidth, scrollView.ExtentWidth);
                    Verify.AreEqual(c_defaultUIScrollViewContentHeight, scrollView.ExtentHeight);
                    Verify.AreEqual(c_defaultUIScrollViewWidth, scrollView.ViewportWidth);
                    Verify.AreEqual(c_defaultUIScrollViewHeight, scrollView.ViewportHeight);
                    Verify.AreEqual(c_defaultUIScrollViewContentWidth - c_defaultUIScrollViewWidth, scrollView.ScrollableWidth);
                    Verify.AreEqual(c_defaultUIScrollViewContentHeight - c_defaultUIScrollViewHeight, scrollView.ScrollableHeight);

                    Log.Comment("Resetting window content and ScrollView");
                    Content = null;
                    scrollView = null;
                });

                WaitForEvent("Waiting for Unloaded event", scrollViewUnloadedEvent);

                IdleSynchronizer.Wait();
                Log.Comment("Garbage collecting...");
                GC.Collect();
                GC.WaitForPendingFinalizers();
                GC.Collect();
                Log.Comment("Done");
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the ScrollView visual state changes based on the AutoHideScrollBars, IsEnabled and ScrollBarVisibility settings.")]
        [TestProperty("Ignore", "True")] // Disabled due to #41343576
        public void VerifyVisualStates()
        {
            UISettings settings = new UISettings();
            if (!settings.AnimationsEnabled)
            {
                Log.Warning("Test is disabled when animations are turned off.");
                return;
            }

            using (PrivateLoggingHelper privateSVLoggingHelper = new PrivateLoggingHelper("ScrollView"))
            {
                MUXControlsTestHooks.LoggingMessage += MUXControlsTestHooks_LoggingMessageForVisualStateChange;

                VerifyVisualStates(ScrollBarVisibility.Auto, autoHideScrollControllers: true);
                VerifyVisualStates(ScrollBarVisibility.Visible, autoHideScrollControllers: true);

                VerifyVisualStates(ScrollBarVisibility.Auto, autoHideScrollControllers: false);
                VerifyVisualStates(ScrollBarVisibility.Visible, autoHideScrollControllers: false);

                MUXControlsTestHooks.LoggingMessage -= MUXControlsTestHooks_LoggingMessageForVisualStateChange;
            }
        }

        private void VerifyVisualStates(ScrollBarVisibility scrollBarVisibility, bool autoHideScrollControllers)
        {
            ScrollView scrollView = null;

            RunOnUIThread.Execute(() =>
            {
                m_trackScrollViewStateChanges = true;
                m_scrollViewVisualStateCounts = new ScrollViewVisualStateCounts();
                scrollView = new ScrollView();
            });

            using (ScrollViewTestHooksHelper scrollViewTestHooksHelper = new ScrollViewTestHooksHelper(scrollView, autoHideScrollControllers))
            {
                Rectangle rectangleScrollViewContent = null;
                AutoResetEvent scrollViewLoadedEvent = new AutoResetEvent(false);
                AutoResetEvent scrollViewUnloadedEvent = new AutoResetEvent(false);

                RunOnUIThread.Execute(() =>
                {
                    rectangleScrollViewContent = new Rectangle();
                    scrollView.HorizontalScrollBarVisibility = scrollBarVisibility;
                    scrollView.VerticalScrollBarVisibility = scrollBarVisibility;

                    SetupDefaultUI(
                        scrollView: scrollView,
                        rectangleScrollViewContent: rectangleScrollViewContent,
                        scrollViewLoadedEvent: scrollViewLoadedEvent,
                        scrollViewUnloadedEvent: scrollViewUnloadedEvent,
                        setAsContentRoot: true,
                        useParentGrid: true);
                });

                WaitForEvent("Waiting for Loaded event", scrollViewLoadedEvent);

                RunOnUIThread.Execute(() =>
                {
                    m_trackScrollViewStateChanges = false;
                    Log.Comment($"VerifyVisualStates: isEnabled:True, scrollBarVisibility:{scrollBarVisibility}, autoHideScrollControllers:{autoHideScrollControllers}");

                    VerifyVisualStates(
                        expectedMouseIndicatorStateCount: autoHideScrollControllers ? 0u : (scrollBarVisibility == ScrollBarVisibility.Auto ? 2u : 3u),
                        expectedTouchIndicatorStateCount: 0,
                        expectedNoIndicatorStateCount: autoHideScrollControllers ? (scrollBarVisibility == ScrollBarVisibility.Auto ? 2u : 3u) : 0u,
                        expectedScrollBarsSeparatorCollapsedStateCount: autoHideScrollControllers ? (scrollBarVisibility == ScrollBarVisibility.Auto ? 1u : 3u) : 0u,
                        expectedScrollBarsSeparatorCollapsedDisabledStateCount: 0,
                        expectedScrollBarsSeparatorExpandedStateCount: autoHideScrollControllers ? 0u : (scrollBarVisibility == ScrollBarVisibility.Auto ? 1u : 3u),
                        expectedScrollBarsSeparatorDisplayedWithoutAnimationStateCount: 0,
                        expectedScrollBarsSeparatorExpandedWithoutAnimationStateCount: 0,
                        expectedScrollBarsSeparatorCollapsedWithoutAnimationStateCount: 0);

                    m_scrollViewVisualStateCounts.ResetStateCounts();
                    m_trackScrollViewStateChanges = true;

                    Log.Comment("Disabling ScrollView");
                    scrollView.IsEnabled = false;
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    m_trackScrollViewStateChanges = false;
                    Log.Comment($"VerifyVisualStates: isEnabled:False, scrollBarVisibility:{scrollBarVisibility}, autoHideScrollControllers:{autoHideScrollControllers}");

                    VerifyVisualStates(
                        expectedMouseIndicatorStateCount: autoHideScrollControllers ? 0u : (scrollBarVisibility == ScrollBarVisibility.Auto ? 1u : 3u),
                        expectedTouchIndicatorStateCount: 0,
                        expectedNoIndicatorStateCount: autoHideScrollControllers ? (scrollBarVisibility == ScrollBarVisibility.Auto ? 1u : 3u) : 0u,
                        expectedScrollBarsSeparatorCollapsedStateCount: 0,
                        expectedScrollBarsSeparatorCollapsedDisabledStateCount: scrollBarVisibility == ScrollBarVisibility.Auto ? 0u : 3u,
                        expectedScrollBarsSeparatorExpandedStateCount: 0,
                        expectedScrollBarsSeparatorDisplayedWithoutAnimationStateCount: 0,
                        expectedScrollBarsSeparatorExpandedWithoutAnimationStateCount: 0,
                        expectedScrollBarsSeparatorCollapsedWithoutAnimationStateCount: 0);

                    m_scrollViewVisualStateCounts.ResetStateCounts();
                    m_trackScrollViewStateChanges = true;

                    Log.Comment("Enabling ScrollView");
                    scrollView.IsEnabled = true;
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    m_trackScrollViewStateChanges = false;
                    Log.Comment($"VerifyVisualStates: isEnabled:True, scrollBarVisibility:{scrollBarVisibility}, autoHideScrollControllers:{autoHideScrollControllers}");

                    VerifyVisualStates(
                        expectedMouseIndicatorStateCount: autoHideScrollControllers ? 0u : 3u,
                        expectedTouchIndicatorStateCount: 0,
                        expectedNoIndicatorStateCount: autoHideScrollControllers ? 3u : 0u,
                        expectedScrollBarsSeparatorCollapsedStateCount: autoHideScrollControllers ? (scrollBarVisibility == ScrollBarVisibility.Auto ? 2u : 3u) : 0u,
                        expectedScrollBarsSeparatorCollapsedDisabledStateCount: 0,
                        expectedScrollBarsSeparatorExpandedStateCount: autoHideScrollControllers ? 0u : (scrollBarVisibility == ScrollBarVisibility.Auto ? 2u : 3u),
                        expectedScrollBarsSeparatorDisplayedWithoutAnimationStateCount: 0,
                        expectedScrollBarsSeparatorExpandedWithoutAnimationStateCount: 0,
                        expectedScrollBarsSeparatorCollapsedWithoutAnimationStateCount: 0);

                    Log.Comment("Resetting window content");
                    Content = null;
                    m_scrollViewVisualStateCounts = null;
                });

                WaitForEvent("Waiting for Unloaded event", scrollViewUnloadedEvent);
            }
        }

        private void MUXControlsTestHooks_LoggingMessageForVisualStateChange(object sender, MUXControlsTestHooksLoggingMessageEventArgs args)
        {
            if(m_trackScrollViewStateChanges)
            {
                if (args.IsVerboseLevel)
                {
                    if (args.Message.Contains("ScrollView::GoToState"))
                    {
                        if (args.Message.Contains("NoIndicator"))
                        {
                            m_scrollViewVisualStateCounts.NoIndicatorStateCount++;
                        }
                        else if (args.Message.Contains("TouchIndicator"))
                        {
                            m_scrollViewVisualStateCounts.TouchIndicatorStateCount++;
                        }
                        else if (args.Message.Contains("MouseIndicator"))
                        {
                            m_scrollViewVisualStateCounts.MouseIndicatorStateCount++;
                        }
                        else if (args.Message.Contains("ScrollBarsSeparatorCollapsedDisabled"))
                        {
                            m_scrollViewVisualStateCounts.ScrollBarsSeparatorCollapsedDisabledStateCount++;
                        }
                        else if (args.Message.Contains("ScrollBarsSeparatorCollapsedWithoutAnimation"))
                        {
                            m_scrollViewVisualStateCounts.ScrollBarsSeparatorCollapsedWithoutAnimationStateCount++;
                        }
                        else if (args.Message.Contains("ScrollBarsSeparatorDisplayedWithoutAnimation"))
                        {
                            m_scrollViewVisualStateCounts.ScrollBarsSeparatorDisplayedWithoutAnimationStateCount++;
                        }
                        else if (args.Message.Contains("ScrollBarsSeparatorExpandedWithoutAnimation"))
                        {
                            m_scrollViewVisualStateCounts.ScrollBarsSeparatorExpandedWithoutAnimationStateCount++;
                        }
                        else if (args.Message.Contains("ScrollBarsSeparatorCollapsed"))
                        {
                            m_scrollViewVisualStateCounts.ScrollBarsSeparatorCollapsedStateCount++;
                        }
                        else if (args.Message.Contains("ScrollBarsSeparatorExpanded"))
                        {
                            m_scrollViewVisualStateCounts.ScrollBarsSeparatorExpandedStateCount++;
                        }
                    }
                }
            }
        }

        private void VerifyVisualStates(
            uint expectedMouseIndicatorStateCount,
            uint expectedTouchIndicatorStateCount,
            uint expectedNoIndicatorStateCount,
            uint expectedScrollBarsSeparatorCollapsedStateCount,
            uint expectedScrollBarsSeparatorCollapsedDisabledStateCount,
            uint expectedScrollBarsSeparatorExpandedStateCount,
            uint expectedScrollBarsSeparatorDisplayedWithoutAnimationStateCount,
            uint expectedScrollBarsSeparatorExpandedWithoutAnimationStateCount,
            uint expectedScrollBarsSeparatorCollapsedWithoutAnimationStateCount)
        {
            Log.Comment($"expectedMouseIndicatorStateCount:{expectedMouseIndicatorStateCount}, mouseIndicatorStateCount:{m_scrollViewVisualStateCounts.MouseIndicatorStateCount}");
            Log.Comment($"expectedNoIndicatorStateCount:{expectedNoIndicatorStateCount}, noIndicatorStateCount:{m_scrollViewVisualStateCounts.NoIndicatorStateCount}");
            Log.Comment($"expectedScrollBarsSeparatorCollapsedStateCount:{expectedScrollBarsSeparatorCollapsedStateCount}, scrollBarsSeparatorCollapsedStateCount:{m_scrollViewVisualStateCounts.ScrollBarsSeparatorCollapsedStateCount}");
            Log.Comment($"expectedScrollBarsSeparatorCollapsedDisabledStateCount:{expectedScrollBarsSeparatorCollapsedDisabledStateCount}, scrollBarsSeparatorCollapsedDisabledStateCount:{m_scrollViewVisualStateCounts.ScrollBarsSeparatorCollapsedDisabledStateCount}");
            Log.Comment($"expectedScrollBarsSeparatorExpandedStateCount:{expectedScrollBarsSeparatorExpandedStateCount}, scrollBarsSeparatorExpandedStateCount:{m_scrollViewVisualStateCounts.ScrollBarsSeparatorExpandedStateCount}");

            Verify.AreEqual(expectedMouseIndicatorStateCount, m_scrollViewVisualStateCounts.MouseIndicatorStateCount, "MouseIndicatorStateCount");
            Verify.AreEqual(expectedTouchIndicatorStateCount, m_scrollViewVisualStateCounts.TouchIndicatorStateCount, "TouchIndicatorStateCount");
            Verify.AreEqual(expectedNoIndicatorStateCount, m_scrollViewVisualStateCounts.NoIndicatorStateCount, "NoIndicatorStateCount");
            Verify.AreEqual(expectedScrollBarsSeparatorCollapsedStateCount, m_scrollViewVisualStateCounts.ScrollBarsSeparatorCollapsedStateCount, "ScrollBarsSeparatorCollapsedStateCount");
            Verify.AreEqual(expectedScrollBarsSeparatorCollapsedDisabledStateCount, m_scrollViewVisualStateCounts.ScrollBarsSeparatorCollapsedDisabledStateCount, "ScrollBarsSeparatorCollapsedDisabledStateCount");
            Verify.AreEqual(expectedScrollBarsSeparatorExpandedStateCount, m_scrollViewVisualStateCounts.ScrollBarsSeparatorExpandedStateCount, "ScrollBarsSeparatorExpandedStateCount");
            Verify.AreEqual(expectedScrollBarsSeparatorDisplayedWithoutAnimationStateCount, m_scrollViewVisualStateCounts.ScrollBarsSeparatorDisplayedWithoutAnimationStateCount, "ScrollBarsSeparatorDisplayedWithoutAnimationStateCount");
            Verify.AreEqual(expectedScrollBarsSeparatorExpandedWithoutAnimationStateCount, m_scrollViewVisualStateCounts.ScrollBarsSeparatorExpandedWithoutAnimationStateCount, "ScrollBarsSeparatorExpandedWithoutAnimationStateCount");
            Verify.AreEqual(expectedScrollBarsSeparatorCollapsedWithoutAnimationStateCount, m_scrollViewVisualStateCounts.ScrollBarsSeparatorCollapsedWithoutAnimationStateCount, "ScrollBarsSeparatorCollapsedWithoutAnimationStateCount");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies anchor candidate registration and unregistration.")]
        public void VerifyAnchorCandidateRegistration()
        {
            using (PrivateLoggingHelper privateSVLoggingHelper = new PrivateLoggingHelper("ScrollView", "ScrollPresenter"))
            {
                int expectedAnchorCandidatesCount = 0;
                ScrollPresenter scrollPresenter = null;
                ScrollView scrollView = null;
                Rectangle rectangleScrollViewContent = null;
                AutoResetEvent scrollViewLoadedEvent = new AutoResetEvent(false);
                AutoResetEvent scrollViewAnchorRequestedEvent = new AutoResetEvent(false);

                RunOnUIThread.Execute(() =>
                {
                    rectangleScrollViewContent = new Rectangle();
                    scrollView = new ScrollView();
                    scrollView.HorizontalAnchorRatio = 0.1;

                    SetupDefaultUI(scrollView, rectangleScrollViewContent, scrollViewLoadedEvent);

                    scrollView.AnchorRequested += (ScrollView sender, ScrollingAnchorRequestedEventArgs args) =>
                    {
                        Log.Comment("ScrollView.AnchorRequested event handler. args.AnchorCandidates.Count: " + args.AnchorCandidates.Count);
                        Verify.IsNull(args.AnchorElement);
                        Verify.IsNull(sender.CurrentAnchor);
                        Verify.AreEqual(expectedAnchorCandidatesCount, args.AnchorCandidates.Count);
                        scrollViewAnchorRequestedEvent.Set();
                    };
                });

                WaitForEvent("Waiting for Loaded event", scrollViewLoadedEvent);

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Accessing inner ScrollPresenter control");
                    scrollPresenter = scrollView.ScrollPresenter;

                    Log.Comment("Registering Rectangle as anchor candidate");
                    scrollView.RegisterAnchorCandidate(rectangleScrollViewContent);
                    expectedAnchorCandidatesCount = 1;

                    Log.Comment("Forcing ScrollPresenter layout");
                    scrollPresenter.InvalidateArrange();
                });

                WaitForEvent("Waiting for AnchorRequested event", scrollViewAnchorRequestedEvent);

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Unregistering Rectangle as anchor candidate");
                    scrollView.UnregisterAnchorCandidate(rectangleScrollViewContent);
                    expectedAnchorCandidatesCount = 0;

                    Log.Comment("Forcing ScrollPresenter layout");
                    scrollPresenter.InvalidateArrange();
                });

                WaitForEvent("Waiting for AnchorRequested event", scrollViewAnchorRequestedEvent);

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("ScrollView CurrentAnchor is " + (scrollView.CurrentAnchor == null ? "null" : "non-null"));
                    Verify.IsNull(scrollView.CurrentAnchor);
                    Verify.AreEqual(scrollView.CurrentAnchor, scrollPresenter.CurrentAnchor);
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "GH #10974 repro: calls ElementCompositionPreview.GetElementVisual on a Grid inside a loaded ScrollView and verifies it succeeds and the ScrollView still scrolls.")]
        public void GetElementVisualOnGridInsideLoadedScrollView()
        {
            VerifyGetElementVisualOnGridInsideScrollView(callBeforeLoad: false);
        }

        [TestMethod]
        [TestProperty("Description", "GH #10974 repro: calls ElementCompositionPreview.GetElementVisual on a Grid inside a ScrollView before the window content is shown (as in a window constructor) and verifies the ScrollView loads and scrolls without error.")]
        public void GetElementVisualOnGridInsideScrollViewBeforeLoad()
        {
            VerifyGetElementVisualOnGridInsideScrollView(callBeforeLoad: true);
        }

        private void VerifyGetElementVisualOnGridInsideScrollView(bool callBeforeLoad)
        {
            ScrollView scrollView = null;
            Grid compositionHost = null;
            AutoResetEvent scrollViewLoadedEvent = new AutoResetEvent(false);
            AutoResetEvent scrollCompletedEvent = new AutoResetEvent(false);
            List<string> unhandledErrors = new List<string>();
            Microsoft.UI.Xaml.UnhandledExceptionEventHandler unhandledExceptionHandler = (s, e) =>
            {
                lock (unhandledErrors)
                {
                    unhandledErrors.Add(e.Message);
                }
                e.Handled = true;
            };

            RunOnUIThread.Execute(() => Application.Current.UnhandledException += unhandledExceptionHandler);

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    compositionHost = new Grid() { Width = 400, Height = 800 };
                    scrollView = new ScrollView() { Content = compositionHost };

                    if (callBeforeLoad)
                    {
                        Verify.IsNotNull(ElementCompositionPreview.GetElementVisual(compositionHost));
                    }

                    SetupDefaultUI(scrollView, null /*rectangleScrollViewContent*/, scrollViewLoadedEvent);
                });

                Log.Comment("Waiting for Loaded event");
                bool loaded = scrollViewLoadedEvent.WaitOne(TimeSpan.FromMilliseconds(c_MaxWaitDuration));
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    if (!callBeforeLoad)
                    {
                        string error = null;

                        try
                        {
                            Verify.IsNotNull(ElementCompositionPreview.GetElementVisual(compositionHost));
                        }
                        catch (Exception ex)
                        {
                            error = ex.Message;
                        }

                        Verify.IsNull(error, "ElementCompositionPreview.GetElementVisual on the Grid inside the loaded ScrollView succeeds. Error: " + error);
                    }
                });

                lock (unhandledErrors)
                {
                    Verify.AreEqual(0, unhandledErrors.Count, "No unhandled error is raised. Errors: " + string.Join(" | ", unhandledErrors));
                }

                Verify.IsTrue(loaded, "The ScrollView Loaded event is raised.");

                RunOnUIThread.Execute(() =>
                {
                    scrollView.ScrollCompleted += (sender, args) => scrollCompletedEvent.Set();
                    scrollView.ScrollTo(0.0, 100.0, new ScrollingScrollOptions(ScrollingAnimationMode.Disabled));
                });

                WaitForEvent("Waiting for ScrollCompleted event", scrollCompletedEvent);
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(100.0, scrollView.VerticalOffset, "The ScrollView scrolls its content.");
                });

                lock (unhandledErrors)
                {
                    Verify.AreEqual(0, unhandledErrors.Count, "No unhandled error is raised while scrolling. Errors: " + string.Join(" | ", unhandledErrors));
                }
            }
            finally
            {
                RunOnUIThread.Execute(() => Application.Current.UnhandledException -= unhandledExceptionHandler);
            }
        }

        private void SetupDefaultUI(
            ScrollView scrollView,
            Rectangle rectangleScrollViewContent = null,
            AutoResetEvent scrollViewLoadedEvent = null,
            AutoResetEvent scrollViewUnloadedEvent = null,
            bool setAsContentRoot = true,
            bool useParentGrid = false)
        {
            Log.Comment("Setting up default UI with ScrollView" + (rectangleScrollViewContent == null ? "" : " and Rectangle"));

            LinearGradientBrush twoColorLGB = new LinearGradientBrush() { StartPoint = new Point(0, 0), EndPoint = new Point(1, 1) };

            GradientStop brownGS = new GradientStop() { Color = Colors.Brown, Offset = 0.0 };
            twoColorLGB.GradientStops.Add(brownGS);

            GradientStop orangeGS = new GradientStop() { Color = Colors.Orange, Offset = 1.0 };
            twoColorLGB.GradientStops.Add(orangeGS);

            if (rectangleScrollViewContent != null)
            {
                rectangleScrollViewContent.Width = c_defaultUIScrollViewContentWidth;
                rectangleScrollViewContent.Height = c_defaultUIScrollViewContentHeight;
                rectangleScrollViewContent.Fill = twoColorLGB;
            }

            Verify.IsNotNull(scrollView);
            scrollView.Name = "scrollView";
            scrollView.Width = c_defaultUIScrollViewWidth;
            scrollView.Height = c_defaultUIScrollViewHeight;
            if (rectangleScrollViewContent != null)
            {
                scrollView.Content = rectangleScrollViewContent;
            }

            if (scrollViewLoadedEvent != null)
            {
                scrollView.Loaded += (object sender, RoutedEventArgs e) =>
                {
                    Log.Comment("ScrollView.Loaded event handler");
                    scrollViewLoadedEvent.Set();
                };
            }

            if (scrollViewUnloadedEvent != null)
            {
                scrollView.Unloaded += (object sender, RoutedEventArgs e) =>
                {
                    Log.Comment("ScrollView.Unloaded event handler");
                    scrollViewUnloadedEvent.Set();
                };
            }

            Grid parentGrid = null;

            if (useParentGrid)
            {
                parentGrid = new Grid();
                parentGrid.Width = c_defaultUIScrollViewWidth * 3;
                parentGrid.Height = c_defaultUIScrollViewHeight * 3;

                scrollView.HorizontalAlignment = HorizontalAlignment.Left;
                scrollView.VerticalAlignment = VerticalAlignment.Top;

                parentGrid.Children.Add(scrollView);
            }

            if (setAsContentRoot)
            {
                Log.Comment("Setting window content");
                if (useParentGrid)
                {
                    Content = parentGrid;
                }
                else
                {
                    Content = scrollView;
                }
            }
        }

        private void WaitForEvent(string logComment, EventWaitHandle eventWaitHandle)
        {
            Log.Comment(logComment);
            if (!IsDebuggerPresent())
            {
                if (!eventWaitHandle.WaitOne(TimeSpan.FromMilliseconds(c_MaxWaitDuration)))
                {
                    throw new Exception("Timeout expiration in WaitForEvent.");
                }
            }
            else
            {
                eventWaitHandle.WaitOne();
            }
        }

        [DllImport("kernel32.dll")]
        private static extern bool IsDebuggerPresent();
    }

    // Custom ScrollView that records its visual state changes.
    public class ScrollViewVisualStateCounts
    {
        public uint NoIndicatorStateCount
        {
            get;
            set;
        }

        public uint TouchIndicatorStateCount
        {
            get;
            set;
        }

        public uint MouseIndicatorStateCount
        {
            get;
            set;
        }

        public uint ScrollBarsSeparatorExpandedStateCount
        {
            get;
            set;
        }

        public uint ScrollBarsSeparatorCollapsedStateCount
        {
            get;
            set;
        }

        public uint ScrollBarsSeparatorCollapsedDisabledStateCount
        {
            get;
            set;
        }

        public uint ScrollBarsSeparatorCollapsedWithoutAnimationStateCount
        {
            get;
            set;
        }

        public uint ScrollBarsSeparatorDisplayedWithoutAnimationStateCount
        {
            get;
            set;
        }

        public uint ScrollBarsSeparatorExpandedWithoutAnimationStateCount
        {
            get;
            set;
        }

        public void ResetStateCounts()
        {
            NoIndicatorStateCount = 0;
            TouchIndicatorStateCount = 0;
            MouseIndicatorStateCount = 0;
            ScrollBarsSeparatorExpandedStateCount = 0;
            ScrollBarsSeparatorCollapsedStateCount = 0;
            ScrollBarsSeparatorCollapsedDisabledStateCount = 0;
            ScrollBarsSeparatorCollapsedWithoutAnimationStateCount = 0;
            ScrollBarsSeparatorDisplayedWithoutAnimationStateCount = 0;
            ScrollBarsSeparatorExpandedWithoutAnimationStateCount = 0;
        }
    }
}
