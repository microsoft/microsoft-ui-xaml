// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using MUXControlsTestApp;
using MUXControlsTestApp.Utilities;
using System;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.Globalization;
using System.Linq;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using System.Threading;
using Windows.Foundation;
using Windows.Foundation.Collections;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation.Provider;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Markup;
using Common;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    // Selection vectors, the flat list (the list control's ItemsSource), content mode lookups and automation peers in
    // cases that the other TreeViewTests don't reach. Every method name starts with "VerifyThat", which no other
    // TreeViewTests method does.
    public partial class TreeViewTests
    {
        private const int E_NOTIMPL = unchecked((int)0x80004001);
        private const int E_BOUNDS = unchecked((int)0x8000000B);
        private const int UIA_E_ELEMENTNOTENABLED_HR = unchecked((int)0x80040200);

        private const string ContentModeItemTemplateXaml = @"
            <TreeView xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Width='400' Height='{0}'>
                <TreeView.ItemTemplate>
                    <DataTemplate>
                        <TreeViewItem ItemsSource='{{Binding Children}}' Content='{{Binding Content}}'{1}/>
                    </DataTemplate>
                </TreeView.ItemTemplate>
            </TreeView>";

        // Scenario: Node mode, Multiple, leaves R0,R1,R2. SelectedNodes.Add(R0); SelectedItems.Insert(0, ghost), where
        //   ghost is an object that is not in the tree; SelectedItems.Add(R1); SelectedItems.RemoveAt(2); SelectedItems.Add(R1)
        //   and IVector.RemoveAtEnd on SelectedItems; SelectedItems.Clear().
        // Expected: ghost stays in SelectedItems without a node; removing R1 through SelectedItems (by index or with
        //   RemoveAtEnd, which removes the last item) unselects the node R1 although the two vectors have different lengths;
        //   Clear empties both vectors and unchecks every row.
        // Failure means: SelectedItemsVector::RemoveAtCore no longer finds the node at the end of SelectedNodes, RemoveAtEnd
        //   removes another item than the last, or Clear no longer removes every item (also items that have no node).
        [TestMethod]
        public void VerifyThatSelectedItemsWithoutNodesAreRemovedByIdentity()
        {
            RunCoverageStep(() =>
            {
                var r0 = MakeNode("R0");
                var r1 = MakeNode("R1");
                var r2 = MakeNode("R2");
                var treeView = ShowTreeView(r0, r1, r2);
                treeView.SelectionMode = TreeViewSelectionMode.Multiple;
                Content.UpdateLayout();
                var ghost = new object();

                treeView.SelectedNodes.Add(r0);
                treeView.SelectedItems.Insert(0, ghost);
                VerifySelectionVectors(treeView, new object[] { ghost, r0 }, new[] { r0 }, "After inserting an item that has no node");

                treeView.SelectedItems.Add(r1);
                VerifySelectionVectors(treeView, new object[] { ghost, r0, r1 }, new[] { r0, r1 }, "After adding R1 to SelectedItems");
                VerifyCheckBoxes(treeView, "After adding R1", r0, true, r1, true, r2, false);

                treeView.SelectedItems.RemoveAt(2);
                VerifySelectionVectors(treeView, new object[] { ghost, r0 }, new[] { r0 }, "After removing R1 at index 2 of SelectedItems");
                VerifyCheckBoxes(treeView, "After removing R1", r0, true, r1, false, r2, false);

                // IVector.RemoveAtEnd (not in C#'s IList projection) removes the last item, here R1, and unselects its node.
                treeView.SelectedItems.Add(r1);
                VerifySelectionVectors(treeView, new object[] { ghost, r0, r1 }, new[] { r0, r1 }, "After adding R1 again");
                using (var selectedItems = new NativeVector(treeView.SelectedItems, typeof(IList<object>)))
                {
                    Verify.AreEqual(0, selectedItems.RemoveAtEnd(), "RemoveAtEnd on SelectedItems returns S_OK");
                }
                VerifySelectionVectors(treeView, new object[] { ghost, r0 }, new[] { r0 }, "RemoveAtEnd removes the last item R1");
                VerifyCheckBoxes(treeView, "After RemoveAtEnd", r0, true, r1, false, r2, false);

                treeView.SelectedItems.Clear();
                VerifySelectionVectors(treeView, new object[0], new TreeViewNode[0], "After SelectedItems.Clear");
                VerifyCheckBoxes(treeView, "After Clear", r0, false, r1, false, r2, false);
                Verify.AreEqual("R0,R1,R2", DescribeItems(treeView.RootNodes), "The selection edits don't change the root nodes");
                Verify.AreEqual("R0,R1,R2", DescribeItems(GetFlatList(treeView)), "The selection edits don't change the rows");
            });
        }

        // Scenario: Node mode, Multiple, leaves R0,R1,R2. SelectedNodes.Add(R0) and SelectedItems.Insert(0, ghost), then
        //   TreeView.SelectedItem = R2.
        // Expected: SelectedItems and SelectedNodes hold only R2 (the item without a node is removed too), R0 is unchecked
        //   and R2 checked, and one SelectionChanged reports R0 as removed.
        // Failure means: ViewModel::SelectSingleItem no longer clears SelectedItems entries that are left after
        //   SelectedNodes was cleared.
        [TestMethod]
        public void VerifyThatSelectedItemReplacesItemsWithoutNodes()
        {
            RunCoverageStep(() =>
            {
                var r0 = MakeNode("R0");
                var r1 = MakeNode("R1");
                var r2 = MakeNode("R2");
                var treeView = ShowTreeView(r0, r1, r2);
                treeView.SelectionMode = TreeViewSelectionMode.Multiple;
                Content.UpdateLayout();
                var ghost = new object();
                treeView.SelectedNodes.Add(r0);
                treeView.SelectedItems.Insert(0, ghost);
                VerifySelectionVectors(treeView, new object[] { ghost, r0 }, new[] { r0 }, "Precondition");

                var events = new List<TreeViewSelectionChangedEventArgs>();
                TypedEventHandler<TreeView, TreeViewSelectionChangedEventArgs> handler = (sender, args) => events.Add(args);
                treeView.SelectionChanged += handler;
                try
                {
                    treeView.SelectedItem = r2;
                }
                finally
                {
                    treeView.SelectionChanged -= handler;
                }

                VerifySelectionVectors(treeView, new object[] { r2 }, new[] { r2 }, "After SelectedItem = R2");
                Verify.AreEqual(r2, treeView.SelectedNode, "SelectedNode");
                Verify.AreEqual(r2, treeView.SelectedItem, "SelectedItem");
                VerifyCheckBoxes(treeView, "After SelectedItem = R2", r0, false, r1, false, r2, true);
                Verify.AreEqual(1, events.Count, "SelectionChanged is raised once for the replacement");
                if (events.Count == 1)
                {
                    Log.Comment("AddedItems: [" + DescribeItems(events[0].AddedItems) + "], RemovedItems: [" + DescribeItems(events[0].RemovedItems) + "]");
                    Verify.IsTrue(events[0].RemovedItems.Contains(r0), "RemovedItems contains R0");
                    Verify.IsFalse(events[0].RemovedItems.Contains(r2), "RemovedItems doesn't contain R2");
                }
            });
        }

        // Scenario: Node mode, Multiple, leaves R0..R3, R0 selected. IVector<TreeViewNode>.ReplaceAll(SelectedNodes, [R1, R2]),
        //   then IVector<Object>.ReplaceAll(SelectedItems, [R3, R0]) (C#'s IList projection has no ReplaceAll).
        // Expected: each call returns S_OK; after the first, both vectors hold R1,R2; after the second, both hold R3,R0; the
        //   check boxes follow; the root nodes and rows don't change.
        // Failure means: SelectedTreeNodeVector::ReplaceAll or SelectedItemsVector::ReplaceAll no longer replace the
        //   selection or no longer keep the other vector in sync.
        [TestMethod]
        public void VerifyThatSelectionVectorsReplaceAllKeepsNodesAndItemsInSync()
        {
            RunCoverageStep(() =>
            {
                var nodes = Enumerable.Range(0, 4).Select(i => MakeNode("R" + i.ToString(CultureInfo.InvariantCulture))).ToArray();
                var treeView = ShowTreeView(nodes);
                treeView.SelectionMode = TreeViewSelectionMode.Multiple;
                Content.UpdateLayout();
                treeView.SelectedNodes.Add(nodes[0]);

                using (var rootNodes = new NativeVector(treeView.RootNodes, typeof(IList<TreeViewNode>)))
                using (var selectedNodes = new NativeVector(treeView.SelectedNodes, typeof(IList<TreeViewNode>)))
                using (var flatList = new NativeVector(GetFlatList(treeView), typeof(IList<object>)))
                using (var selectedItems = new NativeVector(treeView.SelectedItems, typeof(IList<object>)))
                {
                    var nodePointers = rootNodes.GetMany(0, 4, out int nodesHr);
                    Verify.AreEqual(0, nodesHr, "GetMany of RootNodes");
                    Verify.AreEqual(4, nodePointers.Length, "GetMany returns the 4 root nodes");
                    int hr = selectedNodes.ReplaceAll(nodePointers[1], nodePointers[2]);
                    Verify.AreEqual(0, hr, "ReplaceAll on SelectedNodes returns S_OK");
                    VerifySelectionVectors(treeView, new object[] { nodes[1], nodes[2] }, new[] { nodes[1], nodes[2] }, "After SelectedNodes.ReplaceAll(R1, R2)");
                    VerifyCheckBoxes(treeView, "After SelectedNodes.ReplaceAll", nodes[0], false, nodes[1], true, nodes[2], true, nodes[3], false);

                    var rowPointers = flatList.GetMany(0, 4, out int rowsHr);
                    Verify.AreEqual(0, rowsHr, "GetMany of the rows");
                    Verify.AreEqual(4, rowPointers.Length, "GetMany returns the 4 rows");
                    hr = selectedItems.ReplaceAll(rowPointers[3], rowPointers[0]);
                    Verify.AreEqual(0, hr, "ReplaceAll on SelectedItems returns S_OK");
                    VerifySelectionVectors(treeView, new object[] { nodes[3], nodes[0] }, new[] { nodes[3], nodes[0] }, "After SelectedItems.ReplaceAll(R3, R0)");
                    VerifyCheckBoxes(treeView, "After SelectedItems.ReplaceAll", nodes[0], true, nodes[1], false, nodes[2], false, nodes[3], true);
                    Verify.AreEqual("R0,R1,R2,R3", DescribeItems(treeView.RootNodes), "Root nodes are unchanged");
                    Verify.AreEqual("R0,R1,R2,R3", DescribeItems(GetFlatList(treeView)), "Rows are unchanged");
                }
            });
        }

        // Scenario: Content mode, Multiple, ItemsSource [x, y, x] (the same object twice, so two nodes show x). Select the
        //   three nodes through SelectedNodes, then remove the first x node, the second x node and the y node.
        // Expected: x is in SelectedItems once; it stays there while the other node with x is still selected and is removed
        //   with the last one.
        // Failure means: SelectedTreeNodeVector::RemoveAtCore no longer checks, in content mode, whether another selected node
        //   still has the removed node's item (x would be unselected too early or never).
        [TestMethod]
        public void VerifyThatAnItemStaysSelectedWhileAnotherNodeWithItIsSelected()
        {
            RunCoverageStep(() =>
            {
                var x = new TreeViewItemSource() { Content = "x" };
                var y = new TreeViewItemSource() { Content = "y" };
                var treeView = new TreeView() { Width = 400, Height = 400, SelectionMode = TreeViewSelectionMode.Multiple };
                treeView.ItemsSource = new ObservableCollection<TreeViewItemSource>() { x, y, x };
                Content = treeView;
                Content.UpdateLayout();
                Verify.AreEqual(3, treeView.RootNodes.Count, "Three root nodes");
                var nodeX0 = treeView.RootNodes[0];
                var nodeY = treeView.RootNodes[1];
                var nodeX2 = treeView.RootNodes[2];
                Verify.AreSame(x, nodeX0.Content, "The first node shows x");
                Verify.AreSame(x, nodeX2.Content, "The third node shows x");
                Verify.AreNotSame(nodeX0, nodeX2, "x has two different nodes");

                treeView.SelectedNodes.Add(nodeX0);
                treeView.SelectedNodes.Add(nodeY);
                treeView.SelectedNodes.Add(nodeX2);
                VerifySelectionVectors(treeView, new object[] { x, y }, new[] { nodeX0, nodeY, nodeX2 }, "After selecting the three nodes");

                Verify.IsTrue(treeView.SelectedNodes.Remove(nodeX0), "Remove the first x node");
                VerifySelectionVectors(treeView, new object[] { x, y }, new[] { nodeY, nodeX2 }, "x stays selected through the other x node");

                Verify.IsTrue(treeView.SelectedNodes.Remove(nodeX2), "Remove the second x node");
                VerifySelectionVectors(treeView, new object[] { y }, new[] { nodeY }, "x is unselected with its last node");

                Verify.IsTrue(treeView.SelectedNodes.Remove(nodeY), "Remove the y node");
                VerifySelectionVectors(treeView, new object[0], new TreeViewNode[0], "Nothing is selected");
                Verify.AreEqual(3, GetFlatList(treeView).Count, "The rows don't change");
            });
        }

        // Scenario: Content mode, Multiple, ItemsSource [a, b, c], selected through SelectedItems in the order b, a, c (so b's
        //   node is the first entry of SelectedNodes). Remove b from the data (its node leaves the tree but stays in
        //   SelectedNodes), insert an object without node at index 0 of SelectedItems, remove b through SelectedItems, then
        //   add and remove null. Then the same removal in a second TreeView selected in the order a, b, c, where the detached
        //   node is a later entry (index 1) of SelectedNodes.
        // Expected: removing b also removes its detached node (the first entry, and in the second TreeView the entry at index
        //   1) from SelectedNodes, and only that node; null goes into SelectedItems without a node (no node is selected for
        //   it) and can be removed again; the remaining selection is unchanged.
        // Failure means: SelectedItemsVector::RemoveAtCore no longer finds the selected node of an item whose node is not in
        //   the tree, or the content mode lookup (ViewModel::GetAssociatedNode) mishandles null.
        [TestMethod]
        public void VerifyThatSelectedItemsMatchDetachedNodesAndNullByContent()
        {
            RunCoverageStep(() =>
            {
                var a = new TreeViewItemSource() { Content = "a" };
                var b = new TreeViewItemSource() { Content = "b" };
                var c = new TreeViewItemSource() { Content = "c" };
                var data = new ObservableCollection<TreeViewItemSource>() { a, b, c };
                var treeView = new TreeView() { Width = 400, Height = 400, SelectionMode = TreeViewSelectionMode.Multiple, ItemsSource = data };
                Content = treeView;
                Content.UpdateLayout();
                var nodeA = treeView.RootNodes[0];
                var nodeB = treeView.RootNodes[1];
                var nodeC = treeView.RootNodes[2];
                treeView.SelectedItems.Add(b);
                treeView.SelectedItems.Add(a);
                treeView.SelectedItems.Add(c);
                VerifySelectionVectors(treeView, new object[] { b, a, c }, new[] { nodeB, nodeA, nodeC }, "After selecting b, a and c");

                data.Remove(b);
                Content.UpdateLayout();
                Verify.IsNull(nodeB.Parent, "Precondition: b's node left the tree");
                Verify.AreEqual("a,c", DescribeItems(GetFlatList(treeView)), "Precondition: b's row is gone");
                Verify.IsTrue(treeView.SelectedNodes.Contains(nodeB), "Precondition: SelectedNodes still holds b's detached node");

                var ghost = new object();
                treeView.SelectedItems.Insert(0, ghost);
                VerifySelectionVectors(treeView, new object[] { ghost, b, a, c }, new[] { nodeB, nodeA, nodeC }, "After inserting an item without a node");

                Verify.IsTrue(treeView.SelectedItems.Remove(b), "Remove b through SelectedItems");
                VerifySelectionVectors(treeView, new object[] { ghost, a, c }, new[] { nodeA, nodeC }, "Removing b also unselects its detached node, the first entry of SelectedNodes");
                Verify.IsFalse(treeView.SelectedNodes.Contains(nodeB), "b's detached node is no longer selected");

                treeView.SelectedItems.Add(null);
                VerifySelectionVectors(treeView, new object[] { ghost, a, c, null }, new[] { nodeA, nodeC }, "null has no node");

                Verify.IsTrue(treeView.SelectedItems.Remove(null), "Remove null through SelectedItems");
                VerifySelectionVectors(treeView, new object[] { ghost, a, c }, new[] { nodeA, nodeC }, "After removing null");
                Verify.AreEqual("a,c", DescribeItems(GetFlatList(treeView)), "The selection edits don't change the rows");

                // The detached node as a later entry of SelectedNodes: only that entry is removed.
                var a2 = new TreeViewItemSource() { Content = "a2" };
                var b2 = new TreeViewItemSource() { Content = "b2" };
                var c2 = new TreeViewItemSource() { Content = "c2" };
                var data2 = new ObservableCollection<TreeViewItemSource>() { a2, b2, c2 };
                var treeView2 = new TreeView() { Width = 400, Height = 400, SelectionMode = TreeViewSelectionMode.Multiple, ItemsSource = data2 };
                Content = treeView2;
                Content.UpdateLayout();
                var nodeA2 = treeView2.RootNodes[0];
                var nodeB2 = treeView2.RootNodes[1];
                var nodeC2 = treeView2.RootNodes[2];
                treeView2.SelectedItems.Add(a2);
                treeView2.SelectedItems.Add(b2);
                treeView2.SelectedItems.Add(c2);
                VerifySelectionVectors(treeView2, new object[] { a2, b2, c2 }, new[] { nodeA2, nodeB2, nodeC2 }, "Second TreeView: after selecting a2, b2 and c2");

                data2.Remove(b2);
                Content.UpdateLayout();
                Verify.IsNull(nodeB2.Parent, "Second TreeView, precondition: b2's node left the tree");
                Verify.IsTrue(treeView2.SelectedNodes.Contains(nodeB2), "Second TreeView, precondition: SelectedNodes still holds b2's detached node");
                var ghost2 = new object();
                treeView2.SelectedItems.Insert(0, ghost2);
                VerifySelectionVectors(treeView2, new object[] { ghost2, a2, b2, c2 }, new[] { nodeA2, nodeB2, nodeC2 }, "Second TreeView: after inserting an item without a node");

                Verify.IsTrue(treeView2.SelectedItems.Remove(b2), "Second TreeView: remove b2 through SelectedItems");
                VerifySelectionVectors(treeView2, new object[] { ghost2, a2, c2 }, new[] { nodeA2, nodeC2 },
                    "Second TreeView: removing b2 unselects only its detached node, the entry at index 1 of SelectedNodes");
                Verify.IsFalse(treeView2.SelectedNodes.Contains(nodeB2), "Second TreeView: b2's detached node is no longer selected");
                VerifyCheckBoxes(treeView2, "Second TreeView: after removing b2", nodeA2, true, nodeC2, true);
                Verify.AreEqual("a2,c2", DescribeItems(GetFlatList(treeView2)), "Second TreeView: the selection edits don't change the rows");
            });
        }

        // Scenario: Content mode (TreeViewItem template), Multiple. Data: P(f0..f79, x) and Q(x, z), where x is the same
        //   object under both parents; P and Q expanded, so both x rows exist (they are far below the viewport and have
        //   no containers). Remove x from P's children; while TreeViewNodeVector::RemoveAt updates the removed node (its
        //   Depth changes) and its row is still in the flat list, the app calls SelectedItems.Add(x).
        // Expected: the callback runs while P's row for x still exists and its node already has no parent; x selects Q's
        //   node for x (the node that is still in the tree), not the removed node; afterwards the rows match the tree.
        // Failure means: ViewModel::GetVisibleNodeWithContent returns the node of a row whose node was removed from the tree.
        [TestMethod]
        public void VerifyThatItemLookupSkipsTheRowOfARemovedNode()
        {
            TreeView treeView = null;
            TreeViewItemSource p = null, q = null, x = null;
            RunCoverageStep(() =>
            {
                x = new TreeViewItemSource() { Content = "x" };
                p = new TreeViewItemSource() { Content = "P" };
                for (int i = 0; i < 80; i++)
                {
                    p.Children.Add(new TreeViewItemSource() { Content = "f" + i.ToString(CultureInfo.InvariantCulture) });
                }
                p.Children.Add(x);
                q = new TreeViewItemSource() { Content = "Q" };
                q.Children.Add(x);
                q.Children.Add(new TreeViewItemSource() { Content = "z" });
                treeView = LoadContentModeTreeView(200, string.Empty);
                treeView.SelectionMode = TreeViewSelectionMode.Multiple;
                treeView.ItemsSource = new ObservableCollection<TreeViewItemSource>() { p, q };
                Content = treeView;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunCoverageStep(() =>
            {
                var nodeP = treeView.RootNodes[0];
                var nodeQ = treeView.RootNodes[1];
                Verify.AreEqual(81, nodeP.Children.Count, "Precondition: P's children have nodes");
                Verify.AreEqual(2, nodeQ.Children.Count, "Precondition: Q's children have nodes");
                treeView.Expand(nodeP);
                treeView.Expand(nodeQ);
                Content.UpdateLayout();
                var nodeXUnderP = nodeP.Children[80];
                var nodeXUnderQ = nodeQ.Children[0];
                var flatList = GetFlatList(treeView);
                Verify.AreEqual(85, flatList.Count, "Precondition: rows P, f0..f79, x, Q, x, z");
                Verify.IsNull(treeView.ContainerFromNode(nodeXUnderQ), "Precondition: Q's x row has no container");

                int callbackCount = 0;
                int rowsInCallback = -1;
                object rowInCallback = null;
                TreeViewNode parentInCallback = nodeP;
                long token = nodeXUnderP.RegisterPropertyChangedCallback(TreeViewNode.DepthProperty, (sender, property) =>
                {
                    callbackCount++;
                    rowsInCallback = flatList.Count;
                    rowInCallback = flatList[81];
                    parentInCallback = nodeXUnderP.Parent;
                    treeView.SelectedItems.Add(x);
                });
                try
                {
                    p.Children.Remove(x);
                }
                finally
                {
                    nodeXUnderP.UnregisterPropertyChangedCallback(TreeViewNode.DepthProperty, token);
                }
                Content.UpdateLayout();

                Verify.AreEqual(1, callbackCount, "The Depth callback ran once");
                Verify.AreEqual(85, rowsInCallback, "In the callback the removed node's row is still in the flat list");
                Verify.AreSame(x, rowInCallback, "In the callback row 81 still shows x");
                Verify.IsNull(parentInCallback, "In the callback the removed node has no parent");
                Verify.AreEqual(1, treeView.SelectedNodes.Count, "One node is selected");
                if (treeView.SelectedNodes.Count == 1)
                {
                    Verify.AreSame(nodeXUnderQ, treeView.SelectedNodes[0], "x selects Q's node for x");
                    Verify.AreSame(nodeQ, treeView.SelectedNodes[0].Parent, "The selected node is under Q");
                }
                Verify.IsFalse(treeView.SelectedNodes.Contains(nodeXUnderP), "The removed node is not selected");
                Verify.AreEqual(1, treeView.SelectedItems.Count, "SelectedItems count");
                Verify.AreSame(x, treeView.SelectedItems[0], "SelectedItems holds x");
                Verify.AreEqual(84, flatList.Count, "P's x row is removed after the callback");
                VerifyFlatListMatchesTree(treeView, "After removing x from P");
            });
        }

        // Scenario: Content mode, ItemsSource = ExtendedObservableCollection [a, b] with b expanded. (1) Set ItemsSource to a
        //   new collection with the same objects; (2) add c to it; (3) add d to the old collection; (4) Reset the new
        //   collection with equal items (ReplaceAll); (4b) set ItemsSource to [a, b, d] (same count, only the last item
        //   differs); (5) set ItemsSource to [b, a, d] (same items and count, only the order differs).
        // Expected: (1) and (4) keep the same TreeViewNode objects and b's IsExpanded and raise no row event; (2) adds a node
        //   for c; (3) changes nothing; (4b) the nodes and rows show a, b, d; (5) the nodes and rows follow the new order.
        // Failure means: TreeViewNode::AreChildrenNodesEqualToItemsSource no longer recognizes equal items (nodes would be
        //   rebuilt, losing node state) or treats different items (also when only the last one differs) or orders as equal.
        [TestMethod]
        public void VerifyThatAnItemsSourceWithEqualItemsKeepsTheNodes()
        {
            RunCoverageStep(() =>
            {
                var a = new TreeViewItemSource() { Content = "a" };
                var b = new TreeViewItemSource() { Content = "b" };
                var c = new TreeViewItemSource() { Content = "c" };
                var d = new TreeViewItemSource() { Content = "d" };
                var oldItems = new ExtendedObservableCollection<TreeViewItemSource>() { a, b };
                var treeView = new TreeView() { Width = 400, Height = 400, ItemsSource = oldItems };
                Content = treeView;
                Content.UpdateLayout();
                var nodeA = treeView.RootNodes[0];
                var nodeB = treeView.RootNodes[1];
                nodeB.IsExpanded = true;
                var recorder = new FlatListRecorder(treeView);
                try
                {
                    var newItems = new ExtendedObservableCollection<TreeViewItemSource>() { a, b };
                    treeView.ItemsSource = newItems;
                    Content.UpdateLayout();
                    Verify.AreEqual(2, treeView.RootNodes.Count, "(1) Two root nodes");
                    Verify.AreSame(nodeA, treeView.RootNodes[0], "(1) a keeps its node");
                    Verify.AreSame(nodeB, treeView.RootNodes[1], "(1) b keeps its node");
                    Verify.IsTrue(nodeB.IsExpanded, "(1) b's node stays expanded");
                    Verify.AreEqual(0, recorder.Events.Count, "(1) No row events: " + String.Join(",", recorder.Events));

                    newItems.Add(c);
                    Content.UpdateLayout();
                    Verify.AreEqual("a,b,c", DescribeItems(treeView.RootNodes), "(2) The new collection is used");
                    oldItems.Add(d);
                    Content.UpdateLayout();
                    Verify.AreEqual("a,b,c", DescribeItems(treeView.RootNodes), "(3) The old collection is no longer used");
                    int eventsBeforeReset = recorder.Events.Count;

                    newItems.ReplaceAll(new List<TreeViewItemSource>() { a, b, c });
                    Content.UpdateLayout();
                    Verify.AreEqual(3, treeView.RootNodes.Count, "(4) Three root nodes");
                    Verify.AreSame(nodeA, treeView.RootNodes[0], "(4) a keeps its node after a Reset with equal items");
                    Verify.AreSame(nodeB, treeView.RootNodes[1], "(4) b keeps its node after a Reset with equal items");
                    Verify.IsTrue(nodeB.IsExpanded, "(4) b's node stays expanded");
                    Verify.AreEqual(eventsBeforeReset, recorder.Events.Count, "(4) No row events: " + String.Join(",", recorder.Events.Skip(eventsBeforeReset)));

                    treeView.ItemsSource = new ObservableCollection<TreeViewItemSource>() { a, b, d };
                    Content.UpdateLayout();
                    Verify.AreEqual("a,b,d", DescribeItems(treeView.RootNodes), "(4b) The nodes show the new last item d");
                    recorder.VerifyRowsMatchTree("(4b) After setting [a, b, d]");

                    treeView.ItemsSource = new ObservableCollection<TreeViewItemSource>() { b, a, d };
                    Content.UpdateLayout();
                    Verify.AreEqual("b,a,d", DescribeItems(treeView.RootNodes), "(5) The nodes follow the new order");
                    recorder.VerifyRowsMatchTree("(5) After setting [b, a, d]");
                }
                finally
                {
                    recorder.Dispose();
                }
            });
        }

        // Scenario: Content mode, ItemsSource = ObservableCollection [a, b]; IVector<TreeViewNode>.ReplaceAll on RootNodes with
        //   a new node whose Content is c.
        // Expected: S_OK; RootNodes holds exactly the new node (depth 0); the old nodes are detached; the change is written
        //   back so the collection holds only c; the rows show c.
        // Failure means: TreeViewNodeVector::ReplaceAll no longer writes the new contents to the node's writable items source
        //   when it replaces existing children.
        [TestMethod]
        public void VerifyThatChildrenReplaceAllWritesBackToTheItemsSource()
        {
            RunCoverageStep(() =>
            {
                var a = new TreeViewItemSource() { Content = "a" };
                var b = new TreeViewItemSource() { Content = "b" };
                var c = new TreeViewItemSource() { Content = "c" };
                var data = new ObservableCollection<TreeViewItemSource>() { a, b };
                var treeView = new TreeView() { Width = 400, Height = 400, ItemsSource = data };
                Content = treeView;
                Content.UpdateLayout();
                var nodeA = treeView.RootNodes[0];
                var nodeB = treeView.RootNodes[1];
                var newNode = new TreeViewNode() { Content = c };

                int hr = NativeTreeViewNodeVector.ReplaceAll(treeView.RootNodes, newNode);
                Content.UpdateLayout();

                Verify.AreEqual(0, hr, "ReplaceAll returns S_OK");
                Verify.AreEqual(1, treeView.RootNodes.Count, "One root node");
                if (treeView.RootNodes.Count == 1)
                {
                    Verify.AreSame(newNode, treeView.RootNodes[0], "The root node is the new node");
                }
                Verify.IsNotNull(newNode.Parent, "The new node has the root as parent");
                Verify.AreEqual(0, newNode.Depth, "The new node is a top-level node");
                Verify.IsNull(nodeA.Parent, "a's node is detached");
                Verify.IsNull(nodeB.Parent, "b's node is detached");
                Verify.AreEqual(1, data.Count, "The data holds one item");
                if (data.Count == 1)
                {
                    Verify.AreSame(c, data[0], "The new content was written back to the data");
                }
                Verify.AreEqual("c", DescribeItems(GetFlatList(treeView)), "The rows show c");
                VerifyFlatListMatchesTree(treeView, "After ReplaceAll");
                Verify.IsNotNull(treeView.ContainerFromItem(c), "c has a container");
            });
        }

        // Scenario: Node mode R(A, B) expanded, Q (rows R, A, B, Q) and content mode [a, b, c]; on the list control's
        //   ItemsSource (the flat list): GetMany with start 0/1/Size/Size+5, GetView, GetAt(Size), InsertAt(Size+1).
        // Expected: GetMany returns 4/2/0/0 rows (node mode: the nodes; content mode: 3/2/0/0 data items); GetView fails with
        //   E_NOTIMPL; GetAt and InsertAt past the end fail with E_BOUNDS and change nothing.
        // Failure means: ViewModel::GetMany/GetView/ItemAt/InsertAt no longer implement the IVector read and bounds contract.
        [TestMethod]
        public void VerifyThatTheFlatListNativeReadsReturnRowsAndCheckBounds()
        {
            RunCoverageStep(() =>
            {
                var r = MakeNode("R", true, MakeNode("A"), MakeNode("B"));
                var q = MakeNode("Q");
                var treeView = ShowTreeView(r, q);
                var expectedRows = new object[] { r, r.Children[0], r.Children[1], q };
                var recorder = new FlatListRecorder(treeView);
                try
                {
                    using (var flatList = new NativeVector(GetFlatList(treeView), typeof(IList<object>)))
                    {
                        VerifyGetMany(flatList, 0, 4, expectedRows, "Node mode, from 0");
                        VerifyGetMany(flatList, 1, 2, expectedRows.Skip(1).Take(2).ToArray(), "Node mode, from 1 with room for 2");
                        VerifyGetMany(flatList, 4, 1, new object[0], "Node mode, from Size");
                        VerifyGetMany(flatList, 9, 1, new object[0], "Node mode, past the end");

                        Verify.AreEqual(E_NOTIMPL, flatList.GetView(), "GetView is not implemented");
                        Verify.AreEqual(E_BOUNDS, flatList.GetAt(4), "GetAt(Size) fails with E_BOUNDS");

                        var rowPointers = flatList.GetMany(0, 1, out int hr);
                        Verify.AreEqual(0, hr, "GetMany of row 0");
                        Verify.AreEqual(E_BOUNDS, flatList.InsertAt(5, rowPointers[0]), "InsertAt(Size + 1) fails with E_BOUNDS");
                        Verify.AreEqual(0, recorder.Events.Count, "No row events: " + String.Join(",", recorder.Events));
                        Verify.AreEqual("R,A,B,Q", recorder.Rows, "Rows are unchanged");
                    }
                }
                finally
                {
                    recorder.Dispose();
                }

                var a = new TreeViewItemSource() { Content = "a" };
                var b = new TreeViewItemSource() { Content = "b" };
                var c = new TreeViewItemSource() { Content = "c" };
                var contentTreeView = new TreeView() { Width = 400, Height = 400, ItemsSource = new ObservableCollection<TreeViewItemSource>() { a, b, c } };
                Content = contentTreeView;
                Content.UpdateLayout();
                using (var flatList = new NativeVector(GetFlatList(contentTreeView), typeof(IList<object>)))
                {
                    VerifyGetMany(flatList, 0, 5, new object[] { a, b, c }, "Content mode, from 0 with room for 5");
                    VerifyGetMany(flatList, 1, 2, new object[] { b, c }, "Content mode, from 1 with room for 2");
                    VerifyGetMany(flatList, 3, 1, new object[0], "Content mode, from Size");
                    VerifyGetMany(flatList, 8, 1, new object[0], "Content mode, past the end");
                }
            });
        }

        // Scenario: Node mode R0, R1(R1.0) collapsed; detached nodes X(X0) and Y(Y0). Through the flat list: flatList[1] = X,
        //   expand X, expand R1, flatList.Add(Y), expand Y; then undo (collapse, RemoveAt, flatList[1] = R1).
        // Expected: SetAt raises ItemChanged at 1 and the row shows X; X is hooked (expanding it inserts X0 after it) and R1
        //   is unhooked (expanding it changes no row); Append raises ItemInserted at the end and hooks Y. After the undo the
        //   rows match the tree again.
        // Failure means: ViewModel::SetAt or ViewModel::Append no longer move the per-row node event hooks.
        [TestMethod]
        public void VerifyThatFlatListSetAtAndAppendMoveTheNodeEventHooks()
        {
            RunCoverageStep(() =>
            {
                var r0 = MakeNode("R0");
                var r1 = MakeNode("R1", false, MakeNode("R1.0"));
                var x = MakeNode("X", false, MakeNode("X0"));
                var y = MakeNode("Y", false, MakeNode("Y0"));
                var treeView = ShowTreeView(r0, r1);
                var flatList = GetFlatList(treeView);
                var recorder = new FlatListRecorder(treeView);
                int seen = 0;
                try
                {
                    flatList[1] = x;
                    Verify.AreEqual("=1", TakeEvents(recorder, ref seen), "SetAt raises ItemChanged at 1");
                    Verify.AreEqual("R0,X", recorder.Rows, "Row 1 is X");

                    x.IsExpanded = true;
                    Verify.AreEqual("+2", TakeEvents(recorder, ref seen), "X is hooked: expanding it inserts X0");
                    Verify.AreEqual("R0,X,X0", recorder.Rows, "X0 follows X");

                    r1.IsExpanded = true;
                    Verify.AreEqual(string.Empty, TakeEvents(recorder, ref seen), "R1 is unhooked: expanding it changes no row");
                    r1.IsExpanded = false;
                    Verify.AreEqual(string.Empty, TakeEvents(recorder, ref seen), "R1 is unhooked: collapsing it changes no row");

                    flatList.Add(y);
                    Verify.AreEqual("+3", TakeEvents(recorder, ref seen), "Append raises ItemInserted at the end");
                    y.IsExpanded = true;
                    Verify.AreEqual("+4", TakeEvents(recorder, ref seen), "Y is hooked: expanding it inserts Y0");
                    Verify.AreEqual("R0,X,X0,Y,Y0", recorder.Rows, "Rows after Append");

                    y.IsExpanded = false;
                    x.IsExpanded = false;
                    Verify.AreEqual("-4,-2", TakeEvents(recorder, ref seen), "Collapsing Y and X removes their children's rows");
                    flatList.RemoveAt(2);
                    flatList[1] = r1;
                    Verify.AreEqual("-2,=1", TakeEvents(recorder, ref seen), "Undo the Append and the SetAt");
                    VerifyFlatListMatchesTree(treeView, "After the undo");

                    r1.IsExpanded = true;
                    Verify.AreEqual("+2", TakeEvents(recorder, ref seen), "R1 is hooked again after flatList[1] = R1");
                    Verify.AreEqual("R0,R1,R1.0", recorder.Rows, "R1.0 follows R1");
                }
                finally
                {
                    recorder.Dispose();
                }
            });
        }

        // Scenario: Node mode R0(R0.0), R1(R1.0), R2(R2.0), all collapsed. (1) IVector.ReplaceAll on the flat list with the
        //   same rows in the same order; (2) expand and collapse R0; (3) IVector.RemoveAtEnd, then expand and collapse R2 (the
        //   removed last row's node); (4) flatList.Clear(); (5) expand R1 and R0; (6) IVector.RemoveAtEnd on the empty list.
        // Expected: (1) S_OK, a Reset followed by one insert per row, the same rows; (2) R0 is still hooked; (3) S_OK, R2's
        //   row is removed and R2 is unhooked (no row event, no error); (4) one remove per row from the end; (5) no row event
        //   and no error (the hooks of the removed rows' nodes were removed); (6) E_BOUNDS, still empty.
        // Failure means: ViewModel::ReplaceAll, Clear or RemoveAtEnd no longer raise the IVector row events or no longer
        //   remove the node event hooks of exactly the removed rows.
        [TestMethod]
        public void VerifyThatFlatListClearAndReplaceAllUpdateRowsAndHooks()
        {
            RunCoverageStep(() =>
            {
                var r0 = MakeNode("R0", false, MakeNode("R0.0"));
                var r1 = MakeNode("R1", false, MakeNode("R1.0"));
                var r2 = MakeNode("R2", false, MakeNode("R2.0"));
                var treeView = ShowTreeView(r0, r1, r2);
                var flatList = GetFlatList(treeView);
                var recorder = new FlatListRecorder(treeView);
                int seen = 0;
                try
                {
                    using (var nativeFlatList = new NativeVector(flatList, typeof(IList<object>)))
                    {
                        var rows = nativeFlatList.GetMany(0, 3, out int hr);
                        Verify.AreEqual(0, hr, "GetMany of the rows");
                        Verify.AreEqual(0, nativeFlatList.ReplaceAll(rows), "(1) ReplaceAll with the same rows returns S_OK");
                        Verify.AreEqual("reset,+0,+1,+2", TakeEvents(recorder, ref seen), "(1) Reset, then one insert per row");
                        Verify.AreEqual("R0,R1,R2", recorder.Rows, "(1) Same rows");
                        recorder.VerifyRowsMatchTree("(1) After ReplaceAll");

                        r0.IsExpanded = true;
                        r0.IsExpanded = false;
                        Verify.AreEqual("+1,-1", TakeEvents(recorder, ref seen), "(2) R0 is still hooked");

                        Verify.AreEqual(0, nativeFlatList.RemoveAtEnd(), "(3) RemoveAtEnd returns S_OK");
                        Verify.AreEqual("-2", TakeEvents(recorder, ref seen), "(3) RemoveAtEnd removes the last row");
                        Verify.AreEqual("R0,R1", recorder.Rows, "(3) R2's row is gone");
                        Verify.AreEqual(0, GetHResult(() => r2.IsExpanded = true), "(3) Expanding R2 raises no error");
                        Verify.AreEqual(0, GetHResult(() => r2.IsExpanded = false), "(3) Collapsing R2 raises no error");
                        Verify.AreEqual(string.Empty, TakeEvents(recorder, ref seen), "(3) R2 is unhooked: expanding and collapsing it changes no row");
                        Verify.AreEqual("R0,R1", recorder.Rows, "(3) Rows after toggling R2");

                        flatList.Clear();
                        Verify.AreEqual("-1,-0", TakeEvents(recorder, ref seen), "(4) Clear removes the rows from the end");
                        Verify.AreEqual(0, flatList.Count, "(4) No rows");

                        Verify.AreEqual(0, GetHResult(() => r1.IsExpanded = true), "(5) Expanding R1 raises no error");
                        Verify.AreEqual(0, GetHResult(() => r0.IsExpanded = true), "(5) Expanding R0 raises no error");
                        Verify.AreEqual(string.Empty, TakeEvents(recorder, ref seen), "(5) R1 and R0 are unhooked: expanding them adds no row");
                        Verify.AreEqual(0, flatList.Count, "(5) Still no rows");

                        Verify.AreEqual(E_BOUNDS, nativeFlatList.RemoveAtEnd(), "(6) RemoveAtEnd on the empty list fails with E_BOUNDS");
                        Verify.AreEqual(0, flatList.Count, "(6) Still no rows");
                        Verify.AreEqual(string.Empty, TakeEvents(recorder, ref seen), "(6) No row event");
                    }
                }
                finally
                {
                    recorder.Dispose();
                }
            });
        }

        // Replace the flat list with more, fewer and no rows, mixing new nodes with reordered old nodes.
        // Only the current rows should report child and expansion changes, including after a row is removed.
        [TestMethod]
        public void VerifyThatFlatListReplaceAllMovesTheNodeEventHooks()
        {
            RunCoverageStep(() =>
            {
                var r0 = MakeNode("R0", false, MakeNode("R0.0"));
                var r1 = MakeNode("R1", false, MakeNode("R1.0"));
                var r2 = MakeNode("R2", false, MakeNode("R2.0"));
                var x = MakeNode("X", false, MakeNode("X0"));
                var y = MakeNode("Y", false, MakeNode("Y0"));
                var incoming = MakeNode("Incoming", false, x, y);
                var treeView = ShowTreeView(r0, r1, r2);
                var flatList = GetFlatList(treeView);
                var recorder = new FlatListRecorder(treeView);
                int seen = 0;
                try
                {
                    using (var nativeFlatList = new NativeVector(flatList, typeof(IList<object>)))
                    using (var incomingNodes = new NativeVector(incoming.Children, typeof(IList<TreeViewNode>)))
                    {
                        var oldRows = nativeFlatList.GetMany(0, 3, out int hr);
                        Verify.AreEqual(0, hr, "GetMany of the old rows");
                        var newRows = incomingNodes.GetMany(0, 2, out hr);
                        Verify.AreEqual(0, hr, "GetMany of the incoming nodes");

                        Verify.AreEqual(0, nativeFlatList.ReplaceAll(oldRows[2], newRows[0], newRows[1], oldRows[0]), "Replace with more rows");
                        Verify.AreEqual("reset,+0,+1,+2,+3", TakeEvents(recorder, ref seen), "Reset, then one insert per replacement row");
                        Verify.AreEqual("R2,X,Y,R0", recorder.Rows, "New and reordered rows");

                        r1.IsExpanded = true;
                        r1.Children.Add(MakeNode("R1.1"));
                        r1.IsExpanded = false;
                        Verify.AreEqual(string.Empty, TakeEvents(recorder, ref seen), "The replaced node no longer reports expansion or child changes");
                        Verify.AreEqual("R2,X,Y,R0", recorder.Rows, "The old node changes no rows");

                        x.IsExpanded = true;
                        Verify.AreEqual("+2", TakeEvents(recorder, ref seen), "The new node reports expansion");
                        Verify.AreEqual("R2,X,X0,Y,R0", recorder.Rows, "The new node's child is visible");
                        x.Children.Add(MakeNode("X1"));
                        Verify.AreEqual("+3", TakeEvents(recorder, ref seen), "The new node reports child insertion");
                        Verify.AreEqual("R2,X,X0,X1,Y,R0", recorder.Rows, "The inserted child follows X0");
                        x.IsExpanded = false;
                        Verify.AreEqual("-2,-2", TakeEvents(recorder, ref seen), "Collapse removes both child rows");
                        Verify.AreEqual("R2,X,Y,R0", recorder.Rows, "Rows after collapse");

                        flatList.RemoveAt(2);
                        Verify.AreEqual("-2", TakeEvents(recorder, ref seen), "Remove the new row Y");
                        y.IsExpanded = true;
                        y.Children.Add(MakeNode("Y1"));
                        y.IsExpanded = false;
                        Verify.AreEqual(string.Empty, TakeEvents(recorder, ref seen), "The removed new row's handlers are unhooked");
                        Verify.AreEqual("R2,X,R0", recorder.Rows, "Removing Y preserves the other rows");

                        Verify.AreEqual(0, nativeFlatList.ReplaceAll(oldRows[0]), "Replace with fewer rows");
                        Verify.AreEqual("reset,+0", TakeEvents(recorder, ref seen), "Reset and insert the retained row");
                        r2.IsExpanded = true;
                        x.IsExpanded = true;
                        Verify.AreEqual(string.Empty, TakeEvents(recorder, ref seen), "Both old and new nodes removed by the second replacement are unhooked");
                        Verify.AreEqual("R0", recorder.Rows, "Only the retained row remains");
                        r0.IsExpanded = true;
                        r0.IsExpanded = false;
                        Verify.AreEqual("+1,-1", TakeEvents(recorder, ref seen), "The retained node is hooked exactly once");

                        Verify.AreEqual(0, nativeFlatList.ReplaceAll(), "Replace with no rows");
                        Verify.AreEqual("reset", TakeEvents(recorder, ref seen), "An empty replacement only raises Reset");
                        r0.IsExpanded = true;
                        r0.Children.Add(MakeNode("R0.1"));
                        Verify.AreEqual(string.Empty, TakeEvents(recorder, ref seen), "An empty replacement unhooks the last row");
                        Verify.AreEqual(0, flatList.Count, "No rows remain");

                        Verify.AreEqual(0, nativeFlatList.ReplaceAll(newRows[1]), "Replace the empty list with a previously removed node");
                        Verify.AreEqual("reset,+0", TakeEvents(recorder, ref seen), "Reset and insert into the empty list");
                        y.IsExpanded = true;
                        Verify.AreEqual("+1,+2", TakeEvents(recorder, ref seen), "The reinserted node reports expansion exactly once");
                        Verify.AreEqual("Y,Y0,Y1", recorder.Rows, "Both children of the reinserted node are visible");
                        flatList.Clear();
                        Verify.AreEqual("-2,-1,-0", TakeEvents(recorder, ref seen), "Clear removes the replacement rows and their hooks");
                        y.IsExpanded = false;
                        Verify.AreEqual(string.Empty, TakeEvents(recorder, ref seen), "The cleared node is unhooked");
                    }
                }
                finally
                {
                    recorder.Dispose();
                }
            });
        }

        [TestMethod]
        public void VerifyThatFlatListReplaceAllUpdatesHooksBeforeNotifying()
        {
            RunCoverageStep(() =>
            {
                var root = MakeNode("R", false, MakeNode("A"));
                var treeView = ShowTreeView(root);
                var flatList = GetFlatList(treeView);
                var recorder = new FlatListRecorder(treeView);
                void OnVectorChanged(IObservableVector<object> sender, IVectorChangedEventArgs args)
                {
                    if (args.CollectionChange == CollectionChange.Reset)
                    {
                        root.IsExpanded = true;
                        root.Children.Add(MakeNode("B"));
                        root.IsExpanded = false;
                        Verify.AreEqual(0, flatList.Count, "The old row is unhooked before Reset");
                    }
                    else if (args.CollectionChange == CollectionChange.ItemInserted && args.Index == 0)
                    {
                        root.IsExpanded = true;
                    }
                }

                flatList.VectorChanged += OnVectorChanged;
                try
                {
                    using (var nativeFlatList = new NativeVector(flatList, typeof(IList<object>)))
                    {
                        var rows = nativeFlatList.GetMany(0, 1, out int hr);
                        Verify.AreEqual(0, hr, "GetMany of the original row");
                        Verify.AreEqual(0, nativeFlatList.ReplaceAll(rows), "ReplaceAll succeeds when callbacks change the nodes");
                    }
                    Verify.AreEqual("reset,+0,+1,+2", String.Join(",", recorder.Events), "The inserted row is hooked before its notification");
                    Verify.AreEqual("R,A,B", recorder.Rows, "Expansion during ItemInserted adds the child rows");
                    recorder.VerifyRowsMatchTree("After expansion during ReplaceAll");
                }
                finally
                {
                    flatList.VectorChanged -= OnVectorChanged;
                    recorder.Dispose();
                }
            });
        }

        // Scenario: Node mode P(C) and R(Y(Y0)), all expanded. P's HasChildren callback (raised when its last child is removed,
        //   while that child's row still exists) moves C to R and adds D after it; then remove D.
        // Expected: rows P, R, Y, Y0, C, D, matching the tree (D comes after Y's descendant Y0 and C); removing D removes
        //   only its row.
        // Failure means: ViewModel::GetInsertedChildIndexInFlatTree no longer counts the visible descendants of an expanded
        //   earlier sibling when the previous sibling's row is not under the parent.
        [TestMethod]
        public void VerifyThatAnInsertAfterAMovedNodeCountsAnExpandedSiblingsRows()
        {
            RunCoverageStep(() =>
            {
                var c = MakeNode("C");
                var d = MakeNode("D");
                var p = MakeNode("P", true, c);
                var r = MakeNode("R", true, MakeNode("Y", true, MakeNode("Y0")));
                var treeView = ShowTreeView(p, r);
                bool moved = false;
                long token = p.RegisterPropertyChangedCallback(TreeViewNode.HasChildrenProperty, (sender, property) =>
                {
                    if (!moved && !p.HasChildren)
                    {
                        moved = true;
                        r.Children.Add(c);
                        r.Children.Add(d);
                    }
                });
                var recorder = new FlatListRecorder(treeView);
                try
                {
                    Verify.AreEqual("P,C,R,Y,Y0", recorder.Rows, "Precondition rows");
                    recorder.VerifyEdit("Move C from P to R, and add D after it", () => p.Children.Remove(c), "+5,+6,-1", "P,R,Y,Y0,C,D");
                    Verify.IsTrue(moved, "The HasChildren callback ran");
                    Verify.AreSame(r, d.Parent, "D is a child of R");
                    Verify.AreEqual(2, r.Children.IndexOf(d), "D is R's third child");
                    recorder.VerifyEdit("Remove D", () => r.Children.Remove(d), "-5", "P,R,Y,Y0,C");
                }
                finally
                {
                    recorder.Dispose();
                    p.UnregisterPropertyChangedCallback(TreeViewNode.HasChildrenProperty, token);
                }
            });
        }

        // Scenario: Node mode, Single, Height 200: H(h0, h1) collapsed, then 300 leaves. SelectedNodes.Add(h0) and Add(h1)
        //   (no containers, so both stay selected); then the list control selects a leaf far below the viewport
        //   (TreeViewList.SelectedIndex), which has no container.
        // Expected: the TreeView ends with only that leaf selected (SelectedNodes, SelectedItems, SelectedNode,
        //   SelectedItem); h0 and h1 are unselected (their containers aren't selected when H is expanded); one
        //   SelectionChanged reports the leaf as added.
        // Failure means: TreeView::OnListControlSelectionChanged no longer clears a multi-node selection in Single mode.
        [TestMethod]
        public void VerifyThatListSelectionClearsSeveralSelectedNodesInSingleMode()
        {
            RunCoverageStep(() =>
            {
                var h0 = MakeNode("h0");
                var h1 = MakeNode("h1");
                var h = MakeNode("H", false, h0, h1);
                var leaves = Enumerable.Range(0, 300).Select(i => MakeNode("L" + i.ToString(CultureInfo.InvariantCulture))).ToArray();
                var treeView = new TreeView() { Width = 400, Height = 200, SelectionMode = TreeViewSelectionMode.Single };
                treeView.RootNodes.Add(h);
                foreach (var leaf in leaves)
                {
                    treeView.RootNodes.Add(leaf);
                }
                Content = treeView;
                Content.UpdateLayout();
                var target = leaves[289];
                var listControl = GetListControl(treeView);
                Verify.IsNull(treeView.ContainerFromNode(target), "Precondition: the target row has no container");

                treeView.SelectedNodes.Add(h0);
                treeView.SelectedNodes.Add(h1);
                VerifySelectionVectors(treeView, new object[] { h0, h1 }, new[] { h0, h1 }, "Precondition: two hidden nodes are selected");

                var events = new List<TreeViewSelectionChangedEventArgs>();
                TypedEventHandler<TreeView, TreeViewSelectionChangedEventArgs> handler = (sender, args) => events.Add(args);
                treeView.SelectionChanged += handler;
                try
                {
                    listControl.SelectedIndex = 290;
                }
                finally
                {
                    treeView.SelectionChanged -= handler;
                }

                VerifySelectionVectors(treeView, new object[] { target }, new[] { target }, "After selecting row 290 in the list control");
                Verify.AreEqual(target, treeView.SelectedNode, "SelectedNode");
                Verify.AreEqual(target, treeView.SelectedItem, "SelectedItem");
                Verify.AreEqual(1, events.Count, "One SelectionChanged");
                if (events.Count == 1)
                {
                    Verify.AreEqual(1, events[0].AddedItems.Count, "One added item");
                    Verify.IsTrue(events[0].AddedItems.Contains(target), "The leaf is added");
                }

                treeView.Expand(h);
                Content.UpdateLayout();
                foreach (var hidden in new[] { h0, h1 })
                {
                    var container = treeView.ContainerFromNode(hidden) as TreeViewItem;
                    Verify.IsNotNull(container, DescribeItem(hidden) + " has a container after expanding H");
                    if (container != null)
                    {
                        Verify.IsFalse(container.IsSelected, DescribeItem(hidden) + " is not selected");
                    }
                }
            });
        }

        // Scenario: Node mode A(A0, A1), B. Two ItemInvoked handlers; the Invoke pattern of B's item peer.
        // Expected: the first handler sees Handled false and sets it; the second handler gets the same args, sees Handled
        //   true and InvokedItem B; each runs once, in subscription order; Handled reads true after the event; the selection
        //   doesn't change.
        // Failure means: TreeViewItemInvokedEventArgs::Handled no longer stores or returns the value.
        [TestMethod]
        public void VerifyThatItemInvokedHandledIsSharedByHandlers()
        {
            RunCoverageStep(() =>
            {
                var treeView = CreateLaidOutTreeView(out var nodeA, out var nodeA0, out var nodeA1, out var nodeB);
                treeView.SelectionMode = TreeViewSelectionMode.Multiple;
                Content.UpdateLayout();
                var calls = new List<string>();
                TreeViewItemInvokedEventArgs firstArgs = null, secondArgs = null;
                TypedEventHandler<TreeView, TreeViewItemInvokedEventArgs> first = (sender, args) =>
                {
                    calls.Add("first:" + args.Handled.ToString(CultureInfo.InvariantCulture));
                    firstArgs = args;
                    args.Handled = true;
                };
                TypedEventHandler<TreeView, TreeViewItemInvokedEventArgs> second = (sender, args) =>
                {
                    calls.Add("second:" + args.Handled.ToString(CultureInfo.InvariantCulture));
                    secondArgs = args;
                };
                treeView.ItemInvoked += first;
                treeView.ItemInvoked += second;
                try
                {
                    var invokeProvider = GetItemPeer(treeView, nodeB).GetPattern(PatternInterface.Invoke) as IInvokeProvider;
                    Verify.IsNotNull(invokeProvider, "B's peer has the Invoke pattern");
                    if (invokeProvider == null)
                    {
                        return;
                    }
                    invokeProvider.Invoke();
                }
                finally
                {
                    treeView.ItemInvoked -= first;
                    treeView.ItemInvoked -= second;
                }

                Verify.AreEqual("first:False,second:True", String.Join(",", calls), "Handlers in order, with the Handled value each sees");
                Verify.IsNotNull(firstArgs, "The first handler got args");
                Verify.AreSame(firstArgs, secondArgs, "Both handlers get the same args");
                if (secondArgs != null)
                {
                    Verify.AreEqual(nodeB, secondArgs.InvokedItem, "InvokedItem is B");
                    Verify.IsTrue(secondArgs.Handled, "Handled reads true after the event");
                }
                Verify.AreEqual(0, treeView.SelectedNodes.Count, "Invoke doesn't select in Multiple mode");
            });
        }

        // Scenario: Content mode, ItemsSource [ForeignPeerTreeViewItem "A" (its own container, with a ListViewItemAutomationPeer),
        //   TreeViewItemSource "B"]; TreeViewItemDataAutomationPeer for each item on the list peer.
        // Expected: for A, ExpandCollapseState, Expand and Collapse fail with UIA_E_ELEMENTNOTENABLED and A's node stays
        //   collapsed; for B the data peer still reports LeafNode.
        // Failure means: TreeViewItemDataAutomationPeer::GetTreeViewItemAutomationPeer no longer rejects a container whose peer
        //   is not a TreeViewItemAutomationPeer (it would forward to the wrong peer or crash).
        [TestMethod]
        public void VerifyThatADataPeerThrowsForAContainerWithAnotherPeerType()
        {
            RunCoverageStep(() =>
            {
                var foreignItem = new ForeignPeerTreeViewItem() { Content = "A" };
                var b = new TreeViewItemSource() { Content = "B" };
                var treeView = new TreeView() { Width = 400, Height = 400, ItemsSource = new List<object>() { foreignItem, b } };
                Content = treeView;
                Content.UpdateLayout();
                Verify.AreSame(foreignItem, treeView.ContainerFromItem(foreignItem), "Precondition: A is its own container");
                var foreignPeer = FrameworkElementAutomationPeer.CreatePeerForElement(foreignItem);
                Verify.IsTrue(foreignPeer is ListViewItemAutomationPeer && !(foreignPeer is TreeViewItemAutomationPeer),
                    "Precondition: A's peer is a ListViewItemAutomationPeer, not a TreeViewItemAutomationPeer");
                var listPeer = FrameworkElementAutomationPeer.CreatePeerForElement(GetListControl(treeView)) as TreeViewListAutomationPeer;
                Verify.IsNotNull(listPeer, "The list control has a TreeViewListAutomationPeer");
                if (listPeer == null)
                {
                    return;
                }
                var nodeA = treeView.RootNodes[0];

                var dataPeerA = new TreeViewItemDataAutomationPeer(foreignItem, listPeer);
                Verify.AreEqual(UIA_E_ELEMENTNOTENABLED_HR, GetHResult(() => { var state = dataPeerA.ExpandCollapseState; }), "ExpandCollapseState for A");
                Verify.AreEqual(UIA_E_ELEMENTNOTENABLED_HR, GetHResult(() => dataPeerA.Expand()), "Expand for A");
                Verify.IsFalse(nodeA.IsExpanded, "A's node stays collapsed");
                Verify.AreEqual(UIA_E_ELEMENTNOTENABLED_HR, GetHResult(() => dataPeerA.Collapse()), "Collapse for A");

                var dataPeerB = new TreeViewItemDataAutomationPeer(b, listPeer);
                Verify.AreEqual(ExpandCollapseState.LeafNode, dataPeerB.ExpandCollapseState, "B's data peer forwards to B's item peer");
            });
        }

        // Scenario: Content mode with a TwoWay IsExpanded binding in the TreeViewItem template; data P(C(G)), P and C
        //   expanded (rows P, C, G). (1) Collapse P, set C.IsExpanded = false in the data, expand P, let the dispatcher run.
        //   (2) Collapse P, expand C's node while its row is hidden (TreeView.Expand; the data stays false), expand P, let the
        //   dispatcher run: C's row is prepared with a collapsed (bound) container and an expanded node.
        // Expected: each time C's node takes the bound value (collapsed), the data stays false (and is never set to true in
        //   (2)), C's container is collapsed and the rows are P, C (no G), matching the tree.
        // Failure means: when a row is prepared with a container IsExpanded different from its node, TreeViewList no longer
        //   copies a bound container value to the node (the node's stale value would win and overwrite the data).
        [TestMethod]
        public void VerifyThatABoundIsExpandedWinsWhenARowIsRealizedAgain()
        {
            TreeView treeView = null;
            TreeViewItemSource p = null, c = null;
            RunCoverageStep(() =>
            {
                c = new TreeViewItemSource() { Content = "C", IsExpanded = true };
                c.Children.Add(new TreeViewItemSource() { Content = "G" });
                p = new TreeViewItemSource() { Content = "P", IsExpanded = true };
                p.Children.Add(c);
                treeView = LoadContentModeTreeView(400, " IsExpanded='{Binding IsExpanded, Mode=TwoWay}'");
                treeView.ItemsSource = new ObservableCollection<TreeViewItemSource>() { p };
                Content = treeView;
                Content.UpdateLayout();
            });
            for (int round = 0; round < 4; round++)
            {
                IdleSynchronizer.Wait();
                RunCoverageStep(() => Content.UpdateLayout());
            }

            TreeViewNode nodeC = null;
            RunCoverageStep(() =>
            {
                Verify.AreEqual("P,C,G", DescribeItems(GetFlatList(treeView)), "Precondition: the bound values expanded P and C");
                var nodeP = treeView.RootNodes[0];
                nodeC = nodeP.Children[0];
                Verify.IsTrue(nodeC.IsExpanded, "Precondition: C's node is expanded");

                treeView.Collapse(nodeP);
                Content.UpdateLayout();
                Verify.AreEqual("P", DescribeItems(GetFlatList(treeView)), "Precondition: collapsing P removes C's rows");
                Verify.IsTrue(nodeC.IsExpanded, "Precondition: C's node keeps its IsExpanded");
                c.IsExpanded = false;
                treeView.Expand(nodeP);
                Content.UpdateLayout();
            });
            for (int round = 0; round < 3; round++)
            {
                IdleSynchronizer.Wait();
                RunCoverageStep(() => Content.UpdateLayout());
            }

            RunCoverageStep(() =>
            {
                Verify.IsFalse(nodeC.IsExpanded, "C's node takes the bound value");
                Verify.IsFalse(c.IsExpanded, "The data stays collapsed");
                var containerC = treeView.ContainerFromNode(nodeC) as TreeViewItem;
                Verify.IsNotNull(containerC, "C has a container");
                if (containerC != null)
                {
                    Verify.IsFalse(containerC.IsExpanded, "C's container is collapsed");
                }
                Verify.AreEqual("P,C", DescribeItems(GetFlatList(treeView)), "G's row is gone");
                VerifyFlatListMatchesTree(treeView, "After realizing C again");
            });

            // (2) The node changes while its row is hidden; the bound container value still wins when the row comes back.
            var dataValues = new List<bool>();
            global::System.ComponentModel.PropertyChangedEventHandler recordData = (sender, args) =>
            {
                if (args.PropertyName == "IsExpanded")
                {
                    dataValues.Add(c.IsExpanded);
                }
            };
            RunCoverageStep(() =>
            {
                var nodeP = treeView.RootNodes[0];
                treeView.Collapse(nodeP);
                Content.UpdateLayout();
                Verify.AreEqual("P", DescribeItems(GetFlatList(treeView)), "(2) Precondition: collapsing P removes C's row");
                treeView.Expand(nodeC);
                Verify.IsTrue(nodeC.IsExpanded, "(2) Precondition: C's node is expanded while its row is hidden");
                Verify.IsFalse(c.IsExpanded, "(2) Precondition: the data stays collapsed");
                Verify.AreEqual("P", DescribeItems(GetFlatList(treeView)), "(2) Precondition: no row is added for the hidden C");
                c.PropertyChanged += recordData;
                treeView.Expand(nodeP);
                Content.UpdateLayout();
            });
            for (int round = 0; round < 3; round++)
            {
                IdleSynchronizer.Wait();
                RunCoverageStep(() => Content.UpdateLayout());
            }

            RunCoverageStep(() =>
            {
                c.PropertyChanged -= recordData;
                Verify.IsFalse(nodeC.IsExpanded, "(2) C's node takes the bound value again");
                Verify.IsFalse(c.IsExpanded, "(2) The data stays collapsed");
                Verify.IsFalse(dataValues.Contains(true), "(2) The data is never set to expanded: " + String.Join(",", dataValues));
                var containerC = treeView.ContainerFromNode(nodeC) as TreeViewItem;
                Verify.IsNotNull(containerC, "(2) C has a container");
                if (containerC != null)
                {
                    Verify.IsFalse(containerC.IsExpanded, "(2) C's container is collapsed");
                }
                Verify.AreEqual("P,C", DescribeItems(GetFlatList(treeView)), "(2) G's row is gone");
                VerifyFlatListMatchesTree(treeView, "(2) After realizing C again");
            });
        }

        // Scenario: Node mode, Single, Height 200, 100 leaves, focus outside the TreeView. The list control selects L3 (so the
        //   TreeView selects it), the view scrolls to the end (L3's container is reused), SelectedNodes.Remove(L3) (no
        //   container, so the list control still lists L3 as selected), then the view scrolls back.
        // Expected: L3 is not selected again by the TreeView: SelectedNodes and SelectedItems stay empty, SelectedNode is null
        //   and L3's container is not selected.
        // Failure means: preparing a container for a row that the list control still lists as selected changes the TreeView
        //   selection (TreeViewList::PrepareContainerForItemOverride no longer restores the node's selection state).
        [TestMethod]
        public void VerifyThatARealizedRowDoesNotReselectAStaleListSelection()
        {
            TreeView treeView = null;
            TreeViewList listControl = null;
            ScrollViewer scrollViewer = null;
            TreeViewNode[] leaves = null;
            RunCoverageStep(() =>
            {
                leaves = Enumerable.Range(0, 100).Select(i => MakeNode("L" + i.ToString(CultureInfo.InvariantCulture))).ToArray();
                treeView = new TreeView() { Width = 400, Height = 200, SelectionMode = TreeViewSelectionMode.Single };
                foreach (var leaf in leaves)
                {
                    treeView.RootNodes.Add(leaf);
                }
                var focusTarget = new Button() { Content = "Focus" };
                Content = new StackPanel() { Children = { focusTarget, treeView } };
                Content.UpdateLayout();
                Verify.IsTrue(focusTarget.Focus(FocusState.Programmatic), "The button outside the TreeView takes focus");
                listControl = GetListControl(treeView);
                scrollViewer = listControl.FindVisualChildByType<ScrollViewer>();
                Verify.IsNotNull(scrollViewer, "The list control has a ScrollViewer");
                listControl.SelectedIndex = 3;
                Content.UpdateLayout();
                VerifySelectionVectors(treeView, new object[] { leaves[3] }, new[] { leaves[3] }, "Precondition: selecting L3 in the list control selects its node");
            });
            IdleSynchronizer.Wait();

            ScrollListTo(scrollViewer, end: true);
            RunCoverageStep(() =>
            {
                Verify.IsNull(treeView.ContainerFromNode(leaves[3]), "Precondition: L3 has no container at the end");
                treeView.SelectedNodes.Remove(leaves[3]);
                Verify.AreEqual(0, treeView.SelectedNodes.Count, "Precondition: L3 is unselected");
                Verify.AreEqual(3, listControl.SelectedIndex, "Precondition: the list control still lists L3 as selected");
            });

            ScrollListTo(scrollViewer, end: false);
            RunCoverageStep(() =>
            {
                var container = treeView.ContainerFromNode(leaves[3]) as TreeViewItem;
                Verify.IsNotNull(container, "L3 is shown again");
                VerifySelectionVectors(treeView, new object[0], new TreeViewNode[0], "L3 is not selected again");
                Verify.IsNull(treeView.SelectedNode, "SelectedNode");
                if (container != null)
                {
                    Verify.IsFalse(container.IsSelected, "L3's container is not selected");
                }
            });
        }

        // Scenario: Content mode (TreeViewItem template), Multiple: a (visible) and p(p0) collapsed. The TreeView and its list
        //   control are collected while the test keeps the flat list and SelectedItems. Then SelectedItems.Add(a) and
        //   SelectedItems.Add(p0).
        // Expected: no crash; a is found through the remaining rows (its node is selected); p0 has no row, and without the
        //   TreeView there is no tree search, so it is added without a node.
        // Failure means: ViewModel::GetAssociatedNode no longer handles a TreeView that is gone.
        [TestMethod]
        public void VerifyThatSelectedItemsUseTheRowsAfterTheTreeViewIsCollected()
        {
            TreeViewItemSource a = null, p = null, p0 = null;
            IObservableVector<object> flatList = null;
            IList<TreeViewNode> selectedNodes = null;
            IList<object> selectedItems = null;
            WeakReference treeViewReference = null, listControlReference = null;
            TreeViewNode nodeA = null, nodeP0 = null;
            var unloaded = new AutoResetEvent(false);
            RunCoverageStep(() =>
            {
                a = new TreeViewItemSource() { Content = "a" };
                p0 = new TreeViewItemSource() { Content = "p0" };
                p = new TreeViewItemSource() { Content = "p" };
                p.Children.Add(p0);
                ShowContentModeTreeView(new ObservableCollection<TreeViewItemSource>() { a, p }, unloaded, out treeViewReference, out listControlReference);
            });
            IdleSynchronizer.Wait();
            RunCoverageStep(() =>
            {
                GetCollectedTreeViewParts(out flatList, out selectedNodes, out selectedItems, out nodeA, out nodeP0);
                Content = null;
            });
            Verify.IsTrue(unloaded.WaitOne(TimeSpan.FromSeconds(10)), "The TreeView is unloaded");

            for (int attempt = 0; attempt < 10 && (treeViewReference.IsAlive || listControlReference.IsAlive); attempt++)
            {
                IdleSynchronizer.Wait();
                GC.Collect();
                GC.WaitForPendingFinalizers();
                GC.Collect();
            }
            Verify.IsFalse(treeViewReference.IsAlive, "The TreeView is collected");
            Verify.IsFalse(listControlReference.IsAlive, "The list control is collected");
            IdleSynchronizer.Wait();

            RunCoverageStep(() =>
            {
                Verify.AreEqual("a,p", DescribeItems(flatList), "The rows are a and p");
                selectedItems.Add(a);
                Verify.AreEqual(1, selectedNodes.Count, "a's node is selected");
                if (selectedNodes.Count == 1)
                {
                    Verify.AreSame(nodeA, selectedNodes[0], "The selected node is a's node");
                }

                selectedItems.Add(p0);
                Verify.AreEqual(2, selectedItems.Count, "SelectedItems holds a and p0");
                Verify.AreSame(p0, selectedItems[1], "p0 is in SelectedItems");
                Verify.AreEqual(1, selectedNodes.Count, "p0 gets no node without the TreeView");
                Verify.IsFalse(selectedNodes.Contains(nodeP0), "p0's node is not selected");

                selectedItems.Clear();
                Verify.AreEqual(0, selectedNodes.Count, "Clear unselects a's node");
            });
            GC.KeepAlive(flatList);
        }

        // Scenario: Content mode (TreeViewItem template that binds ItemsSource to Children), Multiple. Data [P(c0, c1, c2), Q]
        //   with P expanded. Replace Q with Q2 in the data; select P, which selects its children; replace c1 with c1b in P's
        //   children; then remove c2 from P's children.
        // Expected: each data change is mirrored in the nodes and rows: a replaced entry gets a new node in the same place and
        //   its old node is detached. Under the selected P the new child c1b is selected like its siblings, the detached
        //   nodes of c1 and c2 leave SelectedNodes and their items leave SelectedItems, and P stays selected.
        // Failure means: TreeViewNode no longer handles a Replace of its items source, or ViewModel::SelectedNodeChildrenChanged
        //   no longer keeps the selection in sync when the children of a selected node are replaced or removed.
        [TestMethod]
        public void VerifyThatReplacedAndRemovedChildrenOfASelectedNodeKeepTheSelectionInSync()
        {
            RunCoverageStep(() =>
            {
                var c0 = new TreeViewItemSource() { Content = "c0" };
                var c1 = new TreeViewItemSource() { Content = "c1" };
                var c2 = new TreeViewItemSource() { Content = "c2" };
                var c1b = new TreeViewItemSource() { Content = "c1b" };
                var p = new TreeViewItemSource() { Content = "P" };
                p.Children.Add(c0);
                p.Children.Add(c1);
                p.Children.Add(c2);
                var q = new TreeViewItemSource() { Content = "Q" };
                var q2 = new TreeViewItemSource() { Content = "Q2" };
                var data = new ObservableCollection<TreeViewItemSource>() { p, q };
                var treeView = LoadContentModeTreeView(400, string.Empty);
                treeView.SelectionMode = TreeViewSelectionMode.Multiple;
                treeView.ItemsSource = data;
                Content = treeView;
                Content.UpdateLayout();
                var nodeP = treeView.RootNodes[0];
                var nodeQ = treeView.RootNodes[1];
                nodeP.IsExpanded = true;
                Content.UpdateLayout();
                Verify.AreEqual("P,c0,c1,c2,Q", DescribeItems(GetFlatList(treeView)), "Precondition: P is expanded");
                Verify.AreEqual("c0,c1,c2", DescribeItems(nodeP.Children), "Precondition: P's children have nodes");
                if (nodeP.Children.Count != 3)
                {
                    return;
                }
                var nodeC1 = nodeP.Children[1];
                var nodeC2 = nodeP.Children[2];

                data[1] = q2;
                Content.UpdateLayout();
                Verify.AreEqual("P,Q2", DescribeItems(treeView.RootNodes), "Replacing Q with Q2 in the data replaces the root node's content");
                Verify.AreSame(nodeP, treeView.RootNodes[0], "P keeps its node");
                Verify.IsNull(nodeQ.Parent, "Q's node is detached");
                Verify.IsFalse(treeView.RootNodes.Contains(nodeQ), "Q's node is no longer a root node");
                Verify.AreEqual("P,c0,c1,c2,Q2", DescribeItems(GetFlatList(treeView)), "The rows show Q2 in place of Q");

                treeView.SelectedNodes.Add(nodeP);
                Content.UpdateLayout();
                Verify.AreEqual("P,c0,c1,c2", DescribeSorted(treeView.SelectedNodes), "Selecting P selects its children");
                Verify.AreEqual("P,c0,c1,c2", DescribeSorted(treeView.SelectedItems), "SelectedItems holds P and its children");

                p.Children[1] = c1b;
                Content.UpdateLayout();
                Verify.AreEqual("c0,c1b,c2", DescribeItems(nodeP.Children), "Replacing c1 with c1b replaces P's second child");
                Verify.IsNull(nodeC1.Parent, "c1's node is detached");
                Verify.IsFalse(nodeP.Children.Contains(nodeC1), "c1's node is no longer a child of P");
                Verify.AreEqual("P,c0,c1b,c2", DescribeSorted(treeView.SelectedNodes), "c1b's node is selected and c1's node is not");
                Verify.IsFalse(treeView.SelectedNodes.Contains(nodeC1), "c1's detached node left SelectedNodes");
                Verify.AreEqual("P,c0,c1b,c2", DescribeSorted(treeView.SelectedItems), "SelectedItems holds c1b and not c1");
                Verify.AreEqual("P,c0,c1b,c2,Q2", DescribeItems(GetFlatList(treeView)), "The rows show c1b in place of c1");
                if (nodeP.Children.Count == 3)
                {
                    VerifyCheckBoxes(treeView, "After replacing c1", nodeP, true, nodeP.Children[0], true, nodeP.Children[1], true, nodeC2, true);
                }

                p.Children.Remove(c2);
                Content.UpdateLayout();
                Verify.AreEqual("c0,c1b", DescribeItems(nodeP.Children), "Removing c2 removes P's last child");
                Verify.IsNull(nodeC2.Parent, "c2's node is detached");
                Verify.AreEqual("P,c0,c1b", DescribeSorted(treeView.SelectedNodes), "c2's detached node left SelectedNodes and P is still selected");
                Verify.AreEqual("P,c0,c1b", DescribeSorted(treeView.SelectedItems), "c2 left SelectedItems");
                Verify.AreEqual("P,c0,c1b,Q2", DescribeItems(GetFlatList(treeView)), "c2's row is gone");
                VerifyCheckBoxes(treeView, "After removing c2", nodeP, true);
            });
        }

        // ---------------------------------------------------------------------------------------------------------------
        // Helpers for the VerifyThat tests.

        // The names of the items (see DescribeItem) in ordinal order, for selections whose order the test doesn't check.
        private static string DescribeSorted(IEnumerable<object> items)
        {
            return String.Join(",", items.Select(DescribeItem).OrderBy(name => name, StringComparer.Ordinal));
        }

        // Runs a step on the UI thread. An exception thrown by the step is reported as a test failure on the test thread
        // instead of escaping on the UI thread and taking down the test host.
        private static void RunCoverageStep(Action action)
        {
            Exception error = null;
            RunOnUIThread.Execute(() =>
            {
                try
                {
                    action();
                }
                catch (Exception e)
                {
                    error = e;
                }
            });
            if (error != null)
            {
                Verify.Fail("Unexpected exception on the UI thread: " + error);
            }
        }

        private static int GetHResult(Action action)
        {
            try
            {
                action();
            }
            catch (Exception e)
            {
                return e.HResult;
            }
            return 0;
        }

        private static TreeViewList GetListControl(TreeView treeView)
        {
            var listControl = VisualTreeUtils.FindVisualChildByName(treeView, "ListControl") as TreeViewList;
            if (listControl == null)
            {
                throw new InvalidOperationException("The TreeView has no ListControl");
            }
            return listControl;
        }

        // The flat list: the rows of the TreeView, which are the list control's ItemsSource.
        private static IObservableVector<object> GetFlatList(TreeView treeView)
        {
            return (IObservableVector<object>)GetListControl(treeView).ItemsSource;
        }

        private static TreeView LoadContentModeTreeView(int height, string extraAttributes)
        {
            return (TreeView)XamlReader.Load(String.Format(CultureInfo.InvariantCulture, ContentModeItemTemplateXaml, height, extraAttributes));
        }

        // The row events that the recorder got since the last call, as "+i", "-i", "=i" or "reset".
        private static string TakeEvents(FlatListRecorder recorder, ref int seen)
        {
            string events = String.Join(",", recorder.Events.Skip(seen));
            seen = recorder.Events.Count;
            return events;
        }

        private static void VerifyFlatListMatchesTree(TreeView treeView, string when)
        {
            Verify.AreEqual(DescribeItems(GetVisibleNodesInPreOrder(treeView.RootNodes)), DescribeItems(GetFlatList(treeView)), when + ": the rows match the visible nodes");
        }

        private static void VerifySelectionVectors(TreeView treeView, object[] expectedItems, TreeViewNode[] expectedNodes, string when)
        {
            Verify.AreEqual(DescribeSequence(expectedItems), DescribeSequence(treeView.SelectedItems), when + ": SelectedItems");
            Verify.AreEqual(expectedItems.Length, treeView.SelectedItems.Count, when + ": SelectedItems count");
            for (int i = 0; i < Math.Min(expectedItems.Length, treeView.SelectedItems.Count); i++)
            {
                Verify.IsTrue(ReferenceEquals(expectedItems[i], treeView.SelectedItems[i]),
                    when + ": SelectedItems[" + i.ToString(CultureInfo.InvariantCulture) + "] is the expected object");
            }
            Verify.AreEqual(DescribeSequence(expectedNodes), DescribeSequence(treeView.SelectedNodes), when + ": SelectedNodes");
            Verify.AreEqual(expectedNodes.Length, treeView.SelectedNodes.Count, when + ": SelectedNodes count");
            for (int i = 0; i < Math.Min(expectedNodes.Length, treeView.SelectedNodes.Count); i++)
            {
                Verify.IsTrue(ReferenceEquals(expectedNodes[i], treeView.SelectedNodes[i]),
                    when + ": SelectedNodes[" + i.ToString(CultureInfo.InvariantCulture) + "] is the expected node");
            }
        }

        // Names of the items: a node's or data item's Content, "null" for null and "object" for any other object.
        private static string DescribeSequence(IEnumerable<object> items)
        {
            return String.Join(",", items.Select(item => item == null ? "null" : (item is TreeViewNode || item is TreeViewItemSource || item is string) ? DescribeItem(item) : "object"));
        }

        // Checks the multi-select check box of each realized node: pairs of (node, expected IsChecked).
        private static void VerifyCheckBoxes(TreeView treeView, string when, params object[] nodeAndChecked)
        {
            for (int i = 0; i < nodeAndChecked.Length; i += 2)
            {
                var node = (TreeViewNode)nodeAndChecked[i];
                bool expected = (bool)nodeAndChecked[i + 1];
                var container = treeView.ContainerFromNode(node) as TreeViewItem;
                Verify.IsNotNull(container, when + ": " + DescribeItem(node) + " has a container");
                if (container != null)
                {
                    Verify.AreEqual(expected, GetMultiSelectCheckBox(container).IsChecked == true, when + ": check box of " + DescribeItem(node));
                }
            }
        }

        private static void VerifyGetMany(NativeVector vector, uint start, uint capacity, object[] expected, string when)
        {
            var values = vector.GetMany(start, capacity, out int hr);
            Verify.AreEqual(0, hr, when + ": GetMany HRESULT");
            Verify.AreEqual(expected.Length, values.Length, when + ": GetMany count");
            for (int i = 0; i < Math.Min(expected.Length, values.Length); i++)
            {
                Verify.IsTrue(NativeVector.IsSameObject(values[i], expected[i]),
                    when + ": element " + i.ToString(CultureInfo.InvariantCulture) + " is " + DescribeItem(expected[i]));
            }
        }

        private static void ScrollListTo(ScrollViewer scrollViewer, bool end)
        {
            RunCoverageStep(() =>
            {
                scrollViewer.ChangeView(null, end ? scrollViewer.ScrollableHeight : 0, null, true);
                scrollViewer.UpdateLayout();
            });
            IdleSynchronizer.Wait();
            RunCoverageStep(() => scrollViewer.UpdateLayout());
        }

        // NoInlining, so no local here keeps the TreeView alive.
        [MethodImpl(MethodImplOptions.NoInlining)]
        private void ShowContentModeTreeView(ObservableCollection<TreeViewItemSource> data, AutoResetEvent unloaded,
            out WeakReference treeViewReference, out WeakReference listControlReference)
        {
            var treeView = LoadContentModeTreeView(400, string.Empty);
            treeView.SelectionMode = TreeViewSelectionMode.Multiple;
            treeView.ItemsSource = data;
            treeView.Unloaded += (sender, args) => unloaded.Set();
            Content = treeView;
            Content.UpdateLayout();
            treeViewReference = new WeakReference(treeView);
            listControlReference = new WeakReference(GetListControl(treeView));
        }

        [MethodImpl(MethodImplOptions.NoInlining)]
        private void GetCollectedTreeViewParts(out IObservableVector<object> flatList, out IList<TreeViewNode> selectedNodes,
            out IList<object> selectedItems, out TreeViewNode nodeA, out TreeViewNode nodeP0)
        {
            var treeView = (TreeView)Content;
            flatList = GetFlatList(treeView);
            selectedNodes = treeView.SelectedNodes;
            selectedItems = treeView.SelectedItems;
            nodeA = treeView.RootNodes[0];
            nodeP0 = treeView.RootNodes[1].Children.Count == 1 ? treeView.RootNodes[1].Children[0] : null;
            Verify.IsNotNull(nodeP0, "Precondition: p0 has a node under the collapsed p");
        }

        // A TreeViewItem whose automation peer is not a TreeViewItemAutomationPeer.
        private sealed partial class ForeignPeerTreeViewItem : TreeViewItem
        {
            protected override AutomationPeer OnCreateAutomationPeer()
            {
                return new ListViewItemAutomationPeer(this);
            }
        }

        // Calls Windows.Foundation.Collections.IVector<T> methods that C#'s IList<T> projection does not expose (GetMany,
        // GetView, RemoveAtEnd, ReplaceAll) or whose HRESULT it hides, through the native vtable.
        private sealed class NativeVector : IDisposable
        {
            // IVector<T> vtable slots after IInspectable's 6: GetAt 6, Size 7, GetView 8, IndexOf 9, SetAt 10,
            // InsertAt 11, RemoveAt 12, Append 13, RemoveAtEnd 14, Clear 15, GetMany 16, ReplaceAll 17.
            private const int GetAtSlot = 6;
            private const int GetViewSlot = 8;
            private const int InsertAtSlot = 11;
            private const int RemoveAtEndSlot = 14;
            private const int GetManySlot = 16;
            private const int ReplaceAllSlot = 17;
            private static Guid s_iidUnknown = new Guid("00000000-0000-0000-C000-000000000046");

            private IntPtr m_vector;
            private readonly List<IntPtr> m_owned = new List<IntPtr>();

            public NativeVector(object vector, Type listType)
            {
                var iid = WinRT.GuidGenerator.CreateIID(listType);
                int hr = ((WinRT.IWinRTObject)vector).NativeObject.TryAs(iid, out m_vector);
                if (hr < 0 || m_vector == IntPtr.Zero)
                {
                    throw new InvalidOperationException("The object is not a native " + listType.Name + " (0x" + hr.ToString("X8", CultureInfo.InvariantCulture) + ")");
                }
            }

            private unsafe IntPtr* VTable => *(IntPtr**)m_vector;

            // The returned pointers stay valid until Dispose.
            public unsafe IntPtr[] GetMany(uint start, uint capacity, out int hr)
            {
                var items = new IntPtr[capacity];
                uint actual = 0;
                fixed (IntPtr* itemsPointer = items)
                {
                    hr = ((delegate* unmanaged<IntPtr, uint, uint, IntPtr*, uint*, int>)VTable[GetManySlot])(m_vector, start, capacity, itemsPointer, &actual);
                }
                foreach (var item in items.Where(item => item != IntPtr.Zero))
                {
                    m_owned.Add(item);
                }
                return items.Take((int)actual).ToArray();
            }

            public unsafe int ReplaceAll(params IntPtr[] items)
            {
                fixed (IntPtr* itemsPointer = items)
                {
                    return ((delegate* unmanaged<IntPtr, uint, IntPtr*, int>)VTable[ReplaceAllSlot])(m_vector, (uint)items.Length, itemsPointer);
                }
            }

            public unsafe int GetView()
            {
                IntPtr view = IntPtr.Zero;
                int hr = ((delegate* unmanaged<IntPtr, IntPtr*, int>)VTable[GetViewSlot])(m_vector, &view);
                if (view != IntPtr.Zero)
                {
                    m_owned.Add(view);
                }
                return hr;
            }

            public unsafe int GetAt(uint index)
            {
                IntPtr item = IntPtr.Zero;
                int hr = ((delegate* unmanaged<IntPtr, uint, IntPtr*, int>)VTable[GetAtSlot])(m_vector, index, &item);
                if (item != IntPtr.Zero)
                {
                    m_owned.Add(item);
                }
                return hr;
            }

            public unsafe int InsertAt(uint index, IntPtr item)
            {
                return ((delegate* unmanaged<IntPtr, uint, IntPtr, int>)VTable[InsertAtSlot])(m_vector, index, item);
            }

            public unsafe int RemoveAtEnd()
            {
                return ((delegate* unmanaged<IntPtr, int>)VTable[RemoveAtEndSlot])(m_vector);
            }

            // True if the native IInspectable pointer is the expected object: the same COM identity (the same IUnknown) for
            // a native object, or the same managed object behind the pointer for a managed one.
            public static bool IsSameObject(IntPtr pointer, object expected)
            {
                if (pointer == IntPtr.Zero || expected == null)
                {
                    return pointer == IntPtr.Zero && expected == null;
                }
                if (expected is WinRT.IWinRTObject winrtObject)
                {
                    return GetIdentity(pointer) == GetIdentity(winrtObject.NativeObject.ThisPtr);
                }
                return ReferenceEquals(expected, WinRT.MarshalInspectable<object>.FromAbi(pointer));
            }

            private static IntPtr GetIdentity(IntPtr pointer)
            {
                Verify.AreEqual(0, Marshal.QueryInterface(pointer, ref s_iidUnknown, out IntPtr unknown), "QueryInterface for IUnknown");
                Marshal.Release(unknown);
                return unknown;
            }

            public void Dispose()
            {
                foreach (var pointer in m_owned)
                {
                    Marshal.Release(pointer);
                }
                m_owned.Clear();
                if (m_vector != IntPtr.Zero)
                {
                    Marshal.Release(m_vector);
                    m_vector = IntPtr.Zero;
                }
            }
        }
    }
}
