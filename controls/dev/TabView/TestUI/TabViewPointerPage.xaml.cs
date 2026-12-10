// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Collections.ObjectModel;
using System.Globalization;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Controls;
using Windows.ApplicationModel.DataTransfer;

namespace MUXControlsTestApp
{
    [TopLevelTestPage(Name = "TabView Pointer")]
    public sealed partial class TabViewPointerPage : TestPage
    {
        private readonly ObservableCollection<string> _sourceItems = new ObservableCollection<string> { "DragItem0", "DragItem1", "DragItem2" };

        public TabViewPointerPage()
        {
            this.InitializeComponent();
            SourceTabs.TabItemsSource = _sourceItems;
            UpdateSourceTabsTextBlock();
        }

        private void SourceTabs_TabDragStarting(TabView sender, TabViewTabDragStartingEventArgs args)
        {
            if (CancelDragCheckBox.IsChecked == true)
            {
                args.Cancel = true;
            }
            else
            {
                args.Data.RequestedOperation = DataPackageOperation.Move;
            }

            DragStartingTextBlock.Text = string.Format(CultureInfo.InvariantCulture, "{0};{1};Cancel={2}", args.Item, GetTabName(args.Tab), args.Cancel);
        }

        private void SourceTabs_TabDragCompleted(TabView sender, TabViewTabDragCompletedEventArgs args)
        {
            DragCompletedTextBlock.Text = string.Format(CultureInfo.InvariantCulture, "{0};{1};{2}", args.DropResult, args.Item, GetTabName(args.Tab));
            UpdateSourceTabsTextBlock();
        }

        private void SourceTabs_TabDroppedOutside(TabView sender, TabViewTabDroppedOutsideEventArgs args)
        {
            DroppedOutsideTextBlock.Text = string.Format(CultureInfo.InvariantCulture, "{0};{1}", args.Item, GetTabName(args.Tab));
            UpdateSourceTabsTextBlock();
        }

        private void CloseTabs_TabCloseRequested(TabView sender, TabViewTabCloseRequestedEventArgs args)
        {
            var name = GetTabName(args.Tab);
            CloseRequestsTextBlock.Text = CloseRequestsTextBlock.Text == "none" ? name : CloseRequestsTextBlock.Text + "," + name;
        }

        private void UpdateSourceTabsTextBlock()
        {
            SourceTabsTextBlock.Text = string.Join(",", _sourceItems);
        }

        private static string GetTabName(TabViewItem tab)
        {
            return tab == null ? "(null)" : AutomationProperties.GetName(tab);
        }
    }
}
