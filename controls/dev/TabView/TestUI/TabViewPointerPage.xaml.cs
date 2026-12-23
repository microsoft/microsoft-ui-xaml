// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Collections.ObjectModel;
using System.Globalization;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Controls;
using MUXControlsTestApp.Utilities;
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
        }

        private void SourceTabs_TabDroppedOutside(TabView sender, TabViewTabDroppedOutsideEventArgs args)
        {
            DroppedOutsideTextBlock.Text = string.Format(CultureInfo.InvariantCulture, "{0};{1}", args.Item, GetTabName(args.Tab));
        }

        private void CloseTabs_TabCloseRequested(TabView sender, TabViewTabCloseRequestedEventArgs args)
        {
            var name = GetTabName(args.Tab);
            CloseRequestsTextBlock.Text = CloseRequestsTextBlock.Text == "none" ? name : CloseRequestsTextBlock.Text + "," + name;
        }

        private void ReorderTab1_DropCompleted(UIElement sender, DropCompletedEventArgs args)
        {
            ReorderDragTextBlock.Text = "completed";
        }

        private void GetReorderTab1DragVisualButton_Click(object sender, RoutedEventArgs args)
        {
            ReorderTab1DragVisualTextBlock.Text = ReorderTab1.FindVisualChildByName("TabDragVisualContainer")?.Visibility.ToString() ?? "not found";
        }

        private static string GetTabName(TabViewItem tab)
        {
            return tab == null ? "(null)" : AutomationProperties.GetName(tab);
        }
    }
}
