// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using MUXControlsTestApp;
using MUXControlsTestApp.Utilities;
using System;
using System.Threading;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Common;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    // Method and constructor contract checks for TreeView and TreeViewList that the other TreeViewTests don't make:
    // null arguments to the container lookup methods, Expand/Collapse/SelectAll on a TreeView that is no longer in the
    // live tree, and a TreeViewList created on its own. Each comment lists the API obligations (Controls Factory ids)
    // that the test covers. Every method name starts with "TreeViewMethodApi" or "TreeViewListApi".
    public partial class TreeViewTests
    {
        private const int TreeViewMethodApi_E_INVALIDARG = unchecked((int)0x80070057);

        // Scenario: New TreeView with root nodes A and B that has not been placed in the tree (no template, so no list
        //   control); each container lookup method is called with null. Then the TreeView is laid out.
        // Expected: ContainerFromItem, ContainerFromNode, ItemFromContainer and NodeFromContainer all return null without
        //   throwing; after layout, A's container is found as usual.
        // Failure means: TreeView's lookup methods no longer return null when there is no list control
        //   (TreeView::ContainerFromItem/ContainerFromNode/ItemFromContainer/NodeFromContainer).
        // Obligations: TreeView.API.Methods.ContainerFromItem.InvalidArgument.ItemNull,
        //   TreeView.API.Methods.ItemFromContainer.InvalidArgument.ContainerNull,
        //   TreeView.API.Methods.NodeFromContainer.InvalidArgument.ContainerNull
        [TestMethod]
        public void TreeViewMethodApiLookupsReturnNullForNullBeforeTemplate()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeView = new TreeView() { Width = 400, Height = 400 };
                var nodeA = new TreeViewNode() { Content = "A" };
                var nodeB = new TreeViewNode() { Content = "B" };
                treeView.RootNodes.Add(nodeA);
                treeView.RootNodes.Add(nodeB);

                Verify.IsNull(treeView.ContainerFromItem(null), "ContainerFromItem(null) before the template");
                Verify.IsNull(treeView.ContainerFromNode(null), "ContainerFromNode(null) before the template");
                Verify.IsNull(treeView.ItemFromContainer(null), "ItemFromContainer(null) before the template");
                Verify.IsNull(treeView.NodeFromContainer(null), "NodeFromContainer(null) before the template");

                Content = treeView;
                Content.UpdateLayout();

                var containerA = treeView.ContainerFromNode(nodeA) as TreeViewItem;
                Verify.IsNotNull(containerA, "A has a container after layout");
                Verify.AreSame(nodeA, treeView.NodeFromContainer(containerA), "NodeFromContainer(A's container) after layout");
            });
        }

        // Scenario: Node mode A(A0,A1),B laid out; ContainerFromItem(null) and NodeFromContainer(null) are called. Then the
        //   lookups are used with real values.
        // Expected: Both null calls return null without throwing (no row has a null item, and TreeViewList::NodeFromContainer
        //   checks for null); afterwards ContainerFromItem(A), NodeFromContainer and ItemFromContainer on A's container still
        //   agree.
        // Failure means: A null argument to these lookups now throws or returns a container, or leaves the lookups broken.
        // Obligations: TreeView.API.Methods.ContainerFromItem.InvalidArgument.ItemNull,
        //   TreeView.API.Methods.NodeFromContainer.InvalidArgument.ContainerNull
        [TestMethod]
        public void TreeViewMethodApiContainerFromItemAndNodeFromContainerReturnNullForNullOnLoadedTreeView()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeView = CreateLaidOutTreeView(out var nodeA, out var nodeA0, out var nodeA1, out var nodeB);

                Verify.IsNull(treeView.ContainerFromItem(null), "ContainerFromItem(null)");
                Verify.IsNull(treeView.NodeFromContainer(null), "NodeFromContainer(null)");

                var containerA = treeView.ContainerFromItem(nodeA) as TreeViewItem;
                Verify.IsNotNull(containerA, "ContainerFromItem(A) after the null calls");
                Verify.AreSame(nodeA, treeView.NodeFromContainer(containerA), "NodeFromContainer(A's container) after the null calls");
                Verify.AreSame(nodeA, treeView.ItemFromContainer(containerA), "ItemFromContainer(A's container) after the null calls");
            });
        }

        // Scenario: Node mode A(A0,A1),B laid out; ItemFromContainer(null) is called. Then ItemFromContainer is called
        //   with A's container.
        // Expected: ItemFromContainer(null) fails with E_INVALIDARG: TreeView passes the call to the inner list, and
        //   ItemsControl.ItemFromContainer rejects a null container (ARG_NOTNULL in ItemsControl.g.cpp). The TreeView is
        //   still usable: A's container maps back to A.
        // Failure means: The null check moved or changed. If it now returns null, update this test together with the
        //   needs-spec note on ItemFromContainer in the PR that added it.
        // Obligations: TreeView.API.Methods.ItemFromContainer.InvalidArgument.ContainerNull
        [TestMethod]
        public void TreeViewMethodApiItemFromContainerRejectsNullOnLoadedTreeView()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeView = CreateLaidOutTreeView(out var nodeA, out var nodeA0, out var nodeA1, out var nodeB);

                Verify.AreEqual(TreeViewMethodApi_E_INVALIDARG, GetHResult(() => treeView.ItemFromContainer(null)),
                    "ItemFromContainer(null) on a templated TreeView");

                var containerA = treeView.ContainerFromNode(nodeA) as TreeViewItem;
                Verify.IsNotNull(containerA, "A has a container");
                Verify.AreSame(nodeA, treeView.ItemFromContainer(containerA), "ItemFromContainer(A's container) after the null call");
            });
        }

        // Scenario: Node mode A(A0,A1),B laid out in Multiple mode, then removed from the window and unloaded. While it is
        //   out of the live tree, Expand(A), Collapse(A) and SelectAll() are called.
        // Expected: All three work as in a loaded TreeView, because the list control and its view model are kept after
        //   OnApplyTemplate: Expand raises Expanding for A and adds A0 and A1 to the list (4 rows), Collapse raises
        //   Collapsed and removes them (2 rows), and SelectAll selects A, A0, A1 and B and reports those 4 as added.
        //   (SelectedNodes.Count isn't checked: SelectAll also puts the TreeView's hidden root node in SelectedNodes.)
        // Failure means: TreeView::Expand/Collapse/SelectAll (or the view model they use) stopped working once the TreeView
        //   is unloaded, e.g. because the list control or its handlers are released on Unloaded.
        // Obligations: TreeView.API.Methods.Expand.StateGuard, TreeView.API.Methods.Collapse.StateGuard,
        //   TreeView.API.Methods.SelectAll.StateGuard (templated but not in the live tree; see the PR for the
        //   before-template case)
        [TestMethod]
        public void TreeViewMethodApiExpandCollapseAndSelectAllWorkAfterTheTreeViewIsUnloaded()
        {
            TreeView treeView = null;
            TreeViewList listControl = null;
            TreeViewNode nodeA = null;
            var unloaded = new AutoResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                treeView = CreateLaidOutTreeView(out nodeA, out var nodeA0, out var nodeA1, out var nodeB);
                treeView.SelectionMode = TreeViewSelectionMode.Multiple;
                Content.UpdateLayout();
                listControl = VisualTreeUtils.FindVisualChildByName(treeView, "ListControl") as TreeViewList;
                Verify.IsNotNull(listControl, "Precondition: the TreeView has a list control");
                Verify.AreEqual(2, listControl.Items.Count, "Precondition: 2 rows");

                treeView.Unloaded += (sender, args) => unloaded.Set();
                Content = null;
            });
            Verify.IsTrue(unloaded.WaitOne(TimeSpan.FromSeconds(10)), "The TreeView is unloaded");
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(treeView.IsLoaded, "Precondition: the TreeView is not loaded");

                int expanding = 0, collapsed = 0;
                TreeViewNode expandingNode = null, collapsedNode = null;
                treeView.Expanding += (s, e) => { expanding++; expandingNode = e.Node; };
                treeView.Collapsed += (s, e) => { collapsed++; collapsedNode = e.Node; };

                treeView.Expand(nodeA);
                Verify.IsTrue(nodeA.IsExpanded, "Expand(A) sets A.IsExpanded");
                Verify.AreEqual(1, expanding, "Expanding count");
                Verify.AreSame(nodeA, expandingNode, "Expanding node");
                Verify.AreEqual(4, listControl.Items.Count, "Rows after Expand(A)");

                treeView.Collapse(nodeA);
                Verify.IsFalse(nodeA.IsExpanded, "Collapse(A) clears A.IsExpanded");
                Verify.AreEqual(1, collapsed, "Collapsed count");
                Verify.AreSame(nodeA, collapsedNode, "Collapsed node");
                Verify.AreEqual(2, listControl.Items.Count, "Rows after Collapse(A)");

                int selectionAdded = -1;
                treeView.SelectionChanged += (s, e) => selectionAdded = e.AddedItems.Count;
                treeView.SelectAll();
                Verify.AreEqual(4, selectionAdded, "SelectionChanged reports A, A0, A1 and B as added");
                foreach (var node in new[] { nodeA, nodeA.Children[0], nodeA.Children[1], treeView.RootNodes[1] })
                {
                    Verify.IsTrue(treeView.SelectedNodes.Contains(node), "SelectAll selects " + node.Content);
                }
            });
        }

        // Scenario: A TreeViewList created on its own (not by a TreeView template), checked before and after it is placed
        //   in the window and laid out.
        // Expected: Before the template it has the ListView defaults: no ItemsSource, no items, IsItemClickEnabled false
        //   and SelectionMode Single. After layout, TreeViewList::OnApplyTemplate has set ItemsSource to its own (empty)
        //   view model and turned IsItemClickEnabled on; there are still no items.
        // Failure means: The TreeViewList constructor or TreeViewList::OnApplyTemplate changed what a new TreeViewList
        //   starts with.
        // Obligations: TreeView.API.Constructors.TreeViewList.DefaultConstruction
        [TestMethod]
        public void TreeViewListApiNewInstanceDefaultsBeforeAndAfterTemplate()
        {
            RunOnUIThread.Execute(() =>
            {
                var listControl = new TreeViewList() { Width = 400, Height = 400 };

                Verify.IsNull(listControl.ItemsSource, "ItemsSource before the template");
                Verify.AreEqual(0, listControl.Items.Count, "Items before the template");
                Verify.IsFalse(listControl.IsItemClickEnabled, "IsItemClickEnabled before the template");
                Verify.AreEqual(ListViewSelectionMode.Single, listControl.SelectionMode, "SelectionMode before the template");

                Content = listControl;
                Content.UpdateLayout();

                Verify.IsNotNull(listControl.ItemsSource, "ItemsSource after the template is the list's view model");
                Verify.AreEqual(0, listControl.Items.Count, "Items after the template");
                Verify.IsTrue(listControl.IsItemClickEnabled, "IsItemClickEnabled after the template");
            });
        }
    }
}
