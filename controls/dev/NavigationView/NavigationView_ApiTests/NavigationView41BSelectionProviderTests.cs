// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using MUXControlsTestApp.Utilities;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation.Provider;
using Microsoft.UI.Xaml.Controls;
using System;
using System.Collections.Generic;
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
    }
}
