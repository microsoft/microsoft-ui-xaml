// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Collections.Generic;
using System.Globalization;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;
using Windows.ApplicationModel.DataTransfer;

namespace MUXControlsTestApp
{
    // Page for TreeViewExternalDropInteractionTests (GitHub #10246): content dragged from DragSource (Copy) onto rows of a
    // TreeView that takes no drops itself. Each row's handlers accept Copy in DragOver (and in DragEnter when
    // AcceptInDragEnterCheckBox is checked) and count the events per row in ItemEventsTextBlock.
    [TopLevelTestPage(Name = "TreeView External Drop")]
    public sealed partial class TreeViewExternalDropTestPage : TestPage
    {
        private sealed class ItemEvents
        {
            public int Enter;
            public int Over;
            public int Leave;
            public int Drop;
        }

        private readonly List<string> _items = new List<string>() { "Item 1", "Item 2", "Item 3" };
        private readonly Dictionary<string, ItemEvents> _events = new Dictionary<string, ItemEvents>();

        public TreeViewExternalDropTestPage()
        {
            this.InitializeComponent();
            ExternalDropTreeView.ItemsSource = _items;
        }

        private void DragSource_DragStarting(UIElement sender, DragStartingEventArgs args)
        {
            args.Data.RequestedOperation = DataPackageOperation.Copy;
            args.Data.SetText("External content");
        }

        private void DefaultTreeViewSettingsCheckBox_Changed(object sender, RoutedEventArgs e)
        {
            bool useDefaults = DefaultTreeViewSettingsCheckBox.IsChecked == true;
            ExternalDropTreeView.AllowDrop = useDefaults;
            ExternalDropTreeView.CanReorderItems = useDefaults;
        }

        private void CancelTreeViewDragCheckBox_Changed(object sender, RoutedEventArgs e)
        {
            bool cancelDrags = CancelTreeViewDragCheckBox.IsChecked == true;
            ExternalDropTreeView.CanDragItems = cancelDrags;
            ExternalDropTreeView.DragItemsStarting -= ExternalDropTreeView_DragItemsStarting;
            if (cancelDrags)
            {
                ExternalDropTreeView.DragItemsStarting += ExternalDropTreeView_DragItemsStarting;
            }
        }

        private void ExternalDropTreeView_DragItemsStarting(TreeView sender, TreeViewDragItemsStartingEventArgs args)
        {
            args.Cancel = true;
            TreeViewDragTextBlock.Text = "canceled";
        }

        private void ControlDropTarget_DragOver(object sender, DragEventArgs e)
        {
            e.AcceptedOperation = DataPackageOperation.Copy;
        }

        private void ControlDropTarget_Drop(object sender, DragEventArgs e)
        {
            ControlDropTextBlock.Text = "dropped";
        }

        private void OuterDropZoneRejectsCheckBox_Changed(object sender, RoutedEventArgs e)
        {
            OuterDropZone.AllowDrop = OuterDropZoneRejectsCheckBox.IsChecked == true;
        }

        private void OuterDropZone_DragOver(object sender, DragEventArgs e)
        {
            e.AcceptedOperation = DataPackageOperation.None;
            OuterDropZoneTextBlock.Text = "rejected";
        }

        private void Item_DragEnter(object sender, DragEventArgs e)
        {
            GetEvents(sender).Enter++;
            if (AcceptInDragEnterCheckBox.IsChecked == true)
            {
                e.AcceptedOperation = DataPackageOperation.Copy;
            }
            ShowEvents();
        }

        private void Item_DragOver(object sender, DragEventArgs e)
        {
            GetEvents(sender).Over++;
            e.AcceptedOperation = DataPackageOperation.Copy;
            ShowEvents();
        }

        private void Item_DragLeave(object sender, DragEventArgs e)
        {
            GetEvents(sender).Leave++;
            ShowEvents();
        }

        private async void Item_Drop(object sender, DragEventArgs e)
        {
            GetEvents(sender).Drop++;
            ShowEvents();

            if (DeferDropCheckBox.IsChecked == true)
            {
                // Hold the Drop across several dispatcher turns, like a handler that reads the dropped data asynchronously.
                DragOperationDeferral deferral = e.GetDeferral();
                await System.Threading.Tasks.Task.Delay(500);
                deferral.Complete();
                DeferralTextBlock.Text = "completed";
            }
        }

        private ItemEvents GetEvents(object sender)
        {
            string name = (string)((TreeViewItem)sender).Content;
            if (!_events.TryGetValue(name, out ItemEvents events))
            {
                events = new ItemEvents();
                _events.Add(name, events);
            }
            return events;
        }

        // "<row>:enter=<n>,over=<yes|no>,leave=<n>,drop=<n>" for each row that got a drag event, in row order.
        // DragOver is reported as yes/no because its count depends on the speed of the drag.
        private void ShowEvents()
        {
            var parts = new List<string>();
            foreach (string item in _items)
            {
                if (_events.TryGetValue(item, out ItemEvents events))
                {
                    parts.Add(string.Format(CultureInfo.InvariantCulture, "{0}:enter={1},over={2},leave={3},drop={4}",
                        item, events.Enter, events.Over > 0 ? "yes" : "no", events.Leave, events.Drop));
                }
            }
            ItemEventsTextBlock.Text = string.Join(";", parts);
        }

        private void GetItem1VisualStateButton_Click(object sender, RoutedEventArgs e)
        {
            string state = "not found";
            if (ExternalDropTreeView.ContainerFromItem(_items[0]) is TreeViewItem item &&
                VisualTreeHelper.GetChildrenCount(item) > 0 &&
                VisualTreeHelper.GetChild(item, 0) is FrameworkElement templateRoot)
            {
                foreach (VisualStateGroup group in VisualStateManager.GetVisualStateGroups(templateRoot))
                {
                    if (group.Name == "CommonStates")
                    {
                        state = group.CurrentState?.Name ?? "(none)";
                    }
                }
            }
            Item1VisualStateTextBlock.Text = state;
        }
    }
}
