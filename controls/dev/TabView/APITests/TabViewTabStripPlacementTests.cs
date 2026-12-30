// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using MUXControlsTestApp.Utilities;
using System;
using System.Collections.Generic;
using System.Collections.ObjectModel;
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

        [TestMethod]
        public void CornerRadiusChangesPropagateToTabContainerInAllPlacements()
        {
            TabView tabView = null;
            RunOnUIThread.Execute(() =>
            {
                tabView = CreateTestTabView(2);
                Content = tabView;
            });
            IdleSynchronizer.Wait();

            // Default Top placement must preserve CornerRadius updates after template apply
            RunOnUIThread.Execute(() =>
            {
                var tab0 = (TabViewItem)tabView.TabItems[0];
                tab0.CornerRadius = new CornerRadius(12);
                tabView.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var tab0 = (TabViewItem)tabView.TabItems[0];
                var cr = FindVisualChildByName<Grid>(tab0, "TabContainer").CornerRadius;
                Verify.AreEqual(12.0, cr.TopLeft);
                Verify.AreEqual(12.0, cr.TopRight);
                Verify.AreEqual(0.0, cr.BottomLeft);
                Verify.AreEqual(0.0, cr.BottomRight);

                tabView.TabStripPlacement = TabViewTabStripPlacement.Left;
                tab0.CornerRadius = new CornerRadius(6);
                tabView.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var tab0 = (TabViewItem)tabView.TabItems[0];
                var cr = FindVisualChildByName<Grid>(tab0, "TabContainer").CornerRadius;
                Verify.AreEqual(6.0, cr.TopLeft);
                Verify.AreEqual(0.0, cr.TopRight);
                Verify.AreEqual(6.0, cr.BottomLeft);
                Verify.AreEqual(0.0, cr.BottomRight);

                tabView.TabStripPlacement = TabViewTabStripPlacement.Top;
                tab0.CornerRadius = new CornerRadius(10);
                tabView.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var tab0 = (TabViewItem)tabView.TabItems[0];
                var cr = FindVisualChildByName<Grid>(tab0, "TabContainer").CornerRadius;
                Verify.AreEqual(10.0, cr.TopLeft);
                Verify.AreEqual(10.0, cr.TopRight);
                Verify.AreEqual(0.0, cr.BottomLeft);
                Verify.AreEqual(0.0, cr.BottomRight);
            });
        }

        [TestMethod]
        public void ReloadingOverflowingTabItemsSourceHorizontalViewKeepsScrollButtonsVisible()
        {
            Grid host = null;
            TabView tabView = null;
            RunOnUIThread.Execute(() =>
            {
                var items = new ObservableCollection<string>();
                for (int i = 0; i < 20; i++)
                {
                    items.Add($"Tab {i}");
                }

                tabView = new TabView
                {
                    Width = 360,
                    Height = 300,
                    TabItemsSource = items,
                    SelectedIndex = 0
                };
                host = new Grid { Width = 360, Height = 300 };
                host.Children.Add(tabView);
                Content = host;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var listView = FindVisualChildByName<TabViewListView>(tabView, "TabListView");
                var scrollViewer = FindVisualChildByName<ScrollViewer>(listView, "ScrollViewer");
                Verify.AreEqual(Visibility.Visible, FindVisualChildByName<Border>(scrollViewer, "ScrollIncreaseButtonContainer").Visibility,
                    "Overflowing horizontal TabItemsSource view should show scroll buttons initially");

                host.Children.Remove(tabView);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                host.Children.Add(tabView);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var listView = FindVisualChildByName<TabViewListView>(tabView, "TabListView");
                var scrollViewer = FindVisualChildByName<ScrollViewer>(listView, "ScrollViewer");
                Verify.AreEqual(Visibility.Visible, FindVisualChildByName<Border>(scrollViewer, "ScrollIncreaseButtonContainer").Visibility,
                    "Reloading overflowing horizontal TabItemsSource view at same size must keep scroll buttons visible");
            });
        }

        [TestMethod]
        public void ReturningFromVerticalToHorizontalPreservesHorizontalScrollViewerBinding()
        {
            TabView tabView = null;
            RunOnUIThread.Execute(() =>
            {
                tabView = CreateTestTabView(18);
                tabView.Width = 360;
                tabView.Height = 300;
                Content = tabView;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                tabView.TabStripPlacement = TabViewTabStripPlacement.Left;
                tabView.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                tabView.TabStripPlacement = TabViewTabStripPlacement.Top;
                tabView.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var listView = FindVisualChildByName<TabViewListView>(tabView, "TabListView");
                var scrollViewer = FindVisualChildByName<ScrollViewer>(listView, "ScrollViewer");
                Verify.AreNotEqual(ScrollBarVisibility.Disabled, scrollViewer.HorizontalScrollBarVisibility,
                    "HorizontalScrollBarVisibility template binding must not be stuck Disabled after returning to Top");
                Verify.IsGreaterThan(scrollViewer.ScrollableWidth, 0.0,
                    "Overflowing horizontal TabView must remain horizontally scrollable after returning from Left");
            });
        }

        [TestMethod]
        public void WideFooterDoesNotReserveRightContentColumnMinWidthInVerticalPlacements()
        {
            TabView tabView = null;
            RunOnUIThread.Execute(() =>
            {
                tabView = CreateTestTabView(3);
                tabView.Width = 500;
                tabView.Height = 360;
                tabView.TabStripFooter = new Border { Width = 220, Height = 30 };
                Content = tabView;
            });
            IdleSynchronizer.Wait();

            foreach (var placement in new[] { TabViewTabStripPlacement.Left, TabViewTabStripPlacement.Right })
            {
                RunOnUIThread.Execute(() =>
                {
                    tabView.TabStripPlacement = placement;
                    tabView.UpdateLayout();
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    var tabContainerGrid = FindVisualChildByName<Grid>(tabView, "TabContainerGrid");
                    var rightCol = tabContainerGrid.ColumnDefinitions[3];
                    var contentPresenter = FindVisualChildByName<ContentPresenter>(tabView, "TabContentPresenter");
                    Verify.AreEqual(0.0, rightCol.MinWidth,
                        $"Placement={placement}: RightContentColumn.MinWidth must be cleared in vertical placement");
                    Verify.IsGreaterThan(contentPresenter.ActualWidth, 180.0,
                        $"Placement={placement}: TabContentPresenter must not be pushed out by stale RightContentColumn.MinWidth");
                });
            }
        }

        [TestMethod]
        public void MovingTabBetweenDifferentPlacementTabViewsAndReinsertingRefreshesState()
        {
            TabView topTabView = null;
            TabView leftTabView = null;
            TabViewItem movingTab = null;
            TabViewItem reinsertedTab = null;

            RunOnUIThread.Execute(() =>
            {
                topTabView = CreateTestTabView(2);
                topTabView.Width = 350;
                topTabView.Height = 200;
                topTabView.CloseButtonOverlayMode = TabViewCloseButtonOverlayMode.OnPointerOver;
                topTabView.SelectedIndex = 0;

                leftTabView = CreateTestTabView(1);
                leftTabView.Width = 350;
                leftTabView.Height = 200;
                leftTabView.TabStripPlacement = TabViewTabStripPlacement.Left;
                leftTabView.CloseButtonOverlayMode = TabViewCloseButtonOverlayMode.Always;
                leftTabView.SelectedIndex = 0;

                movingTab = (TabViewItem)topTabView.TabItems[1];
                reinsertedTab = new TabViewItem { Header = "Reinserted" };
                topTabView.TabItems.Add(reinsertedTab);

                var panel = new StackPanel();
                panel.Children.Add(topTabView);
                panel.Children.Add(leftTabView);
                Content = panel;
            });
            IdleSynchronizer.Wait();

            // Move existing tab from live Top/OnPointerOver TabView to live Left/Always TabView
            RunOnUIThread.Execute(() =>
            {
                topTabView.TabItems.Remove(movingTab);
                leftTabView.TabItems.Add(movingTab);

                // Remove reinsertedTab while OnPointerOver, switch owner to Always, then reinsert
                topTabView.TabItems.Remove(reinsertedTab);
                topTabView.CloseButtonOverlayMode = TabViewCloseButtonOverlayMode.Always;
                topTabView.TabItems.Add(reinsertedTab);

                topTabView.UpdateLayout();
                leftTabView.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var movedGeometry = movingTab.TabViewTemplateSettings.TabGeometry as PathGeometry;
                Verify.IsNotNull(movedGeometry);
                var startPoint = movedGeometry.Figures[0].StartPoint;
                Verify.IsLessThan(Math.Abs(startPoint.X - movingTab.ActualWidth), 0.1,
                    "Moved tab must adopt destination Left placement geometry");
                Verify.IsLessThan(Math.Abs(startPoint.Y - 0.0), 0.1,
                    "Moved tab must adopt destination Left placement geometry Y");
                Verify.AreEqual(Visibility.Visible, FindVisualChildByName<Button>(movingTab, "CloseButton").Visibility,
                    "Moved tab must adopt destination Always CloseButtonOverlayMode");

                Verify.AreEqual(Visibility.Visible, FindVisualChildByName<Button>(reinsertedTab, "CloseButton").Visibility,
                    "Reinserted tab must refresh CloseButtonOverlayMode when owner changed to Always while removed");
            });
        }

        [TestMethod]
        public void VerticalHeaderGrowingTallerAtSameViewSizeRecalculatesHeightBudget()
        {
            TabView tabView = null;
            Border headerBorder = null;
            Border footerBorder = null;

            RunOnUIThread.Execute(() =>
            {
                headerBorder = new Border { Height = 30, Width = 80 };
                footerBorder = new Border { Height = 30, Width = 80 };
                tabView = CreateTestTabView(12);
                tabView.Width = 500;
                tabView.Height = 260;
                tabView.TabStripPlacement = TabViewTabStripPlacement.Left;
                tabView.TabStripHeader = headerBorder;
                tabView.TabStripFooter = footerBorder;
                Content = tabView;
            });
            IdleSynchronizer.Wait();

            double initialListViewMaxHeight = 0.0;
            RunOnUIThread.Execute(() =>
            {
                var listView = FindVisualChildByName<TabViewListView>(tabView, "TabListView");
                initialListViewMaxHeight = listView.MaxHeight;

                // Grow header taller without changing TabView's size
                headerBorder.Height = 110;
                tabView.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var listView = FindVisualChildByName<TabViewListView>(tabView, "TabListView");
                Verify.IsLessThan(listView.MaxHeight, initialListViewMaxHeight - 50.0,
                    "TabListView.MaxHeight must shrink when vertical header grows taller at the same TabView height");

                var footerBounds = GetBoundsRelativeTo(FindVisualChildByName<ContentPresenter>(tabView, "RightContentPresenter"), tabView);
                Verify.IsLessThanOrEqual(footerBounds.Bottom, tabView.ActualHeight + 1.0,
                    "Footer must remain within TabView height budget after header grows taller");
            });
        }

        [TestMethod]
        public void ResizingVerticalTabViewFromOverflowToFitCollapsesScrollButtons()
        {
            TabView tabView = null;
            RunOnUIThread.Execute(() =>
            {
                tabView = CreateTestTabView(4);
                tabView.Width = 500;
                tabView.Height = 140;
                tabView.TabStripPlacement = TabViewTabStripPlacement.Left;
                Content = tabView;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var listView = FindVisualChildByName<TabViewListView>(tabView, "TabListView");
                var scrollViewer = FindVisualChildByName<ScrollViewer>(listView, "ScrollViewer");
                Verify.AreEqual(Visibility.Visible, FindVisualChildByName<Border>(scrollViewer, "ScrollIncreaseButtonContainer").Visibility,
                    "Vertical overflow should show scroll buttons before resizing taller");

                // Resize tall enough for 4 tabs to fit without scroll buttons
                tabView.Height = 460;
                tabView.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var listView = FindVisualChildByName<TabViewListView>(tabView, "TabListView");
                var scrollViewer = FindVisualChildByName<ScrollViewer>(listView, "ScrollViewer");
                Verify.AreEqual(Visibility.Collapsed, FindVisualChildByName<Border>(scrollViewer, "ScrollDecreaseButtonContainer").Visibility,
                    "Resizing vertical TabView from overflow to fit must collapse decrease scroll button");
                Verify.AreEqual(Visibility.Collapsed, FindVisualChildByName<Border>(scrollViewer, "ScrollIncreaseButtonContainer").Visibility,
                    "Resizing vertical TabView from overflow to fit must collapse increase scroll button");
            });
        }

        [TestMethod]
        public void TopPlacementAppliesSelectedBorderAndMarginToTabContainer()
        {
            TabView tabView = null;
            var customMargin = new Thickness(3, 5, 3, 0);
            var customThickness = new Thickness(2, 3, 2, 0);
            SolidColorBrush customBrush = null;

            RunOnUIThread.Execute(() =>
            {
                customBrush = new SolidColorBrush(Microsoft.UI.Colors.OrangeRed);
                tabView = CreateTestTabView(2);
                tabView.Resources["TabViewSelectedItemHeaderMargin"] = customMargin;
                tabView.Resources["TabViewSelectedItemBorderThickness"] = customThickness;
                tabView.Resources["TabViewSelectedItemBorderBrush"] = customBrush;
                tabView.SelectedIndex = 0;
                Content = tabView;
            });
            IdleSynchronizer.Wait();

            // Default Top placement must apply selected margin/border directly to TabContainer and keep SelectedTabBorder collapsed
            RunOnUIThread.Execute(() =>
            {
                var tab0 = (TabViewItem)tabView.TabItems[0];
                var tabContainer = FindVisualChildByName<Grid>(tab0, "TabContainer");
                var selectedTabBorder = FindVisualChildByName<Border>(tab0, "SelectedTabBorder");

                Verify.AreEqual(customMargin, tabContainer.Margin, "Top selected tab must apply TabViewSelectedItemHeaderMargin to TabContainer");
                Verify.AreEqual(customThickness, tabContainer.BorderThickness, "Top selected tab must apply TabViewSelectedItemBorderThickness to TabContainer");
                Verify.AreEqual(customBrush, tabContainer.BorderBrush, "Top selected tab must apply TabViewSelectedItemBorderBrush to TabContainer");
                Verify.AreEqual(Visibility.Collapsed, selectedTabBorder.Visibility, "SelectedTabBorder must remain collapsed on Top placement");
            });

            // Switching to Bottom, Left, Right while selected must show SelectedTabBorder and suppress TabContainer border/margin
            foreach (var placement in new[] { TabViewTabStripPlacement.Bottom, TabViewTabStripPlacement.Left, TabViewTabStripPlacement.Right })
            {
                RunOnUIThread.Execute(() =>
                {
                    tabView.TabStripPlacement = placement;
                    tabView.UpdateLayout();
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    var tab0 = (TabViewItem)tabView.TabItems[0];
                    var tabContainer = FindVisualChildByName<Grid>(tab0, "TabContainer");
                    var selectedTabBorder = FindVisualChildByName<Border>(tab0, "SelectedTabBorder");

                    Verify.AreEqual(Visibility.Visible, selectedTabBorder.Visibility, $"Placement={placement}: SelectedTabBorder must be visible when selected");
                    Verify.AreEqual(new Thickness(0), tabContainer.BorderThickness, $"Placement={placement}: TabContainer.BorderThickness must be 0 when SelectedTabBorder is active");
                    Verify.AreEqual(new Thickness(0), tabContainer.Margin, $"Placement={placement}: TabContainer.Margin must not retain Top selected margin");
                });
            }

            // Selecting another tab while already in Right placement must show SelectedTabBorder on the newly selected tab and hide it on the deselected tab
            RunOnUIThread.Execute(() =>
            {
                tabView.SelectedIndex = 1;
                tabView.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var tab0 = (TabViewItem)tabView.TabItems[0];
                var tab1 = (TabViewItem)tabView.TabItems[1];
                Verify.AreEqual(Visibility.Collapsed, FindVisualChildByName<Border>(tab0, "SelectedTabBorder").Visibility,
                    "Deselected tab in Right placement must collapse SelectedTabBorder");
                Verify.AreEqual(Visibility.Visible, FindVisualChildByName<Border>(tab1, "SelectedTabBorder").Visibility,
                    "Newly selected tab in Right placement must show SelectedTabBorder");
                Verify.AreEqual(new Thickness(0), FindVisualChildByName<Grid>(tab1, "TabContainer").BorderThickness,
                    "Newly selected tab in Right placement must zero TabContainer.BorderThickness");
            });

            // Returning to Top while selected must restore TabContainer setters and collapse SelectedTabBorder
            RunOnUIThread.Execute(() =>
            {
                tabView.TabStripPlacement = TabViewTabStripPlacement.Top;
                tabView.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var tab1 = (TabViewItem)tabView.TabItems[1];
                var tabContainer = FindVisualChildByName<Grid>(tab1, "TabContainer");
                var selectedTabBorder = FindVisualChildByName<Border>(tab1, "SelectedTabBorder");

                Verify.AreEqual(customMargin, tabContainer.Margin, "Returning to Top must restore TabViewSelectedItemHeaderMargin on TabContainer");
                Verify.AreEqual(customThickness, tabContainer.BorderThickness, "Returning to Top must restore TabViewSelectedItemBorderThickness on TabContainer");
                Verify.AreEqual(customBrush, tabContainer.BorderBrush, "Returning to Top must restore TabViewSelectedItemBorderBrush on TabContainer");
                Verify.AreEqual(Visibility.Collapsed, selectedTabBorder.Visibility, "Returning to Top must collapse SelectedTabBorder");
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
