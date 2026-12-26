// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using MUXControlsTestApp.Utilities;
using System;
using System.Collections.Generic;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using Windows.Foundation;
using Common;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    [TestClass]
    public class TabViewTabStripPlacementTests : ApiTestBase
    {
        [TestMethod]
        public void DefaultPlacementIsTopAndMatchesHorizontalLayout()
        {
            TabView tabView = null;
            RunOnUIThread.Execute(() =>
            {
                tabView = CreateTestTabView(3);
                Content = tabView;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(TabViewTabStripPlacement.Top, tabView.TabStripPlacement);

                var stripBounds = GetBoundsRelativeTo(FindVisualChildByName<Grid>(tabView, "TabContainerGrid"), tabView);
                var contentBounds = GetBoundsRelativeTo(FindVisualChildByName<ContentPresenter>(tabView, "TabContentPresenter"), tabView);
                Verify.IsLessThanOrEqual(stripBounds.Bottom, contentBounds.Top + 1.0, "Top strip should sit above content");

                var tab0Bounds = GetBoundsRelativeTo((TabViewItem)tabView.TabItems[0], tabView);
                var tab1Bounds = GetBoundsRelativeTo((TabViewItem)tabView.TabItems[1], tabView);
                Verify.IsGreaterThan(tab1Bounds.Left, tab0Bounds.Left, "Top tabs should lay out left-to-right");
                Verify.IsLessThan(Math.Abs(tab1Bounds.Top - tab0Bounds.Top), 1.0, "Top tabs should align vertically");

                var listView = FindVisualChildByName<TabViewListView>(tabView, "TabListView");
                var itemsPanel = listView.ItemsPanelRoot as ItemsStackPanel;
                Verify.IsNotNull(itemsPanel);
                Verify.AreEqual(Orientation.Horizontal, itemsPanel.Orientation);

                var peer = FrameworkElementAutomationPeer.CreatePeerForElement(tabView);
                Verify.AreEqual(AutomationOrientation.Horizontal, peer.GetOrientation());
            });
        }

        [TestMethod]
        public void AllFourPlacementsPositionTabStripHeaderFooterAddButtonAndContentCorrectly()
        {
            TabView tabView = null;
            RunOnUIThread.Execute(() =>
            {
                tabView = CreateTestTabView(3);
                tabView.TabStripHeader = new TextBlock { Text = "Header", MinWidth = 40, MinHeight = 24 };
                tabView.TabStripFooter = new TextBlock { Text = "Footer", MinWidth = 40, MinHeight = 24 };
                Content = tabView;
            });
            IdleSynchronizer.Wait();

            // Verify Top -> Bottom -> Left -> Right -> Top transitions on a live TabView
            var placements = new[]
            {
                TabViewTabStripPlacement.Top,
                TabViewTabStripPlacement.Bottom,
                TabViewTabStripPlacement.Left,
                TabViewTabStripPlacement.Right,
                TabViewTabStripPlacement.Top
            };

            foreach (var placement in placements)
            {
                RunOnUIThread.Execute(() =>
                {
                    tabView.TabStripPlacement = placement;
                    tabView.UpdateLayout();
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(placement, tabView.TabStripPlacement);

                    var stripBounds = GetBoundsRelativeTo(FindVisualChildByName<Grid>(tabView, "TabContainerGrid"), tabView);
                    var contentBounds = GetBoundsRelativeTo(FindVisualChildByName<ContentPresenter>(tabView, "TabContentPresenter"), tabView);
                    var headerBounds = GetBoundsRelativeTo(FindVisualChildByName<ContentPresenter>(tabView, "LeftContentPresenter"), tabView);
                    var footerBounds = GetBoundsRelativeTo(FindVisualChildByName<ContentPresenter>(tabView, "RightContentPresenter"), tabView);
                    var addButtonBounds = GetBoundsRelativeTo(FindVisualChildByName<Button>(tabView, "AddButton"), tabView);
                    var tab0Bounds = GetBoundsRelativeTo((TabViewItem)tabView.TabItems[0], tabView);
                    var tab1Bounds = GetBoundsRelativeTo((TabViewItem)tabView.TabItems[1], tabView);
                    var listView = FindVisualChildByName<TabViewListView>(tabView, "TabListView");
                    var itemsPanel = listView.ItemsPanelRoot as ItemsStackPanel;
                    var peer = FrameworkElementAutomationPeer.CreatePeerForElement(tabView);

                    Log.Comment($"Placement={placement}: strip={stripBounds}, content={contentBounds}, tab0={tab0Bounds}, tab1={tab1Bounds}");

                    switch (placement)
                    {
                        case TabViewTabStripPlacement.Top:
                            Verify.IsLessThanOrEqual(stripBounds.Bottom, contentBounds.Top + 1.0, "Top: strip above content");
                            Verify.IsLessThanOrEqual(headerBounds.Right, tab0Bounds.Left + 1.0, "Top: header left of tabs");
                            Verify.IsGreaterThan(tab1Bounds.Left, tab0Bounds.Left, "Top: tabs laid out horizontally");
                            Verify.IsGreaterThanOrEqual(addButtonBounds.Left, tab1Bounds.Right - 1.0, "Top: add button right of tabs");
                            Verify.IsGreaterThanOrEqual(footerBounds.Left, addButtonBounds.Right - 1.0, "Top: footer right of add button");
                            Verify.AreEqual(Orientation.Horizontal, itemsPanel.Orientation);
                            Verify.AreEqual(AutomationOrientation.Horizontal, peer.GetOrientation());
                            break;

                        case TabViewTabStripPlacement.Bottom:
                            Verify.IsLessThanOrEqual(contentBounds.Bottom, stripBounds.Top + 1.0, "Bottom: content above strip");
                            Verify.IsGreaterThan(tab1Bounds.Left, tab0Bounds.Left, "Bottom: tabs laid out horizontally");
                            Verify.IsLessThan(Math.Abs(tab1Bounds.Top - tab0Bounds.Top), 1.0, "Bottom: tabs share top Y");
                            Verify.AreEqual(Orientation.Horizontal, itemsPanel.Orientation);
                            Verify.AreEqual(AutomationOrientation.Horizontal, peer.GetOrientation());
                            break;

                        case TabViewTabStripPlacement.Left:
                            Verify.IsLessThanOrEqual(stripBounds.Right, contentBounds.Left + 1.0, "Left: strip left of content");
                            Verify.IsLessThanOrEqual(headerBounds.Bottom, tab0Bounds.Top + 1.0, "Left: header above tabs");
                            Verify.IsGreaterThan(tab1Bounds.Top, tab0Bounds.Top, "Left: tabs laid out vertically");
                            Verify.IsLessThan(Math.Abs(tab1Bounds.Left - tab0Bounds.Left), 1.0, "Left: tabs share left X");
                            Verify.IsGreaterThanOrEqual(addButtonBounds.Top, tab1Bounds.Bottom - 1.0, "Left: add button below tabs");
                            Verify.IsGreaterThanOrEqual(footerBounds.Top, addButtonBounds.Bottom - 1.0, "Left: footer below add button");
                            Verify.AreEqual(Orientation.Vertical, itemsPanel.Orientation);
                            Verify.AreEqual(AutomationOrientation.Vertical, peer.GetOrientation());
                            break;

                        case TabViewTabStripPlacement.Right:
                            Verify.IsLessThanOrEqual(contentBounds.Right, stripBounds.Left + 1.0, "Right: content left of strip");
                            Verify.IsGreaterThan(tab1Bounds.Top, tab0Bounds.Top, "Right: tabs laid out vertically");
                            Verify.IsLessThan(Math.Abs(tab1Bounds.Left - tab0Bounds.Left), 1.0, "Right: tabs share left X");
                            Verify.AreEqual(Orientation.Vertical, itemsPanel.Orientation);
                            Verify.AreEqual(AutomationOrientation.Vertical, peer.GetOrientation());
                            break;
                    }
                });
            }
        }

        [TestMethod]
        public void VerticalTabWidthModesAndCloseButtonModesWork()
        {
            TabView tabView = null;
            RunOnUIThread.Execute(() =>
            {
                tabView = CreateTestTabView(3);
                tabView.TabStripPlacement = TabViewTabStripPlacement.Left;
                ((TabViewItem)tabView.TabItems[2]).IsClosable = false;
                Content = tabView;
            });
            IdleSynchronizer.Wait();

            // Equal width mode
            RunOnUIThread.Execute(() =>
            {
                tabView.TabWidthMode = TabViewWidthMode.Equal;
                tabView.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var tab0 = (TabViewItem)tabView.TabItems[0];
                var tab1 = (TabViewItem)tabView.TabItems[1];
                var tab2 = (TabViewItem)tabView.TabItems[2];
                Verify.IsLessThan(Math.Abs(tab0.ActualWidth - tab1.ActualWidth), 1.0, "Equal mode tabs have matching widths");
                Verify.AreEqual(Visibility.Collapsed, FindVisualChildByName<Button>(tab2, "CloseButton").Visibility, "IsClosable=false hides close button");

                // Switch selection and verify content updates
                tabView.SelectedIndex = 1;
                tabView.UpdateLayout();
                var contentPresenter = FindVisualChildByName<ContentPresenter>(tabView, "TabContentPresenter");
                Verify.AreEqual("Content 1", ((TextBlock)contentPresenter.Content).Text);
            });

            // Compact width mode + OnPointerOver close button overlay mode
            RunOnUIThread.Execute(() =>
            {
                tabView.TabWidthMode = TabViewWidthMode.Compact;
                tabView.CloseButtonOverlayMode = TabViewCloseButtonOverlayMode.OnPointerOver;
                tabView.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var unselectedTab = (TabViewItem)tabView.TabItems[0];
                var selectedTab = (TabViewItem)tabView.TabItems[1];
                Verify.AreEqual(Visibility.Collapsed, FindVisualChildByName<ContentPresenter>(unselectedTab, "ContentPresenter").Visibility,
                    "Compact mode collapses unselected tab header text");
                Verify.AreEqual(Visibility.Visible, FindVisualChildByName<ContentPresenter>(selectedTab, "ContentPresenter").Visibility,
                    "Compact mode keeps selected tab header visible");
                Verify.AreEqual(Visibility.Collapsed, FindVisualChildByName<Button>(unselectedTab, "CloseButton").Visibility,
                    "OnPointerOver hides close button on unselected tab");
                Verify.AreEqual(Visibility.Visible, FindVisualChildByName<Button>(selectedTab, "CloseButton").Visibility,
                    "OnPointerOver keeps close button visible on selected tab");
            });

            // SizeToContent width mode on Right placement
            RunOnUIThread.Execute(() =>
            {
                tabView.TabStripPlacement = TabViewTabStripPlacement.Right;
                tabView.TabWidthMode = TabViewWidthMode.SizeToContent;
                tabView.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var tab0 = (TabViewItem)tabView.TabItems[0];
                Verify.IsTrue(double.IsNaN(tab0.Width), "SizeToContent clears fixed tab width in vertical placement");
            });
        }

        [TestMethod]
        public void VerticalOverflowEnablesVerticalScrollingAndScrollButtons()
        {
            TabView tabView = null;
            RunOnUIThread.Execute(() =>
            {
                tabView = CreateTestTabView(20);
                tabView.Width = 600;
                tabView.Height = 220;
                tabView.VerticalAlignment = VerticalAlignment.Stretch;
                tabView.TabStripPlacement = TabViewTabStripPlacement.Left;
                Content = tabView;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var listView = FindVisualChildByName<TabViewListView>(tabView, "TabListView");
                var scrollViewer = FindVisualChildByName<ScrollViewer>(listView, "ScrollViewer");
                var decreaseContainer = FindVisualChildByName<Border>(scrollViewer, "ScrollDecreaseButtonContainer");
                var increaseContainer = FindVisualChildByName<Border>(scrollViewer, "ScrollIncreaseButtonContainer");
                var decreaseButton = FindVisualChildByName<RepeatButton>(scrollViewer, "ScrollDecreaseButton");
                var increaseButton = FindVisualChildByName<RepeatButton>(scrollViewer, "ScrollIncreaseButton");

                Log.Comment($"ScrollableHeight={scrollViewer.ScrollableHeight}, ExtentHeight={scrollViewer.ExtentHeight}, ViewportHeight={scrollViewer.ViewportHeight}, VerticalScrollMode={scrollViewer.VerticalScrollMode}, VerticalScrollBarVisibility={scrollViewer.VerticalScrollBarVisibility}, DecVis={decreaseContainer.Visibility}, IncVis={increaseContainer.Visibility}, DecEn={decreaseButton.IsEnabled}, IncEn={increaseButton.IsEnabled}");

                Verify.IsGreaterThan(scrollViewer.ScrollableHeight, 0.0, "Vertical overflow should make ScrollableHeight > 0");
                Verify.AreEqual(Visibility.Visible, decreaseContainer.Visibility, "Decrease scroll button container should be visible on overflow");
                Verify.AreEqual(Visibility.Visible, increaseContainer.Visibility, "Increase scroll button container should be visible on overflow");
                Verify.IsFalse(decreaseButton.IsEnabled, "Decrease button should be disabled at top");
                Verify.IsTrue(increaseButton.IsEnabled, "Increase button should be enabled at top");

                // Scroll vertically down
                scrollViewer.ChangeView(null, 60.0, null, true);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var listView = FindVisualChildByName<TabViewListView>(tabView, "TabListView");
                var scrollViewer = FindVisualChildByName<ScrollViewer>(listView, "ScrollViewer");
                var decreaseButton = FindVisualChildByName<RepeatButton>(scrollViewer, "ScrollDecreaseButton");
                Verify.IsGreaterThan(scrollViewer.VerticalOffset, 0.0, "VerticalOffset should advance after vertical scroll");
                Verify.IsTrue(decreaseButton.IsEnabled, "Decrease button should be enabled after scrolling down");
            });
        }

        [TestMethod]
        public void TabGeometryAndCornerRadiusAdaptToAllFourPlacements()
        {
            TabView tabView = null;
            RunOnUIThread.Execute(() =>
            {
                tabView = CreateTestTabView(2);
                tabView.SelectedIndex = 0;
                Content = tabView;
            });
            IdleSynchronizer.Wait();

            var placements = new[]
            {
                TabViewTabStripPlacement.Top,
                TabViewTabStripPlacement.Bottom,
                TabViewTabStripPlacement.Left,
                TabViewTabStripPlacement.Right
            };

            foreach (var placement in placements)
            {
                RunOnUIThread.Execute(() =>
                {
                    tabView.TabStripPlacement = placement;
                    tabView.UpdateLayout();
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    var selectedTab = (TabViewItem)tabView.TabItems[0];
                    var tabContainer = FindVisualChildByName<Grid>(selectedTab, "TabContainer");
                    var cr = tabContainer.CornerRadius;
                    var geometry = selectedTab.TabViewTemplateSettings.TabGeometry as PathGeometry;
                    Verify.IsNotNull(geometry, $"Placement={placement}: TabGeometry should be a PathGeometry");
                    Verify.AreEqual(1, geometry.Figures.Count);
                    var startPoint = geometry.Figures[0].StartPoint;

                    switch (placement)
                    {
                        case TabViewTabStripPlacement.Top:
                            Verify.IsGreaterThan(cr.TopLeft, 0.0);
                            Verify.IsGreaterThan(cr.TopRight, 0.0);
                            Verify.AreEqual(0.0, cr.BottomLeft);
                            Verify.AreEqual(0.0, cr.BottomRight);
                            Verify.IsLessThan(Math.Abs(startPoint.X - 0.0), 0.1);
                            Verify.IsLessThan(Math.Abs(startPoint.Y - selectedTab.ActualHeight), 0.1);
                            break;
                        case TabViewTabStripPlacement.Bottom:
                            Verify.AreEqual(0.0, cr.TopLeft);
                            Verify.AreEqual(0.0, cr.TopRight);
                            Verify.IsGreaterThan(cr.BottomLeft, 0.0);
                            Verify.IsGreaterThan(cr.BottomRight, 0.0);
                            Verify.IsLessThan(Math.Abs(startPoint.X - 0.0), 0.1);
                            Verify.IsLessThan(Math.Abs(startPoint.Y - 0.0), 0.1);
                            break;
                        case TabViewTabStripPlacement.Left:
                            Verify.IsGreaterThan(cr.TopLeft, 0.0);
                            Verify.AreEqual(0.0, cr.TopRight);
                            Verify.IsGreaterThan(cr.BottomLeft, 0.0);
                            Verify.AreEqual(0.0, cr.BottomRight);
                            Verify.IsLessThan(Math.Abs(startPoint.X - selectedTab.ActualWidth), 0.1);
                            Verify.IsLessThan(Math.Abs(startPoint.Y - 0.0), 0.1);
                            break;
                        case TabViewTabStripPlacement.Right:
                            Verify.AreEqual(0.0, cr.TopLeft);
                            Verify.IsGreaterThan(cr.TopRight, 0.0);
                            Verify.AreEqual(0.0, cr.BottomLeft);
                            Verify.IsGreaterThan(cr.BottomRight, 0.0);
                            Verify.IsLessThan(Math.Abs(startPoint.X - 0.0), 0.1);
                            Verify.IsLessThan(Math.Abs(startPoint.Y - 0.0), 0.1);
                            break;
                    }
                });
            }
        }

        [TestMethod]
        public void XamlMarkupParsesTabStripPlacement()
        {
            RunOnUIThread.Execute(() =>
            {
                foreach (var name in new[] { "Top", "Bottom", "Left", "Right" })
                {
                    var xaml = $"<TabView xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' TabStripPlacement='{name}' />";
                    var parsed = (TabView)XamlReader.Load(xaml);
                    Verify.AreEqual(Enum.Parse<TabViewTabStripPlacement>(name), parsed.TabStripPlacement);
                }
            });
        }

        private static TabView CreateTestTabView(int count)
        {
            var tabView = new TabView
            {
                Width = 700,
                Height = 400,
                HorizontalAlignment = HorizontalAlignment.Left,
                VerticalAlignment = VerticalAlignment.Top
            };
            for (int i = 0; i < count; i++)
            {
                tabView.TabItems.Add(new TabViewItem
                {
                    Header = $"Tab {i}",
                    IconSource = new SymbolIconSource { Symbol = Symbol.Document },
                    Content = new TextBlock { Text = $"Content {i}", Margin = new Thickness(12) }
                });
            }
            tabView.SelectedIndex = 0;
            return tabView;
        }

        private static Rect GetBoundsRelativeTo(FrameworkElement element, UIElement relativeTo)
        {
            Verify.IsNotNull(element, "Expected visual element to exist");
            var transform = element.TransformToVisual(relativeTo);
            var topLeft = transform.TransformPoint(new Point(0, 0));
            return new Rect(topLeft.X, topLeft.Y, element.ActualWidth, element.ActualHeight);
        }

        private static T FindVisualChildByName<T>(DependencyObject parent, string name) where T : FrameworkElement
        {
            if (parent == null)
            {
                return null;
            }
            int count = VisualTreeHelper.GetChildrenCount(parent);
            for (int i = 0; i < count; i++)
            {
                var child = VisualTreeHelper.GetChild(parent, i);
                if (child is T fe && fe.Name == name)
                {
                    return fe;
                }
                var nested = FindVisualChildByName<T>(child, name);
                if (nested != null)
                {
                    return nested;
                }
            }
            return null;
        }
    }
}
