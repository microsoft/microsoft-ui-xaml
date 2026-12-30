// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Collections.Generic;
using System.Collections.ObjectModel;
using Common;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation.Provider;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;
using MUXControlsTestApp.Utilities;
using WEX.TestExecution.Markup;
using WEX.TestExecution;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    public partial class NavigationViewCoveragePart1Tests
    {
        [TestMethod]
        public void PeerReportsHierarchyAndDetachedDefaults()
        {
            RunFixtureAction(() =>
            {
                var nav = CreateNavigationView();
                var parent = Item("Parent");
                var child = Item("Child");
                var grandchild = Item("Grandchild");
                var sibling = Item("Sibling");
                var header = new NavigationViewItemHeader { Content = "First group" };
                var separator = new NavigationViewItemSeparator();
                parent.MenuItems.Add(child);
                child.MenuItems.Add(grandchild);
                nav.MenuItems.Add(header);
                nav.MenuItems.Add(parent);
                nav.MenuItems.Add(separator);
                nav.MenuItems.Add(new NavigationViewItem { Content = "Hidden", Visibility = Visibility.Collapsed });
                nav.MenuItems.Add(sibling);
                nav.MenuItems.Add(new NavigationViewItemHeader { Content = "Second group" });
                nav.MenuItems.Add(Item("Not in the first group"));
                Show(nav);
                nav.Expand(parent);
                nav.Expand(child);
                nav.UpdateLayout();

                Verify.IsNotNull(VisualTreeHelper.GetParent(grandchild), "The third level must be realized.");
                var parentPeer = Peer(parent);
                var childPeer = Peer(child);
                var grandchildPeer = Peer(grandchild);
                if (parentPeer == null || childPeer == null || grandchildPeer == null)
                {
                    return;
                }
                Verify.AreEqual(1, parentPeer.GetLevel());
                Verify.AreEqual(2, childPeer.GetLevel());
                Verify.AreEqual(3, grandchildPeer.GetLevel());

                // Create both peers before checking set metadata so a realized peer can identify itself in the set.
                var siblingPeer = Peer(sibling);
                if (siblingPeer == null)
                {
                    return;
                }
                Verify.AreEqual(1, parentPeer.GetPositionInSet());
                Verify.AreEqual(2, parentPeer.GetSizeOfSet(), "Headers, separators and hidden items are not selectable members of this group.");
                Verify.AreEqual(2, siblingPeer.GetPositionInSet());
                Verify.AreEqual(2, siblingPeer.GetSizeOfSet());
                var expectedOwnerPeer = FrameworkElementAutomationPeer.CreatePeerForElement(nav);
                Verify.IsNotNull(expectedOwnerPeer);
                var parentSelection = SelectionProvider(parentPeer);
                if (parentSelection != null)
                {
                    var containerProvider = parentSelection.SelectionContainer;
                    Verify.IsNotNull(containerProvider);
                    if (containerProvider != null && expectedOwnerPeer != null)
                    {
                        var actualOwnerPeer = new SelectionContainerPeerProbe().Resolve(containerProvider);
                        Verify.AreSame(expectedOwnerPeer, actualOwnerPeer,
                            "The selection container must resolve to this NavigationView's automation peer.");
                    }
                }

                var orphan = Item("Outside any NavigationView");
                var orphanPeer = Peer(orphan);
                if (orphanPeer == null)
                {
                    return;
                }
                Verify.AreEqual(0, orphanPeer.GetLevel());
                Verify.AreEqual(0, orphanPeer.GetPositionInSet());
                Verify.AreEqual(0, orphanPeer.GetSizeOfSet());
                var orphanSelection = SelectionProvider(orphanPeer);
                if (orphanSelection != null)
                {
                    Verify.IsNull(orphanSelection.SelectionContainer);
                    Verify.IsFalse(orphanSelection.IsSelected);
                }
                global::System.GC.KeepAlive(orphan);
                Verify.IsNull(nav.SelectedItem, "Querying a peer must not select an item.");
                nav.SelectedItem = sibling;
                header.IsSelected = true;
                separator.IsSelected = true;
                Verify.AreSame(sibling, nav.SelectedItem, "Header and separator selection flags must not change the menu selection.");
                Verify.IsTrue(sibling.IsSelected, "The selectable item retains its selection.");
                Verify.AreEqual(2, siblingPeer.GetPositionInSet(), "Headers and separators are not selectable members of the set.");
                Verify.AreEqual(2, siblingPeer.GetSizeOfSet(), "Headers and separators remain outside the set.");
            });
        }

        [TestMethod]
        public void PeerReportsNavigationViewClassName()
        {
            RunFixtureAction(() =>
            {
                var nav = CreateNavigationView();
                Show(nav);

                Verify.AreEqual("Microsoft.UI.Xaml.Controls.NavigationView",
                    FrameworkElementAutomationPeer.CreatePeerForElement(nav).GetClassName(),
                    "UI Automation must get the class name of NavigationView.");
                Verify.AreEqual(nameof(AppNavigationViewPeer), new AppNavigationViewPeer(nav).GetClassName(),
                    "A peer that an app derives keeps its own class name.");
            });
        }

        private sealed partial class AppNavigationViewPeer : NavigationViewAutomationPeer
        {
            public AppNavigationViewPeer(NavigationView owner) : base(owner) { }

            protected override string GetClassNameCore() => nameof(AppNavigationViewPeer);
        }

        [TestMethod]
        public void PeerInvocationDistinguishesItemFromSettings()
        {
            foreach (var mode in new[] { NavigationViewPaneDisplayMode.Left, NavigationViewPaneDisplayMode.Top })
            {
                RunOnUIThread.Execute(() =>
                {
                    var nav = CreateNavigationView(mode);
                    nav.IsSettingsVisible = true;
                    var previous = Item("Initially selected");
                    var ordinary = new NavigationViewItem();
                    nav.MenuItems.Add(previous);
                    nav.MenuItems.Add(ordinary);
                    Show(nav);
                    var settings = nav.SettingsItem as NavigationViewItem;
                    Verify.IsNotNull(settings);
                    if (settings == null)
                    {
                        return;
                    }
                    var settingsName = AutomationProperties.GetName(settings);
                    Verify.IsFalse(string.IsNullOrWhiteSpace(settingsName), mode + ": the built-in Settings automation name must be localized and nonempty.");
                    ordinary.Content = settingsName;
                    AutomationProperties.SetName(ordinary, settingsName);
                    var settingsContent = settings.Content;
                    nav.SelectedItem = previous;
                    nav.UpdateLayout();
                    Verify.IsTrue(previous.IsSelected);
                    var ordinaryPeer = Peer(ordinary);
                    var settingsPeer = Peer(settings);
                    if (ordinaryPeer == null || settingsPeer == null)
                    {
                        return;
                    }
                    Verify.AreEqual(settingsName, settingsPeer.GetName(), mode + ": the Settings peer exposes the built-in name.");
                    Verify.AreEqual(settingsName, ordinaryPeer.GetName(), mode + ": the ordinary item exposes the same name as Settings.");
                    var ordinarySelection = SelectionProvider(ordinaryPeer);
                    var settingsSelection = SelectionProvider(settingsPeer);
                    if (ordinarySelection == null || settingsSelection == null)
                    {
                        return;
                    }

                    var invocations = new List<NavigationViewItemInvokedEventArgs>();
                    global::Windows.Foundation.TypedEventHandler<NavigationView, NavigationViewItemInvokedEventArgs> invoked =
                        (sender, args) => invocations.Add(args);
                    nav.ItemInvoked += invoked;
                    try
                    {
                        ordinarySelection.Select();
                        Verify.AreEqual(1, invocations.Count, mode + ": ordinary invocation count.");
                        NavigationViewItemInvokedEventArgs ordinaryArgs = null;
                        if (invocations.Count > 0)
                        {
                            ordinaryArgs = invocations[0];
                            Verify.IsNotNull(ordinaryArgs, "The ordinary invocation must supply event arguments.");
                            if (ordinaryArgs != null)
                            {
                                Verify.IsFalse(ordinaryArgs.IsSettingsInvoked);
                                Verify.AreEqual(settingsName, ordinaryArgs.InvokedItem);
                                Verify.AreSame(ordinary, ordinaryArgs.InvokedItemContainer);
                            }
                        }
                        Verify.AreSame(ordinary, nav.SelectedItem);
                        Verify.IsTrue(ordinary.IsSelected);
                        Verify.IsFalse(previous.IsSelected);
                        Verify.IsFalse(settings.IsSelected);

                        settingsSelection.Select();
                        Verify.AreEqual(2, invocations.Count, mode + ": Settings invocation count.");
                        if (invocations.Count > 1)
                        {
                            var settingsArgs = invocations[1];
                            Verify.IsNotNull(settingsArgs, "The Settings invocation must supply event arguments.");
                            if (settingsArgs != null)
                            {
                                Verify.IsTrue(settingsArgs.IsSettingsInvoked);
                                Verify.AreEqual(settingsContent, settingsArgs.InvokedItem, mode + ": Settings reports its own content, not the ordinary item's label.");
                                Verify.AreSame(settings, settingsArgs.InvokedItemContainer);
                            }
                        }
                        Verify.AreSame(settings, nav.SelectedItem);
                        Verify.IsTrue(settings.IsSelected);
                        Verify.IsFalse(ordinary.IsSelected);
                        Verify.IsFalse(previous.IsSelected);
                        if (ordinaryArgs != null)
                        {
                            Verify.IsFalse(ordinaryArgs.IsSettingsInvoked, "Later invocations must not change earlier payloads.");
                            Verify.AreEqual(settingsName, ordinaryArgs.InvokedItem);
                            Verify.AreSame(ordinary, ordinaryArgs.InvokedItemContainer);
                        }
                    }
                    finally
                    {
                        nav.ItemInvoked -= invoked;
                    }
                });
            }
        }

        [TestMethod]
        public void PeerCollapseRetainsPreviouslyResolvedItemAfterRemoval()
        {
            foreach (var dataBound in new[] { false, true })
            {
                RunOnUIThread.Execute(() =>
                {
                    var nav = CreateNavigationView();
                    var other = Item("Keep selected");
                    object data = dataBound ? "Parent data" : Item("Explicit parent");
                    var source = new ObservableCollection<object> { data, other };
                    nav.MenuItemsSource = source;
                    Show(nav);
                    var parent = nav.ContainerFromMenuItem(data) as NavigationViewItem;
                    Verify.IsNotNull(parent);
                    if (parent == null)
                    {
                        return;
                    }
                    Verify.AreEqual(dataBound, !ReferenceEquals(data, parent));
                    var peer = Peer(parent);
                    if (peer == null)
                    {
                        return;
                    }
                    Verify.IsNull(peer.GetPattern(PatternInterface.ExpandCollapse), "A leaf has no expansion pattern.");
                    var child = Item("Child");
                    var children = parent.MenuItems;
                    Verify.IsNotNull(children, "The parent must have a child vector.");
                    if (children == null)
                    {
                        return;
                    }
                    children.Add(child);
                    nav.UpdateLayout();
                    var expander = peer.GetPattern(PatternInterface.ExpandCollapse) as IExpandCollapseProvider;
                    Verify.IsNotNull(expander);
                    if (expander == null)
                    {
                        return;
                    }
                    nav.SelectedItem = other;
                    Verify.IsTrue(other.IsSelected);
                    Verify.AreEqual(ExpandCollapseState.Collapsed, expander.ExpandCollapseState);

                    var collapsed = new List<NavigationViewItemCollapsedEventArgs>();
                    global::Windows.Foundation.TypedEventHandler<NavigationView, NavigationViewItemCollapsedEventArgs> onCollapsed =
                        (sender, args) => collapsed.Add(args);
                    nav.Collapsed += onCollapsed;
                    try
                    {
                        expander.Expand();
                        Verify.IsTrue(parent.IsExpanded);
                        Verify.AreEqual(ExpandCollapseState.Expanded, expander.ExpandCollapseState);
                        var childHost = parent.FindVisualChildByName("NavigationViewItemMenuItemsHost") as ItemsRepeater;
                        Verify.IsNotNull(childHost);
                        if (childHost == null)
                        {
                            return;
                        }
                        Verify.AreEqual(Visibility.Visible, childHost.Visibility);
                        Verify.AreEqual(0, collapsed.Count);

                        expander.Collapse();
                        Verify.IsFalse(parent.IsExpanded);
                        Verify.AreEqual(ExpandCollapseState.Collapsed, expander.ExpandCollapseState);
                        Verify.AreEqual(Visibility.Collapsed, childHost.Visibility);
                        Verify.AreEqual(1, collapsed.Count, "One collapse event for a state change.");
                        if (collapsed.Count != 1)
                        {
                            return;
                        }
                        var args = collapsed[0];
                        Verify.IsNotNull(args, "A collapse event must supply its arguments.");
                        if (args == null)
                        {
                            return;
                        }
                        Verify.AreSame(parent, args.CollapsedItemContainer);
                        // Resolve while the container is still in the menu; the later read tests retention of this value.
                        Verify.AreEqual(data, args.CollapsedItem, "CollapsedItem is the menu source item, not the wrapper.");

                        expander.Collapse();
                        Verify.AreEqual(1, collapsed.Count, "Collapsing an already collapsed item must not raise another control event.");
                        var sourceIndex = source.IndexOf(data);
                        Verify.AreEqual(0, sourceIndex, "The original parent must still be first before removal.");
                        if (sourceIndex != 0)
                        {
                            return;
                        }
                        source.RemoveAt(0);
                        nav.UpdateLayout();
                        Verify.IsNull(nav.MenuItemFromContainer(parent), "The previous container is no longer in the menu.");
                        Verify.AreEqual(data, args.CollapsedItem, "The previously resolved CollapsedItem must survive removal.");
                        Verify.AreSame(parent, args.CollapsedItemContainer);
                        Verify.AreSame(other, nav.SelectedItem);
                        Verify.IsTrue(other.IsSelected);
                    }
                    finally
                    {
                        nav.Collapsed -= onCollapsed;
                    }
                });
            }
        }

        [TestMethod]
        public void PeerReportsPaneInLeftTopAndMinimalMode()
        {
            RunFixtureAction(() =>
            {
                foreach (var mode in new[] { NavigationViewPaneDisplayMode.Left, NavigationViewPaneDisplayMode.Top, NavigationViewPaneDisplayMode.LeftMinimal })
                {
                    var nav = CreateNavigationView(mode);
                    nav.MenuItems.Add(Item("Home"));
                    Show(nav);

                    var peer = FrameworkElementAutomationPeer.CreatePeerForElement(nav);
                    Verify.AreEqual(AutomationControlType.Pane, peer.GetAutomationControlType(),
                        mode + " mode: UI Automation must get a role that says what NavigationView is.");

                    AutomationProperties.SetAutomationControlType(nav, AutomationControlType.Group);
                    Verify.AreEqual(AutomationControlType.Group, peer.GetAutomationControlType(),
                        mode + " mode: A role that the app sets comes first.");
                }
            });
        }
    }
}
