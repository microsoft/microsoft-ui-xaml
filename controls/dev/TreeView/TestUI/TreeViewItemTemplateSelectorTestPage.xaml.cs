// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;

namespace MUXControlsTestApp
{
    public sealed partial class TreeViewItemTemplateSelectorTestPage : TestPage
    {
        public TreeViewItemTemplateSelectorTestPage()
        {
            this.InitializeComponent();
            TestTreeView.RootNodes.Add(new TreeViewNode() { Content = 1 });
            TestTreeView.RootNodes.Add(new TreeViewNode() { Content = 2 });
        }
    }

    // Item types for the x:Bind templates XBindNodeATemplate and XBindNodeBTemplate.
    public partial class XBindNodeA
    {
        public string NameA { get; set; }
        public System.Collections.ObjectModel.ObservableCollection<object> Children { get; } = new System.Collections.ObjectModel.ObservableCollection<object>();
    }

    public partial class XBindNodeB
    {
        public string NameB { get; set; }
        public System.Collections.ObjectModel.ObservableCollection<object> Children { get; } = new System.Collections.ObjectModel.ObservableCollection<object>();
    }

    // Item types for the x:Bind templates XBindGroupTemplate and XBindMemberTemplate.
    public partial class XBindGroup
    {
        public string GroupName { get; set; }
        public System.Collections.ObjectModel.ObservableCollection<object> Children { get; } = new System.Collections.ObjectModel.ObservableCollection<object>();
    }

    public partial class XBindMember
    {
        public string MemberName { get; set; }
    }

    // Picks XBindNodeATemplate or XBindNodeBTemplate from the item's type.
    public partial class XBindNodeTemplateSelector : DataTemplateSelector
    {
        public DataTemplate TemplateA { get; set; }
        public DataTemplate TemplateB { get; set; }

        protected override DataTemplate SelectTemplateCore(object item)
        {
            return item is XBindNodeB ? TemplateB : TemplateA;
        }

        protected override DataTemplate SelectTemplateCore(object item, DependencyObject container)
        {
            return SelectTemplateCore(item);
        }
    }

    // A TreeViewItem subclass created by DerivedContainerTreeViewList, so tests can check which code created a container.
    public partial class DerivedContainerTreeViewItem : TreeViewItem
    {
    }

    // A TreeViewList whose GetContainerForItemOverride returns DerivedContainerTreeViewItem. It is referenced from this
    // page's markup so that it has XAML type info and API tests can use it in a TreeView template.
    public partial class DerivedContainerTreeViewList : TreeViewList
    {
        protected override DependencyObject GetContainerForItemOverride()
        {
            return new DerivedContainerTreeViewItem();
        }
    }

    public partial class NonContainerTemplateRootTreeViewList : DerivedContainerTreeViewList
    {
        protected override bool IsItemItsOwnContainerOverride(object item)
        {
            return false;
        }
    }

    public partial class TreeViewItemTemplateSelector : DataTemplateSelector
    {
        public DataTemplate Template1 { get; set; }
        public DataTemplate Template2 { get; set; }

        protected override DataTemplate SelectTemplateCore(object item)
        {
            var node = (TreeViewNode)item;
            int content = (int)node.Content;
            if (content % 2 == 0) return Template2;
            return Template1;
        }
    }

    public partial class TreeViewItemStyleSelector : StyleSelector
    {
        public Style Style1 { get; set; }
        public Style Style2 { get; set; }

        protected override Style SelectStyleCore(object item, DependencyObject container)
        {
            var node = (TreeViewNode)item;
            int content = (int)node.Content;
            if (content % 2 == 0) return Style2;
            return Style1;
        }
    }
}
