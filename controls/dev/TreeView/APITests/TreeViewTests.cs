// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using MUXControlsTestApp.Utilities;
using System;
using System.Linq;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation.Provider;
using System.Threading;
using System.Collections.Generic;
using Windows.Foundation.Collections;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media.Animation;
using System.Collections.ObjectModel;
using System.Runtime.CompilerServices;
using MUXControlsTestApp;
using Common;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;
using MUXControlsTestApp.Samples;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    partial class SpecialTreeView : TreeView { }
    partial class SpecialTreeViewItem : TreeViewItem { }
    partial class SpecialTreeViewList : TreeViewList
    {
        protected override DependencyObject GetContainerForItemOverride()
        {
            return new SpecialTreeViewItem();
        }
    }
    class SpecialTreeViewNode : TreeViewNode { }

    // Picks TemplateA or TemplateB from the first letter of a TreeViewItemSource's Content ("A.12" -> TemplateA).
    partial class TreeViewKindTemplateSelector : DataTemplateSelector
    {
        public DataTemplate TemplateA { get; set; }
        public DataTemplate TemplateB { get; set; }

        protected override DataTemplate SelectTemplateCore(object item)
        {
            var source = item as TreeViewItemSource;
            if (source == null) return null;
            return source.Content.StartsWith("A") ? TemplateA : TemplateB;
        }

        protected override DataTemplate SelectTemplateCore(object item, DependencyObject container)
        {
            return SelectTemplateCore(item);
        }
    }

    // Picks GroupTemplate for items whose Content starts with "Group" and MemberTemplate for the others.
    partial class TreeViewGroupMemberTemplateSelector : DataTemplateSelector
    {
        public DataTemplate GroupTemplate { get; set; }
        public DataTemplate MemberTemplate { get; set; }

        protected override DataTemplate SelectTemplateCore(object item)
        {
            if (item is XBindGroup) return GroupTemplate;
            if (item is XBindMember) return MemberTemplate;
            var source = item as TreeViewItemSource;
            if (source == null) return null;
            return source.Content.StartsWith("Group") ? GroupTemplate : MemberTemplate;
        }

        protected override DataTemplate SelectTemplateCore(object item, DependencyObject container)
        {
            return SelectTemplateCore(item);
        }
    }

    // Selects a template with a function supplied by the test.
    partial class TreeViewDelegateTemplateSelector : DataTemplateSelector
    {
        private readonly Func<object, DataTemplate> m_select;
        public TreeViewDelegateTemplateSelector(Func<object, DataTemplate> select) { m_select = select; }
        protected override DataTemplate SelectTemplateCore(object item) { return m_select(item); }
        protected override DataTemplate SelectTemplateCore(object item, DependencyObject container) { return m_select(item); }
    }
    // Returns a new DataTemplate (TreeViewItem root, same markup) on every call.
    partial class TreeViewNewTemplatePerCallSelector : DataTemplateSelector
    {
        protected override DataTemplate SelectTemplateCore(object item)
        {
            return (DataTemplate)XamlReader.Load(
                @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                      <TreeViewItem ItemsSource='{Binding Children}' Content='{Binding Content}'/>
                  </DataTemplate>");
        }

        protected override DataTemplate SelectTemplateCore(object item, DependencyObject container)
        {
            return SelectTemplateCore(item);
        }
    }

    [TestClass]
    public partial class TreeViewTests : ApiTestBase
    {
        // Scenario: Detached TreeViewNodes (no TreeView): Children.Add/Insert/RemoveAt on a parent node.
        // Expected: HasChildren (+DP) false at first; Parent/Count/order/Depth update (child 0, removed -1);
        //   parent IsExpanded stays false.
        // Failure means: TreeViewNodeVector Append/InsertAt/RemoveAt or TreeViewNode::put_ParentImpl/UpdateDepth
        //   no longer maintain Parent/Depth bookkeeping.
        [TestMethod]
        public void TreeViewNodeTest()
        {
            RunOnUIThread.Execute(() =>
            {
                TreeViewNode treeViewNode1 = new TreeViewNode();
                TreeViewNode treeViewNode2 = new TreeViewNode();
                TreeViewNode treeViewNode3 = new TreeViewNode();

                Verify.AreEqual(false, treeViewNode1.HasChildren);
                Verify.AreEqual(false, (bool)treeViewNode1.GetValue(TreeViewNode.HasChildrenProperty));

                //Test adding a single TreeViewNode
                treeViewNode1.Children.Add(treeViewNode2);

                Verify.AreEqual(treeViewNode2.Parent, treeViewNode1);
                Verify.AreEqual(treeViewNode1.Children.Count, 1);
                Verify.AreEqual(treeViewNode1.Children[0], treeViewNode2);
                Verify.AreEqual(treeViewNode1.IsExpanded, false);
                Verify.AreEqual(treeViewNode2.Depth, 0);

                //Test removing a single TreeViweNode
                treeViewNode1.Children.RemoveAt(0);

                Verify.IsNull(treeViewNode2.Parent);
                Verify.AreEqual(treeViewNode1.Children.Count, 0);
                Verify.AreEqual(treeViewNode2.Depth, -1);

                //Test insert multiple TreeViewNodes
                treeViewNode1.Children.Insert(0, treeViewNode2);
                treeViewNode1.Children.Insert(0, treeViewNode3);

                Verify.AreEqual(treeViewNode1.Children.Count, 2);

                Verify.AreEqual(treeViewNode1.Children[0], treeViewNode3);
                Verify.AreEqual(treeViewNode3.Depth, 0);
                Verify.AreEqual(treeViewNode3.Parent, treeViewNode1);

                Verify.AreEqual(treeViewNode1.Children[1], treeViewNode2);
                Verify.AreEqual(treeViewNode2.Depth, 0);
                Verify.AreEqual(treeViewNode2.Parent, treeViewNode1);

                //Test remove multiple TreeViewNodes
                treeViewNode1.Children.RemoveAt(0);

                Verify.AreEqual(treeViewNode1.Children[0], treeViewNode2);
                Verify.AreEqual(treeViewNode1.Children.Count, 1);
                Verify.IsNull(treeViewNode3.Parent);
                Verify.AreEqual(treeViewNode3.Depth, -1);

                treeViewNode1.Children.RemoveAt(0);

                Verify.AreEqual(treeViewNode1.Children.Count, 0);
                Verify.IsNull(treeViewNode2.Parent);
                Verify.AreEqual(treeViewNode2.Depth, -1);
            });
        }

        // Scenario: Node mode (RootNodes); child1 expanded; SetAt under collapsed child2, SetAt on RootNodes[0],
        //   expand child2, then RootNodes.Clear() twice.
        // Expected: ListControl.Items count 3 -> 3 (collapsed SetAt hidden) -> 4 -> 0 -> 0 (empty Clear is safe).
        // Failure means: ViewModel::TreeViewNodeVectorChanged/SetAt/Clear mishandle replace or reset of nodes in
        //   the flattened view (e.g. a replaced expanded root's descendants are not removed).
        [TestMethod]
        public void TreeViewClearAndSetAtTest()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeView = new TreeView();

                Content = treeView;
                Content.UpdateLayout();
                var listControl = VisualTreeUtils.FindVisualChildByName(treeView, "ListControl") as TreeViewList;
                // Verify TreeViewNode::SetAt
                TreeViewNode setAtChildCheckNode = new TreeViewNode() { Content = "Set At Child" };
                TreeViewNode setAtRootCheckNode = new TreeViewNode() { Content = "Set At Root" };

                TreeViewNode child1 = new TreeViewNode() { Content = "Child 1" };
                child1.Children.Add(new TreeViewNode() { Content = "Child 1:1" });

                TreeViewNode child2 = new TreeViewNode() { Content = "Child 2" };
                child2.Children.Add(new TreeViewNode() { Content = "Child 2:1" });
                child2.Children.Add(new TreeViewNode() { Content = "Child 2:2" });

                treeView.RootNodes.Add(child1);
                child1.IsExpanded = true;
                treeView.RootNodes.Add(child2);
                Verify.AreEqual(listControl.Items.Count, 3);

                // SetAt node under child node which is not expanded
                child2.Children[1] = setAtChildCheckNode;
                Verify.AreEqual(listControl.Items.Count, 3);

                // SetAt node under root node and child2 is expanded
                treeView.RootNodes[0] = setAtRootCheckNode;
                child2.IsExpanded = true;
                Verify.AreEqual(listControl.Items.Count, 4);

                // Verify RootNode.Clear
                treeView.RootNodes.Clear();
                Verify.AreEqual(listControl.Items.Count, 0);

                // test clear without any child node
                treeView.RootNodes.Clear();
                Verify.AreEqual(listControl.Items.Count, 0);
            });
        }

        // Scenario: Content mode (ItemsSource = ExtendedObservableCollection of 3 items), then ReplaceAll with 2
        //   new items (raises a collection Reset).
        // Expected: RootNodes count 3 then 2; RootNodes[0].Content is items[0] before and after the reset.
        // Failure means: TreeViewNode::OnItemsSourceChanged/SyncChildrenNodesWithItemsSource no longer rebuilds
        //   the root nodes on a collection Reset.
        [TestMethod]
        public void TreeViewItemSourceResetRecreateItems()
        {
            RunOnUIThread.Execute(() =>
            {

                ExtendedObservableCollection<TreeViewItemSource> items
                    = new ExtendedObservableCollection<TreeViewItemSource>();
                TreeViewItemSource item1 = new TreeViewItemSource() { Content = "item1" };
                TreeViewItemSource item2 = new TreeViewItemSource() { Content = "item2" };
                TreeViewItemSource item3 = new TreeViewItemSource() { Content = "item3" };
                items.Add(item1);
                items.Add(item2);
                items.Add(item3);

                var treeView = new TreeView();
                treeView.ItemsSource = items;

                Verify.AreEqual(treeView.RootNodes.Count, 3);
                Verify.AreEqual(treeView.RootNodes[0].Content as TreeViewItemSource, items[0]);

                List<TreeViewItemSource> newItems = new List<TreeViewItemSource>();
                TreeViewItemSource item4 = new TreeViewItemSource() { Content = "item4" };
                TreeViewItemSource item5 = new TreeViewItemSource() { Content = "item5" };

                newItems.Add(item4);
                newItems.Add(item5);

                items.ReplaceAll(newItems);

                Verify.AreEqual(treeView.RootNodes.Count, 2);
                Verify.AreEqual(treeView.RootNodes[0].Content as TreeViewItemSource, items[0]);


            });
        }

        // Scenario: Node mode; root with 4 children added to RootNodes, Expand(root), then RemoveAt(2),
        //   Insert(1, node4) and Children.Clear() on the expanded root.
        // Expected: ListControl.Items count 1 -> 5 -> 4 -> 5 -> 1 with the exact flattened order after each edit.
        // Failure means: ViewModel::TreeViewNodeVectorChanged/ExpandNode no longer keep the flattened view in sync
        //   with child edits under an expanded node.
        [TestMethod]
        public void TreeViewUpdateTest()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeViewNode1 = new TreeViewNode();
                var treeViewNode2 = new TreeViewNode();
                var treeViewNode3 = new TreeViewNode();
                var treeViewNode4 = new TreeViewNode();
                var treeViewNode5 = new TreeViewNode();

                treeViewNode1.Children.Add(treeViewNode2);
                treeViewNode1.Children.Add(treeViewNode3);
                treeViewNode1.Children.Add(treeViewNode4);
                treeViewNode1.Children.Add(treeViewNode5);

                var treeView = new TreeView();
                Content = treeView;
                Content.UpdateLayout();
                var listControl = VisualTreeUtils.FindVisualChildByName(treeView, "ListControl") as TreeViewList;
                treeView.RootNodes.Add(treeViewNode1);
                Verify.AreEqual(listControl.Items.Count, 1);

                treeView.Expand(treeViewNode1);
                Verify.AreEqual(listControl.Items.Count, 5);

                treeViewNode1.Children.RemoveAt(2);
                Verify.AreEqual(listControl.Items.Count, 4);
                Verify.AreEqual(listControl.Items[0], treeViewNode1);
                Verify.AreEqual(listControl.Items[1], treeViewNode2);
                Verify.AreEqual(listControl.Items[2], treeViewNode3);
                Verify.AreEqual(listControl.Items[3], treeViewNode5);

                treeViewNode1.Children.Insert(1, treeViewNode4);
                Verify.AreEqual(listControl.Items.Count, 5);
                Verify.AreEqual(listControl.Items[0], treeViewNode1);
                Verify.AreEqual(listControl.Items[1], treeViewNode2);
                Verify.AreEqual(listControl.Items[2], treeViewNode4);
                Verify.AreEqual(listControl.Items[3], treeViewNode3);
                Verify.AreEqual(listControl.Items[4], treeViewNode5);

                treeViewNode1.Children.Clear();
                Verify.AreEqual(listControl.Items.Count, 1);
                Verify.AreEqual(listControl.Items[0], treeViewNode1);
            });
        }

        // Scenario: Lays out code-only managed subclasses SpecialTreeView and SpecialTreeViewList (ItemsSource of
        //   5 strings) in a StackPanel; also constructs SpecialTreeViewItem and SpecialTreeViewNode.
        // Expected: No exception or crash while the subclassed controls are laid out.
        // Failure means: Ignored (PC-2, WinUI platform issue, GitHub #1775): laying out code-only managed
        //   subclasses of TreeView (also Expander/InfoBadge) throws 0x800F1000 and crashes the test host;
        //   a pass would mean such subclasses now lay out and the test can be re-enabled.
        [TestMethod]
        // Not a TreeView bug (GitHub #1775 was closed as stale). Observed in this API-test host: laying out code-only
        // managed subclasses of TreeView, Expander or InfoBadge (MUXC templated controls deriving directly from Control;
        // internal or public; defined in this file or in the TreeView TestUI sources) throws COMException 0x800F1000
        // "No installed components were detected" and then crashes TE.ProcessHost with 0xC000027B in Microsoft.UI.Xaml.dll,
        // aborting the rest of the run. Code-only subclasses of TreeViewList (derives from the core ListView), of the core
        // Button and of TreeViewNode lay out fine, and a missing IXamlMetadataProvider entry is not the discriminator (the
        // Button subclass has none either). WinUI platform issue; re-enable once such subclasses can be laid out here.
        [TestProperty("Ignore", "True")]
        public void TreeViewInheritanceTest()
        {
            RunOnUIThread.Execute(() =>
            {
                StackPanel stackPanel = new StackPanel();
                SpecialTreeView inheritedTreeView = new SpecialTreeView();
                SpecialTreeViewList inheritedTreeViewList = new SpecialTreeViewList();
                SpecialTreeViewItem inheritedTreeViewItem = new SpecialTreeViewItem();
                SpecialTreeViewNode inheritedTreeViewNode = new SpecialTreeViewNode();
                IList<string> data = Enumerable.Range(0, 5).Select(x => "Item " + x).ToList();

                Verify.IsNotNull(stackPanel);
                stackPanel.Children.Add(inheritedTreeView);
                stackPanel.Children.Add(inheritedTreeViewList);
                inheritedTreeViewList.ItemsSource = data;
                Content = stackPanel;
                Content.UpdateLayout();
            });
        }

        // Scenario: Default TreeView placed in the visual tree and laid out.
        // Expected: TreeView.IsTabStop is false (focus goes to the inner list/items, not the TreeView itself).
        // Failure means: The TreeView constructor/default style regressed and made the TreeView itself a tab stop.
        [TestMethod]
        public void VerifyTreeViewIsNotTabStop()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeView = new TreeView();
                Content = treeView;
                Content.UpdateLayout();
                Verify.IsFalse(treeView.IsTabStop);
            });
        }

        // Scenario: Node mode; childless root node in a laid-out TreeView; Children.Clear() on it while a
        //   VectorChanged handler throws on Reset.
        // Expected: One list item; clearing an empty Children vector is a no-op (no Reset raised, no crash).
        // Failure means: TreeViewNodeVector::Clear raises a Reset for an already-empty vector, triggering needless
        //   ViewModel/handler work (here an exception).
        [TestMethod]
        public void VerifyClearingNodeWithNoChildren()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeViewNode1 = new TreeViewNode();
                var treeView = new TreeView();

                Content = treeView;
                Content.UpdateLayout();
                var listControl = VisualTreeUtils.FindVisualChildByName(treeView, "ListControl") as TreeViewList;
                treeView.RootNodes.Add(treeViewNode1);
                var children = (treeViewNode1.Children as IObservableVector<TreeViewNode>);
                children.VectorChanged += (vector, args) =>
                {
                    if (((IVectorChangedEventArgs)args).CollectionChange == CollectionChange.Reset)
                    {
                        // should not reset if there are not children items
                        throw new InvalidOperationException();
                    }
                };
                Verify.AreEqual(listControl.Items.Count, 1);

                // this should no-op and not crash
                treeViewNode1.Children.Clear();
            });
        }

        // Scenario: Detached expanded root node with one child; reads values through GetValue on the DPs.
        // Expected: ContentProperty, DepthProperty (-1 root / 0 child), IsExpandedProperty and HasChildrenProperty
        //   report the expected per-node values.
        // Failure means: TreeViewNode DP registration (TreeViewNode.properties.cpp) or the Depth/HasChildren
        //   updates no longer keep the DP values current.
        [TestMethod]
        public void TreeViewNodeDPTest()
        {
            RunOnUIThread.Execute(() =>
            {
                TreeViewNode rootNode = new TreeViewNode() { Content = "Root" };
                TreeViewNode childNode = new TreeViewNode() { Content = "Child" };
                rootNode.Children.Add(childNode);
                rootNode.IsExpanded = true;

                Verify.AreEqual((string)rootNode.GetValue(TreeViewNode.ContentProperty), "Root");
                Verify.AreEqual((string)childNode.GetValue(TreeViewNode.ContentProperty), "Child");

                Verify.AreEqual((int)rootNode.GetValue(TreeViewNode.DepthProperty), -1);
                Verify.AreEqual((int)childNode.GetValue(TreeViewNode.DepthProperty), 0);

                Verify.AreEqual((bool)rootNode.GetValue(TreeViewNode.IsExpandedProperty), true);
                Verify.AreEqual((bool)childNode.GetValue(TreeViewNode.IsExpandedProperty), false);

                Verify.AreEqual((bool)rootNode.GetValue(TreeViewNode.HasChildrenProperty), true);
                Verify.AreEqual((bool)childNode.GetValue(TreeViewNode.HasChildrenProperty), false);
            });
        }

        // Scenario: Node mode; laid-out TreeView, set ItemTemplate (XAML DataTemplate), add a node, lay out.
        // Expected: The realized TreeViewItem's ContentTemplate is the TreeView.ItemTemplate instance.
        // Failure means: TreeView.ItemTemplate no longer flows (via the default template binding) to the inner
        //   TreeViewList and its containers.
        [TestMethod]
        public void TreeViewItemTemplateTest()
        {
            RunOnUIThread.Execute(() =>
            {
                // The assertions previously lived in a Loaded handler on a TreeView that was never
                // added to the tree, so they never ran. Load the control and assert directly.
                TreeView treeView = new TreeView() { Width = 400, Height = 400 };
                Content = treeView;
                Content.UpdateLayout();

                var dataTemplate = (DataTemplate)XamlReader.Load(
               @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'> 
                      <TextBlock Text='TreeViewItemTemplate'/>
                  </DataTemplate>");
                treeView.ItemTemplate = dataTemplate;
                var node = new TreeViewNode();
                treeView.RootNodes.Add(node);
                Content.UpdateLayout();
                var listControl = VisualTreeUtils.FindVisualChildByName(treeView, "ListControl") as TreeViewList;
                var treeViewItem = listControl.ContainerFromItem(node) as TreeViewItem;
                Verify.IsNotNull(treeViewItem);
                Verify.AreEqual(treeViewItem.ContentTemplate, dataTemplate);
            });
        }

        // Scenario: Content mode (ItemsSource = [5]); then sets the realized TreeViewItem's own ItemsSource.
        // Expected: GlyphOpacity is 0.0 for the leaf and 1.0 once the container has a non-empty ItemsSource.
        // Failure means: TreeViewItem::OnPropertyChanged(ItemsSource)/SetItemsSource no longer updates the node's
        //   children/HasChildren, so the chevron stays hidden.
        [TestMethod]
        public void ValidateTreeViewItemSourceChangeUpdatesChevronOpacity()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeView = new TreeView();
                var collection = new ObservableCollection<int>();
                collection.Add(5);
                treeView.ItemsSource = collection;
                Content = treeView;
                Content.UpdateLayout();
                var tvi = (TreeViewItem)treeView.ContainerFromItem(5);
                Verify.AreEqual(tvi.GlyphOpacity, 0.0);
                tvi.ItemsSource = collection;
                Content.UpdateLayout();
                Verify.AreEqual(tvi.GlyphOpacity, 1.0);
            });
        }

        // Scenario: Node mode; set ItemContainerStyle (Background=Green) on a laid-out TreeView, add a node.
        // Expected: The realized TreeViewItem's Style is the same Style instance.
        // Failure means: TreeView.ItemContainerStyle no longer flows to the inner TreeViewList and its containers.
        [TestMethod]
        public void TreeViewItemContainerStyleTest()
        {
            RunOnUIThread.Execute(() =>
            {
                // Assertions previously lived in a Loaded handler that never fired; assert directly.
                TreeView treeView = new TreeView() { Width = 400, Height = 400 };
                Content = treeView;
                Content.UpdateLayout();

                var style = (Style)XamlReader.Load(
               @"<Style xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' TargetType='TreeViewItem'> 
                      <Setter Property='Background' Value='Green'/>
                  </Style>");
                treeView.ItemContainerStyle = style;
                var node = new TreeViewNode();
                treeView.RootNodes.Add(node);
                Content.UpdateLayout();
                var listControl = VisualTreeUtils.FindVisualChildByName(treeView, "ListControl") as TreeViewList;
                var treeViewItem = listControl.ContainerFromItem(node) as TreeViewItem;
                Verify.IsNotNull(treeViewItem);
                Verify.AreEqual(treeViewItem.Style, style);
            });
        }

        // Scenario: Node mode; set ItemContainerTransitions (one ContentThemeTransition), add a node, lay out.
        // Expected: Container realized; TreeView and inner ListControl share the same TransitionCollection
        //   holding one ContentThemeTransition.
        // Failure means: The TreeView default template no longer binds ItemContainerTransitions to TreeViewList.
        [TestMethod]
        public void TreeViewItemContainerTransitionTest()
        {
            RunOnUIThread.Execute(() =>
            {
                // Assertions previously lived in a Loaded handler that never fired; assert directly.
                TreeView treeView = new TreeView() { Width = 400, Height = 400 };
                Content = treeView;
                Content.UpdateLayout();

                var transition = (TransitionCollection)XamlReader.Load(
               @"<TransitionCollection xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'> 
                        <ContentThemeTransition />
                  </TransitionCollection>");
                treeView.ItemContainerTransitions = transition;
                var node = new TreeViewNode();
                treeView.RootNodes.Add(node);
                Content.UpdateLayout();
                var listControl = VisualTreeUtils.FindVisualChildByName(treeView, "ListControl") as TreeViewList;
                var treeViewItem = listControl.ContainerFromItem(node) as TreeViewItem;
                Verify.IsNotNull(treeViewItem);
                // ItemContainerTransitions is template-bound onto the list control (it is not copied to
                // each container's ContentTransitions).
                Verify.AreEqual(transition, treeView.ItemContainerTransitions);
                Verify.AreEqual(transition, listControl.ItemContainerTransitions);
                Verify.AreEqual(1, listControl.ItemContainerTransitions.Count);
                Verify.IsTrue(listControl.ItemContainerTransitions[0] is ContentThemeTransition);
            });
        }

        // Scenario: Content mode; ItemsSource = CreateTreeViewItemsSource() (2 root items), no layout.
        // Expected: 2 RootNodes are created and RootNodes[0].Content is items[0].
        // Failure means: TreeViewNode::ItemsSource/SyncChildrenNodesWithItemsSource no longer creates root nodes
        //   from the data.
        [TestMethod]
        public void TreeViewItemsSourceTest()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeView = new TreeView();
                var items = CreateTreeViewItemsSource();
                treeView.ItemsSource = items;

                Verify.AreEqual(treeView.RootNodes.Count, 2);
                Verify.AreEqual(treeView.RootNodes[0].Content as TreeViewItemSource, items[0]);
            });
        }

        // Scenario: Content mode; Add, Remove, Replace (items[1] = ...) and Clear on the ObservableCollection.
        // Expected: RootNodes count 3 -> 2; replaced node carries the new content; Clear leaves 0 RootNodes.
        // Failure means: TreeViewNode::OnItemsSourceChanged no longer mirrors Add/Remove/Replace/Reset collection
        //   changes into RootNodes.
        [TestMethod]
        public void TreeViewItemsSourceUpdateTest()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeView = new TreeView();
                var items = CreateTreeViewItemsSource();
                treeView.ItemsSource = items;

                // Insert
                var newItem = new TreeViewItemSource() { Content = "newItem" };
                items.Add(newItem);
                Verify.AreEqual(treeView.RootNodes.Count, 3);
                var itemFromNode = treeView.RootNodes[2].Content as TreeViewItemSource;
                Verify.AreEqual(newItem.Content, itemFromNode.Content);

                // Remove
                items.Remove(newItem);
                Verify.AreEqual(treeView.RootNodes.Count, 2);

                // Replace
                var item3 = new TreeViewItemSource() { Content = "3" };
                items[1] = item3;
                itemFromNode = treeView.RootNodes[1].Content as TreeViewItemSource;
                Verify.AreEqual(item3.Content, itemFromNode.Content);

                // Clear
                items.Clear();
                Verify.AreEqual(treeView.RootNodes.Count, 0);

            });
        }

        // Scenario: object.ToString() on a TreeViewNode (Content "Node") and on a managed subclass TreeViewNode2.
        // Expected: ToString() returns the node's Content for both.
        // Failure means: Ignored (PC-1): C#/WinRT object.ToString() returns the class name because TreeView.idl
        //   does not declare IStringable on TreeViewNode; a pass would mean the IDL now declares IStringable
        //   (re-enable). The native IStringable contract is covered by
        //   TreeViewNodeNativeIStringableReturnsContent.
        [TestMethod]
        // TODO 29556921: Since MUXControlsTestApp became a desktop C#/WinRT app, object.ToString() on a TreeViewNode returns
        // the runtime class name ("Microsoft.UI.Xaml.Controls.TreeViewNode", "MUXControlsTestApp.TreeViewNode2") instead of
        // Content: TreeView.idl does not declare Windows.Foundation.IStringable on TreeViewNode (it is only implemented
        // natively), and C#/WinRT routes ToString() only to declared IStringable. The native IStringable contract is
        // covered by TreeViewNodeNativeIStringableReturnsContent. Re-enable if TreeViewNode declares IStringable.
        [TestProperty("Ignore", "True")]
        public void TreeViewNodeStringableTest()
        {
            RunOnUIThread.Execute(() =>
            {
                var node = new TreeViewNode() { Content = "Node" };
                Verify.AreEqual(node.Content, node.ToString());

                // Test inherited type
                var node2 = new TreeViewNode2() { Content = "Inherited from TreeViewNode" };
                Verify.AreEqual(node2.Content, node2.ToString());
            });
        }

        // Scenario: Casts TreeViewNodes (string Content, then int 42; managed subclass TreeViewNode2) to
        //   Windows.Foundation.IStringable and calls ToString().
        // Expected: "Node", then "42", and the subclass returns its string Content.
        // Failure means: TreeViewNode::ToString (native IStringable) no longer returns the stringified Content.
        [TestMethod]
        public void TreeViewNodeNativeIStringableReturnsContent()
        {
            RunOnUIThread.Execute(() =>
            {
                var node = new TreeViewNode() { Content = "Node" };
                var stringable = (global::Windows.Foundation.IStringable)node;
                Verify.AreEqual("Node", stringable.ToString());

                node.Content = 42;
                Verify.AreEqual("42", ((global::Windows.Foundation.IStringable)node).ToString());

                // A managed subclass reaches the same native IStringable implementation.
                var inherited = new TreeViewNode2() { Content = "Inherited from TreeViewNode" };
                Verify.AreEqual("Inherited from TreeViewNode", ((global::Windows.Foundation.IStringable)inherited).ToString());
            });
        }

        // Scenario: Node mode, Multiple selection; node1 added to SelectedNodes before the TreeView is templated.
        // Expected: After layout node1's multi-select check box is checked and node2's is not.
        // Failure means: SelectedNodes set before TreeView::OnApplyTemplate are no longer applied to the ViewModel
        //   and the realized containers' check boxes.
        [TestMethod]
        public void TreeViewPendingSelectedNodesTest()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeView = new TreeView();
                treeView.SelectionMode = TreeViewSelectionMode.Multiple;

                var node1 = new TreeViewNode() { Content = "Node1" };
                var node2 = new TreeViewNode() { Content = "Node2" };
                treeView.RootNodes.Add(node1);
                treeView.RootNodes.Add(node2);
                treeView.SelectedNodes.Add(node1);

                Content = treeView;
                Content.UpdateLayout();
                Verify.AreEqual(true, IsMultiSelectCheckBoxChecked(treeView, node1));
                Verify.AreEqual(false, IsMultiSelectCheckBoxChecked(treeView, node2));
            });
        }

        // Scenario: Node mode TreeView (400x400, one node) set as visual-tree root and compared against the stored
        //   "TreeView" visual-tree master; gated by TestPass:MaxOSVer 22H2.
        // Expected: The dumped visual tree (elements and properties) matches the master file.
        // Failure means: The TreeView default template/visual tree (or theme resources) changed vs the master.
        [TestMethod]
        [TestProperty("TestPass:MaxOSVer", WindowsOSVersion._22H2)]    // This test is currently failing on 23h2.
        public void VerifyVisualTree()
        {
            TreeView treeView = null;
            RunOnUIThread.Execute(() =>
            {
                treeView = new TreeView() { Width = 400, Height = 400 };
                var node1 = new TreeViewNode() { Content = "Node1" };
                treeView.RootNodes.Add(node1);
            });
            TestUtilities.SetAsVisualTreeRoot(treeView);

            VisualTreeTestHelper.VerifyVisualTree(root: treeView, verificationFileNamePrefix: "TreeView");
        }

        // Scenario: Content mode (ItemsSource [1,2,3]), Single selection; toggles TreeViewItem.IsSelected on
        //   items 1/2, then sets ItemsSource = null.
        // Expected: SelectionChanged fires each time with the exact Added/RemovedItems (data items), incl.
        //   RemovedItems = [1] when ItemsSource is cleared.
        // Failure means: TreeView::OnListControlSelectionChanged/RaiseSelectionChanged report wrong Added/Removed
        //   items or stop raising SelectionChanged when the source is cleared.
        [TestMethod]
        public void TreeViewSelectionChangedSingleMode()
        {
            RunOnUIThread.Execute(() =>
            {
                // input data:
                // - 1
                // - 2
                // - 3
                TreeViewSelectionChangedEventArgs selectionChangedEventArgs = null;

                var treeView = new TreeView { SelectionMode = TreeViewSelectionMode.Single };
                treeView.SelectionChanged += (s, e1) => selectionChangedEventArgs = e1;

                var collection = new ObservableCollection<int> { 1, 2, 3 };
                treeView.ItemsSource = collection;
                Content = treeView;
                Content.UpdateLayout();
                var tvi1 = (TreeViewItem)treeView.ContainerFromItem(1);
                var tvi2 = (TreeViewItem)treeView.ContainerFromItem(2);

                tvi1.IsSelected = true;

                Verify.IsNotNull(selectionChangedEventArgs);
                Verify.AreEqual(1, selectionChangedEventArgs.AddedItems.Count);
                Verify.IsTrue(selectionChangedEventArgs.AddedItems.Contains(1));
                Verify.AreEqual(0, selectionChangedEventArgs.RemovedItems.Count);
                selectionChangedEventArgs = null;

                tvi2.IsSelected = true;

                Verify.IsNotNull(selectionChangedEventArgs);
                Verify.AreEqual(1, selectionChangedEventArgs.AddedItems.Count);
                Verify.IsTrue(selectionChangedEventArgs.AddedItems.Contains(2));
                Verify.AreEqual(1, selectionChangedEventArgs.RemovedItems.Count);
                Verify.IsTrue(selectionChangedEventArgs.RemovedItems.Contains(1));
                selectionChangedEventArgs = null;

                tvi2.IsSelected = false;

                Verify.IsNotNull(selectionChangedEventArgs);
                Verify.AreEqual(0, selectionChangedEventArgs.AddedItems.Count);
                Verify.AreEqual(1, selectionChangedEventArgs.RemovedItems.Count);
                Verify.IsTrue(selectionChangedEventArgs.RemovedItems.Contains(2));
                selectionChangedEventArgs = null;

                tvi1.IsSelected = true;

                Verify.IsNotNull(selectionChangedEventArgs);
                Verify.AreEqual(1, selectionChangedEventArgs.AddedItems.Count);
                Verify.IsTrue(selectionChangedEventArgs.AddedItems.Contains(1));
                Verify.AreEqual(0, selectionChangedEventArgs.RemovedItems.Count);
                selectionChangedEventArgs = null;

                treeView.ItemsSource = null;

                Verify.IsNotNull(selectionChangedEventArgs);
                Verify.AreEqual(0, selectionChangedEventArgs.AddedItems.Count);
                Verify.AreEqual(1, selectionChangedEventArgs.RemovedItems.Count);
                Verify.IsTrue(selectionChangedEventArgs.RemovedItems.Contains(1));
            });
        }

        // Scenario: Single selection (Node mode including null-Content node and reentrant veto, Content mode
        //   with nested items, VectorChanged/SelectedItemProperty reentrant redirects, cyclic callback cap,
        //   ItemRemoved fallback, node removal, and child removal/replacement under a selected parent) plus
        //   Multiple-mode reentrant drift and SelectAll/Clear parity; toggle TreeViewItem.IsSelected and clear ItemsSource.
        // Expected: SelectionChanged observes updated SelectedNode/SelectedNodes and SelectedItem/SelectedItems;
        //   reentrant redirects coalesce and cyclic callbacks reconcile without tearing SelectedNode/SelectedItem;
        //   removing unselected children in Single mode preserves parent selection; Multiple-mode bulk and drifted
        //   removals keep SelectedNodes and SelectedItems aligned.
        // Failure means: TreeView::OnListControlSelectionChanged, ViewModel::SelectedNodeChildrenChanged, or
        //   SelectedTreeNodeVector/SelectedItemsVector failed to keep selection state synchronized.
        [TestMethod]
        public void TreeViewSelectedNodeInSelectionChangedSingleMode()
        {
            RunOnUIThread.Execute(() =>
            {
                TreeViewNode observedSelectedNode = null;
                TreeViewNode[] observedSelectedNodes = Array.Empty<TreeViewNode>();
                object observedSelectedItem = null;
                object[] observedSelectedItems = Array.Empty<object>();
                int selectionChangedCount = 0;
                bool vetoSelection = false;

                var treeView = new TreeView { SelectionMode = TreeViewSelectionMode.Single };
                var node1 = new TreeViewNode { Content = "Node1" };
                var node2 = new TreeViewNode { Content = null };
                treeView.RootNodes.Add(node1);
                treeView.RootNodes.Add(node2);

                treeView.SelectionChanged += (sender, args) =>
                {
                    selectionChangedCount++;
                    observedSelectedNode = sender.SelectedNode;
                    observedSelectedNodes = sender.SelectedNodes.ToArray();
                    observedSelectedItem = sender.SelectedItem;
                    observedSelectedItems = sender.SelectedItems.ToArray();

                    if (vetoSelection && sender.SelectedNode != null)
                    {
                        sender.SelectedNode = null;
                    }
                };

                Content = treeView;
                Content.UpdateLayout();

                var tvi1 = (TreeViewItem)treeView.ContainerFromNode(node1);
                var tvi2 = (TreeViewItem)treeView.ContainerFromNode(node2);

                // Select first item via SelectorItem.IsSelected toggle (Ctrl + Left Click path).
                tvi1.IsSelected = true;
                Verify.AreEqual(1, selectionChangedCount);
                Verify.AreEqual(node1, observedSelectedNode);
                Verify.AreEqual(1, observedSelectedNodes.Length);
                Verify.AreEqual(node1, observedSelectedNodes[0]);
                Verify.AreEqual(node1, observedSelectedItem);
                Verify.AreEqual(1, observedSelectedItems.Length);
                Verify.AreEqual(node1, observedSelectedItems[0]);

                // Switch selection to second item (with null Content) via toggle.
                tvi2.IsSelected = true;
                Verify.AreEqual(2, selectionChangedCount);
                Verify.AreEqual(node2, observedSelectedNode);
                Verify.AreEqual(1, observedSelectedNodes.Length);
                Verify.AreEqual(node2, observedSelectedNodes[0]);
                Verify.AreEqual(node2, observedSelectedItem);
                Verify.AreEqual(1, observedSelectedItems.Length);
                Verify.AreEqual(node2, observedSelectedItems[0]);

                // Deselect active item via Ctrl + Left Click toggle.
                tvi2.IsSelected = false;
                Verify.AreEqual(3, selectionChangedCount);
                Verify.IsNull(observedSelectedNode);
                Verify.AreEqual(0, observedSelectedNodes.Length);
                Verify.IsNull(observedSelectedItem);
                Verify.AreEqual(0, observedSelectedItems.Length);

                // Reentrant handler clearing SelectedNode inside SelectionChanged must not be overwritten.
                vetoSelection = true;
                tvi1.IsSelected = true;
                vetoSelection = false;
                Verify.IsNull(treeView.SelectedNode);
                Verify.IsNull(treeView.SelectedItem);
                Verify.IsFalse(tvi1.IsSelected);

                // Content mode (ItemsSource): toggle selection, switch items, deselect, and clear source.
                var contentTreeView = new TreeView { Width = 400, Height = 400, SelectionMode = TreeViewSelectionMode.Single };
                var contentItems = CreateTreeViewItemsSource();
                contentTreeView.ItemsSource = contentItems;
                contentTreeView.SelectionChanged += (sender, args) =>
                {
                    observedSelectedNode = sender.SelectedNode;
                    observedSelectedNodes = sender.SelectedNodes.ToArray();
                    observedSelectedItem = sender.SelectedItem;
                    observedSelectedItems = sender.SelectedItems.ToArray();
                };

                Content = contentTreeView;
                Content.UpdateLayout();

                var rootNode1 = contentTreeView.RootNodes[1];
                var expectedItem1 = contentItems[1];
                var contentRootTvi1 = (TreeViewItem)contentTreeView.ContainerFromNode(rootNode1);
                contentRootTvi1.IsSelected = true;
                Verify.AreEqual(rootNode1, observedSelectedNode);
                Verify.AreEqual(1, observedSelectedNodes.Length);
                Verify.AreEqual(rootNode1, observedSelectedNodes[0]);
                Verify.AreEqual(expectedItem1, observedSelectedItem);
                Verify.AreEqual(1, observedSelectedItems.Length);
                Verify.AreEqual(expectedItem1, observedSelectedItems[0]);

                contentRootTvi1.IsSelected = false;
                Verify.IsNull(observedSelectedNode);
                Verify.AreEqual(0, observedSelectedNodes.Length);
                Verify.IsNull(observedSelectedItem);
                Verify.AreEqual(0, observedSelectedItems.Length);

                var rootNode0 = contentTreeView.RootNodes[0];
                var contentRootTvi0 = (TreeViewItem)contentTreeView.ContainerFromNode(rootNode0);
                contentRootTvi0.IsSelected = true;
                Verify.AreEqual(rootNode0, observedSelectedNode);
                Verify.AreEqual(contentItems[0], observedSelectedItem);

                contentTreeView.ItemsSource = null;
                Verify.IsNull(observedSelectedNode);
                Verify.AreEqual(0, observedSelectedNodes.Length);
                Verify.IsNull(observedSelectedItem);
                Verify.AreEqual(0, observedSelectedItems.Length);

                // Reentrant SelectedItems.VectorChanged callback on first Ctrl + Left Click clearing or redirecting
                // selection must not crash on an unpopulated token vector or have its choice overwritten by SelectedItem.
                var reentrantTreeView = new TreeView { Width = 400, Height = 400, SelectionMode = TreeViewSelectionMode.Single };
                var reentrantItems = CreateTreeViewItemsSource();
                reentrantTreeView.ItemsSource = reentrantItems;
                Content = reentrantTreeView;
                Content.UpdateLayout();

                var reentrantNode0 = reentrantTreeView.RootNodes[0];
                var reentrantNode1 = reentrantTreeView.RootNodes[1];
                var reentrantTvi0 = (TreeViewItem)reentrantTreeView.ContainerFromNode(reentrantNode0);
                var reentrantTvi1 = (TreeViewItem)reentrantTreeView.ContainerFromNode(reentrantNode1);

                var reentrantNotifications = new List<(object[] Added, object[] Removed, object SelectedItem, TreeViewNode SelectedNode)>();
                reentrantTreeView.SelectionChanged += (s, e) =>
                {
                    reentrantNotifications.Add((e.AddedItems.ToArray(), e.RemovedItems.ToArray(), s.SelectedItem, s.SelectedNode));
                };

                int vectorCallbackMode = 1; // 1 = clear on first insert, 2 = redirect to node1 on node0 insert
                var observableSelectedItems = (IObservableVector<object>)reentrantTreeView.SelectedItems;
                observableSelectedItems.VectorChanged += (s, e) =>
                {
                    if (e.CollectionChange == CollectionChange.ItemInserted)
                    {
                        if (vectorCallbackMode == 1)
                        {
                            vectorCallbackMode = 0;
                            reentrantTreeView.SelectedNode = null;
                        }
                        else if (vectorCallbackMode == 2 && ReferenceEquals(reentrantTreeView.SelectedNode, reentrantNode0))
                        {
                            vectorCallbackMode = 0;
                            reentrantTreeView.SelectedNode = reentrantNode1;
                        }
                    }
                };

                reentrantTvi0.IsSelected = true;
                Verify.IsNull(reentrantTreeView.SelectedNode);
                Verify.AreEqual(0, reentrantTreeView.SelectedNodes.Count);
                Verify.IsNull(reentrantTreeView.SelectedItem);
                Verify.AreEqual(0, reentrantTreeView.SelectedItems.Count);
                Verify.IsFalse(reentrantTvi0.IsSelected);
                Verify.AreEqual(0, reentrantNotifications.Count);

                vectorCallbackMode = 2;
                reentrantTvi0.IsSelected = true;
                Verify.AreEqual(reentrantNode1, reentrantTreeView.SelectedNode);
                Verify.AreEqual(1, reentrantTreeView.SelectedNodes.Count);
                Verify.AreEqual(reentrantItems[1], reentrantTreeView.SelectedItem);
                Verify.AreEqual(1, reentrantTreeView.SelectedItems.Count);
                Verify.IsFalse(reentrantTvi0.IsSelected);
                Verify.IsTrue(reentrantTvi1.IsSelected);
                Verify.AreEqual(1, reentrantNotifications.Count);
                Verify.AreEqual(1, reentrantNotifications[0].Added.Length);
                Verify.AreEqual(reentrantItems[1], reentrantNotifications[0].Added[0]);
                Verify.AreEqual(0, reentrantNotifications[0].Removed.Length);
                Verify.AreEqual(reentrantItems[1], reentrantNotifications[0].SelectedItem);
                Verify.AreEqual(reentrantNode1, reentrantNotifications[0].SelectedNode);

                // SelectedItem property-changed callback redirecting A -> B must coalesce into a single
                // SelectionChanged notification for the settled selection rather than raising A last.
                var redirectTreeView = new TreeView { Width = 400, Height = 400, SelectionMode = TreeViewSelectionMode.Single };
                var redirectItems = CreateTreeViewItemsSource();
                redirectItems.Add(new TreeViewItemSource { Content = "3" });
                redirectTreeView.ItemsSource = redirectItems;
                Content = redirectTreeView;
                Content.UpdateLayout();

                var redirectNode0 = redirectTreeView.RootNodes[0];
                var redirectNode1 = redirectTreeView.RootNodes[1];
                var redirectNode2 = redirectTreeView.RootNodes[2];
                var redirectTvi0 = (TreeViewItem)redirectTreeView.ContainerFromNode(redirectNode0);
                var redirectTvi1 = (TreeViewItem)redirectTreeView.ContainerFromNode(redirectNode1);
                var redirectTvi2 = (TreeViewItem)redirectTreeView.ContainerFromNode(redirectNode2);

                var redirectNotifications = new List<(object[] Added, object[] Removed, object SelectedItem, TreeViewNode SelectedNode)>();
                redirectTreeView.SelectionChanged += (s, e) =>
                {
                    redirectNotifications.Add((e.AddedItems.ToArray(), e.RemovedItems.ToArray(), s.SelectedItem, s.SelectedNode));
                };

                object redirectTargetItem = redirectItems[1];
                long selectedItemCallbackToken = redirectTreeView.RegisterPropertyChangedCallback(
                    TreeView.SelectedItemProperty,
                    (sender, dp) =>
                    {
                        var tv = (TreeView)sender;
                        if (redirectTargetItem != null && ReferenceEquals(tv.SelectedItem, redirectItems[0]))
                        {
                            var target = redirectTargetItem;
                            redirectTargetItem = null;
                            tv.SelectedItem = target;
                        }
                    });

                try
                {
                    // Initial empty -> item0 redirected to item1: single event with Added=[item1], Removed=[].
                    redirectTvi0.IsSelected = true;
                    Verify.AreEqual(1, redirectNotifications.Count);
                    Verify.AreEqual(1, redirectNotifications[0].Added.Length);
                    Verify.AreEqual(redirectItems[1], redirectNotifications[0].Added[0]);
                    Verify.AreEqual(0, redirectNotifications[0].Removed.Length);
                    Verify.AreEqual(redirectItems[1], redirectNotifications[0].SelectedItem);
                    Verify.AreEqual(redirectNode1, redirectNotifications[0].SelectedNode);
                    Verify.IsFalse(redirectTvi0.IsSelected);
                    Verify.IsTrue(redirectTvi1.IsSelected);

                    // Switching item1 -> item0 redirected to item2: single event with Added=[item2], Removed=[item1].
                    redirectNotifications.Clear();
                    redirectTargetItem = redirectItems[2];
                    redirectTvi0.IsSelected = true;
                    Verify.AreEqual(1, redirectNotifications.Count);
                    Verify.AreEqual(1, redirectNotifications[0].Added.Length);
                    Verify.AreEqual(redirectItems[2], redirectNotifications[0].Added[0]);
                    Verify.AreEqual(1, redirectNotifications[0].Removed.Length);
                    Verify.AreEqual(redirectItems[1], redirectNotifications[0].Removed[0]);
                    Verify.AreEqual(redirectItems[2], redirectNotifications[0].SelectedItem);
                    Verify.AreEqual(redirectNode2, redirectNotifications[0].SelectedNode);
                    Verify.IsFalse(redirectTvi0.IsSelected);
                    Verify.IsFalse(redirectTvi1.IsSelected);
                    Verify.IsTrue(redirectTvi2.IsSelected);

                    // Switching item2 -> item0 redirected back to item2: net selection unchanged, so no SelectionChanged.
                    redirectNotifications.Clear();
                    redirectTargetItem = redirectItems[2];
                    redirectTvi0.IsSelected = true;
                    Verify.AreEqual(0, redirectNotifications.Count);
                    Verify.AreEqual(redirectItems[2], redirectTreeView.SelectedItem);
                    Verify.AreEqual(redirectNode2, redirectTreeView.SelectedNode);
                    Verify.IsFalse(redirectTvi0.IsSelected);
                    Verify.IsTrue(redirectTvi2.IsSelected);
                }
                finally
                {
                    redirectTreeView.UnregisterPropertyChangedCallback(TreeView.SelectedItemProperty, selectedItemCallbackToken);
                }

                // In Single mode, removing or replacing unselected children of a selected parent inside a selection
                // callback must not deselect the parent or select replacement children via multi-select aggregation.
                var singleParentTreeView = new TreeView { Width = 400, Height = 400, SelectionMode = TreeViewSelectionMode.Single };
                var parentNode = new TreeViewNode { Content = "Parent", IsExpanded = true };
                var childNodeA = new TreeViewNode { Content = "ChildA" };
                var childNodeB = new TreeViewNode { Content = "ChildB" };
                parentNode.Children.Add(childNodeA);
                parentNode.Children.Add(childNodeB);
                singleParentTreeView.RootNodes.Add(parentNode);
                Content = singleParentTreeView;
                Content.UpdateLayout();

                bool removeChildInSelectionCallback = true;
                var observableSelectedNodes = (IObservableVector<TreeViewNode>)singleParentTreeView.SelectedNodes;
                observableSelectedNodes.VectorChanged += (s, e) =>
                {
                    if (removeChildInSelectionCallback &&
                        e.CollectionChange == CollectionChange.ItemInserted &&
                        ReferenceEquals(singleParentTreeView.SelectedNode, parentNode))
                    {
                        removeChildInSelectionCallback = false;
                        parentNode.Children.Remove(childNodeA);
                    }
                };

                var parentTvi = (TreeViewItem)singleParentTreeView.ContainerFromNode(parentNode);
                parentTvi.IsSelected = true;
                Verify.AreEqual(1, parentNode.Children.Count);
                Verify.AreEqual(parentNode, singleParentTreeView.SelectedNode);
                Verify.AreEqual(1, singleParentTreeView.SelectedNodes.Count);
                Verify.AreEqual(parentNode, singleParentTreeView.SelectedItem);
                Verify.IsTrue(parentTvi.IsSelected);

                var replacementChild = new TreeViewNode { Content = "ChildReplacement" };
                parentNode.Children[0] = replacementChild;
                Verify.AreEqual(parentNode, singleParentTreeView.SelectedNode);
                Verify.AreEqual(1, singleParentTreeView.SelectedNodes.Count);
                Verify.AreEqual(parentNode, singleParentTreeView.SelectedItem);
                Verify.IsTrue(parentTvi.IsSelected);

                // Removing the newly selected root node inside SelectedNodes.VectorChanged must clear selection
                // rather than leaving SelectedNode/SelectedItem pointing at the detached node.
                var detachOnSelectTreeView = new TreeView { Width = 400, Height = 400, SelectionMode = TreeViewSelectionMode.Single };
                var detachNode0 = new TreeViewNode { Content = "Detach0" };
                var detachNode1 = new TreeViewNode { Content = "Detach1" };
                detachOnSelectTreeView.RootNodes.Add(detachNode0);
                detachOnSelectTreeView.RootNodes.Add(detachNode1);
                Content = detachOnSelectTreeView;
                Content.UpdateLayout();

                int detachSelectionChangedCount = 0;
                detachOnSelectTreeView.SelectionChanged += (s, e) => detachSelectionChangedCount++;
                ((IObservableVector<TreeViewNode>)detachOnSelectTreeView.SelectedNodes).VectorChanged += (s, e) =>
                {
                    if (e.CollectionChange == CollectionChange.ItemInserted &&
                        ReferenceEquals(detachOnSelectTreeView.SelectedNode, detachNode0))
                    {
                        detachOnSelectTreeView.RootNodes.Remove(detachNode0);
                    }
                };

                var detachTvi0 = (TreeViewItem)detachOnSelectTreeView.ContainerFromNode(detachNode0);
                detachTvi0.IsSelected = true;
                Verify.IsNull(detachOnSelectTreeView.SelectedNode);
                Verify.AreEqual(0, detachOnSelectTreeView.SelectedNodes.Count);
                Verify.IsNull(detachOnSelectTreeView.SelectedItem);
                Verify.AreEqual(0, detachOnSelectTreeView.SelectedItems.Count);
                Verify.AreEqual(0, detachSelectionChangedCount);

                // Redirecting via SelectedItem inside SelectedNodes.VectorChanged must keep SelectedNodes and
                // SelectedItems synchronized and emit one coalesced notification.
                var crossVectorTreeView = new TreeView { Width = 400, Height = 400, SelectionMode = TreeViewSelectionMode.Single };
                var crossItems = CreateTreeViewItemsSource();
                crossVectorTreeView.ItemsSource = crossItems;
                Content = crossVectorTreeView;
                Content.UpdateLayout();

                int crossEventCount = 0;
                object crossAddedItem = null;
                crossVectorTreeView.SelectionChanged += (s, e) =>
                {
                    crossEventCount++;
                    crossAddedItem = e.AddedItems.Count > 0 ? e.AddedItems[0] : null;
                };

                bool redirectCross = true;
                ((IObservableVector<TreeViewNode>)crossVectorTreeView.SelectedNodes).VectorChanged += (s, e) =>
                {
                    if (redirectCross &&
                        e.CollectionChange == CollectionChange.ItemInserted &&
                        ReferenceEquals(crossVectorTreeView.SelectedNode, crossVectorTreeView.RootNodes[0]))
                    {
                        redirectCross = false;
                        crossVectorTreeView.SelectedItem = crossItems[1];
                    }
                };

                var crossTvi0 = (TreeViewItem)crossVectorTreeView.ContainerFromNode(crossVectorTreeView.RootNodes[0]);
                var crossTvi1 = (TreeViewItem)crossVectorTreeView.ContainerFromNode(crossVectorTreeView.RootNodes[1]);
                crossTvi0.IsSelected = true;
                Verify.AreEqual(1, crossEventCount);
                Verify.AreEqual(crossItems[1], crossAddedItem);
                Verify.AreEqual(crossVectorTreeView.RootNodes[1], crossVectorTreeView.SelectedNode);
                Verify.AreEqual(crossItems[1], crossVectorTreeView.SelectedItem);
                Verify.IsFalse(crossTvi0.IsSelected);
                Verify.IsTrue(crossTvi1.IsSelected);

                // Cyclic SelectedItemProperty callback bouncing SelectedNode between A and B must terminate cleanly
                // and still leave SelectedNode and SelectedItem synchronized when SelectionChanged fires.
                var cyclicTreeView = new TreeView { Width = 400, Height = 400, SelectionMode = TreeViewSelectionMode.Single };
                var cyclicItems = CreateTreeViewItemsSource();
                cyclicTreeView.ItemsSource = cyclicItems;
                Content = cyclicTreeView;
                Content.UpdateLayout();

                TreeViewNode cyclicObservedNode = null;
                object cyclicObservedItem = null;
                int cyclicEventCount = 0;
                cyclicTreeView.SelectionChanged += (s, e) =>
                {
                    cyclicEventCount++;
                    cyclicObservedNode = s.SelectedNode;
                    cyclicObservedItem = s.SelectedItem;
                };

                long cyclicCallbackToken = cyclicTreeView.RegisterPropertyChangedCallback(
                    TreeView.SelectedItemProperty,
                    (sender, dp) =>
                    {
                        var tv = (TreeView)sender;
                        if (ReferenceEquals(tv.SelectedItem, cyclicItems[0]))
                        {
                            tv.SelectedNode = tv.RootNodes[1];
                        }
                        else if (ReferenceEquals(tv.SelectedItem, cyclicItems[1]))
                        {
                            tv.SelectedNode = tv.RootNodes[0];
                        }
                    });

                try
                {
                    var cyclicTvi0 = (TreeViewItem)cyclicTreeView.ContainerFromNode(cyclicTreeView.RootNodes[0]);
                    cyclicTvi0.IsSelected = true;
                    Verify.AreEqual(1, cyclicEventCount);
                    Verify.IsNotNull(cyclicObservedNode);
                    Verify.AreEqual(cyclicObservedNode.Content, cyclicObservedItem);
                    Verify.AreEqual(cyclicObservedNode, cyclicTreeView.SelectedNode);
                    Verify.AreEqual(cyclicObservedItem, cyclicTreeView.SelectedItem);
                }
                finally
                {
                    cyclicTreeView.UnregisterPropertyChangedCallback(TreeView.SelectedItemProperty, cyclicCallbackToken);
                }

                // Re-entrant ItemRemoved callback selecting a fallback node must remove the original item by identity
                // rather than removing the fallback item via a stale positional index.
                var fallbackTreeView = new TreeView { Width = 400, Height = 400, SelectionMode = TreeViewSelectionMode.Single };
                var fallbackNode0 = new TreeViewNode { Content = "Fallback0" };
                var fallbackNode1 = new TreeViewNode { Content = "Fallback1" };
                fallbackTreeView.RootNodes.Add(fallbackNode0);
                fallbackTreeView.RootNodes.Add(fallbackNode1);
                Content = fallbackTreeView;
                Content.UpdateLayout();

                var fallbackTvi0 = (TreeViewItem)fallbackTreeView.ContainerFromNode(fallbackNode0);
                fallbackTvi0.IsSelected = true;
                bool selectFallbackOnRemove = true;
                ((IObservableVector<TreeViewNode>)fallbackTreeView.SelectedNodes).VectorChanged += (s, e) =>
                {
                    if (selectFallbackOnRemove && e.CollectionChange == CollectionChange.ItemRemoved)
                    {
                        selectFallbackOnRemove = false;
                        fallbackTreeView.SelectedNode = fallbackNode1;
                    }
                };
                fallbackTvi0.IsSelected = false;
                Verify.AreEqual(fallbackNode1, fallbackTreeView.SelectedNode);
                Verify.AreEqual(1, fallbackTreeView.SelectedNodes.Count);
                Verify.AreEqual(fallbackNode1, fallbackTreeView.SelectedItem);
                Verify.AreEqual(1, fallbackTreeView.SelectedItems.Count);
                Verify.AreEqual(fallbackNode1, fallbackTreeView.SelectedItems[0]);

                // Multiple mode: SelectAll + single-item uncheck + Clear in Content mode (where m_originNode has null Content)
                // and re-entrant ItemRemoved append followed by non-reentrant removal in Node mode must keep
                // SelectedNodes and SelectedItems aligned without index-drift corruption.
                var multiContentTreeView = new TreeView { Width = 400, Height = 400, SelectionMode = TreeViewSelectionMode.Multiple };
                var multiContentItems = CreateTreeViewItemsSource();
                multiContentTreeView.ItemsSource = multiContentItems;
                Content = multiContentTreeView;
                Content.UpdateLayout();

                multiContentTreeView.SelectAll();
                Verify.IsTrue(multiContentTreeView.SelectedItems.Contains(multiContentItems[0]));
                Verify.IsTrue(multiContentTreeView.SelectedItems.Contains(multiContentItems[1]));
                multiContentTreeView.SelectedItems.Remove(multiContentItems[0]);
                Verify.IsFalse(multiContentTreeView.SelectedItems.Contains(multiContentItems[0]));
                Verify.IsTrue(multiContentTreeView.SelectedItems.Contains(multiContentItems[1]));
                multiContentTreeView.SelectedNodes.Clear();
                Verify.AreEqual(0, multiContentTreeView.SelectedNodes.Count);
                Verify.AreEqual(0, multiContentTreeView.SelectedItems.Count);

                var multiDriftTreeView = new TreeView { Width = 400, Height = 400, SelectionMode = TreeViewSelectionMode.Multiple };
                var driftN0 = new TreeViewNode { Content = "Drift0" };
                var driftN1 = new TreeViewNode { Content = "Drift1" };
                var driftN2 = new TreeViewNode { Content = "Drift2" };
                multiDriftTreeView.RootNodes.Add(driftN0);
                multiDriftTreeView.RootNodes.Add(driftN1);
                multiDriftTreeView.RootNodes.Add(driftN2);
                Content = multiDriftTreeView;
                Content.UpdateLayout();

                multiDriftTreeView.SelectedNodes.Add(driftN0);
                multiDriftTreeView.SelectedNodes.Add(driftN1);
                bool appendDriftN2 = true;
                ((IObservableVector<TreeViewNode>)multiDriftTreeView.SelectedNodes).VectorChanged += (s, e) =>
                {
                    if (appendDriftN2 && e.CollectionChange == CollectionChange.ItemRemoved)
                    {
                        appendDriftN2 = false;
                        multiDriftTreeView.SelectedNodes.Add(driftN2);
                    }
                };
                multiDriftTreeView.SelectedNodes.Remove(driftN0);
                // Now remove driftN1 non-reentrantly even if SelectedNodes and SelectedItems order drifted.
                multiDriftTreeView.SelectedNodes.Remove(driftN1);
                Verify.AreEqual(1, multiDriftTreeView.SelectedNodes.Count);
                Verify.AreEqual(driftN2, multiDriftTreeView.SelectedNodes[0]);
                Verify.AreEqual(1, multiDriftTreeView.SelectedItems.Count);
                Verify.AreEqual(driftN2, multiDriftTreeView.SelectedItems[0]);
                multiDriftTreeView.SelectedNodes.Clear();
                Verify.AreEqual(0, multiDriftTreeView.SelectedNodes.Count);
                Verify.AreEqual(0, multiDriftTreeView.SelectedItems.Count);
            });
        }

        // Scenario: Node mode, Multiple selection, pre-expanded 1(11,12,13), 2(21), 3; select 1, set 11 selected
        //   then unselected, then SelectAll().
        // Expected: AddedItems = 1 + its 3 children; then RemovedItems = [11] only; SelectAll adds all 7 nodes.
        // Failure means: ViewModel::UpdateSelection/SelectAll no longer propagate selection to descendants or
        //   batch Added/RemovedItems into a single TreeView.SelectionChanged.
        [TestMethod]
        public void TreeViewSelectionChangedMultipleMode()
        {
            RunOnUIThread.Execute(() =>
            {
                // input data:
                // - 1
                //   - 11
                //   - 12
                //   - 13
                // - 2
                //   - 21
                // - 3
                TreeViewSelectionChangedEventArgs selectionChangedEventArgs = null;

                var treeView = new TreeView { SelectionMode = TreeViewSelectionMode.Multiple };
                treeView.SelectionChanged += (s, e) =>
                {
                    selectionChangedEventArgs = e;
                };

                var node1 = new TreeViewNode { Content = "1", IsExpanded = true };
                var node11 = new TreeViewNode { Content = "11" };
                var node12 = new TreeViewNode { Content = "12" };
                var node13 = new TreeViewNode { Content = "13" };
                node1.Children.Add(node11);
                node1.Children.Add(node12);
                node1.Children.Add(node13);

                var node2 = new TreeViewNode { Content = "2", IsExpanded = true };
                var node21 = new TreeViewNode { Content = "21" };
                node2.Children.Add(node21);

                var node3 = new TreeViewNode { Content = "3" };

                treeView.RootNodes.Add(node1);
                treeView.RootNodes.Add(node2);
                treeView.RootNodes.Add(node3);
                Content = treeView;
                Content.UpdateLayout();

                var tvi1 = (TreeViewItem)treeView.ContainerFromItem(node1);
                var tvi11 = (TreeViewItem)treeView.ContainerFromItem(node11);
                var tvi12 = (TreeViewItem)treeView.ContainerFromItem(node12);
                var tvi13 = (TreeViewItem)treeView.ContainerFromItem(node13);
                var tvi2 = (TreeViewItem)treeView.ContainerFromItem(node2);
                var tvi21 = (TreeViewItem)treeView.ContainerFromItem(node21);
                var tvi3 = (TreeViewItem)treeView.ContainerFromItem(node3);

                // - 1         selected
                //   - 11      selected
                //   - 12      selected
                //   - 13      selected
                // - 2
                //   - 21
                // - 3
                tvi1.IsSelected = true;

                Verify.IsNotNull(selectionChangedEventArgs);
                Verify.AreEqual(4, selectionChangedEventArgs.AddedItems.Count);
                Verify.IsTrue(selectionChangedEventArgs.AddedItems.Contains(node1));
                Verify.IsTrue(selectionChangedEventArgs.AddedItems.Contains(node11));
                Verify.IsTrue(selectionChangedEventArgs.AddedItems.Contains(node12));
                Verify.IsTrue(selectionChangedEventArgs.AddedItems.Contains(node13));
                Verify.AreEqual(0, selectionChangedEventArgs.RemovedItems.Count);
                selectionChangedEventArgs = null;

                // - 1         selected
                //   - 11
                //   - 12      selected
                //   - 13      selected
                // - 2
                //   - 21
                // - 3
                tvi11.IsSelected = true;
                tvi11.IsSelected = false;

                Verify.IsNotNull(selectionChangedEventArgs);
                Verify.AreEqual(0, selectionChangedEventArgs.AddedItems.Count);
                Verify.AreEqual(1, selectionChangedEventArgs.RemovedItems.Count);
                Verify.IsTrue(selectionChangedEventArgs.RemovedItems.Contains(node11));
                selectionChangedEventArgs = null;

                // - 1         selected
                //   - 11      selected
                //   - 12      selected
                //   - 13      selected
                // - 2         selected
                //   - 21      selected
                // - 3         selected
                treeView.SelectAll();
                Verify.IsNotNull(selectionChangedEventArgs);
                var items = selectionChangedEventArgs.AddedItems.ToList();
                Verify.AreEqual(7, selectionChangedEventArgs.AddedItems.Count);
                Verify.IsTrue(selectionChangedEventArgs.AddedItems.Contains(node1));
                Verify.IsTrue(selectionChangedEventArgs.AddedItems.Contains(node11));
                Verify.IsTrue(selectionChangedEventArgs.AddedItems.Contains(node12));
                Verify.IsTrue(selectionChangedEventArgs.AddedItems.Contains(node13));
                Verify.IsTrue(selectionChangedEventArgs.AddedItems.Contains(node2));
                Verify.IsTrue(selectionChangedEventArgs.AddedItems.Contains(node21));
                Verify.IsTrue(selectionChangedEventArgs.AddedItems.Contains(node3));
                Verify.AreEqual(0, selectionChangedEventArgs.RemovedItems.Count);
            });
        }

        // Scenario: Detached node mode: expanded non-root node with children; Children.Clear(), Remove(last child)
        //   and RemoveAt(0) of the last child, re-expanding between steps.
        // Expected: IsExpanded becomes false each time the node loses its last child.
        // Failure means: TreeViewNodeVector::Clear/RemoveAt (updateIsExpanded) no longer auto-collapse a non-root
        //   parent whose last child is removed.
        [TestMethod]
        public void RemovingLastChildrenSetsIsExpandedToFalse()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeViewRoot = new TreeViewNode();
                var treeViewNode1 = new TreeViewNode();
                var treeViewNode2 = new TreeViewNode();
                var treeViewNode3 = new TreeViewNode();
                var treeViewNode4 = new TreeViewNode();
                var treeViewNode5 = new TreeViewNode();

                // Need root since in TreeView we otherwise 
                // could collapse whole tree and hide it forever
                treeViewRoot.Children.Add(treeViewNode1);

                treeViewNode1.Children.Add(treeViewNode2);
                treeViewNode1.Children.Add(treeViewNode3);
                treeViewNode1.Children.Add(treeViewNode4);
                treeViewNode1.Children.Add(treeViewNode5);

                treeViewNode1.IsExpanded = true;
                Verify.IsTrue(treeViewNode1.IsExpanded);

                treeViewNode1.Children.Clear();
                Verify.IsFalse(treeViewNode1.IsExpanded);

                treeViewNode1.Children.Add(treeViewNode2);
                treeViewNode1.IsExpanded = true;
                Verify.IsTrue(treeViewNode1.IsExpanded);

                treeViewNode1.Children.Remove(treeViewNode2);
                Verify.IsFalse(treeViewNode1.IsExpanded);

                treeViewNode1.Children.Add(treeViewNode2);
                treeViewNode1.IsExpanded = true;
                Verify.IsTrue(treeViewNode1.IsExpanded);

                treeViewNode1.Children.RemoveAt(0);
                Verify.IsFalse(treeViewNode1.IsExpanded);
            });
        }

        // Scenario: Content mode; root container ItemsSource [1,2], expand, RemoveAt both via the data source
        //   (Remove notifications), then Add one back. Regression for GitHub issue #10251.
        // Expected: 0 children with IsExpanded still true and HasChildren false; after Add: 1 child, still
        //   expanded, HasChildren true.
        // Failure means: ItemsSource-driven removals (TreeViewNode::OnItemsSourceChanged/RemoveFromChildrenNodes,
        //   RemoveAt without updateIsExpanded) collapse the parent again (#10251 regression).
        [TestMethod]
        public void RemovingLastChildFromItemsSourcePreservesIsExpanded()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeView = new TreeView();
                var rootData = new ObservableCollection<int> { 0 };
                treeView.ItemsSource = rootData;
                Content = treeView;
                Content.UpdateLayout();

                var tvi = (TreeViewItem)treeView.ContainerFromItem(0);
                var childrenData = new ObservableCollection<int> { 1, 2 };
                tvi.ItemsSource = childrenData;
                Content.UpdateLayout();

                var parentNode = treeView.RootNodes[0];
                Verify.AreEqual(2, (int)parentNode.Children.Count);

                parentNode.IsExpanded = true;
                Verify.IsTrue(parentNode.IsExpanded);
                Verify.IsTrue(parentNode.HasChildren);

                // Remove children one at a time until empty using RemoveAt.
                // This emits Remove (not Reset) notifications on the data source.
                childrenData.RemoveAt(1);
                childrenData.RemoveAt(0);
                Content.UpdateLayout();

                Verify.AreEqual(0, (int)parentNode.Children.Count);
                // Regression: an ItemsSource-driven removal of the last child must
                // not collapse the parent (see GitHub issue #10251).
                Verify.IsTrue(parentNode.IsExpanded);
                // HasChildren (glyph) and IsExpanded (state) are independent: the
                // chevron hides while empty even though the expansion state persists.
                Verify.IsFalse(parentNode.HasChildren);

                // Adding a child back keeps the parent expanded and re-shows the glyph.
                childrenData.Add(3);
                Content.UpdateLayout();
                Verify.AreEqual(1, (int)parentNode.Children.Count);
                Verify.IsTrue(parentNode.IsExpanded);
                Verify.IsTrue(parentNode.HasChildren);
            });
        }

        // Scenario: Default laid-out TreeView; sets TreeView.Background to a green SolidColorBrush.
        // Expected: Inner ListControl background is not green by default and becomes green after the set.
        // Failure means: The default TreeView template no longer TemplateBinds Background onto the TreeViewList.
        [TestMethod]
        public void TreeViewBackgroundTest()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeView = new TreeView();

                Content = treeView;
                Content.UpdateLayout();

                var treeViewList = VisualTreeUtils.FindVisualChildByName(treeView, "ListControl") as TreeViewList;

                // Make sure the TreeViewList does not already have the background color we are using for this test.
                bool testCondition = treeViewList.Background is SolidColorBrush brush && brush.Color == Colors.Green;
                Verify.IsFalse(testCondition, "The default TreeView background color should not match the test color used.");

                // Check if the Background API affects the TreeView control.
                treeView.Background = new SolidColorBrush(Colors.Green);
                Content.UpdateLayout();

                testCondition = treeViewList.Background is SolidColorBrush brush2 && brush2.Color == Colors.Green;
                Verify.IsTrue(testCondition, "The TreeView background UI should have matched the specified test color.");
            });
        }

        // Scenario: Sets SelectedItem on an untemplated TreeView before and after assigning ItemsSource (strings).
        // Expected: No exception; the SelectedItem getter returns the value just set each time.
        // Failure means: TreeView SelectedItem handling (TreeView::OnPropertyChanged) crashes or drops the value
        //   when there is no list control yet.
        [TestMethod]
        public void VerifySettingSelectionDoesNotCrash()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeview = new TreeView();

                var items = new ObservableCollection<string>() { 
                    "Item0", "Item1", "Item2"
                };

                treeview.SelectedItem = items[0];
                Verify.AreEqual(treeview.SelectedItem, items[0]);

                treeview.ItemsSource = items;
                treeview.SelectedItem = items[1];
                Verify.AreEqual(treeview.SelectedItem, items[1]);
            });
        }

        // Scenario: Content mode via XAML (Multiple; ItemTemplate TreeViewItem binding IsExpanded/ItemsSource;
        //   3x3x3 data); adds/removes items via both SelectedItems and SelectedNodes.
        // Expected: After each edit SelectedNodes and SelectedItems match the expected set, incl. whole-subtree
        //   selection of a parent and the parent dropping out when one of its children is deselected.
        // Failure means: SelectedItemsVector/SelectedTreeNodeVector (ViewModel.cpp) no longer keep SelectedItems
        //   and SelectedNodes in sync or propagate selection to descendants/ancestors.
        [TestMethod]
        public void SelectedItemsTest()
        {
            ObservableCollection<TreeViewItemSource> data = null;
            TreeView treeview = null;

            RunOnUIThread.Execute(() =>
            {
                data = CreateItems();

                string treeViewXamlStr = @"
                <TreeView 
                        xmlns=""http://schemas.microsoft.com/winfx/2006/xaml/presentation""
                        xmlns:x=""http://schemas.microsoft.com/winfx/2006/xaml""
                        Name=""DessertTree""
                        SelectionMode=""Multiple""
                        ItemsSource=""{Binding}"">
                    <TreeView.ItemTemplate>
                        <DataTemplate>
                            <TreeViewItem
                                IsExpanded=""True""
                                ItemsSource=""{Binding Children}""
                                Content=""{Binding Content}""/>
                        </DataTemplate>
                    </TreeView.ItemTemplate>
                </TreeView>";

                treeview = XamlReader.Load(treeViewXamlStr) as TreeView;
                treeview.DataContext = data;

                Content = treeview;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Log.Comment("Add 1.1 to SelectedItems");
                treeview.SelectedItems.Add(data[1].Children[1]);
                VerifySelectedNodesAndSelectedItems(treeview, new[] { "1.1", "1.1.0", "1.1.1", "1.1.2" });

                Log.Comment("Add 1.2.1 to SelectedItems");
                treeview.SelectedItems.Add(data[1].Children[2].Children[1]);
                VerifySelectedNodesAndSelectedItems(treeview, new[] { "1.1", "1.1.0", "1.1.1", "1.1.2", "1.2.1" });

                Log.Comment("Add 0.2 to SelectedNodes");
                treeview.SelectedNodes.Add(treeview.RootNodes[0].Children[2]);
                VerifySelectedNodesAndSelectedItems(treeview, new[] { "1.1", "1.1.0", "1.1.1", "1.1.2", "1.2.1", "0.2", "0.2.0", "0.2.1", "0.2.2" });

                Log.Comment("Remove 0.2.1 from SelectedItems");
                treeview.SelectedItems.Remove(data[0].Children[2].Children[1]);
                VerifySelectedNodesAndSelectedItems(treeview, new[] { "1.1", "1.1.0", "1.1.1", "1.1.2", "1.2.1", "0.2.0", "0.2.2" });

                Log.Comment("Remove 1.1 from SelectedNodes");
                treeview.SelectedNodes.Remove(treeview.RootNodes[1].Children[1]);
                VerifySelectedNodesAndSelectedItems(treeview, new[] { "1.2.1", "0.2.0", "0.2.2" });
            });
        }

        // Builds A(A0, A1), B in a sized, laid out TreeView. Must be called on the UI thread.
        private TreeView CreateLaidOutTreeView(
            out TreeViewNode nodeA, out TreeViewNode nodeA0, out TreeViewNode nodeA1, out TreeViewNode nodeB)
        {
            var treeView = new TreeView() { Width = 400, Height = 400 };
            nodeA = new TreeViewNode() { Content = "A" };
            nodeA0 = new TreeViewNode() { Content = "A0" };
            nodeA1 = new TreeViewNode() { Content = "A1" };
            nodeB = new TreeViewNode() { Content = "B" };
            nodeA.Children.Add(nodeA0);
            nodeA.Children.Add(nodeA1);
            treeView.RootNodes.Add(nodeA);
            treeView.RootNodes.Add(nodeB);
            Content = treeView;
            Content.UpdateLayout();
            return treeView;
        }

        private TreeViewItemAutomationPeer GetItemPeer(TreeView treeView, TreeViewNode node)
        {
            var container = treeView.ContainerFromNode(node) as TreeViewItem;
            Verify.IsNotNull(container, "Container should be realized");
            var peer = FrameworkElementAutomationPeer.CreatePeerForElement(container) as TreeViewItemAutomationPeer;
            Verify.IsNotNull(peer, "TreeViewItem should create a TreeViewItemAutomationPeer");
            return peer;
        }

        // Scenario: Node mode A(A0,A1),B laid out; Expand(A); TreeViewItemAutomationPeer for each container.
        // Expected: PositionInSet/SizeOfSet/Level: A 1/2/1, B 2/2/1, A0 1/2/2, A1 2/2/2.
        // Failure means: TreeViewItemAutomationPeer::GetPositionInSetCore/GetSizeOfSetCore/GetLevelCore compute
        //   wrong UIA set/level values.
        [TestMethod]
        public void TreeViewItemPeerReportsPositionSizeAndLevel()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeView = CreateLaidOutTreeView(out var nodeA, out var nodeA0, out var nodeA1, out var nodeB);
                treeView.Expand(nodeA);
                Content.UpdateLayout();

                var peerA = GetItemPeer(treeView, nodeA);
                Verify.AreEqual(1, peerA.GetPositionInSet());
                Verify.AreEqual(2, peerA.GetSizeOfSet());
                Verify.AreEqual(1, peerA.GetLevel());

                var peerB = GetItemPeer(treeView, nodeB);
                Verify.AreEqual(2, peerB.GetPositionInSet());
                Verify.AreEqual(2, peerB.GetSizeOfSet());
                Verify.AreEqual(1, peerB.GetLevel());

                var peerA0 = GetItemPeer(treeView, nodeA0);
                Verify.AreEqual(1, peerA0.GetPositionInSet());
                Verify.AreEqual(2, peerA0.GetSizeOfSet());
                Verify.AreEqual(2, peerA0.GetLevel());

                var peerA1 = GetItemPeer(treeView, nodeA1);
                Verify.AreEqual(2, peerA1.GetPositionInSet());
                Verify.AreEqual(2, peerA1.GetSizeOfSet());
                Verify.AreEqual(2, peerA1.GetLevel());
            });
        }

        // Scenario: Node mode A(A0,A1),B; automation peer for A's container.
        // Expected: ControlType TreeItem, ClassName "Microsoft.UI.Xaml.Controls.TreeViewItem"; the ExpandCollapse
        //   pattern is returned and is the peer itself.
        // Failure means: TreeViewItemAutomationPeer::GetAutomationControlTypeCore/GetClassNameCore/GetPatternCore
        //   regressed.
        [TestMethod]
        public void TreeViewItemPeerIdentity()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeView = CreateLaidOutTreeView(out var nodeA, out var nodeA0, out var nodeA1, out var nodeB);
                var peerA = GetItemPeer(treeView, nodeA);

                Verify.AreEqual(AutomationControlType.TreeItem, peerA.GetAutomationControlType());
                Verify.AreEqual("Microsoft.UI.Xaml.Controls.TreeViewItem", peerA.GetClassName());
                Verify.IsNotNull(peerA.GetPattern(PatternInterface.ExpandCollapse));
                Verify.AreEqual(peerA, peerA.GetPattern(PatternInterface.ExpandCollapse));
            });
        }

        // Scenario: Node mode A(A0,A1),B; AutomationProperties.Name set on B's container.
        // Expected: B's peer GetName() returns "Explicit name".
        // Failure means: TreeViewItemAutomationPeer::GetNameCore no longer prefers an explicit
        //   AutomationProperties.Name over the node content.
        [TestMethod]
        public void TreeViewItemPeerNameUsesExplicitAutomationName()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeView = CreateLaidOutTreeView(out var nodeA, out var nodeA0, out var nodeA1, out var nodeB);
                var containerB = treeView.ContainerFromNode(nodeB) as TreeViewItem;
                AutomationProperties.SetName(containerB, "Explicit name");

                var peerB = GetItemPeer(treeView, nodeB);
                Verify.AreEqual("Explicit name", peerB.GetName());
            });
        }

        // Scenario: Node mode; peers for node "A", a node with null Content and a node with "" Content.
        // Expected: Names "A", "Microsoft.UI.Xaml.Controls.TreeViewNode" (null) and "TreeViewNode" (empty string).
        // Failure means: TreeViewItemAutomationPeer::GetNameCore fallbacks (node string representation, then
        //   "TreeViewNode" for an empty name) regressed.
        [TestMethod]
        public void TreeViewItemPeerNameFallsBackToNodeContent()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeView = CreateLaidOutTreeView(out var nodeA, out var nodeA0, out var nodeA1, out var nodeB);
                var peerA = GetItemPeer(treeView, nodeA);
                Log.Comment("Name for node with string content: '" + peerA.GetName() + "'");
                Verify.AreEqual("A", peerA.GetName());

                // A node without content is presented through its own string representation,
                // which falls back to the node's runtime class name.
                var nullContentNode = new TreeViewNode();
                treeView.RootNodes.Add(nullContentNode);
                // A node whose content is an empty string yields an empty base name, so the peer
                // must use its "TreeViewNode" fallback rather than reporting an empty name.
                var emptyContentNode = new TreeViewNode() { Content = "" };
                treeView.RootNodes.Add(emptyContentNode);
                Content.UpdateLayout();

                var nullContentPeer = GetItemPeer(treeView, nullContentNode);
                Log.Comment("Name for node without content: '" + nullContentPeer.GetName() + "'");
                Verify.AreEqual("Microsoft.UI.Xaml.Controls.TreeViewNode", nullContentPeer.GetName());

                var emptyContentPeer = GetItemPeer(treeView, emptyContentNode);
                Log.Comment("Name for node with empty content: '" + emptyContentPeer.GetName() + "'");
                Verify.AreEqual("TreeViewNode", emptyContentPeer.GetName());
            });
        }

        // Scenario: Node mode A(A0,A1),B; UIA Expand/Collapse on A's peer, then Expand on leaf B's peer.
        // Expected: Collapsed/LeafNode initially; Expand/Collapse toggle A.IsExpanded and the state, raising
        //   Expanding/Collapsed once each with node A; leaf B stays LeafNode.
        // Failure means: TreeViewItemAutomationPeer::Expand/Collapse/ExpandCollapseState no longer drive the node
        //   or raise TreeView Expanding/Collapsed.
        [TestMethod]
        public void TreeViewItemPeerExpandCollapseProvider()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeView = CreateLaidOutTreeView(out var nodeA, out var nodeA0, out var nodeA1, out var nodeB);
                var expandingNodes = new List<TreeViewNode>();
                var collapsedNodes = new List<TreeViewNode>();
                treeView.Expanding += (sender, args) => expandingNodes.Add(args.Node);
                treeView.Collapsed += (sender, args) => collapsedNodes.Add(args.Node);

                var peerA = GetItemPeer(treeView, nodeA);
                var peerB = GetItemPeer(treeView, nodeB);

                Verify.AreEqual(ExpandCollapseState.Collapsed, peerA.ExpandCollapseState);
                Verify.AreEqual(ExpandCollapseState.LeafNode, peerB.ExpandCollapseState);

                peerA.Expand();
                Verify.IsTrue(nodeA.IsExpanded);
                Verify.AreEqual(ExpandCollapseState.Expanded, peerA.ExpandCollapseState);
                Verify.AreEqual(1, expandingNodes.Count);
                Verify.AreEqual(nodeA, expandingNodes[0]);

                peerA.Collapse();
                Verify.IsFalse(nodeA.IsExpanded);
                Verify.AreEqual(ExpandCollapseState.Collapsed, peerA.ExpandCollapseState);
                Verify.AreEqual(1, collapsedNodes.Count);
                Verify.AreEqual(nodeA, collapsedNodes[0]);

                // Expanding a leaf must not change its state.
                peerB.Expand();
                Verify.AreEqual(ExpandCollapseState.LeafNode, peerB.ExpandCollapseState);
            });
        }

        // Scenario: Peer for a standalone TreeViewItem with no owning TreeView; calls Expand and Collapse.
        // Expected: LeafNode, Level -1, PositionInSet 0, SizeOfSet 0; Expand/Collapse are harmless no-ops.
        // Failure means: TreeViewItemAutomationPeer null handling of GetParentTreeView/GetParentListView regressed
        //   (crash or bogus values for orphaned items).
        [TestMethod]
        public void TreeViewItemPeerWithoutTreeViewReportsDefaults()
        {
            RunOnUIThread.Execute(() =>
            {
                var item = new TreeViewItem();
                var peer = FrameworkElementAutomationPeer.CreatePeerForElement(item) as TreeViewItemAutomationPeer;
                Verify.IsNotNull(peer);

                Verify.AreEqual(ExpandCollapseState.LeafNode, peer.ExpandCollapseState);
                Verify.AreEqual(-1, peer.GetLevel());
                Verify.AreEqual(0, peer.GetPositionInSet());
                Verify.AreEqual(0, peer.GetSizeOfSet());

                // These must be harmless no-ops without an owning TreeView.
                peer.Expand();
                peer.Collapse();
                Verify.AreEqual(ExpandCollapseState.LeafNode, peer.ExpandCollapseState);
            });
        }

        // Scenario: Node mode A(A0,A1),B, Single selection; SelectionItem pattern on B's peer: Select, then
        //   RemoveFromSelection.
        // Expected: Pattern/SelectionContainer non-null; IsSelected toggles; SelectedNode = B, SelectedItem set;
        //   both null after removal.
        // Failure means: TreeViewItemAutomationPeer::Select/RemoveFromSelection/IsSelected or
        //   TreeView::OnListControlSelectionChanged no longer update SelectedNode/SelectedItem.
        [TestMethod]
        public void TreeViewItemPeerSelectionItemPatternSingleMode()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeView = CreateLaidOutTreeView(out var nodeA, out var nodeA0, out var nodeA1, out var nodeB);
                treeView.SelectionMode = TreeViewSelectionMode.Single;
                Content.UpdateLayout();

                var peerB = GetItemPeer(treeView, nodeB);
                var selectionItem = peerB.GetPattern(PatternInterface.SelectionItem) as ISelectionItemProvider;
                Verify.IsNotNull(selectionItem);
                Verify.IsNotNull(selectionItem.SelectionContainer);
                Verify.IsFalse(selectionItem.IsSelected);

                selectionItem.Select();
                Verify.IsTrue(selectionItem.IsSelected);
                Verify.AreEqual(nodeB, treeView.SelectedNode);
                Verify.IsNotNull(treeView.SelectedItem, "SelectedItem should be updated by OnListControlSelectionChanged");
                Verify.IsTrue(treeView.SelectedItem == nodeB || (treeView.SelectedItem as string) == "B",
                    "SelectedItem should reflect the selected node or its content");

                selectionItem.RemoveFromSelection();
                Verify.IsFalse(selectionItem.IsSelected);
                Verify.IsNull(treeView.SelectedNode);
                Verify.IsNull(treeView.SelectedItem, "SelectedItem should be cleared after RemoveFromSelection");
            });
        }

        // Scenario: Node mode A(A0,A1),B, Multiple selection; Invoke pattern on A0's peer (what Voice Access "click A0" does).
        // Expected: ItemInvoked is raised once for A0, the selection does not change, and A0 has Keyboard focus so its
        //   focus rectangle is drawn. A following Space then toggles A0's selection on the visible item (ADO 62851374).
        // Failure means: TreeViewItemAutomationPeer's Invoke pattern leaves the invoked item with Pointer focus (no focus
        //   rectangle), or no longer forwards to the ListView invoke (ItemInvoked/selection behavior changed).
        [TestMethod]
        public void TreeViewItemPeerInvokeGivesKeyboardFocus()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeView = CreateLaidOutTreeView(out var nodeA, out var nodeA0, out var nodeA1, out var nodeB);
                treeView.SelectionMode = TreeViewSelectionMode.Multiple;
                treeView.Expand(nodeA);
                Content.UpdateLayout();

                var invoked = new List<object>();
                treeView.ItemInvoked += (sender, args) => invoked.Add(args.InvokedItem);

                var invokeProvider = GetItemPeer(treeView, nodeA0).GetPattern(PatternInterface.Invoke) as IInvokeProvider;
                Verify.IsNotNull(invokeProvider, "TreeViewItem peer should expose the Invoke pattern");
                invokeProvider.Invoke();

                var container = treeView.ContainerFromNode(nodeA0) as TreeViewItem;
                Verify.AreEqual(1, invoked.Count, "ItemInvoked should be raised once");
                Verify.AreEqual(nodeA0, invoked[0]);
                Verify.AreEqual(0, treeView.SelectedNodes.Count, "Invoke should not change the selection");
                Verify.AreEqual(FocusState.Keyboard, container.FocusState, "The invoked item should have Keyboard focus");
            });
        }

        // Scenario: Node mode A(A0,A1),B, Multiple selection, with an ItemInvoked handler that moves focus to a Button
        //   outside the TreeView; Invoke pattern on B's peer.
        // Expected: the Button keeps focus; B is not focused.
        // Failure means: the TreeViewItem Invoke pattern takes focus back after the app's ItemInvoked handler moved it.
        [TestMethod]
        public void TreeViewItemPeerInvokeKeepsFocusMovedByItemInvoked()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeView = new TreeView() { Width = 400, Height = 300, SelectionMode = TreeViewSelectionMode.Multiple };
                var nodeA = new TreeViewNode() { Content = "A" };
                var nodeB = new TreeViewNode() { Content = "B" };
                treeView.RootNodes.Add(nodeA);
                treeView.RootNodes.Add(nodeB);
                var otherButton = new Button() { Content = "Other" };
                var panel = new StackPanel();
                panel.Children.Add(otherButton);
                panel.Children.Add(treeView);
                Content = panel;
                Content.UpdateLayout();

                treeView.ItemInvoked += (sender, args) => otherButton.Focus(FocusState.Programmatic);

                var invokeProvider = GetItemPeer(treeView, nodeB).GetPattern(PatternInterface.Invoke) as IInvokeProvider;
                invokeProvider.Invoke();

                Verify.AreNotEqual(FocusState.Unfocused, otherButton.FocusState, "The Button focused by ItemInvoked should keep focus");
                Verify.AreEqual(FocusState.Unfocused, (treeView.ContainerFromNode(nodeB) as TreeViewItem).FocusState);
            });
        }

        // Scenario: Node mode A(A0,A1),B, Multiple selection; AddToSelection on A and B, RemoveFromSelection on A.
        // Expected: SelectedNodes contains A and B, both IsSelected; after removal only B remains selected.
        // Failure means: TreeViewItemAutomationPeer::AddToSelection/RemoveFromSelection (UpdateSelection) no
        //   longer edit TreeView.SelectedNodes in multi-select mode.
        [TestMethod]
        public void TreeViewItemPeerSelectionItemPatternMultipleMode()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeView = CreateLaidOutTreeView(out var nodeA, out var nodeA0, out var nodeA1, out var nodeB);
                treeView.SelectionMode = TreeViewSelectionMode.Multiple;
                Content.UpdateLayout();

                var selectionA = GetItemPeer(treeView, nodeA).GetPattern(PatternInterface.SelectionItem) as ISelectionItemProvider;
                var selectionB = GetItemPeer(treeView, nodeB).GetPattern(PatternInterface.SelectionItem) as ISelectionItemProvider;
                Verify.IsNotNull(selectionA);
                Verify.IsNotNull(selectionB);

                selectionA.AddToSelection();
                selectionB.AddToSelection();
                Verify.IsTrue(treeView.SelectedNodes.Contains(nodeA));
                Verify.IsTrue(treeView.SelectedNodes.Contains(nodeB));
                Verify.IsTrue(selectionA.IsSelected);
                Verify.IsTrue(selectionB.IsSelected);

                selectionA.RemoveFromSelection();
                Verify.IsFalse(treeView.SelectedNodes.Contains(nodeA));
                Verify.IsTrue(treeView.SelectedNodes.Contains(nodeB));
                Verify.IsFalse(selectionA.IsSelected);
            });
        }

        // Scenario: Node mode A(A0,A1),B with SelectionMode None; queries the SelectionItem pattern on A's peer.
        // Expected: GetPattern(SelectionItem) returns null.
        // Failure means: TreeViewItemAutomationPeer::GetPatternCore exposes SelectionItem while selection is
        //   disabled.
        [TestMethod]
        public void TreeViewItemPeerHasNoSelectionItemPatternWhenSelectionModeIsNone()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeView = CreateLaidOutTreeView(out var nodeA, out var nodeA0, out var nodeA1, out var nodeB);
                treeView.SelectionMode = TreeViewSelectionMode.None;
                Content.UpdateLayout();

                var peerA = GetItemPeer(treeView, nodeA);
                var pattern = peerA.GetPattern(PatternInterface.SelectionItem);
                Log.Comment("SelectionItem pattern with SelectionMode=None: " + (pattern == null ? "null" : pattern.GetType().Name));
                Verify.IsNull(pattern);
            });
        }

        // Scenario: Node mode A(A0,A1),B; TreeViewListAutomationPeer for the inner ListControl.
        // Expected: ControlType is Tree and a DropTarget pattern is exposed.
        // Failure means: TreeViewListAutomationPeer::GetAutomationControlTypeCore/GetPatternCore regressed.
        [TestMethod]
        public void TreeViewListPeerReportsTreeControlType()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeView = CreateLaidOutTreeView(out var nodeA, out var nodeA0, out var nodeA1, out var nodeB);
                var listControl = VisualTreeUtils.FindVisualChildByName(treeView, "ListControl") as TreeViewList;
                var listPeer = FrameworkElementAutomationPeer.CreatePeerForElement(listControl) as TreeViewListAutomationPeer;
                Verify.IsNotNull(listPeer);
                Verify.AreEqual(AutomationControlType.Tree, listPeer.GetAutomationControlType());
                Verify.IsNotNull(listPeer.GetPattern(PatternInterface.DropTarget));
            });
        }

        // Scenario: Node mode A(A0,A1),B, Multiple selection; Selection pattern on the list peer; B added to
        //   SelectedNodes.
        // Expected: CanSelectMultiple true, IsSelectionRequired false, GetSelection() returns no elements.
        // Failure means: TreeViewListAutomationPeer::CanSelectMultiple/IsMultiselect/IsSelectionRequired/
        //   GetSelection regressed.
        [TestMethod]
        public void TreeViewListPeerSelectionPatternMultipleMode()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeView = CreateLaidOutTreeView(out var nodeA, out var nodeA0, out var nodeA1, out var nodeB);
                treeView.SelectionMode = TreeViewSelectionMode.Multiple;
                Content.UpdateLayout();

                var listControl = VisualTreeUtils.FindVisualChildByName(treeView, "ListControl") as TreeViewList;
                var listPeer = FrameworkElementAutomationPeer.CreatePeerForElement(listControl);
                var selection = listPeer.GetPattern(PatternInterface.Selection) as ISelectionProvider;
                Verify.IsNotNull(selection);
                Verify.IsTrue(selection.CanSelectMultiple);
                Verify.IsFalse(selection.IsSelectionRequired);

                // The selected items may be collapsed or virtualized, so the peer reports none.
                treeView.SelectedNodes.Add(nodeB);
                var selected = selection.GetSelection();
                Verify.AreEqual(0, selected == null ? 0 : selected.Length);
            });
        }

        // Scenario: Node mode A(A0,A1),B, Single selection; Selection pattern on the list peer.
        // Expected: CanSelectMultiple false and IsSelectionRequired false.
        // Failure means: TreeViewListAutomationPeer::CanSelectMultiple/IsMultiselect misreport the selection mode.
        [TestMethod]
        public void TreeViewListPeerCannotSelectMultipleInSingleMode()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeView = CreateLaidOutTreeView(out var nodeA, out var nodeA0, out var nodeA1, out var nodeB);
                treeView.SelectionMode = TreeViewSelectionMode.Single;
                Content.UpdateLayout();

                var listControl = VisualTreeUtils.FindVisualChildByName(treeView, "ListControl") as TreeViewList;
                var listPeer = FrameworkElementAutomationPeer.CreatePeerForElement(listControl);
                var selection = listPeer.GetPattern(PatternInterface.Selection) as ISelectionProvider;
                Verify.IsNotNull(selection);
                Verify.IsFalse(selection.CanSelectMultiple);
                Verify.IsFalse(selection.IsSelectionRequired);
            });
        }

        // Scenario: Node mode A(A0,A1),B; TreeViewItemDataAutomationPeers for A and B on the list peer;
        //   Expand/Collapse through A's data peer.
        // Expected: ExpandCollapse pattern exposed; A Collapsed / B LeafNode; Expand/Collapse update A.IsExpanded
        //   and the reported state.
        // Failure means: TreeViewItemDataAutomationPeer::Expand/Collapse/ExpandCollapseState no longer forward to
        //   the realized item's TreeViewItemAutomationPeer.
        [TestMethod]
        public void TreeViewListPeerCreatesDataPeersThatForwardExpandCollapse()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeView = CreateLaidOutTreeView(out var nodeA, out var nodeA0, out var nodeA1, out var nodeB);
                var listControl = VisualTreeUtils.FindVisualChildByName(treeView, "ListControl") as TreeViewList;
                var listPeer = FrameworkElementAutomationPeer.CreatePeerForElement(listControl) as TreeViewListAutomationPeer;

                var dataPeerA = new TreeViewItemDataAutomationPeer(nodeA, listPeer);
                var dataPeerB = new TreeViewItemDataAutomationPeer(nodeB, listPeer);
                Verify.IsNotNull(dataPeerA.GetPattern(PatternInterface.ExpandCollapse));

                Verify.AreEqual(ExpandCollapseState.Collapsed, dataPeerA.ExpandCollapseState);
                Verify.AreEqual(ExpandCollapseState.LeafNode, dataPeerB.ExpandCollapseState);

                dataPeerA.Expand();
                Verify.IsTrue(nodeA.IsExpanded);
                Verify.AreEqual(ExpandCollapseState.Expanded, dataPeerA.ExpandCollapseState);

                dataPeerA.Collapse();
                Verify.IsFalse(nodeA.IsExpanded);
                Verify.AreEqual(ExpandCollapseState.Collapsed, dataPeerA.ExpandCollapseState);
            });
        }

        // Scenario: Node mode, A collapsed so A0 has no container; data peer for A0; reads ExpandCollapseState,
        //   calls Expand and Collapse.
        // Expected: Each throws UIA_E_ELEMENTNOTENABLED (0x80040200) and A0 stays collapsed.
        // Failure means: TreeViewItemDataAutomationPeer::GetTreeViewItemAutomationPeer no longer throws for
        //   unrealized items (null deref or silent success instead).
        [TestMethod]
        public void TreeViewDataPeerForUnrealizedItemThrowsElementNotEnabled()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeView = CreateLaidOutTreeView(out var nodeA, out var nodeA0, out var nodeA1, out var nodeB);
                var listControl = VisualTreeUtils.FindVisualChildByName(treeView, "ListControl") as TreeViewList;
                var listPeer = FrameworkElementAutomationPeer.CreatePeerForElement(listControl) as TreeViewListAutomationPeer;

                // A0 is not realized because A is collapsed.
                Verify.IsNull(treeView.ContainerFromNode(nodeA0));
                var dataPeer = new TreeViewItemDataAutomationPeer(nodeA0, listPeer);

                const int UIA_E_ELEMENTNOTENABLED = unchecked((int)0x80040200);
                int hr = 0;
                try
                {
                    var state = dataPeer.ExpandCollapseState;
                }
                catch (Exception e)
                {
                    hr = e.HResult;
                }
                Verify.AreEqual(UIA_E_ELEMENTNOTENABLED, hr);

                hr = 0;
                try
                {
                    dataPeer.Expand();
                }
                catch (Exception e)
                {
                    hr = e.HResult;
                }
                Verify.AreEqual(UIA_E_ELEMENTNOTENABLED, hr);
                Verify.IsFalse(nodeA0.IsExpanded);

                hr = 0;
                try
                {
                    dataPeer.Collapse();
                }
                catch (Exception e)
                {
                    hr = e.HResult;
                }
                Verify.AreEqual(UIA_E_ELEMENTNOTENABLED, hr);
                Verify.IsFalse(nodeA0.IsExpanded);
            });
        }

        // Scenario: Node mode A(A0,A1),B; TreeView.Expand(A) then Collapse(A).
        // Expected: Expanding and Collapsed fire exactly once each; args.Node is A and args.Item is "A" (Content).
        // Failure means: TreeView::OnNodeExpanding/OnNodeCollapsed or the event args' Node/Item regressed in
        //   node mode.
        [TestMethod]
        public void TreeViewExpandingAndCollapsedEventArgsExposeNodeAndItemInNodeMode()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeView = CreateLaidOutTreeView(out var nodeA, out var nodeA0, out var nodeA1, out var nodeB);
                TreeViewExpandingEventArgs expandingArgs = null;
                TreeViewCollapsedEventArgs collapsedArgs = null;
                int expandingCount = 0;
                int collapsedCount = 0;
                treeView.Expanding += (sender, args) => { expandingArgs = args; expandingCount++; };
                treeView.Collapsed += (sender, args) => { collapsedArgs = args; collapsedCount++; };

                treeView.Expand(nodeA);
                Verify.AreEqual(1, expandingCount);
                Verify.AreEqual(0, collapsedCount);
                Verify.AreEqual(nodeA, expandingArgs.Node);
                Verify.AreEqual("A", expandingArgs.Item as string);

                treeView.Collapse(nodeA);
                Verify.AreEqual(1, expandingCount);
                Verify.AreEqual(1, collapsedCount);
                Verify.AreEqual(nodeA, collapsedArgs.Node);
                Verify.AreEqual("A", collapsedArgs.Item as string);
            });
        }

        // Scenario: Content mode (ItemsSource = CreateTreeViewItemsSource()); Expand then Collapse RootNodes[0].
        // Expected: Expanding/Collapsed args.Node is the root node and args.Item is the data item items[0].
        // Failure means: TreeViewExpandingEventArgs::Item/TreeViewCollapsedEventArgs::Item no longer return the
        //   data item in content mode.
        [TestMethod]
        public void TreeViewExpandingAndCollapsedEventArgsExposeDataItemInContentMode()
        {
            RunOnUIThread.Execute(() =>
            {
                var items = CreateTreeViewItemsSource();
                var treeView = new TreeView() { Width = 400, Height = 400, ItemsSource = items };
                Content = treeView;
                Content.UpdateLayout();

                TreeViewExpandingEventArgs expandingArgs = null;
                TreeViewCollapsedEventArgs collapsedArgs = null;
                treeView.Expanding += (sender, args) => expandingArgs = args;
                treeView.Collapsed += (sender, args) => collapsedArgs = args;

                var node = treeView.RootNodes[0];
                treeView.Expand(node);
                Verify.IsNotNull(expandingArgs);
                Verify.AreEqual(node, expandingArgs.Node);
                Verify.AreEqual(items[0], expandingArgs.Item);

                treeView.Collapse(node);
                Verify.IsNotNull(collapsedArgs);
                Verify.AreEqual(node, collapsedArgs.Node);
                Verify.AreEqual(items[0], collapsedArgs.Item);
            });
        }

        // Scenario: Node mode A(A0,A1),B; TreeView.Expand(A) then Collapse(A).
        // Expected: Node and container IsExpanded track; ExpandedGlyphVisibility/CollapsedGlyphVisibility in
        //   TreeViewItemTemplateSettings swap Visible/Collapsed.
        // Failure means: TreeView::OnNodeExpanding/OnNodeCollapsed or TreeViewItem::OnPropertyChanged(IsExpanded)
        //   no longer sync container state and glyph visibility.
        [TestMethod]
        public void TreeViewExpandCollapseUpdatesContainerAndGlyphVisibility()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeView = CreateLaidOutTreeView(out var nodeA, out var nodeA0, out var nodeA1, out var nodeB);
                var containerA = treeView.ContainerFromNode(nodeA) as TreeViewItem;
                Verify.IsFalse(containerA.IsExpanded);

                treeView.Expand(nodeA);
                Verify.IsTrue(nodeA.IsExpanded);
                Verify.IsTrue(containerA.IsExpanded);
                Verify.AreEqual(Visibility.Visible, containerA.TreeViewItemTemplateSettings.ExpandedGlyphVisibility);
                Verify.AreEqual(Visibility.Collapsed, containerA.TreeViewItemTemplateSettings.CollapsedGlyphVisibility);

                treeView.Collapse(nodeA);
                Verify.IsFalse(nodeA.IsExpanded);
                Verify.IsFalse(containerA.IsExpanded);
                Verify.AreEqual(Visibility.Collapsed, containerA.TreeViewItemTemplateSettings.ExpandedGlyphVisibility);
                Verify.AreEqual(Visibility.Visible, containerA.TreeViewItemTemplateSettings.CollapsedGlyphVisibility);
            });
        }

        // Scenario: Node mode A(A0,A1),B; cycles TreeView.SelectionMode Single -> Multiple -> None -> Single.
        // Expected: ListControl.SelectionMode is Single, None, None, Single (multi-select is done by TreeView).
        // Failure means: TreeView::UpdateItemsSelectionMode maps TreeViewSelectionMode to the wrong
        //   ListViewSelectionMode.
        [TestMethod]
        public void TreeViewSelectionModeChangeUpdatesListControlSelectionMode()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeView = CreateLaidOutTreeView(out var nodeA, out var nodeA0, out var nodeA1, out var nodeB);
                var listControl = VisualTreeUtils.FindVisualChildByName(treeView, "ListControl") as TreeViewList;

                treeView.SelectionMode = TreeViewSelectionMode.Single;
                Verify.AreEqual(ListViewSelectionMode.Single, listControl.SelectionMode);

                // Multi-select is implemented by TreeView itself, so the list stays unselectable.
                treeView.SelectionMode = TreeViewSelectionMode.Multiple;
                Verify.AreEqual(ListViewSelectionMode.None, listControl.SelectionMode);

                treeView.SelectionMode = TreeViewSelectionMode.None;
                Verify.AreEqual(ListViewSelectionMode.None, listControl.SelectionMode);

                treeView.SelectionMode = TreeViewSelectionMode.Single;
                Verify.AreEqual(ListViewSelectionMode.Single, listControl.SelectionMode);
            });
        }

        // Scenario: Content mode, Single selection; sets SelectedItem = items[1], then items[0].
        // Expected: SelectedItem round-trips; SelectedNode is the matching root node; SelectedItems has 1 entry.
        // Failure means: TreeView::OnPropertyChanged(SelectedItem)/UpdateSelection no longer map the data item to
        //   its node and select it.
        [TestMethod]
        public void TreeViewSelectedItemPropertySelectsMatchingNode()
        {
            RunOnUIThread.Execute(() =>
            {
                var items = CreateTreeViewItemsSource();
                var treeView = new TreeView() { Width = 400, Height = 400, ItemsSource = items };
                treeView.SelectionMode = TreeViewSelectionMode.Single;
                Content = treeView;
                Content.UpdateLayout();

                treeView.SelectedItem = items[1];
                Verify.AreEqual(items[1], treeView.SelectedItem);
                Verify.AreEqual(treeView.RootNodes[1], treeView.SelectedNode);
                Verify.AreEqual(1, treeView.SelectedItems.Count);
                Verify.AreEqual(items[1], treeView.SelectedItems[0]);

                treeView.SelectedItem = items[0];
                Verify.AreEqual(treeView.RootNodes[0], treeView.SelectedNode);
                Verify.AreEqual(1, treeView.SelectedItems.Count);
            });
        }

        // Scenario: Content mode (item template TreeViewItem with ItemsSource and Content bindings): Big(Big.0..Big.29)
        //   collapsed, then Small(Small.0..Small.2) expanded. SelectedItem = a visible item (Small.1), an item inside
        //   the collapsed Big (Big.20), a root item (Big), then null.
        // Expected: each time SelectedNode is the node of that item and SelectedItems holds only it; null clears.
        // Failure means: ViewModel::GetAssociatedNode (the item to node lookup of content mode, now visible rows first
        //   and then the whole tree) returns a wrong node or none, for visible or for hidden items.
        [TestMethod]
        public void TreeViewSelectedItemFindsVisibleAndHiddenItemsInContentMode()
        {
            TreeView treeView = null;
            TreeViewItemSource big = null, small = null;
            RunOnUIThread.Execute(() =>
            {
                big = new TreeViewItemSource() { Content = "Big" };
                for (int i = 0; i < 30; i++)
                {
                    big.Children.Add(new TreeViewItemSource() { Content = "Big." + i });
                }
                small = new TreeViewItemSource() { Content = "Small" };
                for (int i = 0; i < 3; i++)
                {
                    small.Children.Add(new TreeViewItemSource() { Content = "Small." + i });
                }

                treeView = XamlReader.Load(@"
                    <TreeView xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                              Width='400' Height='400' ItemsSource='{Binding}'>
                        <TreeView.ItemTemplate>
                            <DataTemplate>
                                <TreeViewItem ItemsSource='{Binding Children}' Content='{Binding Content}'/>
                            </DataTemplate>
                        </TreeView.ItemTemplate>
                    </TreeView>") as TreeView;
                treeView.DataContext = new ObservableCollection<TreeViewItemSource>() { big, small };
                Content = treeView;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                treeView.Expand(treeView.RootNodes[1]);
                Content.UpdateLayout();
                var listControl = VisualTreeUtils.FindVisualChildByName(treeView, "ListControl") as TreeViewList;
                Verify.AreEqual(5, listControl.Items.Count, "Rows: Big, Small and Small's 3 children");
                Verify.AreEqual(30, treeView.RootNodes[0].Children.Count, "Big's nodes exist while it is collapsed");

                treeView.SelectedItem = small.Children[1];
                Verify.AreEqual(treeView.RootNodes[1].Children[1], treeView.SelectedNode, "Visible item");
                Verify.AreEqual(1, treeView.SelectedItems.Count);
                Verify.AreEqual(small.Children[1], treeView.SelectedItems[0]);

                treeView.SelectedItem = big.Children[20];
                Verify.AreEqual(treeView.RootNodes[0].Children[20], treeView.SelectedNode, "Item inside a collapsed node");
                Verify.AreEqual(1, treeView.SelectedItems.Count);

                treeView.SelectedItem = big;
                Verify.AreEqual(treeView.RootNodes[0], treeView.SelectedNode, "Root item");
                Verify.AreEqual(1, treeView.SelectedNodes.Count);

                treeView.SelectedItem = null;
                Verify.IsNull(treeView.SelectedNode);
                Verify.AreEqual(0, treeView.SelectedItems.Count);
            });
        }

        // Scenario: Content mode: Hidden(shared) collapsed, then Shown(shared) expanded, where both children are the same
        //   item object. SelectedItem = shared.
        // Expected: SelectedNode is the visible node under Shown, not the hidden node under Hidden that comes first in
        //   tree order.
        // Failure means: the item to node lookup of content mode (ViewModel::GetAssociatedNode) searched the whole tree
        //   first instead of the visible rows. That search walks every collapsed node before a visible item, which makes
        //   selecting by item slow in large trees, and selects a row the user cannot see.
        [TestMethod]
        public void TreeViewSelectedItemPrefersTheVisibleNodeOfAnItemInContentMode()
        {
            TreeView treeView = null;
            TreeViewItemSource shared = null;
            RunOnUIThread.Execute(() =>
            {
                shared = new TreeViewItemSource() { Content = "Shared" };
                var hidden = new TreeViewItemSource() { Content = "Hidden" };
                hidden.Children.Add(shared);
                var shown = new TreeViewItemSource() { Content = "Shown" };
                shown.Children.Add(shared);

                treeView = XamlReader.Load(@"
                    <TreeView xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                              Width='400' Height='400' ItemsSource='{Binding}'>
                        <TreeView.ItemTemplate>
                            <DataTemplate>
                                <TreeViewItem ItemsSource='{Binding Children}' Content='{Binding Content}'/>
                            </DataTemplate>
                        </TreeView.ItemTemplate>
                    </TreeView>") as TreeView;
                treeView.DataContext = new ObservableCollection<TreeViewItemSource>() { hidden, shown };
                Content = treeView;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                treeView.Expand(treeView.RootNodes[1]);
                Content.UpdateLayout();
                Verify.IsFalse(treeView.RootNodes[0].IsExpanded, "Hidden stays collapsed");
                Verify.AreEqual(1, treeView.RootNodes[0].Children.Count, "Hidden's node for the shared item exists");

                treeView.SelectedItem = shared;
                Verify.AreEqual(treeView.RootNodes[1].Children[0], treeView.SelectedNode, "The visible node is selected");
                Verify.AreEqual(1, treeView.SelectedItems.Count);
                Verify.AreEqual(shared, treeView.SelectedItems[0]);
            });
        }

        // Scenario: ICustomPropertyProvider (and IStringable) on nodes with string, null, int, nested-node, Uri
        //   and SolidColorBrush Content.
        // Expected: Content string/"42"/inner node's string/Uri text; null and brush fall back to the full type
        //   name; Type.Name "TreeViewNode"; GetCustomProperty/GetIndexedProperty return null.
        // Failure means: TreeViewNode::GetStringRepresentation/GetContentAsString/ToString/Type/GetCustomProperty
        //   regressed.
        [TestMethod]
        public void TreeViewNodeStringRepresentationUsesContent()
        {
            RunOnUIThread.Execute(() =>
            {
                var textNode = new TreeViewNode() { Content = "Node" };
                var provider = textNode as Microsoft.UI.Xaml.Data.ICustomPropertyProvider;
                Verify.IsNotNull(provider);
                Verify.AreEqual("Node", provider.GetStringRepresentation());
                Verify.AreEqual("TreeViewNode", provider.Type.Name);

                // Without content the node falls back to its full type name; non-string content is stringified.
                var emptyNode = new TreeViewNode();
                Verify.AreEqual("Microsoft.UI.Xaml.Controls.TreeViewNode",
                    (emptyNode as Microsoft.UI.Xaml.Data.ICustomPropertyProvider).GetStringRepresentation());

                var numberNode = new TreeViewNode() { Content = 42 };
                Verify.AreEqual("42",
                    (numberNode as Microsoft.UI.Xaml.Data.ICustomPropertyProvider).GetStringRepresentation());

                Verify.IsNull(provider.GetCustomProperty("Content"));
                Verify.IsNull(provider.GetIndexedProperty("Item", typeof(int)));

                // Content that is itself an ICustomPropertyProvider (another node) supplies its own representation.
                var outerNode = new TreeViewNode() { Content = new TreeViewNode() { Content = "Inner" } };
                Verify.AreEqual("Inner", (outerNode as Microsoft.UI.Xaml.Data.ICustomPropertyProvider).GetStringRepresentation());
                Verify.AreEqual("Inner", ((global::Windows.Foundation.IStringable)outerNode).ToString());

                // A System.Uri is marshaled as a native Windows.Foundation.Uri, which is IStringable.
                const string uriText = "https://www.example.com/path";
                var uriNode = new TreeViewNode() { Content = new Uri(uriText) };
                Verify.AreEqual(uriText, (uriNode as Microsoft.UI.Xaml.Data.ICustomPropertyProvider).GetStringRepresentation());
                Verify.AreEqual(uriText, ((global::Windows.Foundation.IStringable)uriNode).ToString());

                // Native content that is neither a provider, IStringable nor a string falls back to the node's type name.
                var brushNode = new TreeViewNode() { Content = new SolidColorBrush(Colors.Red) };
                Verify.AreEqual("Microsoft.UI.Xaml.Controls.TreeViewNode",
                    (brushNode as Microsoft.UI.Xaml.Data.ICustomPropertyProvider).GetStringRepresentation());
                Verify.AreEqual("Microsoft.UI.Xaml.Controls.TreeViewNode", ((global::Windows.Foundation.IStringable)brushNode).ToString());
            });
        }

        // Scenario: Detached parent with one child; Children.RemoveAt(1) (past the end).
        // Expected: Throws ArgumentOutOfRangeException; Count stays 1; child's Parent and Depth (0) unchanged.
        // Failure means: TreeViewNodeVector::RemoveAt no longer rejects an out-of-range index before detaching
        //   or mutating children.
        [TestMethod]
        public void TreeViewNodeChildrenRemoveAtOutOfRangeThrowsAndLeavesChildrenIntact()
        {
            RunOnUIThread.Execute(() =>
            {
                var parent = new TreeViewNode();
                var child = new TreeViewNode();
                parent.Children.Add(child);

                Exception thrown = null;
                try
                {
                    parent.Children.RemoveAt(1);
                }
                catch (Exception e)
                {
                    thrown = e;
                }

                Verify.IsNotNull(thrown, "RemoveAt past the end must throw");
                Log.Comment("RemoveAt(1) threw " + thrown.GetType().FullName + " HResult=0x" + thrown.HResult.ToString("X8"));
                Verify.IsTrue(thrown is ArgumentOutOfRangeException, "RemoveAt past the end must report an out-of-range index");
                Verify.AreEqual(1, parent.Children.Count);
                Verify.AreEqual(parent, child.Parent);
                Verify.AreEqual(0, child.Depth);
            });
        }

        // Scenario: Detached parent with two children; Children[0] = replacement.
        // Expected: Count 2, order [replacement, second]; replacement Parent = parent, Depth 0; old child Parent
        //   null, Depth -1.
        // Failure means: TreeViewNodeVector::SetAt no longer detaches the old child and reparents the new one.
        [TestMethod]
        public void TreeViewNodeChildrenSetAtReplacesChildAndReparents()
        {
            RunOnUIThread.Execute(() =>
            {
                var parent = new TreeViewNode();
                var first = new TreeViewNode() { Content = "first" };
                var second = new TreeViewNode() { Content = "second" };
                var replacement = new TreeViewNode() { Content = "replacement" };
                parent.Children.Add(first);
                parent.Children.Add(second);

                parent.Children[0] = replacement;

                Verify.AreEqual(2, parent.Children.Count);
                Verify.AreEqual(replacement, parent.Children[0]);
                Verify.AreEqual(second, parent.Children[1]);
                Verify.AreEqual(parent, replacement.Parent);
                Verify.AreEqual(0, replacement.Depth);
                Verify.IsNull(first.Parent);
                Verify.AreEqual(-1, first.Depth);
            });
        }

        // Scenario: Detached root > expanded parent with two children; parent.Children.Clear().
        // Expected: Count 0; both children Parent null; child1 Depth -1; parent HasChildren and IsExpanded false.
        // Failure means: TreeViewNodeVector::Clear no longer detaches children (put_ParentImpl/UpdateDepth) or
        //   collapses the non-root parent, or UpdateHasChildren is stale.
        [TestMethod]
        public void TreeViewNodeChildrenClearDetachesAllChildren()
        {
            RunOnUIThread.Execute(() =>
            {
                var root = new TreeViewNode();
                var parent = new TreeViewNode();
                var child1 = new TreeViewNode();
                var child2 = new TreeViewNode();
                root.Children.Add(parent);
                parent.Children.Add(child1);
                parent.Children.Add(child2);
                parent.IsExpanded = true;

                parent.Children.Clear();

                Verify.AreEqual(0, parent.Children.Count);
                Verify.IsNull(child1.Parent);
                Verify.IsNull(child2.Parent);
                Verify.AreEqual(-1, child1.Depth);
                Verify.IsFalse(parent.HasChildren);
                Verify.IsFalse(parent.IsExpanded);
            });
        }

        // Scenario: Node mode R (no children, HasUnrealizedChildren); a TreeView.Expanding handler fills the node it
        //   expands with Children.ReplaceAll (through the native IVector; C#'s IList has no ReplaceAll), as lazy loading
        //   does. The test expands R.
        // Expected: the handler runs once; R stays expanded with children a,b; rows R,a,b.
        // Failure means: TreeViewNodeVector::ReplaceAll again drops the children of a node without children, or it
        //   replaces the inner vector of an expanded node, whose Reset makes TreeView collapse and expand the node again
        //   and call the handler again while the node is still empty.
        [TestMethod]
        public void TreeViewNodeChildrenReplaceAllFillsNodeInExpanding()
        {
            TreeView treeView = null;
            TreeViewNode root = null;
            int expandingCount = 0;
            RunOnUIThread.Execute(() =>
            {
                root = new TreeViewNode() { Content = "R", HasUnrealizedChildren = true };
                treeView = ShowTreeView(root);
                treeView.Expanding += (sender, args) =>
                {
                    // Stop after a few calls, so that a handler called again and again fails the test instead of
                    // overflowing the stack.
                    if (++expandingCount < 5 && args.Node.Children.Count == 0)
                    {
                        Verify.AreEqual(0, NativeTreeViewNodeVector.ReplaceAll(args.Node.Children, MakeNode("a"), MakeNode("b")),
                            "ReplaceAll HRESULT");
                        args.Node.HasUnrealizedChildren = false;
                    }
                };
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() => root.IsExpanded = true);
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(1, expandingCount, "Expanding is raised once");
                Verify.IsTrue(root.IsExpanded);
                Verify.AreEqual("a,b", String.Join(",", root.Children.Select(n => n.Content as string)));
                var listControl = VisualTreeUtils.FindVisualChildByName(treeView, "ListControl") as TreeViewList;
                Verify.AreEqual("R,a,b", GetFlattenedContent(listControl));
            });
        }
        // Scenario: Detached nodes: mid(leaf) is added under root, then removed from root.
        // Expected: leaf Depth 0 -> 1 when mid is attached and back to 0 when detached; mid Depth -1 and Parent
        //   null; leaf.Parent stays mid.
        // Failure means: TreeViewNode::UpdateDepth no longer recurses into descendants when a subtree is
        //   reparented.
        [TestMethod]
        public void TreeViewNodeDepthFollowsReparenting()
        {
            RunOnUIThread.Execute(() =>
            {
                var root = new TreeViewNode();
                var mid = new TreeViewNode();
                var leaf = new TreeViewNode();
                mid.Children.Add(leaf);
                Verify.AreEqual(0, leaf.Depth);

                root.Children.Add(mid);
                Verify.AreEqual(0, mid.Depth);
                Verify.AreEqual(1, leaf.Depth, "Grandchild depth must follow its parent's new depth");

                root.Children.Remove(mid);
                Verify.AreEqual(-1, mid.Depth);
                Verify.AreEqual(0, leaf.Depth, "Grandchild depth must follow its parent's detached depth");
                Verify.IsNull(mid.Parent);
                Verify.AreEqual(mid, leaf.Parent);
            });
        }

        // Scenario: Node mode (int content); checks DP defaults, then sets CanDragItems/CanReorderItems, item
        //   template/style selectors and ItemTemplate/ItemContainerStyle before and after templating.
        // Expected: Defaults true/true/null; getters and GetValue agree and flow to ListControl; selectors pick
        //   T1/S1 for 1, T2/S2 for 2; drag/reorder flags are independent; clearing selectors clears the list's.
        // Failure means: TreeView.properties.cpp getters/setters (e.g. swapped CanDrag/CanReorder) or the
        //   default template bindings to the TreeViewList regressed.
        [TestMethod]
        public void TreeViewPropertiesRoundTripAndFlowToListControl()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeView = new TreeView() { Width = 400, Height = 400 };

                // Defaults (DP metadata) before any template is applied.
                Verify.IsTrue(treeView.CanDragItems);
                Verify.IsTrue(treeView.CanReorderItems);
                Verify.IsNull(treeView.ItemContainerStyle);
                Verify.IsNull(treeView.ItemContainerStyleSelector);
                Verify.IsNull(treeView.ItemTemplate);
                Verify.IsNull(treeView.ItemTemplateSelector);

                var template1 = (DataTemplate)XamlReader.Load(
                    @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><TextBlock Text='T1'/></DataTemplate>");
                var template2 = (DataTemplate)XamlReader.Load(
                    @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><TextBlock Text='T2'/></DataTemplate>");
                var style1 = (Style)XamlReader.Load(
                    @"<Style xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' TargetType='TreeViewItem'><Setter Property='Tag' Value='S1'/></Style>");
                var style2 = (Style)XamlReader.Load(
                    @"<Style xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' TargetType='TreeViewItem'><Setter Property='Tag' Value='S2'/></Style>");
                // Reuse the TestUI selectors: odd int content -> Template1/Style1, even -> Template2/Style2.
                var templateSelector = new TreeViewItemTemplateSelector() { Template1 = template1, Template2 = template2 };
                var styleSelector = new TreeViewItemStyleSelector() { Style1 = style1, Style2 = style2 };

                treeView.CanDragItems = false;
                treeView.CanReorderItems = false;
                treeView.ItemTemplateSelector = templateSelector;
                treeView.ItemContainerStyleSelector = styleSelector;

                Verify.IsFalse(treeView.CanDragItems);
                Verify.IsFalse((bool)treeView.GetValue(TreeView.CanDragItemsProperty));
                Verify.IsFalse(treeView.CanReorderItems);
                Verify.IsFalse((bool)treeView.GetValue(TreeView.CanReorderItemsProperty));
                Verify.AreSame(templateSelector, treeView.ItemTemplateSelector);
                Verify.AreSame(templateSelector, treeView.GetValue(TreeView.ItemTemplateSelectorProperty));
                Verify.AreSame(styleSelector, treeView.ItemContainerStyleSelector);
                Verify.AreSame(styleSelector, treeView.GetValue(TreeView.ItemContainerStyleSelectorProperty));

                var node1 = new TreeViewNode() { Content = 1 };
                var node2 = new TreeViewNode() { Content = 2 };
                treeView.RootNodes.Add(node1);
                treeView.RootNodes.Add(node2);
                Content = treeView;
                Content.UpdateLayout();

                // The template binds these properties onto the inner list.
                var listControl = VisualTreeUtils.FindVisualChildByName(treeView, "ListControl") as TreeViewList;
                Verify.IsFalse(listControl.CanDragItems);
                Verify.IsFalse(listControl.CanReorderItems);
                Verify.AreSame(templateSelector, listControl.ItemTemplateSelector);
                Verify.AreSame(styleSelector, listControl.ItemContainerStyleSelector);

                // The selectors are applied per item.
                var container1 = treeView.ContainerFromNode(node1) as TreeViewItem;
                var container2 = treeView.ContainerFromNode(node2) as TreeViewItem;
                Verify.AreEqual("S1", container1.Tag as string);
                Verify.AreEqual("S2", container2.Tag as string);
                Verify.AreEqual("T1", (container1.ContentTemplateRoot as TextBlock)?.Text);
                Verify.AreEqual("T2", (container2.ContentTemplateRoot as TextBlock)?.Text);

                // Flipping the drag/reorder flags back flows through the template binding.
                treeView.CanDragItems = true;
                treeView.CanReorderItems = true;
                Verify.IsTrue(listControl.CanDragItems);
                Verify.IsTrue(listControl.CanReorderItems);

                // The two flags are independent: each getter must read its own property.
                treeView.CanDragItems = false;
                treeView.CanReorderItems = true;
                Verify.IsFalse(treeView.CanDragItems);
                Verify.IsFalse((bool)treeView.GetValue(TreeView.CanDragItemsProperty));
                Verify.IsTrue(treeView.CanReorderItems);
                Verify.IsTrue((bool)treeView.GetValue(TreeView.CanReorderItemsProperty));
                Verify.IsFalse(listControl.CanDragItems);
                Verify.IsTrue(listControl.CanReorderItems);

                treeView.CanDragItems = true;
                treeView.CanReorderItems = false;
                Verify.IsTrue(treeView.CanDragItems);
                Verify.IsTrue((bool)treeView.GetValue(TreeView.CanDragItemsProperty));
                Verify.IsFalse(treeView.CanReorderItems);
                Verify.IsFalse((bool)treeView.GetValue(TreeView.CanReorderItemsProperty));
                Verify.IsTrue(listControl.CanDragItems);
                Verify.IsFalse(listControl.CanReorderItems);

                // Explicit ItemTemplate / ItemContainerStyle getters and their DP values agree.
                treeView.ItemTemplate = template2;
                treeView.ItemContainerStyle = style2;
                Verify.AreSame(template2, treeView.ItemTemplate);
                Verify.AreSame(template2, treeView.GetValue(TreeView.ItemTemplateProperty));
                Verify.AreSame(style2, treeView.ItemContainerStyle);
                Verify.AreSame(style2, treeView.GetValue(TreeView.ItemContainerStyleProperty));
                Verify.AreSame(template2, listControl.ItemTemplate);
                Verify.AreSame(style2, listControl.ItemContainerStyle);

                // Clearing the selectors clears them on the list as well.
                treeView.ItemTemplateSelector = null;
                treeView.ItemContainerStyleSelector = null;
                Verify.IsNull(treeView.ItemTemplateSelector);
                Verify.IsNull(treeView.ItemContainerStyleSelector);
                Verify.IsNull(listControl.ItemTemplateSelector);
                Verify.IsNull(listControl.ItemContainerStyleSelector);
            });
        }

        // Scenario: Node mode A(A0,A1),B, Multiple; subscribe Expanding/Collapsed/SelectionChanged, Expand/
        //   Collapse/SelectAll, unsubscribe, add new handlers and repeat.
        // Expected: Original handlers fire once and never after removal; the new handlers fire once each.
        // Failure means: TreeView event remove accessors (event token bookkeeping) no longer detach handlers.
        [TestMethod]
        public void TreeViewEventHandlersStopFiringAfterUnsubscribe()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeView = CreateLaidOutTreeView(out var nodeA, out var nodeA0, out var nodeA1, out var nodeB);
                treeView.SelectionMode = TreeViewSelectionMode.Multiple;
                Content.UpdateLayout();

                // ItemInvoked, DragItemsStarting and DragItemsCompleted are only raised by real input, so their unsubscription
                // can't be observed in-process; the interaction tests cover those events. Only observable events are checked here.
                int expanding = 0, collapsed = 0, selectionChanged = 0;
                global::Windows.Foundation.TypedEventHandler<TreeView, TreeViewExpandingEventArgs> onExpanding = (s, e) => expanding++;
                global::Windows.Foundation.TypedEventHandler<TreeView, TreeViewCollapsedEventArgs> onCollapsed = (s, e) => collapsed++;
                global::Windows.Foundation.TypedEventHandler<TreeView, TreeViewSelectionChangedEventArgs> onSelectionChanged = (s, e) => selectionChanged++;

                treeView.Expanding += onExpanding;
                treeView.Collapsed += onCollapsed;
                treeView.SelectionChanged += onSelectionChanged;

                treeView.Expand(nodeA);
                treeView.Collapse(nodeA);
                treeView.SelectAll();
                Verify.AreEqual(1, expanding);
                Verify.AreEqual(1, collapsed);
                Verify.AreEqual(1, selectionChanged);

                treeView.Expanding -= onExpanding;
                treeView.Collapsed -= onCollapsed;
                treeView.SelectionChanged -= onSelectionChanged;

                // A second, still-subscribed handler proves the operations still raise the events.
                int stillExpanding = 0, stillCollapsed = 0, stillSelectionChanged = 0;
                treeView.Expanding += (s, e) => stillExpanding++;
                treeView.Collapsed += (s, e) => stillCollapsed++;
                treeView.SelectionChanged += (s, e) => stillSelectionChanged++;

                treeView.SelectedNodes.Clear();
                treeView.Expand(nodeA);
                treeView.Collapse(nodeA);
                treeView.SelectAll();

                Verify.AreEqual(1, stillExpanding);
                Verify.AreEqual(1, stillCollapsed);
                Verify.AreEqual(1, stillSelectionChanged);
                Verify.AreEqual(1, expanding, "Removed Expanding handler must not run");
                Verify.AreEqual(1, collapsed, "Removed Collapsed handler must not run");
                Verify.AreEqual(1, selectionChanged, "Removed SelectionChanged handler must not run");
            });
        }

        // Scenario: Standalone TreeViewItem/TemplateSettings defaults; node mode A(A0(A0a),A1),B expanded; sets
        //   glyph props and HasUnrealizedChildren on B's container, then on a detached node.
        // Expected: Default glyphs/size 8/null brush; indentation 0/16/32 by depth; glyph props reach the glyph
        //   template parts (TextBlock or FontIcon); HasUnrealizedChildren drives node HasChildren and GlyphOpacity 0/1.
        // Failure means: TreeViewItem glyph DP defaults/UpdateIndentation/OnPropertyChanged(HasUnrealizedChildren)
        //   or TreeViewNode::HasUnrealizedChildren/UpdateHasChildren regressed.
        [TestMethod]
        public void TreeViewItemGlyphUnrealizedChildrenAndTemplateSettings()
        {
            RunOnUIThread.Execute(() =>
            {
                // Defaults on an unstyled container and on standalone template settings.
                var standalone = new TreeViewItem();
                Verify.AreEqual("\uE76C", standalone.CollapsedGlyph);
                Verify.AreEqual("\uE70D", standalone.ExpandedGlyph);
                Verify.AreEqual(8.0, standalone.GlyphSize);
                Verify.IsNull(standalone.GlyphBrush);
                Verify.IsFalse(standalone.HasUnrealizedChildren);

                var settings = new TreeViewItemTemplateSettings();
                Verify.AreEqual(0, settings.DragItemsCount);
                Verify.AreEqual(0, (int)settings.GetValue(TreeViewItemTemplateSettings.DragItemsCountProperty));
                Verify.AreEqual(new Thickness(0), settings.Indentation);
                Verify.AreEqual(Visibility.Collapsed, settings.ExpandedGlyphVisibility);
                Verify.AreEqual(Visibility.Collapsed, settings.CollapsedGlyphVisibility);

                // A(A0(A0a), A1), B
                var treeView = CreateLaidOutTreeView(out var nodeA, out var nodeA0, out var nodeA1, out var nodeB);
                var nodeA0a = new TreeViewNode() { Content = "A0a" };
                nodeA0.Children.Add(nodeA0a);
                treeView.Expand(nodeA);
                treeView.Expand(nodeA0);
                Content.UpdateLayout();

                var containerA = treeView.ContainerFromNode(nodeA) as TreeViewItem;
                var containerA0 = treeView.ContainerFromNode(nodeA0) as TreeViewItem;
                var containerA0a = treeView.ContainerFromNode(nodeA0a) as TreeViewItem;
                var containerB = treeView.ContainerFromNode(nodeB) as TreeViewItem;

                // Indentation grows by 16px per depth level.
                Verify.AreEqual(0.0, containerA.TreeViewItemTemplateSettings.Indentation.Left);
                Verify.AreEqual(16.0, containerA0.TreeViewItemTemplateSettings.Indentation.Left);
                Verify.AreEqual(32.0, containerA0a.TreeViewItemTemplateSettings.Indentation.Left);
                Verify.AreEqual(0, containerA0a.TreeViewItemTemplateSettings.DragItemsCount);

                // Glyph properties round-trip and flow into the chevron glyph template parts.
                // The glyph parts are looked up as FrameworkElement so the test works whether the template uses
                // TextBlock or FontIcon for them (see ReadGlyphPart).
                var collapsedGlyph = VisualTreeUtils.FindVisualChildByName(containerB, "CollapsedGlyph") as FrameworkElement;
                var expandedGlyph = VisualTreeUtils.FindVisualChildByName(containerB, "ExpandedGlyph") as FrameworkElement;
                Verify.IsNotNull(collapsedGlyph);
                Verify.IsNotNull(expandedGlyph);
                Verify.IsNotNull(containerB.GlyphBrush, "Default style supplies a glyph brush");

                var brush = new SolidColorBrush(Colors.Red);
                containerB.CollapsedGlyph = "+";
                containerB.ExpandedGlyph = "-";
                containerB.GlyphSize = 14.0;
                containerB.GlyphBrush = brush;
                Content.UpdateLayout();

                Verify.AreEqual("+", containerB.CollapsedGlyph);
                Verify.AreEqual("+", (string)containerB.GetValue(TreeViewItem.CollapsedGlyphProperty));
                Verify.AreEqual("-", containerB.ExpandedGlyph);
                Verify.AreEqual("-", (string)containerB.GetValue(TreeViewItem.ExpandedGlyphProperty));
                Verify.AreEqual(14.0, containerB.GlyphSize);
                Verify.AreEqual(14.0, (double)containerB.GetValue(TreeViewItem.GlyphSizeProperty));
                Verify.AreSame(brush, containerB.GlyphBrush);
                Verify.AreSame(brush, containerB.GetValue(TreeViewItem.GlyphBrushProperty));
                var collapsedPart = ReadGlyphPart(collapsedGlyph, "CollapsedGlyph");
                var expandedPart = ReadGlyphPart(expandedGlyph, "ExpandedGlyph");
                Verify.AreEqual("+", collapsedPart.Glyph);
                Verify.AreEqual("-", expandedPart.Glyph);
                Verify.AreEqual(14.0, collapsedPart.FontSize);
                Verify.AreEqual(14.0, expandedPart.FontSize);
                Verify.AreSame(brush, collapsedPart.Foreground);
                Verify.AreSame(brush, expandedPart.Foreground);

                // HasUnrealizedChildren on a realized container is pushed to its node, which then
                // reports children and shows the chevron even though it has no child nodes.
                Verify.IsFalse(nodeB.HasUnrealizedChildren);
                Verify.IsFalse(nodeB.HasChildren);
                Verify.AreEqual(0.0, containerB.GlyphOpacity);

                containerB.HasUnrealizedChildren = true;
                Verify.IsTrue((bool)containerB.GetValue(TreeViewItem.HasUnrealizedChildrenProperty));
                Verify.IsTrue(nodeB.HasUnrealizedChildren);
                Verify.IsTrue(nodeB.HasChildren);
                Verify.AreEqual(0, nodeB.Children.Count);
                Verify.AreEqual(1.0, containerB.GlyphOpacity);

                containerB.HasUnrealizedChildren = false;
                Verify.IsFalse(nodeB.HasUnrealizedChildren);
                Verify.IsFalse(nodeB.HasChildren);
                Verify.AreEqual(0.0, containerB.GlyphOpacity);

                // Setting it directly on a detached node behaves the same way.
                var detached = new TreeViewNode();
                detached.HasUnrealizedChildren = true;
                Verify.IsTrue(detached.HasUnrealizedChildren);
                Verify.IsTrue(detached.HasChildren);
            });
        }

        // Scenario: Node mode TreeView queried before templating (pending SelectedNode), then laid out; then a
        //   content-mode TreeView for container/item lookups.
        // Expected: Pre-template lookups and SelectedItems are null, SelectedNode is pending; after layout it is
        //   applied; container/node/item lookups agree in both modes; SelectedNode set/null updates containers.
        // Failure means: TreeView ContainerFromNode/ContainerFromItem/NodeFromContainer/ItemFromContainer/
        //   SelectedNode null handling or pending-selection application in OnApplyTemplate regressed.
        [TestMethod]
        public void TreeViewContainerAndSelectionApisBeforeAndAfterTemplate()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeView = new TreeView() { Width = 400, Height = 400 };
                var nodeA = new TreeViewNode() { Content = "A" };
                var nodeB = new TreeViewNode() { Content = "B" };
                treeView.RootNodes.Add(nodeA);
                treeView.RootNodes.Add(nodeB);
                var strayContainer = new TreeViewItem();

                // Without a template there is no list control: lookups return null and
                // SelectedItems is unavailable, while SelectedNodes is a pending collection.
                Verify.IsNull(treeView.ContainerFromNode(nodeA));
                Verify.IsNull(treeView.ContainerFromItem(nodeA));
                Verify.IsNull(treeView.NodeFromContainer(strayContainer));
                Verify.IsNull(treeView.ItemFromContainer(strayContainer));
                Verify.IsNull(treeView.SelectedItems);
                Verify.AreEqual(0, treeView.SelectedNodes.Count);
                Verify.IsNull(treeView.SelectedNode);

                treeView.SelectedNode = nodeB;
                Verify.AreEqual(nodeB, treeView.SelectedNode);
                Verify.AreEqual(1, treeView.SelectedNodes.Count);

                treeView.SelectedNode = nodeA;
                Verify.AreEqual(nodeA, treeView.SelectedNode);
                Verify.AreEqual(1, treeView.SelectedNodes.Count, "Setting SelectedNode replaces the pending selection");

                Content = treeView;
                Content.UpdateLayout();

                // The pending selection is applied when the template is applied.
                var containerA = treeView.ContainerFromNode(nodeA) as TreeViewItem;
                var containerB = treeView.ContainerFromNode(nodeB) as TreeViewItem;
                Verify.IsNotNull(containerA);
                Verify.IsNotNull(containerB);
                Verify.AreEqual(nodeA, treeView.SelectedNode);
                Verify.AreEqual(1, treeView.SelectedItems.Count);
                Verify.AreEqual(nodeA, treeView.SelectedItems[0]);
                Verify.IsTrue(containerA.IsSelected);

                // Container <-> node/item lookups agree in node mode.
                Verify.AreEqual(nodeA, treeView.NodeFromContainer(containerA));
                Verify.AreEqual(nodeA, treeView.ItemFromContainer(containerA));
                Verify.AreEqual(containerA, treeView.ContainerFromItem(nodeA));
                Verify.IsNull(treeView.ItemFromContainer(strayContainer));
                Verify.IsNull(treeView.NodeFromContainer(strayContainer));
                Verify.IsNull(treeView.ContainerFromNode(null));

                // The SelectedNode setter replaces the selection and updates the containers.
                treeView.SelectedNode = nodeB;
                Verify.AreEqual(nodeB, treeView.SelectedNode);
                Verify.AreEqual(1, treeView.SelectedNodes.Count);
                Verify.AreEqual(nodeB, treeView.SelectedItems[0]);
                Verify.IsTrue(containerB.IsSelected);
                Verify.IsFalse(containerA.IsSelected);

                treeView.SelectedNode = null;
                Verify.IsNull(treeView.SelectedNode);
                Verify.AreEqual(0, treeView.SelectedNodes.Count);
                Verify.AreEqual(0, treeView.SelectedItems.Count);
                Verify.IsFalse(containerB.IsSelected);

                // Content mode: ItemFromContainer returns the data item and NodeFromContainer its node.
                var items = CreateTreeViewItemsSource();
                var contentTreeView = new TreeView() { Width = 400, Height = 400, ItemsSource = items };
                Content = contentTreeView;
                Content.UpdateLayout();
                var contentContainer = contentTreeView.ContainerFromItem(items[1]) as TreeViewItem;
                Verify.IsNotNull(contentContainer);
                Verify.AreEqual(items[1], contentTreeView.ItemFromContainer(contentContainer));
                Verify.AreEqual(contentTreeView.RootNodes[1], contentTreeView.NodeFromContainer(contentContainer));
                Verify.AreEqual(contentContainer, contentTreeView.ContainerFromNode(contentTreeView.RootNodes[1]));
                Verify.IsNull(contentTreeView.ContainerFromNode(null));
            });
        }

        // Scenario: Node mode A(A0,A1),B in Multiple with B selected; switch to None, then back to Multiple.
        // Expected: EnabledUnselected/EnabledSelected -> Disabled (check boxes Collapsed, B still selected)
        //   -> states restored with check boxes Visible.
        // Failure means: TreeViewList::EnableMultiselect/TreeViewItem::UpdateTreeViewItemVisualState no longer
        //   refresh realized containers on a SelectionMode change.
        [TestMethod]
        public void TreeViewSelectionModeSwitchUpdatesMultiSelectVisualStates()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeView = CreateLaidOutTreeView(out var nodeA, out var nodeA0, out var nodeA1, out var nodeB);
                treeView.SelectionMode = TreeViewSelectionMode.Multiple;
                Content.UpdateLayout();
                treeView.SelectedNodes.Add(nodeB);

                var containerA = treeView.ContainerFromNode(nodeA) as TreeViewItem;
                var containerB = treeView.ContainerFromNode(nodeB) as TreeViewItem;
                Verify.AreEqual("TreeViewMultiSelectEnabledUnselected", GetMultiSelectState(containerA));
                Verify.AreEqual("TreeViewMultiSelectEnabledSelected", GetMultiSelectState(containerB));
                Verify.AreEqual(Visibility.Visible, GetMultiSelectCheckBox(containerA).Visibility);

                // Leaving multi-select disables the check boxes but keeps the node selection.
                treeView.SelectionMode = TreeViewSelectionMode.None;
                Verify.AreEqual("TreeViewMultiSelectDisabled", GetMultiSelectState(containerA));
                Verify.AreEqual("TreeViewMultiSelectDisabled", GetMultiSelectState(containerB));
                Verify.AreEqual(Visibility.Collapsed, GetMultiSelectCheckBox(containerA).Visibility);
                Verify.AreEqual(Visibility.Collapsed, GetMultiSelectCheckBox(containerB).Visibility);
                Verify.IsTrue(treeView.SelectedNodes.Contains(nodeB));

                // Re-entering multi-select restores each realized item's state from the node selection.
                treeView.SelectionMode = TreeViewSelectionMode.Multiple;
                Verify.AreEqual("TreeViewMultiSelectEnabledUnselected", GetMultiSelectState(containerA));
                Verify.AreEqual("TreeViewMultiSelectEnabledSelected", GetMultiSelectState(containerB));
                Verify.AreEqual(Visibility.Visible, GetMultiSelectCheckBox(containerA).Visibility);
                Verify.AreEqual(Visibility.Visible, GetMultiSelectCheckBox(containerB).Visibility);
            });
        }

        // Scenario: Node mode P(c0,c1,c2) expanded and Q, Multiple selection. SelectedNodes.Add(P) from code; then the
        //   user unchecks c1's check box (IsChecked set from outside, as a click does); then SelectedNodes.Clear().
        // Expected: after Add: P,c0,c1,c2 selected, their check boxes checked and rows EnabledSelected, Q not;
        //   after unchecking c1: c0,c2 selected, c1 EnabledUnselected, P partly selected (check box null);
        //   after Clear: nothing selected, every check box unchecked and every row EnabledUnselected.
        // Failure means: TreeViewItem::UpdateSelectionVisual/OnCheckToggle changed what is selected or shown. TreeView
        //   setting a row's check box must not select the row again; a click on the check box must still select.
        [TestMethod]
        public void TreeViewMultiSelectCheckBoxesFollowSelectionFromCodeAndClicks()
        {
            RunOnUIThread.Execute(() =>
            {
                var p = MakeNode("P", true, MakeNode("c0"), MakeNode("c1"), MakeNode("c2"));
                var q = MakeNode("Q");
                var treeView = ShowTreeView(p, q);
                treeView.SelectionMode = TreeViewSelectionMode.Multiple;
                Content.UpdateLayout();

                treeView.SelectedNodes.Add(p);
                VerifySelectedNodeSet(treeView, p, p.Children[0], p.Children[1], p.Children[2]);
                foreach (var node in new[] { p, p.Children[0], p.Children[1], p.Children[2] })
                {
                    var container = treeView.ContainerFromNode(node) as TreeViewItem;
                    Verify.AreEqual((bool?)true, GetMultiSelectCheckBox(container).IsChecked, node.Content + " check box");
                    Verify.AreEqual("TreeViewMultiSelectEnabledSelected", GetMultiSelectState(container), node.Content + " state");
                }
                var containerQ = treeView.ContainerFromNode(q) as TreeViewItem;
                Verify.AreEqual((bool?)false, GetMultiSelectCheckBox(containerQ).IsChecked, "Q check box");
                Verify.AreEqual("TreeViewMultiSelectEnabledUnselected", GetMultiSelectState(containerQ), "Q state");

                var containerC1 = treeView.ContainerFromNode(p.Children[1]) as TreeViewItem;
                GetMultiSelectCheckBox(containerC1).IsChecked = false;
                VerifySelectedNodeSet(treeView, p.Children[0], p.Children[2]);
                Verify.AreEqual("TreeViewMultiSelectEnabledUnselected", GetMultiSelectState(containerC1), "c1 state after the click");
                Verify.IsNull(GetMultiSelectCheckBox(treeView.ContainerFromNode(p) as TreeViewItem).IsChecked, "P is partly selected");

                treeView.SelectedNodes.Clear();
                VerifySelectedNodeSet(treeView);
                foreach (var node in new[] { p, p.Children[0], p.Children[1], p.Children[2], q })
                {
                    var container = treeView.ContainerFromNode(node) as TreeViewItem;
                    Verify.AreEqual((bool?)false, GetMultiSelectCheckBox(container).IsChecked, node.Content + " check box after Clear");
                    Verify.AreEqual("TreeViewMultiSelectEnabledUnselected", GetMultiSelectState(container), node.Content + " state after Clear");
                }
            });
        }

        // Scenario: Node mode nested pre-expanded tree; remove/add root, insert expanded subtree, remove/replace/
        //   clear expanded children, collapse/expand root, clear last root's children, then re-template.
        // Expected: ListControl flattened content matches after every edit; depths, indentation, parent links and
        //   auto-collapse are correct; a new template rebuilds the same view on a new ListControl.
        // Failure means: ViewModel::TreeViewNodeVectorChanged/IndexOfNextSibling no longer removes the removed
        //   child's expanded descendants or miscomputes flat indexes (or PrepareView fails on re-template).
        [TestMethod]
        public void TreeViewFlattenedViewTracksNestedEditsUnderExpandedParents()
        {
            RunOnUIThread.Execute(() =>
            {
                // R0 (expanded): C0 (expanded): G0, G1 | C1 (expanded): G2 | C2 (expanded): G3
                // R1
                var r0 = new TreeViewNode() { Content = "R0", IsExpanded = true };
                var c0 = new TreeViewNode() { Content = "C0", IsExpanded = true };
                var c1 = new TreeViewNode() { Content = "C1", IsExpanded = true };
                var c2 = new TreeViewNode() { Content = "C2", IsExpanded = true };
                var g0 = new TreeViewNode() { Content = "G0" };
                var g1 = new TreeViewNode() { Content = "G1" };
                var g2 = new TreeViewNode() { Content = "G2" };
                var g3 = new TreeViewNode() { Content = "G3" };
                var r1 = new TreeViewNode() { Content = "R1" };
                c0.Children.Add(g0);
                c0.Children.Add(g1);
                c1.Children.Add(g2);
                c2.Children.Add(g3);
                r0.Children.Add(c0);
                r0.Children.Add(c1);
                r0.Children.Add(c2);

                var treeView = new TreeView() { Width = 400, Height = 800 };
                treeView.RootNodes.Add(r0);
                treeView.RootNodes.Add(r1);
                Content = treeView;
                Content.UpdateLayout();
                var listControl = VisualTreeUtils.FindVisualChildByName(treeView, "ListControl") as TreeViewList;

                // The initial view includes every pre-expanded descendant.
                Verify.AreEqual("R0,C0,G0,G1,C1,G2,C2,G3,R1", GetFlattenedContent(listControl));

                // Remove a root whose preceding sibling has expanded nested descendants: the removed node's flat index
                // must account for every visible descendant of R0 (7), not only R0's direct children.
                treeView.RootNodes.Remove(r1);
                Verify.AreEqual("R0,C0,G0,G1,C1,G2,C2,G3", GetFlattenedContent(listControl));
                treeView.RootNodes.Add(r1);
                Verify.AreEqual("R0,C0,G0,G1,C1,G2,C2,G3,R1", GetFlattenedContent(listControl));

                // Insert a pre-expanded subtree after an expanded sibling.
                var n = new TreeViewNode() { Content = "N", IsExpanded = true };
                var n0 = new TreeViewNode() { Content = "N0" };
                n.Children.Add(n0);
                r0.Children.Insert(1, n);
                Verify.AreEqual("R0,C0,G0,G1,N,N0,C1,G2,C2,G3,R1", GetFlattenedContent(listControl));
                Verify.AreEqual(1, n.Depth);
                Verify.AreEqual(2, n0.Depth);
                Content.UpdateLayout();
                var containerN0 = treeView.ContainerFromNode(n0) as TreeViewItem;
                Verify.IsNotNull(containerN0);
                Verify.AreEqual(32.0, containerN0.TreeViewItemTemplateSettings.Indentation.Left);

                // Remove an expanded child that follows expanded siblings: its descendants leave the view too.
                r0.Children.Remove(c1);
                Verify.AreEqual("R0,C0,G0,G1,N,N0,C2,G3,R1", GetFlattenedContent(listControl));
                Verify.IsNull(c1.Parent);
                Verify.AreEqual(0, g2.Depth);
                Content.UpdateLayout();
                Verify.IsNull(treeView.ContainerFromNode(c1));
                Verify.IsNull(treeView.ContainerFromNode(g2));

                // Replace an expanded child: the replaced subtree is removed and the new node takes its slot.
                var x = new TreeViewNode() { Content = "X" };
                r0.Children[0] = x;
                Verify.AreEqual("R0,X,N,N0,C2,G3,R1", GetFlattenedContent(listControl));
                Verify.IsNull(c0.Parent);
                Verify.AreEqual(r0, x.Parent);

                // Clearing an expanded child that has a next sibling removes only its descendants and collapses it.
                n.Children.Clear();
                Verify.AreEqual("R0,X,N,C2,G3,R1", GetFlattenedContent(listControl));
                Verify.IsFalse(n.IsExpanded);
                Verify.IsFalse(n.HasChildren);

                // Clearing the last child of a non-last root walks up to the next root sibling.
                c2.Children.Clear();
                Verify.AreEqual("R0,X,N,C2,R1", GetFlattenedContent(listControl));
                Verify.IsFalse(c2.IsExpanded);

                // Collapse/expand of the root removes and restores the remaining visible descendants.
                treeView.Collapse(r0);
                Verify.AreEqual("R0,R1", GetFlattenedContent(listControl));
                treeView.Expand(r0);
                Verify.AreEqual("R0,X,N,C2,R1", GetFlattenedContent(listControl));

                // Clearing the children of the expanded LAST root removes everything up to the end of the view.
                r1.Children.Add(new TreeViewNode() { Content = "Z0" });
                r1.Children.Add(new TreeViewNode() { Content = "Z1" });
                treeView.Expand(r1);
                Verify.AreEqual("R0,X,N,C2,R1,Z0,Z1", GetFlattenedContent(listControl));
                r1.Children.Clear();
                Verify.AreEqual("R0,X,N,C2,R1", GetFlattenedContent(listControl));
                Verify.IsFalse(r1.IsExpanded);

                // Re-templating rebuilds the view from the existing root nodes and their expansion state.
                var newTemplate = (ControlTemplate)XamlReader.Load(
                    @"<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                                       xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                                       TargetType='TreeView'>
                          <TreeViewList x:Name='ListControl' />
                      </ControlTemplate>");
                treeView.Template = newTemplate;
                Content.UpdateLayout();
                var newListControl = VisualTreeUtils.FindVisualChildByName(treeView, "ListControl") as TreeViewList;
                Verify.IsNotNull(newListControl);
                Verify.AreNotSame(listControl, newListControl);
                Verify.AreEqual("R0,X,N,C2,R1", GetFlattenedContent(newListControl));
                var containerX = treeView.ContainerFromNode(x) as TreeViewItem;
                Verify.IsNotNull(containerX);
                Verify.AreEqual(newListControl, ItemsControl.ItemsControlFromItemContainer(containerX));
            });
        }

        // Scenario: Node mode Multiple, P(K0,K1) collapsed, Q; select unrealized K0, expand P, select P, add/
        //   remove/replace P's children, SelectedNodes[0] = Q, then SelectedNodes.Clear().
        // Expected: P check box indeterminate (not UIA-selected) then checked; selection follows child add/remove/
        //   replace; SetAt/Clear keep SelectedNodes, SelectedItems and check boxes consistent.
        // Failure means: ViewModel::SelectedNodeChildrenChanged/UpdateSelectionStateOfAncestors or
        //   SelectedTreeNodeVector::SetAt/Clear no longer keep multi-select state consistent.
        [TestMethod]
        public void TreeViewMultiSelectStateTracksChildEditsAndSelectedNodesEdits()
        {
            RunOnUIThread.Execute(() =>
            {
                // P (collapsed): K0, K1
                // Q
                var p = new TreeViewNode() { Content = "P" };
                var k0 = new TreeViewNode() { Content = "K0" };
                var k1 = new TreeViewNode() { Content = "K1" };
                var q = new TreeViewNode() { Content = "Q" };
                p.Children.Add(k0);
                p.Children.Add(k1);

                var treeView = new TreeView() { Width = 400, Height = 600, SelectionMode = TreeViewSelectionMode.Multiple };
                treeView.RootNodes.Add(p);
                treeView.RootNodes.Add(q);
                Content = treeView;
                Content.UpdateLayout();
                var containerP = treeView.ContainerFromNode(p) as TreeViewItem;
                var containerQ = treeView.ContainerFromNode(q) as TreeViewItem;
                Verify.IsNull(treeView.ContainerFromNode(k0), "K0 is not realized while P is collapsed");

                // Selecting one of two unrealized children makes the realized parent partially selected.
                treeView.SelectedNodes.Add(k0);
                Verify.AreEqual(1, treeView.SelectedNodes.Count);
                Verify.IsNull(GetMultiSelectCheckBox(containerP).IsChecked, "Parent check box is indeterminate");
                var selectionP = GetItemPeer(treeView, p).GetPattern(PatternInterface.SelectionItem) as ISelectionItemProvider;
                Verify.IsFalse(selectionP.IsSelected, "A partially selected parent is not reported as selected");
                Verify.IsFalse(treeView.SelectedNodes.Contains(p));

                // Realizing the children syncs their check boxes with the node selection.
                treeView.Expand(p);
                Content.UpdateLayout();
                var containerK0 = treeView.ContainerFromNode(k0) as TreeViewItem;
                var containerK1 = treeView.ContainerFromNode(k1) as TreeViewItem;
                Verify.AreEqual(true, GetMultiSelectCheckBox(containerK0).IsChecked);
                Verify.AreEqual(false, GetMultiSelectCheckBox(containerK1).IsChecked);
                Verify.IsNull(GetMultiSelectCheckBox(containerP).IsChecked);

                // Selecting the parent selects every child.
                treeView.SelectedNodes.Add(p);
                VerifySelectedNodeSet(treeView, k0, p, k1);
                Verify.AreEqual(true, GetMultiSelectCheckBox(containerP).IsChecked);
                Verify.IsTrue(selectionP.IsSelected);

                // A child added under a selected parent inherits the selection.
                var k2 = new TreeViewNode() { Content = "K2" };
                p.Children.Add(k2);
                VerifySelectedNodeSet(treeView, k0, p, k1, k2);
                Content.UpdateLayout();
                Verify.AreEqual(true, GetMultiSelectCheckBox(treeView.ContainerFromNode(k2) as TreeViewItem).IsChecked);

                // A child removed from the tree leaves the selection.
                p.Children.Remove(k1);
                VerifySelectedNodeSet(treeView, k0, p, k2);
                Verify.AreEqual(3, treeView.SelectedItems.Count);
                Verify.IsFalse(treeView.SelectedItems.Contains(k1));

                // Replacing a selected child drops the old node and selects the replacement.
                var k3 = new TreeViewNode() { Content = "K3" };
                p.Children[0] = k3;
                VerifySelectedNodeSet(treeView, p, k2, k3);
                Verify.IsFalse(treeView.SelectedItems.Contains(k0));

                // SelectedNodes[i] = node unselects the old node (and its subtree) and selects the new one.
                Verify.AreEqual(p, treeView.SelectedNodes[0]);
                treeView.SelectedNodes[0] = q;
                VerifySelectedNodeSet(treeView, q);
                Verify.AreEqual(q, treeView.SelectedItems[0]);
                Verify.AreEqual(false, GetMultiSelectCheckBox(containerP).IsChecked);
                Verify.AreEqual(true, GetMultiSelectCheckBox(containerQ).IsChecked);

                // Clear() removes from the end until empty and recomputes ancestor state.
                treeView.SelectedNodes.Add(k2);
                VerifySelectedNodeSet(treeView, q, k2);
                Verify.IsNull(GetMultiSelectCheckBox(containerP).IsChecked);
                treeView.SelectedNodes.Clear();
                Verify.AreEqual(0, treeView.SelectedNodes.Count);
                Verify.AreEqual(0, treeView.SelectedItems.Count);
                Verify.AreEqual(false, GetMultiSelectCheckBox(containerP).IsChecked);
                Verify.AreEqual(false, GetMultiSelectCheckBox(containerQ).IsChecked);
            });
        }

        // Scenario: Content mode, Multiple (ItemsSource a,b,c); SelectedItems[0] = c, items[1] = b2, then
        //   RootNodes Insert/RemoveAt/Clear.
        // Expected: SelectedNodes/check boxes follow SelectedItems SetAt; source Replace swaps node and container;
        //   node edits write back to ItemsSource without duplicate nodes.
        // Failure means: SelectedItemsVector::SetAt, TreeViewNode::OnItemsSourceChanged or the
        //   TreeViewNodeVector::GetWritableParentItemsSource write-back regressed.
        [TestMethod]
        public void TreeViewContentModeEditsSyncItemsSourceAndSelectedItems()
        {
            RunOnUIThread.Execute(() =>
            {
                var a = new TreeViewItemSource() { Content = "a" };
                var b = new TreeViewItemSource() { Content = "b" };
                var c = new TreeViewItemSource() { Content = "c" };
                var items = new ObservableCollection<TreeViewItemSource>() { a, b, c };
                var treeView = new TreeView() { Width = 400, Height = 400, SelectionMode = TreeViewSelectionMode.Multiple, ItemsSource = items };
                Content = treeView;
                Content.UpdateLayout();

                // SelectedItems[i] = item replaces the selected item and keeps SelectedNodes in sync.
                treeView.SelectedItems.Add(a);
                Verify.AreEqual(1, treeView.SelectedNodes.Count);
                Verify.AreEqual(treeView.RootNodes[0], treeView.SelectedNodes[0]);
                treeView.SelectedItems[0] = c;
                Verify.AreEqual(1, treeView.SelectedItems.Count);
                Verify.AreEqual(c, treeView.SelectedItems[0]);
                Verify.AreEqual(1, treeView.SelectedNodes.Count);
                Verify.AreEqual(treeView.RootNodes[2], treeView.SelectedNodes[0]);
                Verify.AreEqual(false, GetMultiSelectCheckBox(treeView.ContainerFromItem(a) as TreeViewItem).IsChecked);
                Verify.AreEqual(true, GetMultiSelectCheckBox(treeView.ContainerFromItem(c) as TreeViewItem).IsChecked);

                // Replacing an item in the source replaces the corresponding node.
                var oldNodeB = treeView.RootNodes[1];
                var b2 = new TreeViewItemSource() { Content = "b2" };
                items[1] = b2;
                Verify.AreEqual(3, treeView.RootNodes.Count);
                Verify.AreEqual(b2, treeView.RootNodes[1].Content);
                Verify.AreNotSame(oldNodeB, treeView.RootNodes[1]);
                Verify.IsNull(oldNodeB.Parent);
                Content.UpdateLayout();
                Verify.IsNotNull(treeView.ContainerFromItem(b2));
                Verify.IsNull(treeView.ContainerFromItem(b));

                // Node edits write through to a writable ItemsSource.
                var z = new TreeViewItemSource() { Content = "z" };
                treeView.RootNodes.Insert(0, new TreeViewNode() { Content = z });
                Verify.AreEqual(4, items.Count);
                Verify.AreEqual(z, items[0]);
                Verify.AreEqual(4, treeView.RootNodes.Count, "The write-back must not add a duplicate node");
                Verify.AreEqual(z, treeView.RootNodes[0].Content);

                treeView.RootNodes.RemoveAt(0);
                Verify.AreEqual(3, items.Count);
                Verify.AreEqual(a, items[0]);
                Verify.AreEqual(3, treeView.RootNodes.Count);
                Verify.AreEqual(a, treeView.RootNodes[0].Content);

                treeView.RootNodes.Clear();
                Verify.AreEqual(0, items.Count);
                Verify.AreEqual(0, treeView.RootNodes.Count);
            });
        }

        // Scenario: Node mode: set container IsExpanded true/false; then content mode XAML with TwoWay
        //   IsExpanded binding, with data-side and node-side changes.
        // Expected: Node updates only after a dispatcher pass; bound state realizes children (4, then 5 items);
        //   TreeView.Collapse updates the container and writes back to the data (3 items).
        // Failure means: TreeViewItem::UpdateNodeIsExpandedAsync or TreeView::OnNodeCollapsed container sync
        //   regressed (lost, or synchronous during layout, IsExpanded propagation).
        [TestMethod]
        public void TreeViewContainerIsExpandedDrivesNodeAfterDispatch()
        {
            TreeView treeView = null;
            TreeViewNode nodeA = null, nodeA0 = null, nodeA1 = null, nodeB = null;
            TreeViewItem containerA = null;

            RunOnUIThread.Execute(() =>
            {
                treeView = CreateLaidOutTreeView(out nodeA, out nodeA0, out nodeA1, out nodeB);
                containerA = treeView.ContainerFromNode(nodeA) as TreeViewItem;

                // Setting IsExpanded on the container is deferred to the dispatcher (it cannot change the
                // list's items during layout), so the node is unchanged on return.
                containerA.IsExpanded = true;
                Verify.IsFalse(nodeA.IsExpanded);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(nodeA.IsExpanded);
                Content.UpdateLayout();
                Verify.IsNotNull(treeView.ContainerFromNode(nodeA0));
                containerA.IsExpanded = false;
                Verify.IsTrue(nodeA.IsExpanded);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(nodeA.IsExpanded);
            });

            // Content mode with a TwoWay IsExpanded binding on the item container.
            ObservableCollection<TreeViewItemSource> data = null;
            RunOnUIThread.Execute(() =>
            {
                var item0 = new TreeViewItemSource() { Content = "0", IsExpanded = true };
                item0.Children.Add(new TreeViewItemSource() { Content = "0.0" });
                item0.Children.Add(new TreeViewItemSource() { Content = "0.1" });
                var item1 = new TreeViewItemSource() { Content = "1" };
                item1.Children.Add(new TreeViewItemSource() { Content = "1.0" });
                data = new ObservableCollection<TreeViewItemSource>() { item0, item1 };

                treeView = XamlReader.Load(@"
                    <TreeView xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                              Width='400' Height='400' ItemsSource='{Binding}'>
                        <TreeView.ItemTemplate>
                            <DataTemplate>
                                <TreeViewItem ItemsSource='{Binding Children}'
                                              Content='{Binding Content}'
                                              IsExpanded='{Binding IsExpanded, Mode=TwoWay}'/>
                            </DataTemplate>
                        </TreeView.ItemTemplate>
                    </TreeView>") as TreeView;
                treeView.DataContext = data;
                Content = treeView;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var listControl = VisualTreeUtils.FindVisualChildByName(treeView, "ListControl") as TreeViewList;
                // The bound container state was pushed to the node, which then realized its children.
                Verify.IsTrue(treeView.RootNodes[0].IsExpanded);
                Verify.IsFalse(treeView.RootNodes[1].IsExpanded);
                Verify.AreEqual(4, listControl.Items.Count);

                // A data-side change flows through the binding to the container and then to the node.
                data[1].IsExpanded = true;
                Verify.IsTrue((treeView.ContainerFromItem(data[1]) as TreeViewItem).IsExpanded);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var listControl = VisualTreeUtils.FindVisualChildByName(treeView, "ListControl") as TreeViewList;
                Verify.IsTrue(treeView.RootNodes[1].IsExpanded);
                Verify.AreEqual(5, listControl.Items.Count);

                // A node-side collapse updates the container and writes back through the TwoWay binding.
                treeView.Collapse(treeView.RootNodes[0]);
                Verify.IsFalse((treeView.ContainerFromItem(data[0]) as TreeViewItem).IsExpanded);
                Verify.IsFalse(data[0].IsExpanded);
                Verify.AreEqual(3, listControl.Items.Count);
            });
        }

        // Scenario: Content mode (item template TreeViewItem with ItemsSource and Content bindings, no IsExpanded
        //   binding), items 0(0.0,0.1,0.2) and 1; the app expands RootNodes[0] in TreeView.Loaded, after the rows'
        //   templates were applied.
        // Expected: after the dispatcher runs, RootNodes[0] is still expanded and the list shows 5 rows.
        // Failure means: TreeViewItem::OnApplyTemplate again queues a copy of the row's IsExpanded (false, equal to the
        //   node's at that time) to the node; it runs after Loaded and collapses the node that the app expanded.
        [TestMethod]
        public void TreeViewContentModeNodeExpandedInLoadedStaysExpanded()
        {
            TreeView treeView = null;
            bool expandedInLoaded = false;
            bool rowExistedInLoaded = false;
            RunOnUIThread.Execute(() =>
            {
                var item0 = new TreeViewItemSource() { Content = "0" };
                item0.Children.Add(new TreeViewItemSource() { Content = "0.0" });
                item0.Children.Add(new TreeViewItemSource() { Content = "0.1" });
                item0.Children.Add(new TreeViewItemSource() { Content = "0.2" });
                var data = new ObservableCollection<TreeViewItemSource>() { item0, new TreeViewItemSource() { Content = "1" } };

                treeView = XamlReader.Load(@"
                    <TreeView xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                              Width='400' Height='400' ItemsSource='{Binding}'>
                        <TreeView.ItemTemplate>
                            <DataTemplate>
                                <TreeViewItem ItemsSource='{Binding Children}' Content='{Binding Content}'/>
                            </DataTemplate>
                        </TreeView.ItemTemplate>
                    </TreeView>") as TreeView;
                treeView.DataContext = data;
                treeView.Loaded += (sender, args) =>
                {
                    rowExistedInLoaded = treeView.ContainerFromNode(treeView.RootNodes[0]) != null;
                    treeView.RootNodes[0].IsExpanded = true;
                    expandedInLoaded = true;
                };
                // No UpdateLayout here: as in an app, the rows' templates are applied and TreeView.Loaded is raised
                // in the same frame, before the dispatcher runs work that was queued during that layout.
                Content = treeView;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(expandedInLoaded, "Loaded was raised");
                Verify.IsTrue(rowExistedInLoaded, "Precondition: the first row exists when Loaded is raised");
                var listControl = VisualTreeUtils.FindVisualChildByName(treeView, "ListControl") as TreeViewList;
                Verify.IsTrue(treeView.RootNodes[0].IsExpanded, "The node expanded in Loaded stays expanded");
                Verify.IsFalse(treeView.RootNodes[1].IsExpanded);
                Verify.AreEqual(5, listControl.Items.Count);
            });
        }

        // Scenario: Node mode A(A0,A1),B; DropTarget pattern from the list peer with no drag in progress.
        // Expected: DropEffect is ""; DropEffects throws E_NOTIMPL (0x80004001), a documented product gap.
        // Failure means: TreeViewListAutomationPeer::DropEffect/DropEffects changed; if DropEffects is now
        //   implemented, update the expectation.
        [TestMethod]
        public void TreeViewListPeerDropTargetOutsideDrag()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeView = CreateLaidOutTreeView(out var nodeA, out var nodeA0, out var nodeA1, out var nodeB);
                var listControl = VisualTreeUtils.FindVisualChildByName(treeView, "ListControl") as TreeViewList;
                var listPeer = FrameworkElementAutomationPeer.CreatePeerForElement(listControl);
                var dropTarget = listPeer.GetPattern(PatternInterface.DropTarget) as IDropTargetProvider;
                Verify.IsNotNull(dropTarget);

                // With nothing being dragged there is no drop effect to describe.
                Verify.AreEqual(string.Empty, dropTarget.DropEffect);

                // Known product gap: DropEffects is not implemented and throws E_NOTIMPL. This documents the
                // current behavior; update the expectation when the product implements it.
                Exception thrown = null;
                try
                {
                    var effects = dropTarget.DropEffects;
                }
                catch (Exception e)
                {
                    thrown = e;
                }
                Verify.IsNotNull(thrown);
                Log.Comment("DropEffects threw " + thrown.GetType().FullName + " HResult=0x" + thrown.HResult.ToString("X8"));
                Verify.AreEqual(unchecked((int)0x80004001), thrown.HResult);
            });
        }

        // Edits nodes after the TreeView and its list control are collected, while the test keeps the ViewModel
        // (the list's ItemsSource) alive. Keeping the ViewModel makes the crash deterministic.
        [TestMethod]
        public void TreeViewNodeEditsAfterTheTreeViewIsCollectedDoNotCrash()
        {
            TreeViewNode p = null, q = null;
            IObservableVector<object> flatList = null;
            IList<TreeViewNode> selectedNodes = null;
            IList<object> selectedItems = null;
            WeakReference treeViewReference = null, listControlReference = null;
            var unloaded = new AutoResetEvent(false);
            RunOnUIThread.Execute(() =>
            {
                p = new TreeViewNode() { Content = "P", IsExpanded = true };
                var a = new TreeViewNode() { Content = "A", IsExpanded = true };
                q = new TreeViewNode() { Content = "Q" };
                a.Children.Add(new TreeViewNode() { Content = "A0" });
                p.Children.Add(a);
                ShowAndRemoveTreeView(unloaded, new[] { p, q }, out treeViewReference, out listControlReference, out flatList, out selectedNodes, out selectedItems);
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

            RunOnUIThread.Execute(() =>
            {
                Func<string> describeRows = () => String.Join(",", flatList.Select(row => (row as TreeViewNode)?.Content as string));
                Verify.AreEqual("P,A,A0,Q", describeRows());

                var p1 = new TreeViewNode() { Content = "P1" };
                var p2 = new TreeViewNode() { Content = "P2" };
                p.Children.Add(p1);
                Verify.IsTrue(selectedNodes.Contains(p1), "A new child of a selected node is selected");
                p.Children.Add(p2);
                q.Children.Add(new TreeViewNode() { Content = "Q0" });
                p.IsExpanded = false;
                p.IsExpanded = true;
                Verify.AreEqual("P,A,A0,P1,P2,Q", describeRows());
                Verify.AreEqual(5, selectedNodes.Count);
                Verify.AreEqual(5, selectedItems.Count);

                selectedNodes.Remove(p2);
                Verify.IsFalse(selectedNodes.Contains(p2));
                Verify.AreEqual(selectedNodes.Count, selectedItems.Count);

                selectedNodes.Add(p);
                selectedNodes.Remove(p);
                Verify.AreEqual(0, selectedNodes.Count);
                Verify.AreEqual(0, selectedItems.Count);

                p.Children.Clear();
                Verify.AreEqual("P,Q", describeRows());
            });
            GC.KeepAlive(flatList);
        }

        // NoInlining, so no local here keeps the TreeView alive.
        [MethodImpl(MethodImplOptions.NoInlining)]
        private void ShowAndRemoveTreeView(AutoResetEvent unloaded, TreeViewNode[] rootNodes, out WeakReference treeViewReference,
            out WeakReference listControlReference, out IObservableVector<object> flatList, out IList<TreeViewNode> selectedNodes, out IList<object> selectedItems)
        {
            var treeView = new TreeView() { Width = 400, Height = 400, SelectionMode = TreeViewSelectionMode.Multiple };
            foreach (var node in rootNodes)
            {
                treeView.RootNodes.Add(node);
            }
            treeView.Unloaded += (sender, args) => unloaded.Set();
            Content = treeView;
            Content.UpdateLayout();
            treeView.SelectedNodes.Add(rootNodes[0]);

            var listControl = VisualTreeUtils.FindVisualChildByName(treeView, "ListControl") as TreeViewList;
            flatList = (IObservableVector<object>)listControl.ItemsSource;
            selectedNodes = treeView.SelectedNodes;
            selectedItems = treeView.SelectedItems;
            treeViewReference = new WeakReference(treeView);
            listControlReference = new WeakReference(listControl);
            Content = null;
        }

        // Makes 5 x 250 random edits at any depth: insert a new subtree, insert a removed node again, remove a node,
        // clear children, and expand or collapse. After each edit, the rows must match the visible nodes in pre-order.
        [TestMethod]
        public void TreeViewFlatListMatchesTreeAfterRandomEdits()
        {
            RunOnUIThread.Execute(() =>
            {
                for (int seed = 1; seed <= 5; seed++)
                {
                    RunRandomEdits(seed, 250);
                }
            });
        }

        // Checks the exact row events of the flat list in node mode. "+i" inserts row i, and "-i" removes it.
        // Selection, focus and automation react to each event, so review them if this order changes.
        [TestMethod]
        public void TreeViewFlatListRaisesRowEventsInExpectedOrder()
        {
            RunOnUIThread.Execute(() =>
            {
                var r = MakeNode("R", true, MakeNode("A", true, MakeNode("A0"), MakeNode("A1")), MakeNode("B"));
                var a = r.Children[0];
                var n = MakeNode("N", true, MakeNode("N0"), MakeNode("N1"));
                var treeView = ShowTreeView(r, MakeNode("Q"));
                using (var recorder = new FlatListRecorder(treeView))
                {
                    Verify.AreEqual("R,A,A0,A1,B,Q", recorder.Rows);
                    recorder.VerifyEdit("Collapse R", () => treeView.Collapse(r), "-2,-2,-1,-1", "R,Q");
                    recorder.VerifyEdit("Expand R", () => treeView.Expand(r), "+1,+2,+3,+4", "R,A,A0,A1,B,Q");
                    recorder.VerifyEdit("Remove A", () => r.Children.Remove(a), "-2,-2,-1", "R,B,Q");
                    recorder.VerifyEdit("Insert expanded N(N0,N1) before B", () => r.Children.Insert(0, n), "+1,+2,+3", "R,N,N0,N1,B,Q");
                    recorder.VerifyEdit("Clear N's children", () => n.Children.Clear(), "-3,-2", "R,N,B,Q");
                    Verify.IsFalse(n.IsExpanded);
                    recorder.VerifyEdit("Replace B with X", () => r.Children[1] = MakeNode("X"), "-2,+2", "R,N,X,Q");
                    recorder.VerifyEdit("Remove root R", () => treeView.RootNodes.Remove(r), "-1,-1,-0", "Q");
                }
            });
        }

        // App code can run while a removed child still has its old row: the parent's HasChildren changes before the flat
        // list removes that row. If the app then moves the child to a later root and adds a sibling after it, the child has
        // 2 rows for a moment, and the new sibling must still go under the later root.
        [TestMethod]
        public void TreeViewInsertAfterANodeMovedDuringItsRemovalKeepsRowsCorrect()
        {
            RunOnUIThread.Execute(() =>
            {
                var c = MakeNode("C");
                var d = MakeNode("D");
                var p = MakeNode("P", true, c);
                var r = MakeNode("R", true, MakeNode("Y"));
                var treeView = ShowTreeView(p, r);
                bool moved = false;
                p.RegisterPropertyChangedCallback(TreeViewNode.HasChildrenProperty, (sender, property) =>
                {
                    if (!moved && !p.HasChildren)
                    {
                        moved = true;
                        r.Children.Add(c);
                        r.Children.Add(d);
                    }
                });
                using (var recorder = new FlatListRecorder(treeView))
                {
                    Verify.AreEqual("P,C,R,Y", recorder.Rows);
                    recorder.VerifyEdit("Move C from P to R, and add D after it", () => p.Children.Remove(c), "+4,+5,-1", "P,R,Y,C,D");
                    recorder.VerifyEdit("Remove D", () => r.Children.Remove(d), "-4", "P,R,Y,C");
                }
            });
        }

        // The same as TreeViewFlatListRaisesRowEventsInExpectedOrder, in content mode, with edits to the data items.
        [TestMethod]
        public void TreeViewContentModeFlatListRaisesRowEventsInExpectedOrder()
        {
            RunOnUIThread.Execute(() =>
            {
                TreeViewItemSource Item(string content, params TreeViewItemSource[] children)
                {
                    var item = new TreeViewItemSource() { Content = content };
                    foreach (var child in children)
                    {
                        item.Children.Add(child);
                    }
                    return item;
                }

                var a = Item("a", Item("a0"), Item("a1"));
                var data = new ObservableCollection<TreeViewItemSource>() { a, Item("b", Item("b0")), Item("c") };
                var treeView = (TreeView)XamlReader.Load(@"
                    <TreeView xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Width='400' Height='800'>
                        <TreeView.ItemTemplate>
                            <DataTemplate>
                                <TreeViewItem ItemsSource='{Binding Children}' Content='{Binding Content}'/>
                            </DataTemplate>
                        </TreeView.ItemTemplate>
                    </TreeView>");
                treeView.ItemsSource = data;
                Content = treeView;
                Content.UpdateLayout();
                var nodeA = treeView.RootNodes[0];
                using (var recorder = new FlatListRecorder(treeView))
                {
                    Verify.AreEqual("a,b,c", recorder.Rows);
                    recorder.VerifyEdit("Expand a", () => treeView.Expand(nodeA), "+1,+2", "a,a0,a1,b,c");
                    recorder.VerifyEdit("Insert d at 1", () => data.Insert(1, Item("d")), "+3", "a,a0,a1,d,b,c");
                    recorder.VerifyEdit("Remove a0", () => a.Children.RemoveAt(0), "-1", "a,a1,d,b,c");
                    recorder.VerifyEdit("Add a2", () => a.Children.Add(Item("a2")), "+2", "a,a1,a2,d,b,c");
                    recorder.VerifyEdit("Replace b with e", () => data[2] = Item("e"), "-4,+4", "a,a1,a2,d,e,c");
                    recorder.VerifyEdit("Collapse a", () => treeView.Collapse(nodeA), "-1,-1", "a,d,e,c");
                    recorder.VerifyEdit("Remove a", () => data.RemoveAt(0), "-0", "d,e,c");
                    recorder.VerifyEdit("Clear the data", () => data.Clear(), "-2,-1,-0", "");
                }
            });
        }

        // Scenario: Content mode whose child collections the TreeView cannot write node moves back to
        //   (IObservableVector<object> without IBindableVector, as in C++/WinRT apps). As drops do, move a0 from A to the
        //   expanded B, and a1 from A to C, which has no child collection, and expand C; the empty A collapses. Then scroll
        //   A, B and C out of view and back, so that containers that showed other rows are prepared for them during
        //   layout. Then set a new collection on B's container.
        // Expected: Scrolling adds no rows and changes no children: A stays empty, a0 stays under B and a1 under C, and
        //   the rows match the nodes. The new collection replaces B's children.
        // Failure means: Preparing a container made TreeViewNode::ItemsSource rebuild the node's children from the
        //   collection (or null) that the node already had. That undoes the moves (duplicate or missing rows) and changes
        //   the list's items during layout, which can crash the list.
        [TestMethod]
        public void TreeViewContentModeKeepsMovedNodesWhenContainersAreRecycled()
        {
            string fillerRows = String.Join(",", Enumerable.Range(0, 100).Select(i => "F" + i));
            string expectedRows = "P,A,B,a0,b0,C,a1," + fillerRows;
            TreeView treeView = null;
            ScrollViewer scrollViewer = null;
            TreeViewNode nodeA = null, nodeB = null, nodeC = null, nodeA0 = null, nodeA1 = null;
            DependencyObject[] originalContainers = null;
            FlatListRecorder recorder = null;

            void ScrollTo(bool end)
            {
                RunOnUIThread.Execute(() =>
                {
                    scrollViewer.ChangeView(null, end ? scrollViewer.ScrollableHeight : 0, null, true);
                    Content.UpdateLayout();
                });
                IdleSynchronizer.Wait();
            }

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    var a = new VectorOnlyItem("A", new VectorOnlyItem("a0"), new VectorOnlyItem("a1"));
                    var b = new VectorOnlyItem("B", new VectorOnlyItem("b0"));
                    var c = new VectorOnlyItem("C") { Children = null };
                    // P comes first because the list can keep the first row's container. 100 rows after A, B and C in a
                    // 200 px high TreeView, so that scrolling to the end reuses their containers.
                    var items = new[] { new VectorOnlyItem("P"), a, b, c }.Concat(Enumerable.Range(0, 100).Select(i => new VectorOnlyItem("F" + i)));
                    treeView = (TreeView)XamlReader.Load(@"
                        <TreeView xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Width='400' Height='200'>
                            <TreeView.ItemTemplate>
                                <DataTemplate>
                                    <TreeViewItem ItemsSource='{Binding Children}' Content='{Binding Content}'/>
                                </DataTemplate>
                            </TreeView.ItemTemplate>
                        </TreeView>");
                    treeView.ItemsSource = new VectorOnlyCollection(items);
                    // Focus stays out of the TreeView, because the list keeps the focused item's container.
                    var focusTarget = new Button() { Content = "Focus" };
                    Content = new StackPanel() { Children = { focusTarget, treeView } };
                    Content.UpdateLayout();
                    Verify.IsTrue(focusTarget.Focus(FocusState.Programmatic), "The button outside the TreeView takes focus");
                    scrollViewer = VisualTreeUtils.FindVisualChildByName(treeView, "ListControl").FindVisualChildByType<ScrollViewer>();
                    nodeA = treeView.RootNodes[1];
                    nodeB = treeView.RootNodes[2];
                    nodeC = treeView.RootNodes[3];
                    nodeA0 = nodeA.Children[0];
                    nodeA1 = nodeA.Children[1];
                    recorder = new FlatListRecorder(treeView);

                    recorder.VerifyEdit("Expand A and B", () => { treeView.Expand(nodeA); treeView.Expand(nodeB); }, "+2,+3,+5", "P,A,a0,a1,B,b0,C," + fillerRows);
                    recorder.VerifyEdit("Move a0 from A to B", () =>
                    {
                        nodeA.Children.RemoveAt(0);
                        nodeB.Children.Insert(0, nodeA0);
                    }, "-2,+4", "P,A,a1,B,a0,b0,C," + fillerRows);
                    recorder.VerifyEdit("Move a1 from A to C, and expand C", () =>
                    {
                        nodeA.Children.RemoveAt(0);
                        nodeC.Children.Insert(0, nodeA1);
                        treeView.Expand(nodeC);
                    }, "-2,+6", expectedRows);
                    Verify.IsFalse(nodeA.IsExpanded, "Removing its last child collapses A");
                    Verify.AreEqual("a0,a1", DescribeItems(a.Children), "Precondition: the moves are not written back to A's children");
                    Verify.AreEqual("b0", DescribeItems(b.Children), "Precondition: the move is not written back to B's children");
                    originalContainers = new[] { nodeA, nodeB, nodeC }.Select(node => treeView.ContainerFromNode(node)).ToArray();
                });
                IdleSynchronizer.Wait();

                ScrollTo(end: true);
                RunOnUIThread.Execute(() =>
                {
                    foreach (var node in new[] { nodeA, nodeB, nodeC })
                    {
                        Verify.IsNull(treeView.ContainerFromNode(node), DescribeItem(node) + " has no container");
                    }
                    Verify.IsTrue(originalContainers.Any(container => DescribeItem(treeView.NodeFromContainer(container)).StartsWith("F")),
                        "A container that showed A, B or C now shows another row");
                });

                ScrollTo(end: false);
                RunOnUIThread.Execute(() =>
                {
                    foreach (var node in new[] { nodeA, nodeB, nodeC })
                    {
                        Verify.IsNotNull(treeView.ContainerFromNode(node), DescribeItem(node) + " is shown again");
                    }
                    Verify.IsFalse(recorder.Events.Any(e => e.StartsWith("+") || e == "reset"),
                        "Scrolling adds no rows, row events: " + String.Join(",", recorder.Events));
                    recorder.VerifyRowsMatchTree("Scroll A, B and C out of view and back");
                    Verify.AreEqual(0, nodeA.Children.Count, "A has no children");
                    Verify.AreEqual("a0,b0", DescribeItems(nodeB.Children), "B's children");
                    Verify.AreSame(nodeA0, nodeB.Children[0], "a0 is the moved node");
                    Verify.AreEqual("a1", DescribeItems(nodeC.Children), "C's children");
                    Verify.AreSame(nodeA1, nodeC.Children[0], "a1 is the moved node");

                    // Containers created during the scroll can collapse B and C, so expand them again before checking the rows.
                    recorder.Dispose();
                    recorder = null;
                    treeView.Expand(nodeB);
                    treeView.Expand(nodeC);
                    Content.UpdateLayout();
                    recorder = new FlatListRecorder(treeView);
                    Verify.AreEqual(expectedRows, recorder.Rows, "Rows with B and C expanded");

                    ((TreeViewItem)treeView.ContainerFromNode(nodeB)).ItemsSource = new VectorOnlyCollection(new[] { new VectorOnlyItem("b1") });
                    Content.UpdateLayout();
                    recorder.VerifyRowsMatchTree("Set a new collection on B's container");
                    Verify.AreEqual("b1", DescribeItems(nodeB.Children), "B's children are the new collection's items");
                    Verify.IsNull(nodeA0.Parent, "a0 is no longer under B");
                    Verify.AreEqual("P,A,B,b1,C,a1," + fillerRows, recorder.Rows, "Rows after the new collection");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() => recorder?.Dispose());
                IdleSynchronizer.Wait();
            }
        }

        // Collapsing R while A1 has focus moves focus through B to Q, the first row after the collapsed rows.
        [TestMethod]
        public void TreeViewCollapseMovesFocusToTheRowAfterTheCollapsedRows()
        {
            TreeView treeView = null;
            TreeViewNode r = null, q = null;
            RunOnUIThread.Execute(() =>
            {
                r = MakeNode("R", true, MakeNode("A", true, MakeNode("A0"), MakeNode("A1")), MakeNode("B"));
                q = MakeNode("Q");
                treeView = ShowTreeView(r, q);
                var containerA1 = (TreeViewItem)treeView.ContainerFromNode(r.Children[0].Children[1]);
                Verify.IsTrue(containerA1.Focus(FocusState.Keyboard), "A1 takes focus");
            });

            // The list control learns the focused row from GotFocus, which is asynchronous.
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var focusedRows = new List<string>();
                treeView.GettingFocus += (sender, args) => focusedRows.Add(args.NewFocusedElement is TreeViewItem item ?
                    DescribeItem(treeView.NodeFromContainer(item)) : args.NewFocusedElement?.GetType().Name);
                treeView.Collapse(r);
                Content.UpdateLayout();
                Verify.AreEqual("B,Q", String.Join(",", focusedRows), "Focus goes through B, then Q");
                Verify.AreSame(treeView.ContainerFromNode(q), Microsoft.UI.Xaml.Input.FocusManager.GetFocusedElement(treeView.XamlRoot), "Focus is on Q");
            });
        }

        // About 250 rows, so that the rows span several of the flat list's storage blocks. After each edit, the rows must
        // match the visible nodes, IndexOf must return the row of each shown node, and -1 for nodes that are not shown.
        [TestMethod]
        public void TreeViewFlatListRowsAndIndexOfStayCorrectWithManyRows()
        {
            RunOnUIThread.Execute(() =>
            {
                TreeViewNode Root(string name, bool isExpanded, int childCount) =>
                    MakeNode(name, isExpanded, Enumerable.Range(0, childCount).Select(i => MakeNode(name + i)).ToArray());

                var a = Root("A", true, 150);
                var hidden = Root("H", false, 3);
                var b = Root("B", true, 100);
                var treeView = ShowTreeView(a, hidden, b);
                var flatList = (IList<object>)((TreeViewList)VisualTreeUtils.FindVisualChildByName(treeView, "ListControl")).ItemsSource;
                using (var recorder = new FlatListRecorder(treeView))
                {
                    void VerifyRowsAndIndexOf(string when, params TreeViewNode[] notShown)
                    {
                        recorder.VerifyRowsMatchTree(when);
                        for (int i = 0; i < flatList.Count; i++)
                        {
                            int index = flatList.IndexOf(flatList[i]);
                            if (index != i)
                            {
                                Verify.Fail($"{when}: IndexOf({DescribeItem(flatList[i])}) is {index}, expected {i}");
                                break;
                            }
                        }
                        foreach (var node in notShown.Append(hidden.Children[0]).Append(MakeNode("New")))
                        {
                            Verify.AreEqual(-1, flatList.IndexOf(node), $"{when}: IndexOf({DescribeItem(node)})");
                        }
                    }

                    VerifyRowsAndIndexOf("Shown");
                    a.IsExpanded = false;
                    VerifyRowsAndIndexOf("Collapse A", a.Children[0], a.Children[149]);
                    a.IsExpanded = true;
                    VerifyRowsAndIndexOf("Expand A");
                    var removed = a.Children[100];
                    a.Children.Insert(0, MakeNode("A+"));
                    a.Children.Remove(removed);
                    VerifyRowsAndIndexOf("Insert a child at the start of A, and remove one in the middle", removed);
                    var replaced = b.Children[50];
                    b.Children[50] = MakeNode("B*");
                    VerifyRowsAndIndexOf("Replace a child of B", replaced);
                    treeView.RootNodes.Remove(a);
                    VerifyRowsAndIndexOf("Remove A", a, a.Children[0], a.Children[149]);
                    b.Children.Clear();
                    VerifyRowsAndIndexOf("Clear the children of B", replaced);
                }
            });
        }

        // Scenario: Node mode, 140 collapsed roots N0..N139 (N0 has a child), so the rows span 3 of the flat list's storage
        //           blocks (rows 0-63, 64-127, 128-139). Through the flat list (TreeViewList.ItemsSource): put N0 also in
        //           row 1 (same block), then also in row 69 (another block), put N1 in row 0 and then in row 1, and write
        //           back N0 and N69. Then, in the 3-block layout, write N70 to row 130 and then to row 5, and N10 to row 132
        //           and then to row 80, and write back the original nodes; finally expand N0.
        // Expected: every write replaces one row in place (one ItemChanged event, same Count). IndexOf returns the FIRST row
        //           that holds a node, wherever its other rows are (same block, a later block, or an earlier and a later
        //           block written in either order: N70 -> 5, N10 -> 10), the row of a node that is only in a later block,
        //           and -1 for a node that was overwritten everywhere. After writing back the original nodes the rows match
        //           the tree again, IndexOf finds every row, and expanding N0 inserts its child row.
        // A failure means: ViewModel::IndexOfItem (indexed_list::find_first) does not return the first of several rows, or
        //           ViewModel::SetAt (indexed_list::replace) leaves stale or missing entries in the row lookup.
        [TestMethod]
        public void TreeViewFlatListIndexOfReturnsTheFirstRowOfARepeatedNode()
        {
            RunOnUIThread.Execute(() =>
            {
                try
                {
                    const int rootCount = 140;
                    var roots = Enumerable.Range(0, rootCount).Select(i => MakeNode("N" + i)).ToArray();
                    roots[0].Children.Add(MakeNode("N0.0"));
                    var treeView = ShowTreeView(roots);
                    var flatList = (IList<object>)((TreeViewList)VisualTreeUtils.FindVisualChildByName(treeView, "ListControl")).ItemsSource;
                    using (var recorder = new FlatListRecorder(treeView))
                    {
                        Verify.AreEqual(rootCount, flatList.Count, "Precondition: one row per root");
                        recorder.VerifyRowsMatchTree("Precondition");

                        void VerifyRow(int row, string expected, string when) =>
                            Verify.AreEqual(expected, DescribeItem(flatList[row]), $"{when}: row {row}");

                        void VerifyIndexOfEveryRoot(string when)
                        {
                            for (int i = 0; i < flatList.Count; i++)
                            {
                                int index = flatList.IndexOf(roots[i]);
                                if (index != i)
                                {
                                    Verify.Fail($"{when}: IndexOf(N{i}) is {index}, expected {i}");
                                    break;
                                }
                            }
                        }

                        flatList[1] = roots[0];
                        Verify.AreEqual(rootCount, flatList.Count, "N0 in row 1: Count does not change");
                        VerifyRow(0, "N0", "N0 in row 1");
                        VerifyRow(1, "N0", "N0 in row 1");
                        VerifyRow(2, "N2", "N0 in row 1");
                        Verify.AreEqual(0, flatList.IndexOf(roots[0]), "N0 in rows 0 and 1: IndexOf returns the first row");
                        Verify.AreEqual(-1, flatList.IndexOf(roots[1]), "N0 in row 1: the overwritten N1 is not found");

                        flatList[69] = roots[0];
                        VerifyRow(69, "N0", "N0 in row 69");
                        VerifyRow(68, "N68", "N0 in row 69");
                        Verify.AreEqual(0, flatList.IndexOf(roots[0]), "N0 in rows 0, 1 and 69: IndexOf returns the first row");
                        Verify.AreEqual(-1, flatList.IndexOf(roots[69]), "N0 in row 69: the overwritten N69 is not found");

                        flatList[0] = roots[1];
                        VerifyRow(0, "N1", "N1 in row 0");
                        Verify.AreEqual(0, flatList.IndexOf(roots[1]), "N1 in row 0: IndexOf finds it");
                        Verify.AreEqual(1, flatList.IndexOf(roots[0]), "N0 in rows 1 and 69: IndexOf returns row 1");

                        flatList[1] = roots[1];
                        VerifyRow(1, "N1", "N1 in row 1");
                        Verify.AreEqual(0, flatList.IndexOf(roots[1]), "N1 in rows 0 and 1: IndexOf returns the first row");
                        Verify.AreEqual(69, flatList.IndexOf(roots[0]), "N0 only in row 69 (the second block): IndexOf finds it there");

                        flatList[0] = roots[0];
                        flatList[69] = roots[69];
                        Verify.AreEqual(rootCount, flatList.Count, "After writing back: Count does not change");
                        Verify.AreEqual("=1,=69,=0,=1,=0,=69", String.Join(",", recorder.Events), "One ItemChanged event per write, at the written row");
                        recorder.VerifyRowsMatchTree("After writing back the original nodes");
                        VerifyIndexOfEveryRoot("After writing back");

                        // Three blocks: a node whose rows are in all three blocks, written in two different orders, so the
                        // result cannot depend on the order in which the lookup visits the blocks.
                        flatList[130] = roots[70];
                        VerifyRow(130, "N70", "N70 in row 130");
                        Verify.AreEqual(70, flatList.IndexOf(roots[70]), "N70 in rows 70 and 130: IndexOf returns row 70");
                        Verify.AreEqual(-1, flatList.IndexOf(roots[130]), "N70 in row 130: the overwritten N130 is not found");
                        flatList[5] = roots[70];
                        VerifyRow(5, "N70", "N70 in row 5");
                        Verify.AreEqual(5, flatList.IndexOf(roots[70]), "N70 in rows 5, 70 and 130 (three blocks): IndexOf returns row 5");
                        Verify.AreEqual(-1, flatList.IndexOf(roots[5]), "N70 in row 5: the overwritten N5 is not found");

                        flatList[132] = roots[10];
                        VerifyRow(132, "N10", "N10 in row 132");
                        Verify.AreEqual(10, flatList.IndexOf(roots[10]), "N10 in rows 10 and 132: IndexOf returns row 10");
                        flatList[80] = roots[10];
                        VerifyRow(80, "N10", "N10 in row 80");
                        Verify.AreEqual(10, flatList.IndexOf(roots[10]), "N10 in rows 10, 80 and 132 (three blocks): IndexOf returns row 10");
                        Verify.AreEqual(-1, flatList.IndexOf(roots[132]), "N10 in row 132: the overwritten N132 is not found");
                        Verify.AreEqual(-1, flatList.IndexOf(roots[80]), "N10 in row 80: the overwritten N80 is not found");

                        flatList[130] = roots[130];
                        flatList[5] = roots[5];
                        flatList[132] = roots[132];
                        flatList[80] = roots[80];
                        Verify.AreEqual(rootCount, flatList.Count, "After writing back the three-block rows: Count does not change");
                        Verify.AreEqual("=1,=69,=0,=1,=0,=69,=130,=5,=132,=80,=130,=5,=132,=80", String.Join(",", recorder.Events),
                            "One ItemChanged event per write, at the written row (three-block writes included)");
                        recorder.VerifyRowsMatchTree("After writing back the three-block rows");
                        VerifyIndexOfEveryRoot("After writing back the three-block rows");

                        roots[0].IsExpanded = true;
                        Content.UpdateLayout();
                        Verify.AreEqual(rootCount + 1, flatList.Count, "Expanding N0 adds its child row");
                        VerifyRow(1, "N0.0", "After expanding N0");
                        Verify.AreEqual(1, flatList.IndexOf(roots[0].Children[0]), "IndexOf finds N0's child row");
                        Verify.AreEqual(2, flatList.IndexOf(roots[1]), "IndexOf finds N1 after the inserted row");
                        recorder.VerifyRowsMatchTree("After expanding N0");
                    }
                }
                catch (Exception e)
                {
                    Verify.Fail("Unexpected exception on the UI thread: " + e);
                }
                finally
                {
                    Content = null;
                }
            });
            IdleSynchronizer.Wait();
        }

        // Benchmark. It never fails on timing, and only logs the time in ms, including layout, to collapse and expand a
        // root with 2,000 children.
        [TestMethod]
        public void TreeViewExpandCollapseBenchmark()
        {
            const int children = 2000;
            MeasureExpandCollapse("no other rows", children, rowsBefore: 0, rowsAfter: 0);
            MeasureExpandCollapse(children + " rows after", children, rowsBefore: 0, rowsAfter: children);
            MeasureExpandCollapse(children + " rows before", children, rowsBefore: children, rowsAfter: 0);
        }

        // Benchmark. It never fails on timing, and only logs the time in ms, including layout, to add 2,000 children
        // one at a time to an expanded root. Apps do this when they fill an expanded node.
        [TestMethod]
        public void TreeViewAddChildrenToExpandedNodeBenchmark()
        {
            const int children = 2000;
            RunOnUIThread.Execute(() =>
            {
                var root = MakeNode("Root", true);
                var treeView = ShowTreeView(root);

                var stopwatch = global::System.Diagnostics.Stopwatch.StartNew();
                for (int i = 0; i < children; i++)
                {
                    root.Children.Add(MakeNode("Root." + i));
                }
                Content.UpdateLayout();
                Log.Comment($"Add {children} children to an expanded root: {stopwatch.Elapsed.TotalMilliseconds:F0} ms");
                var listControl = (TreeViewList)VisualTreeUtils.FindVisualChildByName(treeView, "ListControl");
                Verify.AreEqual(children + 1, ((IObservableVector<object>)listControl.ItemsSource).Count, "rows after adding the children");
                Content = null;
            });
            IdleSynchronizer.Wait();
        }

        private void RunRandomEdits(int seed, int editCount)
        {
            var random = new Random(seed);
            int nextId = 0;
            TreeViewNode CreateSubtree(int depth)
            {
                var node = MakeNode("N" + nextId++, random.Next(2) == 0);
                for (int i = depth > 0 ? random.Next(4) : 0; i > 0; i--)
                {
                    node.Children.Add(CreateSubtree(depth - 1));
                }
                return node;
            }

            var treeView = ShowTreeView(CreateSubtree(3), CreateSubtree(3), CreateSubtree(3));
            var removedNodes = new List<TreeViewNode>();

            // Applies one random edit and returns a description of it.
            string ApplyRandomEdit()
            {
                // Every node in the tree, shown or not, with the collection that holds it.
                var slots = new List<(TreeViewNode Node, IList<TreeViewNode> Siblings)>();
                void AddSlots(IList<TreeViewNode> siblings)
                {
                    foreach (var node in siblings)
                    {
                        slots.Add((node, siblings));
                        AddSlots(node.Children);
                    }
                }
                AddSlots(treeView.RootNodes);

                int kind = slots.Count == 0 ? 0 : random.Next(5);
                if (kind == 1 && removedNodes.Count == 0)
                {
                    kind = 0;
                }
                if (kind == 0 && slots.Count > 120)
                {
                    kind = 2;
                }

                if (kind <= 1)
                {
                    var node = kind == 0 ? CreateSubtree(random.Next(3)) : removedNodes[random.Next(removedNodes.Count)];
                    removedNodes.Remove(node);
                    int pick = random.Next(slots.Count + 1);
                    var target = pick == slots.Count ? treeView.RootNodes : slots[pick].Node.Children;
                    int index = random.Next(target.Count + 1);
                    target.Insert(index, node);
                    return $"insert {DescribeItem(node)} at {index}";
                }

                var slot = slots[random.Next(slots.Count)];
                if (kind == 2)
                {
                    slot.Siblings.Remove(slot.Node);
                    removedNodes.Add(slot.Node);
                    return $"remove {DescribeItem(slot.Node)}";
                }
                if (kind == 3 && slot.Node.Children.Count > 0)
                {
                    removedNodes.AddRange(slot.Node.Children);
                    slot.Node.Children.Clear();
                    return $"clear the children of {DescribeItem(slot.Node)}";
                }
                slot.Node.IsExpanded = !slot.Node.IsExpanded;
                return $"set IsExpanded={slot.Node.IsExpanded} on {DescribeItem(slot.Node)}";
            }

            using (var recorder = new FlatListRecorder(treeView))
            {
                for (int edit = 0; edit < editCount; edit++)
                {
                    string description = ApplyRandomEdit();
                    if (edit % 10 == 9)
                    {
                        treeView.UpdateLayout();
                    }
                    recorder.VerifyRowsMatchTree($"Seed {seed}, edit {edit}, {description}");
                }
            }
        }

        private void MeasureExpandCollapse(string scenario, int children, int rowsBefore, int rowsAfter)
        {
            TreeViewNode CreateRoot(string name, int childCount) =>
                MakeNode(name, true, Enumerable.Range(0, childCount).Select(i => MakeNode(name + "." + i)).ToArray());

            RunOnUIThread.Execute(() =>
            {
                var root = CreateRoot("Measured", children);
                var rootNodes = new List<TreeViewNode>() { root };
                if (rowsBefore > 0)
                {
                    rootNodes.Insert(0, CreateRoot("Before", rowsBefore));
                }
                if (rowsAfter > 0)
                {
                    rootNodes.Add(CreateRoot("After", rowsAfter));
                }
                ShowTreeView(rootNodes.ToArray());

                double Time(Action change)
                {
                    var stopwatch = global::System.Diagnostics.Stopwatch.StartNew();
                    change();
                    Content.UpdateLayout();
                    return stopwatch.Elapsed.TotalMilliseconds;
                }

                double collapse = Time(() => root.IsExpanded = false);
                double expand = Time(() => root.IsExpanded = true);
                Log.Comment($"A root with {children} children, {scenario}: collapse {collapse:F0} ms, expand {expand:F0} ms");
                Content = null;
            });
            IdleSynchronizer.Wait();
        }

        // Calls Windows.Foundation.Collections.IVector<TreeViewNode>.ReplaceAll, which C#'s IList<T> projection does not
        // expose, on a TreeViewNode.Children vector, and returns its HRESULT.
        private static class NativeTreeViewNodeVector
        {
            // IVector<T> vtable slots after IInspectable's 6: GetAt 6, Size 7, GetView 8, IndexOf 9, SetAt 10,
            // InsertAt 11, RemoveAt 12, Append 13, RemoveAtEnd 14, Clear 15, GetMany 16, ReplaceAll 17.
            private const int GetManySlot = 16;
            private const int ReplaceAllSlot = 17;

            // The values must not be in any Children vector yet.
            public static unsafe int ReplaceAll(IList<TreeViewNode> children, params TreeViewNode[] values)
            {
                // The values' ABI pointers, in the element type of IVector<TreeViewNode>, come from a native vector
                // that holds them for a moment and is emptied again, so that the values have no parent.
                var holder = new TreeViewNode();
                foreach (var value in values)
                {
                    holder.Children.Add(value);
                }
                var items = new IntPtr[values.Length];
                IntPtr holderVector = QueryVector(holder.Children);
                IntPtr vector = QueryVector(children);
                try
                {
                    fixed (IntPtr* itemsPointer = items)
                    {
                        uint actual = 0;
                        int hr = ((delegate* unmanaged<IntPtr, uint, uint, IntPtr*, uint*, int>)(*(IntPtr**)holderVector)[GetManySlot])(
                            holderVector, 0, (uint)items.Length, itemsPointer, &actual);
                        Verify.AreEqual(0, hr, "GetMany HRESULT");
                        Verify.AreEqual((uint)items.Length, actual, "GetMany count");
                        holder.Children.Clear();
                        return ((delegate* unmanaged<IntPtr, uint, IntPtr*, int>)(*(IntPtr**)vector)[ReplaceAllSlot])(
                            vector, (uint)items.Length, itemsPointer);
                    }
                }
                finally
                {
                    foreach (var item in items.Where(item => item != IntPtr.Zero))
                    {
                        global::System.Runtime.InteropServices.Marshal.Release(item);
                    }
                    global::System.Runtime.InteropServices.Marshal.Release(holderVector);
                    global::System.Runtime.InteropServices.Marshal.Release(vector);
                }
            }

            private static IntPtr QueryVector(IList<TreeViewNode> children)
            {
                var iid = WinRT.GuidGenerator.CreateIID(typeof(IList<TreeViewNode>));
                int hr = ((WinRT.IWinRTObject)children).NativeObject.TryAs(iid, out IntPtr vector);
                Verify.IsTrue(hr >= 0 && vector != IntPtr.Zero, "Children must be a native IVector<TreeViewNode>");
                return vector;
            }
        }
        private static TreeViewNode MakeNode(string content, bool isExpanded = false, params TreeViewNode[] children)
        {
            var node = new TreeViewNode() { Content = content, IsExpanded = isExpanded };
            foreach (var child in children)
            {
                node.Children.Add(child);
            }
            return node;
        }

        // Shows a laid out TreeView with the given root nodes. Must be called on the UI thread.
        private TreeView ShowTreeView(params TreeViewNode[] rootNodes)
        {
            var treeView = new TreeView() { Width = 400, Height = 400 };
            foreach (var node in rootNodes)
            {
                treeView.RootNodes.Add(node);
            }
            Content = treeView;
            Content.UpdateLayout();
            return treeView;
        }

        // The rows that the flat list should hold: every node whose ancestors are all expanded, in pre-order.
        private static IEnumerable<object> GetVisibleNodesInPreOrder(IEnumerable<TreeViewNode> nodes)
        {
            return nodes.SelectMany(node => new object[] { node }.Concat(
                node.IsExpanded ? GetVisibleNodesInPreOrder(node.Children) : Enumerable.Empty<object>()));
        }

        // A row name: the node Content, or the TreeViewItemSource.Content for a data item or a content mode node.
        private static string DescribeItem(object item)
        {
            if (item is TreeViewNode node)
            {
                item = node.Content;
            }
            return (item as TreeViewItemSource)?.Content ?? item as string ?? item?.ToString() ?? "null";
        }

        private static string DescribeItems(IEnumerable<object> items)
        {
            return String.Join(",", items.Select(DescribeItem));
        }

        // A content mode data item whose children are in a VectorOnlyCollection.
        public sealed class VectorOnlyItem
        {
            public VectorOnlyItem(string content, params VectorOnlyItem[] children)
            {
                Content = content;
                Children = new VectorOnlyCollection(children);
            }

            public string Content { get; }
            public VectorOnlyCollection Children { get; set; }

            public override string ToString() => Content;
        }

        // An IObservableVector<object> that is not a System.Collections.IList, so it is not an IBindableVector, like the
        // collections of C++/WinRT apps. The TreeView writes node edits back only to an IBindableVector. It never changes.
        public sealed partial class VectorOnlyCollection : IObservableVector<object>
        {
            private readonly List<object> m_items;

            public VectorOnlyCollection(IEnumerable<object> items)
            {
                m_items = new List<object>(items);
            }

            // Never raised, because the collection never changes.
            public event VectorChangedEventHandler<object> VectorChanged { add { } remove { } }

            public object this[int index] { get => m_items[index]; set => throw new NotSupportedException(); }
            public int Count => m_items.Count;
            public bool IsReadOnly => true;
            public void Add(object item) => throw new NotSupportedException();
            public void Clear() => throw new NotSupportedException();
            public bool Contains(object item) => m_items.Contains(item);
            public void CopyTo(object[] array, int arrayIndex) => m_items.CopyTo(array, arrayIndex);
            public IEnumerator<object> GetEnumerator() => m_items.GetEnumerator();
            global::System.Collections.IEnumerator global::System.Collections.IEnumerable.GetEnumerator() => m_items.GetEnumerator();
            public int IndexOf(object item) => m_items.IndexOf(item);
            public void Insert(int index, object item) => throw new NotSupportedException();
            public bool Remove(object item) => throw new NotSupportedException();
            public void RemoveAt(int index) => throw new NotSupportedException();
        }

        // Records the flat list's row events as "+i", "-i", "=i" or "reset", and replays each one on a copy. The list
        // control applies each event when it is raised, so the copy must match the rows after every event.
        private sealed class FlatListRecorder : IDisposable
        {
            private readonly TreeView m_treeView;
            private readonly IObservableVector<object> m_list;
            private readonly List<object> m_copy;
            private readonly List<string> m_events = new List<string>();
            private string m_firstError;

            public FlatListRecorder(TreeView treeView)
            {
                m_treeView = treeView;
                var listControl = (TreeViewList)VisualTreeUtils.FindVisualChildByName(treeView, "ListControl");
                m_list = (IObservableVector<object>)listControl.ItemsSource;
                m_copy = ReadList();
                m_list.VectorChanged += OnVectorChanged;
            }

            public string Rows => DescribeItems(ReadList());

            // The row events since the last VerifyEdit.
            public IReadOnlyList<string> Events => m_events;

            public void Dispose()
            {
                m_list.VectorChanged -= OnVectorChanged;
            }

            // Fails if an event did not replay to the rows, or if the rows differ from the visible nodes.
            public void VerifyRowsMatchTree(string when)
            {
                string expected = DescribeItems(GetVisibleNodesInPreOrder(m_treeView.RootNodes));
                string rows = Rows;
                if (m_firstError != null || rows != expected)
                {
                    Verify.Fail($"{when}: {m_firstError ?? "rows [" + rows + "], expected [" + expected + "]"}");
                }
            }

            // Applies one edit, then checks the events that it raised and the rows after it.
            public void VerifyEdit(string edit, Action action, string expectedEvents, string expectedRows)
            {
                action();
                m_treeView.UpdateLayout();
                VerifyRowsMatchTree(edit);
                Verify.AreEqual(expectedEvents, String.Join(",", m_events), edit + ": row events");
                Verify.AreEqual(expectedRows, Rows, edit + ": rows");
                m_events.Clear();
            }

            private List<object> ReadList()
            {
                return Enumerable.Range(0, m_list.Count).Select(i => m_list[i]).ToList();
            }

            private void OnVectorChanged(IObservableVector<object> sender, IVectorChangedEventArgs args)
            {
                int index = (int)args.Index;
                var rows = ReadList();
                string error = null;
                try
                {
                    switch (args.CollectionChange)
                    {
                        case CollectionChange.ItemInserted:
                            m_events.Add("+" + index);
                            m_copy.Insert(index, rows[index]);
                            break;
                        case CollectionChange.ItemRemoved:
                            m_events.Add("-" + index);
                            m_copy.RemoveAt(index);
                            break;
                        case CollectionChange.ItemChanged:
                            m_events.Add("=" + index);
                            m_copy[index] = rows[index];
                            break;
                        default:
                            m_events.Add("reset");
                            m_copy.Clear();
                            m_copy.AddRange(rows);
                            break;
                    }
                }
                catch (ArgumentOutOfRangeException)
                {
                    error = "the index is out of range";
                }

                if (m_firstError == null && (error != null || !m_copy.SequenceEqual(rows)))
                {
                    m_firstError = $"event {m_events.Last()} ({error ?? "replayed [" + DescribeItems(m_copy) + "]"}), but the rows are [{DescribeItems(rows)}]";
                }
            }
        }

        // Reads the glyph text, font size and foreground from a TreeViewItem chevron glyph template part, which is a
        // TextBlock (Text) today and may be a FontIcon (Glyph); fails clearly for any other part type.
        private static (string Glyph, double FontSize, Brush Foreground) ReadGlyphPart(FrameworkElement part, string partName)
        {
            if (part is TextBlock textBlock)
            {
                return (textBlock.Text, textBlock.FontSize, textBlock.Foreground);
            }
            if (part is FontIcon fontIcon)
            {
                return (fontIcon.Glyph, fontIcon.FontSize, fontIcon.Foreground);
            }
            Verify.Fail(partName + " is a " + (part == null ? "null" : part.GetType().FullName) + ", expected TextBlock or FontIcon");
            throw new InvalidOperationException(partName + " has an unsupported type");
        }

        // Flattened view of the inner list (node mode) as comma-separated node content.
        private static string GetFlattenedContent(TreeViewList listControl)
        {
            return String.Join(",", listControl.Items.Select(item => (item as TreeViewNode)?.Content as string));
        }

        private static string GetMultiSelectState(TreeViewItem container)
        {
            var templateRoot = VisualTreeHelper.GetChild(container, 0) as FrameworkElement;
            var group = VisualStateManager.GetVisualStateGroups(templateRoot).First(g => g.Name == "TreeViewMultiSelectStates");
            return group.CurrentState?.Name;
        }

        private static CheckBox GetMultiSelectCheckBox(TreeViewItem container)
        {
            var checkBox = VisualTreeUtils.FindVisualChildByName(container, "MultiSelectCheckBox") as CheckBox;
            Verify.IsNotNull(checkBox, "Realized TreeViewItem must have a MultiSelectCheckBox");
            return checkBox;
        }

        private static void VerifySelectedNodeSet(TreeView treeView, params TreeViewNode[] expected)
        {
            var actual = String.Join(",", treeView.SelectedNodes.Select(n => n.Content as string));
            Log.Comment("SelectedNodes: " + actual);
            Verify.AreEqual(expected.Length, treeView.SelectedNodes.Count, "SelectedNodes count (actual: " + actual + ")");
            Verify.AreEqual(expected.Length, treeView.SelectedItems.Count, "SelectedItems count");
            foreach (var node in expected)
            {
                Verify.IsTrue(treeView.SelectedNodes.Contains(node), "SelectedNodes should contain " + node.Content);
                Verify.IsTrue(treeView.SelectedItems.Contains(node), "SelectedItems should contain " + node.Content);
            }
        }

        private void VerifySelectedNodesAndSelectedItems(TreeView treeView, string[] expected)
        {
            var expectedStr = String.Join(", ", expected);
            var actualNodesStr = String.Join(", ", treeView.SelectedNodes.Select(node => (node.Content as TreeViewItemSource)?.Content));
            var actualItemsStr = String.Join(", ", treeView.SelectedItems.Select(item => (item as TreeViewItemSource)?.Content));

            Log.Comment($"Verify SelectedItems and SelectedNodes of TreeView. Expected: [{expectedStr}], Actual Nodes: [{actualNodesStr}], ActualItems: [{actualItemsStr}]");

            Log.Comment($"Verify TreeView.SelectedNodes");
            Verify.AreEqual(expected.Length, treeView.SelectedNodes.Count, "Verify TreeView SelectedNodes count");
            for(int i=0; i<expected.Length; i++)
            {
                var nodeContent = treeView.SelectedNodes[i].Content as TreeViewItemSource;
                Verify.IsNotNull(nodeContent);
                Verify.AreEqual(expected[i], nodeContent.Content, $"Verify TreeView SelectedNodes[{i}]");
            }

            Log.Comment($"Verify TreeView.SelectedItems");
            Verify.AreEqual(expected.Length, treeView.SelectedItems.Count, "Verify TreeView SelectedItems count");
            for (int i = 0; i < expected.Length; i++)
            {
                var selectedItem = treeView.SelectedItems[i] as TreeViewItemSource;
                Verify.IsNotNull(selectedItem);
                Verify.AreEqual(expected[i], selectedItem.Content, $"Verify TreeView SelectedItems[{i}]");
            }
        }

        private ObservableCollection<TreeViewItemSource> CreateItems(int itemsPerLevel = 3, int depth = 3)
        {
            ObservableCollection<TreeViewItemSource> items = new ObservableCollection<TreeViewItemSource>();
            foreach (var item in CreateItemsImpl(itemsPerLevel, depth))
            {
                items.Add(item);
            }
            return items;
        }

        private IEnumerable<TreeViewItemSource> CreateItemsImpl(int numItems, int depth, string prefix = "")
        {
            List<TreeViewItemSource> items = new List<TreeViewItemSource>();
            for (int i = 0; i < numItems; i++)
            {
                string name;
                if (string.IsNullOrEmpty(prefix))
                {
                    name = $"{i}";
                }
                else
                {
                    name = $"{prefix}.{i}";
                }
                TreeViewItemSource item = new TreeViewItemSource();
                item.Content = name;
                if (depth > 1)
                {
                    var children = CreateItemsImpl(numItems, depth - 1, name);
                    foreach (var child in children)
                    {
                        item.Children.Add(child);
                    }
                }
                items.Add(item);
            }
            return items;
        }

        // Scenario: Content mode; 100 "A" items followed by 100 "B" items; ItemTemplateSelector returns a DataTemplate
        //   whose root is a TreeViewItem tagged "A" or "B" (the pattern apps use to bind TreeViewItem.ItemsSource per
        //   data type). Jump to the end and back, then scroll down step by step, so the panel recycles containers built from
        //   one template for items that select the other (GitHub #9440, #9189).
        // Expected: every realized container is the root of the template selected for its item (Tag matches the item's
        //   kind) and shows that item's content.
        // Failure means: TreeViewList reused a TreeViewItem created as the root of one DataTemplate for an item that
        //   selects another template. That container keeps the other template's content and bindings, which show wrong
        //   data or, with x:Bind, throw an invalid cast and crash the app.
        [TestMethod]
        public void TreeViewTemplateSelectorWithTreeViewItemRootsUsesMatchingContainers()
        {
            VerifyTemplateSelectorContainersMatchItemsWhileScrolling(rootIsTreeViewItemA: true, rootIsTreeViewItemB: true);
        }

        // Scenario: Same as above, but the selected DataTemplates hold a TextBlock (not a TreeViewItem), so TreeViewList
        //   generates the TreeViewItem containers and applies the selected template as their ContentTemplate.
        // Expected: every realized container's ContentTemplateRoot comes from the template selected for its item.
        // Failure means: container recycling no longer re-applies the selected template to recycled TreeViewItems.
        [TestMethod]
        public void TreeViewTemplateSelectorWithContentTemplatesUsesMatchingTemplates()
        {
            VerifyTemplateSelectorContainersMatchItemsWhileScrolling(rootIsTreeViewItemA: false, rootIsTreeViewItemB: false);
        }

        // Scenario: Same as above, but only template A has a TreeViewItem root; template B holds a TextBlock, so B items
        //   get containers generated by TreeViewList with B as their ContentTemplate.
        // Expected: A items always get a template A root; B items always get a generated container (no Tag) whose
        //   ContentTemplateRoot comes from template B.
        // Failure means: TreeViewList handed a template A root to a B item (it keeps A's content), or put a generated
        //   container where a template A root is needed.
        [TestMethod]
        public void TreeViewTemplateSelectorMixingTreeViewItemAndContentRootsUsesMatchingContainers()
        {
            VerifyTemplateSelectorContainersMatchItemsWhileScrolling(rootIsTreeViewItemA: true, rootIsTreeViewItemB: false);
        }

        // Scenario: Same as the mixed test, but the TreeView is re-templated to use DerivedContainerTreeViewList, whose
        //   GetContainerForItemOverride returns DerivedContainerTreeViewItem.
        // Expected: every B item (plain template) gets a DerivedContainerTreeViewItem, including containers that
        //   TreeViewList creates itself when it rejects a template A root suggested for a B item.
        // Failure means: TreeViewList created a base TreeViewItem for a replacement container instead of calling the
        //   (overridden) GetContainerForItemOverride, so a derived list that expects its own container type gets another.
        [TestMethod]
        public void TreeViewTemplateSelectorReplacementContainersComeFromGetContainerForItemOverride()
        {
            VerifyTemplateSelectorContainersMatchItemsWhileScrolling(rootIsTreeViewItemA: true, rootIsTreeViewItemB: false, useDerivedListControl: true);
        }

        // Scenario: A derived TreeViewList returns false from IsItemItsOwnContainerOverride, opting out of using
        //   TreeViewItem template roots as containers. Its selector returns two such templates, while
        //   GetContainerForItemOverride supplies DerivedContainerTreeViewItem containers.
        // Expected: both items get generated derived containers, with the selected TreeViewItem roots as content.
        // Failure means: template-root matching bypassed IsItemItsOwnContainerOverride and supplied a template root
        //   as the outer container even though the derived list explicitly rejected that use.
        [TestMethod]
        public void TreeViewTemplateSelectorTryToBreakIsItemItsOwnContainerOverride()
        {
            TreeViewList listControl = null;
            RunOnUIThread.Execute(() =>
            {
                Func<string, DataTemplate> makeTemplate = (kind) => (DataTemplate)XamlReader.Load(
                    $@"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                           <TreeViewItem Tag='{kind}' Content='{{Binding Content}}'/>
                       </DataTemplate>");
                var resources = new TreeViewItemTemplateSelectorTestPage().Resources;
                var treeView = new TreeView()
                {
                    Width = 400,
                    Height = 400,
                    Template = (ControlTemplate)resources["TreeViewWithNonContainerTemplateRootsTemplate"],
                    ItemTemplateSelector = new TreeViewKindTemplateSelector()
                    {
                        TemplateA = makeTemplate("A"),
                        TemplateB = makeTemplate("B")
                    },
                    ItemsSource = new ObservableCollection<TreeViewItemSource>()
                    {
                        new TreeViewItemSource() { Content = "A.0" },
                        new TreeViewItemSource() { Content = "B.0" }
                    }
                };
                Content = treeView;
                Content.UpdateLayout();
                listControl = VisualTreeUtils.FindVisualChildByName(treeView, "ListControl") as TreeViewList;
                Verify.IsTrue(listControl is NonContainerTemplateRootTreeViewList,
                    "the list opts out of treating template roots as containers");
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(2, listControl.Items.Count);
                for (int i = 0; i < listControl.Items.Count; i++)
                {
                    var item = (TreeViewItemSource)listControl.Items[i];
                    var container = listControl.ContainerFromIndex(i) as TreeViewItem;
                    Verify.IsNotNull(container, $"item {i} is realized");
                    Verify.IsTrue(container is DerivedContainerTreeViewItem,
                        $"item {i} must use GetContainerForItemOverride, not the rejected template root");
                    Verify.IsNull(container.Tag, $"item {i}: the outer container is not the selected template root");
                    var root = container.ContentTemplateRoot as TreeViewItem;
                    Verify.IsNotNull(root, $"item {i}: the TreeViewItem template root is the container's content");
                    Verify.AreEqual(item.Content.Substring(0, 1), root.Tag as string,
                        $"item {i}: the selected template is applied inside the generated container");
                    Verify.AreEqual(item.Content, root.Content as string, $"item {i}: the template shows its item");
                }
            });
        }

        private void VerifyTemplateSelectorContainersMatchItemsWhileScrolling(bool rootIsTreeViewItemA, bool rootIsTreeViewItemB, bool useDerivedListControl = false)
        {
            Func<string, bool> rootIsTreeViewItem = (kind) => kind == "A" ? rootIsTreeViewItemA : rootIsTreeViewItemB;
            const int itemsPerKind = 100;
            TreeViewList listControl = null;

            RunOnUIThread.Execute(() =>
            {
                Func<string, DataTemplate> makeTemplate = (kind) => (DataTemplate)XamlReader.Load(rootIsTreeViewItem(kind) ?
                    $@"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                           <TreeViewItem Tag='{kind}' ItemsSource='{{Binding Children}}' Content='{{Binding Content}}'/>
                       </DataTemplate>" :
                    $@"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                           <TextBlock Tag='{kind}' Text='{{Binding Content}}'/>
                       </DataTemplate>");

                var items = new ObservableCollection<TreeViewItemSource>();
                foreach (var kind in new[] { "A", "B" })
                {
                    for (int i = 0; i < itemsPerKind; i++)
                    {
                        items.Add(new TreeViewItemSource() { Content = $"{kind}.{i}" });
                    }
                }

                var treeView = new TreeView() {
                    Width = 400,
                    Height = 400,
                    ItemTemplateSelector = new TreeViewKindTemplateSelector() { TemplateA = makeTemplate("A"), TemplateB = makeTemplate("B") },
                    ItemsSource = items
                };
                if (useDerivedListControl)
                {
                    treeView.Template = (ControlTemplate)XamlReader.Load(
                        @"<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                                           xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                                           xmlns:muxcontrols='using:Microsoft.UI.Xaml.Controls'
                                           xmlns:local='using:MUXControlsTestApp'
                                           TargetType='muxcontrols:TreeView'>
                              <local:DerivedContainerTreeViewList x:Name='ListControl' ItemTemplateSelector='{TemplateBinding ItemTemplateSelector}'/>
                          </ControlTemplate>");
                }
                Content = treeView;
                Content.UpdateLayout();
                listControl = VisualTreeUtils.FindVisualChildByName(treeView, "ListControl") as TreeViewList;
                Verify.AreEqual(useDerivedListControl, listControl is DerivedContainerTreeViewList, "the TreeView uses the expected list control");
            });
            IdleSynchronizer.Wait();

            Action<string> verifyRealizedContainers = (step) =>
            {
                RunOnUIThread.Execute(() =>
                {
                    int realizedCount = 0;
                    for (int i = 0; i < listControl.Items.Count; i++)
                    {
                        var container = listControl.ContainerFromIndex(i) as TreeViewItem;
                        if (container == null) continue;
                        realizedCount++;

                        var item = (TreeViewItemSource)listControl.Items[i];
                        var expectedKind = item.Content.Substring(0, 1);
                        var templateRoot = rootIsTreeViewItem(expectedKind) ? container : container.ContentTemplateRoot as FrameworkElement;
                        Verify.AreEqual(expectedKind, templateRoot?.Tag as string,
                            $"{step}: the container of item '{item.Content}' (index {i}) must come from template {expectedKind}");
                        if (rootIsTreeViewItem(expectedKind))
                        {
                            Verify.AreEqual(item.Content, container.Content as string, $"{step}: content of item at index {i}");
                        }
                        else
                        {
                            Verify.IsNull(container.Tag, $"{step}: item '{item.Content}' (index {i}) must not get a template root container");
                            if (useDerivedListControl)
                            {
                                Verify.IsTrue(container is DerivedContainerTreeViewItem,
                                    $"{step}: the container of item '{item.Content}' (index {i}) must come from GetContainerForItemOverride, got {container.GetType().Name}");
                            }
                        }
                    }
                    Verify.IsGreaterThan(realizedCount, 0, $"{step}: some containers are realized");
                });
            };

            Action<Func<ScrollViewer, double>, string> scrollTo = (getOffset, step) =>
            {
                double expectedOffset = 0;
                RunOnUIThread.Execute(() =>
                {
                    var scrollViewer = VisualTreeUtils.FindVisualChildByType<ScrollViewer>(listControl);
                    expectedOffset = getOffset(scrollViewer);
                    scrollViewer.ChangeView(null, expectedOffset, null, true /* disableAnimation */);
                });
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    var scrollViewer = VisualTreeUtils.FindVisualChildByType<ScrollViewer>(listControl);
                    Verify.IsLessThan(Math.Abs(scrollViewer.VerticalOffset - expectedOffset), 1.0, $"{step}: the list scrolled");
                });
                verifyRealizedContainers(step);
            };

            verifyRealizedContainers("initial");
            // Jump from the A block to the end of the B block and back, then walk down one viewport at a time.
            scrollTo((sv) => sv.ScrollableHeight, "after jumping to the end");
            scrollTo((sv) => 0, "after jumping back to the top");
            for (int step = 1; step <= 12; step++)
            {
                scrollTo((sv) => Math.Min(sv.ScrollableHeight, sv.VerticalOffset + 300), $"after scrolling down step {step}");
            }
        }

        // Scenario: Content mode, 100 "A" + 100 "B" items. First the ItemTemplateSelector creates a new TreeViewItem-rooted
        //   template per call (more than 16 in the first layout, so TreeViewList stops matching containers). Then the app sets
        //   a selector with two shared TreeViewItem-rooted templates (tagged A/B), scrolls, replaces ItemsSource with B items
        //   followed by A items and scrolls again. The app also handles the inner list's ChoosingItemContainer and leaves it alone.
        // Expected: after the selector change every realized container comes from its item's template, also after the
        //   ItemsSource change, and the app's ChoosingItemContainer handler still runs.
        // Failure means: TreeViewList kept its "stopped" state (or its template count) from the previous selector, so the
        //   items panel hands containers of one template to items of the other again (GitHub #9440).
        [TestMethod]
        public void TreeViewTemplateSelectorMatchingRestartsWhenSelectorOrItemsSourceChanges()
        {
            TreeView treeView = null;
            TreeViewList listControl = null;
            int appChoosingItemContainerCalls = 0;
            Func<bool, ObservableCollection<TreeViewItemSource>> makeItems = (aFirst) =>
            {
                var items = new ObservableCollection<TreeViewItemSource>();
                foreach (var kind in aFirst ? new[] { "A", "B" } : new[] { "B", "A" })
                {
                    for (int i = 0; i < 100; i++) items.Add(new TreeViewItemSource() { Content = $"{kind}.{i}" });
                }
                return items;
            };

            RunOnUIThread.Execute(() =>
            {
                treeView = new TreeView() {
                    Width = 400,
                    Height = 400,
                    ItemTemplateSelector = new TreeViewNewTemplatePerCallSelector(),
                    ItemsSource = makeItems(true)
                };
                Content = treeView;
                Content.UpdateLayout();
                listControl = VisualTreeUtils.FindVisualChildByName(treeView, "ListControl") as TreeViewList;
                listControl.ChoosingItemContainer += (s, e) => { appChoosingItemContainerCalls++; };
            });
            IdleSynchronizer.Wait();

            Action<string> verify = (step) =>
            {
                RunOnUIThread.Execute(() =>
                {
                    for (int i = 0; i < listControl.Items.Count; i++)
                    {
                        if (listControl.ContainerFromIndex(i) is TreeViewItem container)
                        {
                            var item = (TreeViewItemSource)listControl.Items[i];
                            var expectedKind = item.Content.Substring(0, 1);
                            Verify.AreEqual(expectedKind, container.Tag as string,
                                $"{step}: the container of item '{item.Content}' (index {i}) must come from template {expectedKind}");
                            Verify.AreEqual(item.Content, container.Content as string, $"{step}: content of item at index {i}");
                        }
                    }
                });
            };
            Action<string> scrollAround = (phase) =>
            {
                var offsets = new List<Func<ScrollViewer, double>>() { (sv) => sv.ScrollableHeight, (sv) => 0 };
                for (int step = 1; step <= 12; step++) offsets.Add((sv) => Math.Min(sv.ScrollableHeight, sv.VerticalOffset + 300));
                for (int k = 0; k < offsets.Count; k++)
                {
                    RunOnUIThread.Execute(() =>
                    {
                        var scrollViewer = VisualTreeUtils.FindVisualChildByType<ScrollViewer>(listControl);
                        scrollViewer.ChangeView(null, offsets[k](scrollViewer), null, true /* disableAnimation */);
                    });
                    IdleSynchronizer.Wait();
                    verify($"{phase}, scroll step {k}");
                }
            };

            RunOnUIThread.Execute(() =>
            {
                Func<string, DataTemplate> makeTemplate = (kind) => (DataTemplate)XamlReader.Load(
                    $@"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                           <TreeViewItem Tag='{kind}' ItemsSource='{{Binding Children}}' Content='{{Binding Content}}'/>
                       </DataTemplate>");
                treeView.ItemTemplateSelector = new TreeViewKindTemplateSelector() { TemplateA = makeTemplate("A"), TemplateB = makeTemplate("B") };
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();
            verify("after changing the selector");
            scrollAround("after changing the selector");

            RunOnUIThread.Execute(() =>
            {
                treeView.ItemsSource = makeItems(false);
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();
            verify("after changing ItemsSource");
            scrollAround("after changing ItemsSource");

            Verify.IsGreaterThan(appChoosingItemContainerCalls, 0, "the app's ChoosingItemContainer handler on the inner list still runs");
        }

        // Scenario: Content mode, 100 "A" + 100 "B" items, plus 4 "C" items spread through the list. The selector returns
        //   two shared TreeViewItem-rooted templates (A, B) and a NEW TreeViewItem-rooted template (Tag C) on every call for
        //   C items. The test forces garbage collection before every scroll step, so TreeViewList's list of known templates
        //   holds expired entries mixed with the live A and B templates. Scroll down one viewport at a time and back.
        // Expected: every realized container comes from its item's template (Tag A, B or C) and shows its item.
        // Failure means: pruning expired templates dropped or confused the live ones, so A/B containers were mixed up again.
        [TestMethod]
        public void TreeViewTemplateSelectorWithExpiredAndLiveTemplatesUsesMatchingContainers()
        {
            TreeViewList listControl = null;
            RunOnUIThread.Execute(() =>
            {
                Func<string, DataTemplate> makeTemplate = (kind) => (DataTemplate)XamlReader.Load(
                    $@"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                           <TreeViewItem Tag='{kind}' ItemsSource='{{Binding Children}}' Content='{{Binding Content}}'/>
                       </DataTemplate>");
                var items = new ObservableCollection<TreeViewItemSource>();
                foreach (var kind in new[] { "A", "B" })
                {
                    for (int i = 0; i < 100; i++)
                    {
                        items.Add(new TreeViewItemSource() { Content = (i % 50 == 25) ? $"C.{kind}{i}" : $"{kind}.{i}" });
                    }
                }
                var templateA = makeTemplate("A");
                var templateB = makeTemplate("B");
                var treeView = new TreeView() {
                    Width = 400,
                    Height = 400,
                    ItemTemplateSelector = new TreeViewDelegateTemplateSelector((item) =>
                    {
                        var content = ((TreeViewItemSource)item).Content;
                        return content.StartsWith("C") ? makeTemplate("C") : content.StartsWith("A") ? templateA : templateB;
                    }),
                    ItemsSource = items
                };
                Content = treeView;
                Content.UpdateLayout();
                listControl = VisualTreeUtils.FindVisualChildByName(treeView, "ListControl") as TreeViewList;
            });
            IdleSynchronizer.Wait();

            Action<string> verify = (step) =>
            {
                RunOnUIThread.Execute(() =>
                {
                    for (int i = 0; i < listControl.Items.Count; i++)
                    {
                        if (listControl.ContainerFromIndex(i) is TreeViewItem container)
                        {
                            var item = (TreeViewItemSource)listControl.Items[i];
                            var expectedKind = item.Content.Substring(0, 1);
                            Verify.AreEqual(expectedKind, container.Tag as string,
                                $"{step}: the container of item '{item.Content}' (index {i}) must come from template {expectedKind}");
                            Verify.AreEqual(item.Content, container.Content as string, $"{step}: content of item at index {i}");
                        }
                    }
                });
            };

            verify("initial");
            var offsets = new List<Func<ScrollViewer, double>>();
            for (int step = 1; step <= 18; step++) offsets.Add((sv) => Math.Min(sv.ScrollableHeight, sv.VerticalOffset + 400));
            offsets.Add((sv) => 0);
            for (int k = 0; k < offsets.Count; k++)
            {
                GC.Collect();
                GC.WaitForPendingFinalizers();
                RunOnUIThread.Execute(() =>
                {
                    var scrollViewer = VisualTreeUtils.FindVisualChildByType<ScrollViewer>(listControl);
                    scrollViewer.ChangeView(null, offsets[k](scrollViewer), null, true /* disableAnimation */);
                });
                IdleSynchronizer.Wait();
                verify($"scroll step {k}");
            }
        }
        // Scenario: Content mode; 200 items in a TreeView one row high; the ItemTemplateSelector creates a NEW DataTemplate
        //   (TreeViewItem root, same markup) on every call. The test scrolls one row at a time and forces garbage
        //   collection before each step, so only a few selected templates are alive at once (like a C++ selector, which
        //   releases them right away). The short viewport keeps the first layout under 16 templates. Scroll through the
        //   list four times.
        // Expected: the number of TreeViewItems in the items panel levels off well below the item count, as on main (the
        //   panel reuses queued containers once 30 are waiting), and every row shows its item.
        // Failure means: TreeViewList keeps rejecting the suggested container (it was built from an older template object)
        //   and creating a new one. The panel keeps each rejected container as a child, so containers pile up while the
        //   user scrolls.
        [TestMethod]
        public void TreeViewTemplateSelectorCreatingTemplatesPerCallKeepsContainerCountBounded()
        {
            const int itemCount = 200;
            TreeViewList listControl = null;

            RunOnUIThread.Execute(() =>
            {
                var items = new ObservableCollection<TreeViewItemSource>();
                for (int i = 0; i < itemCount; i++)
                {
                    items.Add(new TreeViewItemSource() { Content = $"Item.{i}" });
                }

                var treeView = new TreeView() {
                    Width = 400,
                    Height = 40,
                    ItemTemplateSelector = new TreeViewNewTemplatePerCallSelector(),
                    ItemsSource = items
                };
                Content = treeView;
                Content.UpdateLayout();
                listControl = VisualTreeUtils.FindVisualChildByName(treeView, "ListControl") as TreeViewList;
            });
            IdleSynchronizer.Wait();

            Func<string, int> verifyAndCountContainers = (step) =>
            {
                int panelChildren = 0;
                RunOnUIThread.Execute(() =>
                {
                    for (int i = 0; i < listControl.Items.Count; i++)
                    {
                        if (listControl.ContainerFromIndex(i) is TreeViewItem container)
                        {
                            var item = (TreeViewItemSource)listControl.Items[i];
                            Verify.AreEqual(item.Content, container.Content as string, $"{step}: content of item at index {i}");
                        }
                    }
                    panelChildren = listControl.ItemsPanelRoot.Children.OfType<TreeViewItem>().Count();
                    Log.Comment($"{step}: {panelChildren} TreeViewItems in the items panel");
                });
                return panelChildren;
            };

            // Scrolls down one row at a time to the end, then jumps back to the top.
            Action scrollThroughList = () =>
            {
                for (bool atEnd = false; !atEnd;)
                {
                    GC.Collect();
                    GC.WaitForPendingFinalizers();
                    RunOnUIThread.Execute(() =>
                    {
                        var scrollViewer = VisualTreeUtils.FindVisualChildByType<ScrollViewer>(listControl);
                        atEnd = scrollViewer.VerticalOffset >= scrollViewer.ScrollableHeight - 1;
                        scrollViewer.ChangeView(null, atEnd ? 0 : scrollViewer.VerticalOffset + 32, null, true /* disableAnimation */);
                    });
                    IdleSynchronizer.Wait();
                }
            };

            GC.Collect();
            GC.WaitForPendingFinalizers();
            verifyAndCountContainers("initial");
            scrollThroughList();
            scrollThroughList();
            scrollThroughList();
            int afterThreePasses = verifyAndCountContainers("after three passes");
            scrollThroughList();
            int afterFourPasses = verifyAndCountContainers("after four passes");

            // A leak adds about one container per realized row, i.e. about itemCount per pass.
            Verify.IsLessThan(afterFourPasses, itemCount / 2, "far fewer containers than items after four passes");
            Verify.IsLessThanOrEqual(afterFourPasses - afterThreePasses, 20, "another pass doesn't keep adding containers");
        }

        // Scenario: GitHub #10248. Content mode; 7 groups of 20 members, all expanded by ItemContainerStyle; the
        //   ItemTemplateSelector returns a group or member DataTemplate whose root is a TreeViewItem (tagged "Group" or
        //   "Member"; the group root binds ItemsSource, the member root is 40px high). The 500px TreeView is scrolled
        //   rapidly between the top and the bottom, like dragging the scrollbar thumb up and down.
        // Expected: every realized container is the root of the template selected for its item and shows that item.
        // Failure means: TreeViewList reused a TreeViewItem built from the other template's root. With x:Bind templates
        //   that template's compiled bindings run against the wrong item type and the app crashes.
        [TestMethod]
        public void TreeViewTemplateSelectorWithTreeViewItemRootsSurvivesRapidScrolling()
        {
            VerifyGroupMemberTemplatesSurviveRapidScrolling(useXBind: false);
        }

        private void VerifyGroupMemberTemplatesSurviveRapidScrolling(bool useXBind)
        {
            const int groupCount = 7;
            const int membersPerGroup = 20;
            TreeViewList listControl = null;
            Func<object, string> contentOf = (item) =>
                item is XBindGroup g ? g.GroupName : item is XBindMember m ? m.MemberName : ((TreeViewItemSource)item).Content;
            var unhandled = new List<string>();
            Microsoft.UI.Xaml.UnhandledExceptionEventHandler onUnhandled = (s, e) => { lock (unhandled) { unhandled.Add(e.Exception.ToString()); } e.Handled = true; };

            RunOnUIThread.Execute(() =>
            {
                Application.Current.UnhandledException += onUnhandled;
                Func<string, string, DataTemplate> makeTemplate = (tag, extra) => (DataTemplate)XamlReader.Load(
                    $@"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                           <TreeViewItem Tag='{tag}' Content='{{Binding Content}}' {extra}/>
                       </DataTemplate>");

                var groups = new ObservableCollection<object>();
                for (int g = 0; g < groupCount; g++)
                {
                    if (useXBind)
                    {
                        var group = new XBindGroup() { GroupName = $"Group {g}" };
                        for (int m = 0; m < membersPerGroup; m++) group.Children.Add(new XBindMember() { MemberName = $"Member {g}.{m}" });
                        groups.Add(group);
                    }
                    else
                    {
                        var group = new TreeViewItemSource() { Content = $"Group {g}", Children = new ObservableCollection<TreeViewItemSource>() };
                        for (int m = 0; m < membersPerGroup; m++) group.Children.Add(new TreeViewItemSource() { Content = $"Member {g}.{m}" });
                        groups.Add(group);
                    }
                }
                var resources = useXBind ? new TreeViewItemTemplateSelectorTestPage().Resources : null;

                var containerStyle = new Style(typeof(TreeViewItem));
                containerStyle.Setters.Add(new Setter(TreeViewItem.IsExpandedProperty, true));

                var treeView = new TreeView() {
                    Width = 200,
                    Height = 500,
                    ItemContainerStyle = containerStyle,
                    ItemTemplateSelector = new TreeViewGroupMemberTemplateSelector() {
                        GroupTemplate = useXBind ? (DataTemplate)resources["XBindGroupTemplate"] : makeTemplate("Group", "ItemsSource='{Binding Children}'"),
                        MemberTemplate = useXBind ? (DataTemplate)resources["XBindMemberTemplate"] : makeTemplate("Member", "Height='40'")
                    },
                    ItemsSource = groups
                };
                Content = treeView;
                Content.UpdateLayout();
                listControl = VisualTreeUtils.FindVisualChildByName(treeView, "ListControl") as TreeViewList;
            });
            IdleSynchronizer.Wait();

            Action<string> verifyRealizedContainers = (step) =>
            {
                RunOnUIThread.Execute(() =>
                {
                    lock (unhandled)
                    {
                        Verify.AreEqual(0, unhandled.Count, $"{step}: no exception from the item templates' bindings: {string.Join(" | ", unhandled)}");
                    }
                    Verify.AreEqual(groupCount * (membersPerGroup + 1), listControl.Items.Count, $"{step}: all groups are expanded");
                    int realizedCount = 0;
                    for (int i = 0; i < listControl.Items.Count; i++)
                    {
                        var container = listControl.ContainerFromIndex(i) as TreeViewItem;
                        if (container == null) continue;
                        realizedCount++;

                        var content = contentOf(listControl.Items[i]);
                        var expectedTag = content.StartsWith("Group") ? "Group" : "Member";
                        Verify.AreEqual(expectedTag, container.Tag as string,
                            $"{step}: the container of item '{content}' (index {i}) must come from the {expectedTag} template");
                        Verify.AreEqual(content, container.Content as string, $"{step}: content of item at index {i}");
                    }
                    Verify.IsGreaterThan(realizedCount, 0, $"{step}: some containers are realized");
                });
            };

            Action<Func<ScrollViewer, double>, string> scrollTo = (getOffset, step) =>
            {
                double expectedOffset = 0;
                RunOnUIThread.Execute(() =>
                {
                    var scrollViewer = VisualTreeUtils.FindVisualChildByType<ScrollViewer>(listControl);
                    expectedOffset = getOffset(scrollViewer);
                    scrollViewer.ChangeView(null, expectedOffset, null, true /* disableAnimation */);
                });
                IdleSynchronizer.Wait();
                verifyRealizedContainers(step);
                RunOnUIThread.Execute(() =>
                {
                    // Rows have different heights (members are 40px), so the panel may correct its estimated offset
                    // by a few pixels; only check that the list moved to about the requested position.
                    var scrollViewer = VisualTreeUtils.FindVisualChildByType<ScrollViewer>(listControl);
                    Verify.IsLessThan(Math.Abs(scrollViewer.VerticalOffset - expectedOffset), 100.0, $"{step}: the list scrolled");
                });
            };

            try
            {
                verifyRealizedContainers("initial");
                // Like dragging the scrollbar thumb: down and up in eighths of the scrollable height, then jumps between the ends.
                for (int pass = 1; pass <= 4; pass++)
                {
                    for (int k = 1; k <= 8; k++)
                    {
                        scrollTo((sv) => sv.ScrollableHeight * k / 8, $"pass {pass}: after dragging down to {k}/8");
                    }
                    for (int k = 7; k >= 0; k--)
                    {
                        scrollTo((sv) => sv.ScrollableHeight * k / 8, $"pass {pass}: after dragging up to {k}/8");
                    }
                    scrollTo((sv) => sv.ScrollableHeight, $"pass {pass}: after jumping to the bottom");
                    scrollTo((sv) => 0, $"pass {pass}: after jumping to the top");
                }
            }
            finally
            {
                RunOnUIThread.Execute(() => { Application.Current.UnhandledException -= onUnhandled; });
            }
        }

        private bool IsMultiSelectCheckBoxChecked(TreeView tree, TreeViewNode node)
        {
            var treeViewItem = tree.ContainerFromNode(node) as TreeViewItem;
            var checkBox = VisualTreeUtils.FindVisualChildByName(treeViewItem, "MultiSelectCheckBox") as CheckBox;
            return checkBox.IsChecked == true;
        }

        public ObservableCollection<TreeViewItemSource> CreateTreeViewItemsSource()
        {
            var items = new ObservableCollection<TreeViewItemSource>();
            var item1 = new TreeViewItemSource() { Content = "1" };
            var item1_1 = new TreeViewItemSource() { Content = "1.1" };
            var item2 = new TreeViewItemSource() { Content = "2" };

            item1.Children.Add(item1_1);
            items.Add(item1);
            items.Add(item2);

            return items;
        }
    }
}
