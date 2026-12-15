// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using MUXControlsTestApp.Utilities;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation.Provider;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Markup;
using System;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using WEX.TestExecution;
using WEX.TestExecution.Markup;
using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.NavigationView41BTestHelpers;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    [TestClass]
    public partial class NavigationView41BSelectionProviderTests : ApiTestBase
    {
        [TestMethod]
        public void SelectionProviderReportsDataFooterAndMarkupMenuItems()
        {
            var snapshots = new List<(int InitialCount, string FooterName, bool FooterOwnerMatches,
                string MainName, bool MainOwnerMatches, int ClearedCount)>();
            ObserveSelectionProvider(snapshots);
            Verify.AreEqual(2, snapshots.Count, "Both top and left navigation must report selection.");
            foreach (var snapshot in snapshots)
            {
                Verify.AreEqual(0, snapshot.InitialCount, "The initial selection should be empty.");
                Verify.AreEqual("Footer destination", snapshot.FooterName, "UIA must identify the selected data footer.");
                Verify.IsTrue(snapshot.FooterOwnerMatches, "The footer provider must represent the selected live footer container.");
                Verify.AreEqual("Main destination", snapshot.MainName, "UIA must identify the selected markup item.");
                Verify.IsTrue(snapshot.MainOwnerMatches, "The main provider must represent the selected live markup container.");
                Verify.AreEqual(0, snapshot.ClearedCount, "Clearing selection must clear the provider result.");
            }
        }

        private void ObserveSelectionProvider(List<(int InitialCount, string FooterName, bool FooterOwnerMatches,
            string MainName, bool MainOwnerMatches, int ClearedCount)> snapshots)
        {
            RunOnUIThread.Execute(() =>
            {
                foreach (var mode in new[] { NavigationViewPaneDisplayMode.Left, NavigationViewPaneDisplayMode.Top })
                {
                    var nav = CreateLeftNavigation();
                    nav.PaneDisplayMode = mode;
                    var main = new NavigationViewItem { Content = "Main destination" };
                    const string footerData = "Footer destination";
                    nav.MenuItems.Add(main);
                    nav.FooterMenuItemsSource = new[] { footerData };
                    Content = nav;
                    try
                    {
                        nav.UpdateLayout();
                        var footer = nav.ContainerFromMenuItem(footerData) as NavigationViewItem;
                        Verify.IsNotNull(footer, "The data-bound footer must have a realized container in " + mode + ".");
                        if (footer == null)
                        {
                            continue;
                        }
                        Verify.IsTrue(main == nav.ContainerFromMenuItem(main) as NavigationViewItem);
                        var mainHostName = mode == NavigationViewPaneDisplayMode.Top ? "TopNavMenuItemsHost" : "MenuItemsHost";
                        var mainHost = VisualTreeUtils.FindVisualChildByName(nav, mainHostName) as ItemsRepeater;
                        int mainIndex = mainHost?.GetElementIndex(main) ?? -1;
                        Verify.IsTrue(mainIndex >= 0 && mainIndex < (mainHost?.ItemsSourceView?.Count ?? 0) &&
                            (mainHost.TryGetElement(mainIndex) as NavigationViewItem) == main,
                            "The markup item must be realized in the active menu repeater in " + mode + ".");
                        Verify.AreEqual(footerData, nav.MenuItemFromContainer(footer));
                        Verify.IsNull(nav.ContainerFromMenuItem(null), "Null input must not map to a container.");
                        Verify.IsNull(nav.ContainerFromMenuItem("Not in either collection"));
                        var navPeer = FrameworkElementAutomationPeer.CreatePeerForElement(nav);
                        var selection = navPeer?.GetPattern(PatternInterface.Selection) as ISelectionProvider;
                        Verify.IsNotNull(selection, "The NavigationView must expose the UI Automation Selection pattern in " + mode + ".");
                        if (selection == null)
                        {
                            continue;
                        }
                        var peerResolver = new NavigationView41BSelectionPeerResolver(nav);
                        Verify.IsFalse(selection.CanSelectMultiple);
                        Verify.IsFalse(selection.IsSelectionRequired);
                        var initialCount = selection.GetSelection()?.Length ?? 0;

                        nav.SelectedItem = footerData;
                        Verify.AreEqual(footerData, nav.SelectedItem);
                        Verify.IsTrue(footer.IsSelected);
                        Verify.IsFalse(main.IsSelected);
                        var selected = selection.GetSelection();
                        Verify.AreEqual(1, selected?.Length ?? 0, "A data-bound selection should report exactly one provider.");
                        var footerPeer = (selected?.Length == 1 && selected[0] != null) ? peerResolver.Resolve(selected[0]) : null;
                        var footerName = footerPeer?.GetName();
                        bool footerOwnerMatches = HasSelectionPeerOwner(footerPeer as FrameworkElementAutomationPeer, footer);

                        nav.SelectedItem = main;
                        Verify.AreEqual(main, nav.SelectedItem);
                        Verify.IsTrue(main.IsSelected);
                        Verify.IsFalse(footer.IsSelected);
                        selected = selection.GetSelection();
                        Verify.AreEqual(1, selected?.Length ?? 0, "A markup selection should report exactly one provider.");
                        var mainPeer = (selected?.Length == 1 && selected[0] != null) ? peerResolver.Resolve(selected[0]) : null;
                        var mainName = mainPeer?.GetName();
                        bool mainOwnerMatches = HasSelectionPeerOwner(mainPeer as FrameworkElementAutomationPeer, main);

                        nav.SelectedItem = null;
                        snapshots.Add((initialCount, footerName, footerOwnerMatches, mainName, mainOwnerMatches,
                            selection.GetSelection()?.Length ?? 0));
                        Verify.IsFalse(main.IsSelected);
                        Verify.IsFalse(footer.IsSelected);
                        Verify.AreEqual(footerData, nav.MenuItemFromContainer(footer), "Clearing selection must not change the footer mapping.");
                    }
                    finally
                    {
                        Content = null;
                    }
                }
            });
        }

        private static bool HasSelectionPeerOwner(FrameworkElementAutomationPeer peer, NavigationViewItem expected)
        {
            // Comparing the same projected type uses native identity, not wrapper identity.
            return expected != null && (peer?.Owner as NavigationViewItem) == expected;
        }

        [TestMethod]
        public void RealizedFooterChildMapsToItsModelAndCanBeSelected()
        {
            var childModel = new Category("Footer child", "Child", null, null, true);
            var parentModel = new Category("Footer parent", "Parent", null, new ObservableCollection<Category> { childModel }, true);
            NavigationView nav = null;
            NavigationViewItem parent = null;
            Exception failure = null;
            (bool Realized, bool ModelMapped, bool ModelSelected, bool ChildSelected, bool ParentSelected, bool ParentTracksChild) state = default;

            void RunOnUI(Action action)
            {
                RunOnUIThread.Execute(() =>
                {
                    try
                    {
                        action();
                    }
                    catch (Exception ex)
                    {
                        if (failure == null)
                        {
                            failure = ex;
                        }
                    }
                });
            }

            try
            {
                RunOnUI(() =>
                {
                    nav = CreateLeftNavigation();
                    nav.MenuItemTemplate = (DataTemplate)XamlReader.Load(@"
                        <DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                            <NavigationViewItem Content='{Binding Content}' MenuItemsSource='{Binding Children}'/>
                        </DataTemplate>");
                    nav.FooterMenuItemsSource = new[] { parentModel };
                    Content = nav;
                    nav.UpdateLayout();
                    parent = nav.ContainerFromMenuItem(parentModel) as NavigationViewItem;
                    if (parent != null)
                    {
                        nav.Expand(parent);
                    }
                });
                if (failure == null)
                {
                    IdleSynchronizer.Wait();
                    RunOnUI(() =>
                    {
                        var child = nav.ContainerFromMenuItem(childModel) as NavigationViewItem;
                        if (child == null || parent == null || child == parent || !child.IsLoaded ||
                            child.ActualHeight <= 0 || !parent.IsExpanded)
                        {
                            return;
                        }

                        bool mapsToModel = ReferenceEquals(childModel, nav.MenuItemFromContainer(child));
                        nav.SelectedItem = childModel;
                        state = (true, mapsToModel, ReferenceEquals(childModel, nav.SelectedItem),
                            child.IsSelected, parent.IsSelected, parent.IsChildSelected);
                    });
                }
            }
            finally
            {
                RunOnUI(() => Content = null);
            }

            Verify.IsNull(failure, "Resolving and selecting the already arranged footer child must not throw.");
            Verify.IsTrue(state.Realized, "Expand the footer parent and realize its child before selecting anything.");
            Verify.IsTrue(state.ModelMapped, "The child container must round-trip to its exact footer model.");
            Verify.IsTrue(state.ModelSelected, "Selecting the model must make it the current item.");
            Verify.IsTrue(state.ChildSelected, "Its already arranged child container must become selected.");
            Verify.IsFalse(state.ParentSelected, "Selecting the child must leave its parent unselected.");
            Verify.IsTrue(state.ParentTracksChild, "The footer parent must track its selected descendant.");
        }
    }
}
