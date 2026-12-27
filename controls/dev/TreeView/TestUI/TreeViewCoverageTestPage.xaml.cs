// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using System.Text;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Windows.ApplicationModel.DataTransfer;

namespace MUXControlsTestApp
{
    // Page for TreeViewCoverageInteractionTests: a node mode TreeView Root(Root.0, Root.1(Root.1.0), Root.2) with Root
    // expanded. StateTextBlock shows, after "Get state", the children order of Root, which nodes are expanded and the
    // selected nodes. The drag handlers record TreeViewDragItemsStartingEventArgs.Cancel (before and after the handler's
    // own change) and TreeViewDragItemsCompletedEventArgs.DropResult; CancelDragCheckBox makes the starting handler cancel.
    // "Replace drag handlers" removes those two handlers and attaches replacements that write to ReplacementDragTextBlock.
    [TopLevelTestPage(Name = "TreeView Coverage")]
    public sealed partial class TreeViewCoverageTestPage : TestPage
    {
        private readonly TreeViewNode _root;
        private bool _dragHandlersReplaced;

        public TreeViewCoverageTestPage()
        {
            this.InitializeComponent();

            _root = new TreeViewNode() { Content = "Root", IsExpanded = true };
            _root.Children.Add(new TreeViewNode() { Content = "Root.0" });
            var root1 = new TreeViewNode() { Content = "Root.1" };
            root1.Children.Add(new TreeViewNode() { Content = "Root.1.0" });
            _root.Children.Add(root1);
            _root.Children.Add(new TreeViewNode() { Content = "Root.2" });
            CoverageTreeView.RootNodes.Add(_root);
        }

        private void SetMultipleSelectionButton_Click(object sender, RoutedEventArgs e)
        {
            CoverageTreeView.SelectionMode = TreeViewSelectionMode.Multiple;
        }

        private void GetStateButton_Click(object sender, RoutedEventArgs e)
        {
            var expanded = new List<string>();
            CollectExpanded(_root, expanded);
            StateTextBlock.Text = string.Format(CultureInfo.InvariantCulture, "order={0};expanded={1};selected={2}",
                string.Join(",", _root.Children.Select(node => node.Content)),
                string.Join(",", expanded),
                string.Join(",", CoverageTreeView.SelectedNodes.Select(node => node.Content)));
        }

        private static void CollectExpanded(TreeViewNode node, List<string> expanded)
        {
            if (node.IsExpanded)
            {
                expanded.Add((string)node.Content);
            }
            foreach (var child in node.Children)
            {
                CollectExpanded(child, expanded);
            }
        }

        private void CoverageTreeView_DragItemsStarting(TreeView sender, TreeViewDragItemsStartingEventArgs args)
        {
            bool cancelBefore = args.Cancel;
            if (CancelDragCheckBox.IsChecked == true)
            {
                args.Cancel = true;
            }
            else
            {
                args.Data.RequestedOperation = DataPackageOperation.Move;
            }

            DragStartingTextBlock.Text = string.Format(CultureInfo.InvariantCulture, "{0};Cancel={1}->{2}",
                DescribeItems(args.Items), cancelBefore, args.Cancel);
        }

        private void CoverageTreeView_DragItemsCompleted(TreeView sender, TreeViewDragItemsCompletedEventArgs args)
        {
            DragCompletedTextBlock.Text = string.Format(CultureInfo.InvariantCulture, "{0};DropResult={1}",
                DescribeItems(args.Items), args.DropResult);
        }

        // Removes the drag handlers attached in markup and attaches replacements that write to ReplacementDragTextBlock,
        // so a drag shows which handlers the TreeView still calls.
        private void ReplaceDragHandlersButton_Click(object sender, RoutedEventArgs e)
        {
            if (_dragHandlersReplaced)
            {
                return;
            }
            _dragHandlersReplaced = true;

            CoverageTreeView.DragItemsStarting -= CoverageTreeView_DragItemsStarting;
            CoverageTreeView.DragItemsCompleted -= CoverageTreeView_DragItemsCompleted;
            CoverageTreeView.DragItemsStarting += ReplacementDragItemsStarting;
            CoverageTreeView.DragItemsCompleted += ReplacementDragItemsCompleted;
            ReplacementDragTextBlock.Text = "attached";
        }

        private void ReplacementDragItemsStarting(TreeView sender, TreeViewDragItemsStartingEventArgs args)
        {
            args.Data.RequestedOperation = DataPackageOperation.Move;
            ReplacementDragTextBlock.Text = string.Format(CultureInfo.InvariantCulture, "starting={0}", DescribeItems(args.Items));
        }

        private void ReplacementDragItemsCompleted(TreeView sender, TreeViewDragItemsCompletedEventArgs args)
        {
            ReplacementDragTextBlock.Text += string.Format(CultureInfo.InvariantCulture, ";completed={0};DropResult={1}",
                DescribeItems(args.Items), args.DropResult);
        }

        private static string DescribeItems(IEnumerable<object> items)
        {
            var names = new StringBuilder();
            foreach (var item in items)
            {
                if (names.Length > 0)
                {
                    names.Append('|');
                }
                names.Append((item as TreeViewNode)?.Content ?? "(not a node)");
            }
            return names.ToString();
        }
    }
}
