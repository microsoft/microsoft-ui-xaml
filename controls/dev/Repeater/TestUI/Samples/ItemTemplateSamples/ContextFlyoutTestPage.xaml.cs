// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Linq;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;

namespace MUXControlsTestApp.Samples
{
    public sealed partial class ContextFlyoutTestPage : Page
    {
        public ContextFlyoutTestPage()
        {
            InitializeComponent();
            contextFlyoutRepeater.ItemsSource = Enumerable.Range(1, 100).Select(index => $"Item {index}").ToList();
        }

        internal void OpenContextFlyout(int index)
        {
            var item = (Border)contextFlyoutRepeater.TryGetElement(index);
            var textBlock = (TextBlock)VisualTreeHelper.GetChild(item, 0);
            new TextBlockAutomationPeer(textBlock).ShowContextMenu();
        }
    }
}
