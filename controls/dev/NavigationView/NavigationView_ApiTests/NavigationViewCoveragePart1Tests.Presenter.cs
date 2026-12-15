// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.Linq;
using Common;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using MUXControlsTestApp.Utilities;
using WEX.TestExecution.Markup;
using WEX.TestExecution;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    public partial class NavigationViewCoveragePart1Tests
    {
        [TestMethod]
        public void PresenterRunsBothCustomChevronAnimations()
        {
            NavigationView nav = null;
            NavigationViewItem parent = null;
            TextBlock marker = null;
            RunOnUIThread.Execute(() =>
            {
                nav = CreateNavigationView();
                parent = Item("Parent with app-defined chevron presentation");
                parent.Template = (ControlTemplate)XamlReader.Load(@"
                    <ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                                     xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' xmlns:p='using:Microsoft.UI.Xaml.Controls.Primitives'
                                     TargetType='NavigationViewItem'>
                        <StackPanel>
                            <p:NavigationViewItemPresenter x:Name='NavigationViewItemPresenter' Content='{TemplateBinding Content}'>
                                <p:NavigationViewItemPresenter.Template>
                                    <ControlTemplate TargetType='p:NavigationViewItemPresenter'>
                                        <Grid>
                                            <Grid.Resources>
                                                <Storyboard x:Name='ExpandCollapseRotateExpandedStoryboard' FillBehavior='HoldEnd'>
                                                    <DoubleAnimation Storyboard.TargetName='ChevronMarker' Storyboard.TargetProperty='Opacity'
                                                                     To='1' Duration='0:0:0'/>
                                                </Storyboard>
                                                <Storyboard x:Name='ExpandCollapseRotateCollapsedStoryboard' FillBehavior='HoldEnd'>
                                                    <DoubleAnimation Storyboard.TargetName='ChevronMarker' Storyboard.TargetProperty='Opacity'
                                                                     To='0.5' Duration='0:0:0'/>
                                                </Storyboard>
                                            </Grid.Resources>
                                            <TextBlock x:Name='ChevronMarker' Text='&#x203A;' Opacity='0.25'/>
                                        </Grid>
                                    </ControlTemplate>
                                </p:NavigationViewItemPresenter.Template>
                            </p:NavigationViewItemPresenter>
                            <ItemsRepeater x:Name='NavigationViewItemMenuItemsHost' Visibility='Collapsed'>
                                <ItemsRepeater.Layout><StackLayout/></ItemsRepeater.Layout>
                            </ItemsRepeater>
                        </StackPanel>
                    </ControlTemplate>");
                parent.MenuItems.Add(Item("Child"));
                nav.MenuItems.Add(parent);
                Show(nav);
                marker = parent.FindVisualChildByName("ChevronMarker") as TextBlock;
                Verify.IsNotNull(marker, "The chevron template must realize its animated TextBlock.");
                if (marker == null)
                {
                    return;
                }
                Verify.AreEqual(0.25, marker.Opacity, "The template starts with its unanimated opacity.");
                Verify.IsFalse(parent.IsExpanded);
            });
            if (marker == null)
            {
                return;
            }

            foreach (bool expanded in new[] { true, false, true })
            {
                RunOnUIThread.Execute(() =>
                {
                    if (expanded) { nav.Expand(parent); }
                    else { nav.Collapse(parent); }
                    Verify.AreEqual(expanded, parent.IsExpanded);
                });
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(expanded ? 1.0 : 0.5, marker.Opacity,
                        "The app's named chevron storyboard must animate the visible marker for this expansion state.");
                    Verify.IsNull(nav.SelectedItem, "Animation must not select an item.");
                });
            }
        }

        [TestMethod]
        public void PresenterRootRoutesPlacementAndInnerStatesSeparately()
        {
            Flyout overflowFlyout = null;
            bool overflowRequested = false;
            ItemsRepeater primary = null;
            ItemsRepeater overflow = null;
            NavigationView topNav = null;
            var badgeHosts = new Dictionary<NavigationViewItem, (InfoBadge Badge, ContentPresenter Host)>();
            RunFixtureAction(() =>
            {
                var item = CreatePresenterRootItem("Left menu item");
                var leftNav = CreateNavigationView();
                leftNav.MenuItems.Add(item);
                Show(leftNav);
                var left = leftNav.FindVisualChildByName("MenuItemsHost") as ItemsRepeater;
                Verify.IsNotNull(left, "The stock Left NavigationView must expose its menu repeater.");
                if (left != null)
                {
                    var realized = left.TryGetElement(0);
                    Verify.AreSame(item, realized, "The custom item is realized in the Left menu.");
                    if (ReferenceEquals(item, realized))
                    {
                        VerifyPresenterPlacement(item, 0.5, "Left");
                    }
                }
                Verify.IsNull(leftNav.SelectedItem, "Applying visual states must not change Left navigation selection.");
            });

            try
            {
                RunFixtureAction(() =>
                {
                    var source = new ObservableCollection<NavigationViewItem>();
                    for (int i = 0; i < 6; i++)
                    {
                        source.Add(CreatePresenterRootItem("Top menu item " + i));
                    }
                    topNav = CreateTopFixture(source);
                    foreach (var item in source)
                    {
                        var oldHost = item.FindVisualChildByName("InfoBadgePresenter") as ContentPresenter;
                        Verify.IsNotNull(oldHost, "Each wide Top Primary item must have the app template's badge host.");
                        if (oldHost == null)
                        {
                            return;
                        }
                        var badge = item.InfoBadge;
                        oldHost.Content = badge;
                        badgeHosts.Add(item, (badge, oldHost));
                    }
                    topNav.UpdateLayout();
                    foreach (var (badge, host) in badgeHosts.Values)
                    {
                        Verify.AreSame(host, VisualTreeHelper.GetParent(badge), "The original template must host the real badge before narrowing.");
                    }
                    topNav.Width = 360;
                    topNav.UpdateLayout();
                    if (!TryGetTopPartition(topNav, out primary, out overflow, out var overflowButton, out overflowFlyout) ||
                        !TryGetPartitionViews(primary, overflow, out _, out var overflowView))
                    {
                        return;
                    }
                    var first = source[0]; // The source was populated by the test before hosting.
                    var realized = primary.TryGetElement(0);
                    Verify.AreSame(first, realized, "The first custom item is realized in Top Primary.");
                    if (ReferenceEquals(first, realized))
                    {
                        VerifyPresenterPlacement(first, 0.75, "Top Primary");
                    }
                    Verify.IsTrue(overflowView.Count > 0, "The narrow Top menu must have overflow entries.");
                    Verify.AreEqual(Visibility.Visible, overflowButton.Visibility, "The real overflow affordance must be visible.");
                    if (overflowView.Count == 0 || overflowButton.Visibility != Visibility.Visible)
                    {
                        return;
                    }
                    overflowFlyout.ShowAt(overflowButton);
                    overflowRequested = true;
                });
                if (!overflowRequested)
                {
                    return;
                }
                IdleSynchronizer.Wait();
                RunFixtureAction(() =>
                {
                    Verify.IsTrue(overflowFlyout.IsOpen, "Open the real Top Overflow flyout to realize its items.");
                    if (!overflowFlyout.IsOpen || !TryGetPartitionViews(primary, overflow, out var primaryView, out var overflowView))
                    {
                        return;
                    }
                    var overflowItem = overflowView.Count > 0 ? overflow.TryGetElement(0) as NavigationViewItem : null;
                    Verify.IsNotNull(overflowItem, "The first Top Overflow item must be realized.");
                    if (overflowItem != null)
                    {
                        var firstOverflow = overflowView.GetAt(0);
                        bool inPrimary = PartitionItems(primaryView).Contains(overflowItem);
                        Verify.AreSame(firstOverflow, overflowItem, "Use the actual first overflow entry.");
                        Verify.IsFalse(inPrimary, "This must not be a Top Primary container.");
                        if (ReferenceEquals(firstOverflow, overflowItem) && !inPrimary)
                        {
                            VerifyPresenterPlacement(overflowItem, 0.875, "Top Overflow");
                            var newHost = overflowItem.FindVisualChildByName("OverflowBadgeHost") as ContentPresenter;
                            Verify.IsNotNull(newHost, "Overflow uses the app's distinct badge template.");
                            bool hadBadge = badgeHosts.TryGetValue(overflowItem, out var original);
                            Verify.IsTrue(hadBadge, "The realized overflow item must come from the original wide menu.");
                            if (newHost != null && hadBadge)
                            {
                                Verify.IsFalse(ReferenceEquals(original.Host, newHost), "The app's overflow template replaces the primary badge host.");
                                Verify.AreSame(original.Badge, overflowItem.InfoBadge, "The item still owns the original badge.");
                                Verify.AreSame(original.Badge, newHost.Content, "The original badge must appear in overflow.");
                                Verify.AreSame(newHost, VisualTreeHelper.GetParent(original.Badge), "The overflow host must own the badge in the visual tree.");
                            }
                        }
                    }
                    Verify.IsNull(topNav.SelectedItem, "Showing the overflow flyout and applying visual states must not select an item.");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    if (overflowFlyout?.IsOpen == true)
                    {
                        overflowFlyout.Hide();
                    }
                });
                IdleSynchronizer.Wait();
            }
        }

        private static NavigationViewItem CreatePresenterRootItem(string title)
        {
            var item = TopItem(title);
            item.Height = 40;
            item.InfoBadge = new InfoBadge { Value = 7 };
            item.Template = (ControlTemplate)XamlReader.Load(@"
                    <ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                                     xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' xmlns:p='using:Microsoft.UI.Xaml.Controls.Primitives'
                                     TargetType='NavigationViewItem'>
                        <p:NavigationViewItemPresenter x:Name='NavigationViewItemPresenter' InfoBadge='{TemplateBinding InfoBadge}'>
                            <p:NavigationViewItemPresenter.Resources>
                                <ControlTemplate x:Key='OverflowPresenterTemplate' TargetType='p:NavigationViewItemPresenter'>
                                    <Grid>
                                        <VisualStateManager.VisualStateGroups>
                                            <VisualStateGroup>
                                                <VisualState x:Name='OnTopNavigationOverflow'>
                                                    <VisualState.Setters>
                                                        <Setter Target='InnerMarker.Text' Value='Inner Overflow placement'/>
                                                    </VisualState.Setters>
                                                </VisualState>
                                                <VisualState x:Name='AppInteraction'>
                                                    <VisualState.Setters>
                                                        <Setter Target='InnerMarker.Text' Value='Inner interaction'/>
                                                    </VisualState.Setters>
                                                </VisualState>
                                            </VisualStateGroup>
                                        </VisualStateManager.VisualStateGroups>
                                        <StackPanel Orientation='Horizontal'>
                                            <TextBlock x:Name='InnerMarker' Text='Initial'/>
                                            <ContentPresenter x:Name='OverflowBadgeHost' Content='{TemplateBinding InfoBadge}'/>
                                        </StackPanel>
                                    </Grid>
                                </ControlTemplate>
                            </p:NavigationViewItemPresenter.Resources>
                            <VisualStateManager.VisualStateGroups>
                                <VisualStateGroup>
                                    <VisualState x:Name='OnTopNavigationPrimary'>
                                        <VisualState.Setters>
                                            <Setter Target='NavigationViewItemPresenter.Opacity' Value='0.75'/>
                                        </VisualState.Setters>
                                    </VisualState>
                                    <VisualState x:Name='OnLeftNavigation'>
                                        <VisualState.Setters>
                                            <Setter Target='NavigationViewItemPresenter.Opacity' Value='0.5'/>
                                        </VisualState.Setters>
                                    </VisualState>
                                    <VisualState x:Name='OnTopNavigationOverflow'>
                                        <VisualState.Setters>
                                            <Setter Target='NavigationViewItemPresenter.Opacity' Value='0.875'/>
                                            <Setter Target='NavigationViewItemPresenter.Template' Value='{StaticResource OverflowPresenterTemplate}'/>
                                        </VisualState.Setters>
                                    </VisualState>
                                    <VisualState x:Name='AppInteraction'>
                                        <VisualState.Setters>
                                            <Setter Target='NavigationViewItemPresenter.Opacity' Value='0.25'/>
                                        </VisualState.Setters>
                                    </VisualState>
                                </VisualStateGroup>
                            </VisualStateManager.VisualStateGroups>
                            <p:NavigationViewItemPresenter.Template>
                                <ControlTemplate TargetType='p:NavigationViewItemPresenter'>
                                    <Grid>
                                        <VisualStateManager.VisualStateGroups>
                                            <VisualStateGroup>
                                                <VisualState x:Name='OnTopNavigationPrimary'>
                                                    <VisualState.Setters>
                                                        <Setter Target='InnerMarker.Text' Value='Inner placement'/>
                                                    </VisualState.Setters>
                                                </VisualState>
                                                <VisualState x:Name='OnLeftNavigation'>
                                                    <VisualState.Setters>
                                                        <Setter Target='InnerMarker.Text' Value='Inner Left placement'/>
                                                    </VisualState.Setters>
                                                </VisualState>
                                                <VisualState x:Name='OnTopNavigationOverflow'>
                                                    <VisualState.Setters>
                                                        <Setter Target='InnerMarker.Text' Value='Inner Overflow placement'/>
                                                    </VisualState.Setters>
                                                </VisualState>
                                                <VisualState x:Name='AppInteraction'>
                                                    <VisualState.Setters>
                                                        <Setter Target='InnerMarker.Text' Value='Inner interaction'/>
                                                    </VisualState.Setters>
                                                </VisualState>
                                            </VisualStateGroup>
                                        </VisualStateManager.VisualStateGroups>
                                        <StackPanel Orientation='Horizontal'>
                                            <TextBlock x:Name='InnerMarker' Text='Initial'/>
                                            <ContentPresenter x:Name='InfoBadgePresenter' Content='{TemplateBinding InfoBadge}'/>
                                        </StackPanel>
                                    </Grid>
                                </ControlTemplate>
                            </p:NavigationViewItemPresenter.Template>
                        </p:NavigationViewItemPresenter>
                    </ControlTemplate>");
            return item;
        }

        private static void VerifyPresenterPlacement(NavigationViewItem item, double opacity, string placement)
        {
            var presenter = VisualTreeHelper.GetChildrenCount(item) == 0 ? null :
                VisualTreeHelper.GetChild(item, 0) as NavigationViewItemPresenter;
            Verify.IsNotNull(presenter, placement + ": the presenter must be the item template root.");
            if (presenter == null)
            {
                return;
            }
            var marker = presenter.FindVisualChildByName("InnerMarker") as TextBlock;
            Verify.IsNotNull(marker, placement + ": the presenter template must expose its inner marker.");
            if (marker == null)
            {
                return;
            }

            // Actual NavigationView placement must activate the outer setter, not the competing inner setter.
            Verify.AreEqual(opacity, presenter.Opacity, placement + ": NavigationView applied the outer placement state.");
            Verify.AreEqual("Initial", marker.Text, placement + ": placement must not apply an inner setter.");
            Verify.IsTrue(VisualStateManager.GoToState(item, "AppInteraction", false), placement + ": route an app-defined non-placement state.");
            Verify.AreEqual("Inner interaction", marker.Text, placement + ": other states use the presenter's inner template.");
            Verify.AreEqual(opacity, presenter.Opacity, placement + ": the inner state preserves outer placement.");
        }
    }
}
