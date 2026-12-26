// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Collections;
using System.Collections.Generic;
using System.Globalization;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;

namespace MUXControlsTestApp
{
    [TopLevelTestPage(Name = "TabView Keyboard")]
    public sealed partial class TabViewKeyboardPage : TestPage
    {
        private int _addTabButtonClickCount;

        public TabViewKeyboardPage()
        {
            this.InitializeComponent();

            // An items source that is only enumerable (no list or vector interface), so its items can only be
            // counted by iterating it.
            IterableTabs.TabItemsSource = new EnumerableOnlyItems(new[] { "IterTab0", "IterTab1", "IterTab2", "IterTab3" });

            UntypedTabs.TabItemsSource = new ArrayList { "UntypedTab0", "UntypedTab1", "UntypedTab2" };

            NoTabListTabs.TabItemsSource = new List<string> { "Tab 0", "Tab 1", "Tab 2" };
        }

        private void KeyTabs_SelectionChanged(object sender, SelectionChangedEventArgs e)
        {
            KeyTabsSelectedIndexTextBlock.Text = KeyTabs.SelectedIndex.ToString(CultureInfo.InvariantCulture);
        }

        private void IterableTabs_SelectionChanged(object sender, SelectionChangedEventArgs e)
        {
            IterableTabsSelectedIndexTextBlock.Text = IterableTabs.SelectedIndex.ToString(CultureInfo.InvariantCulture);
        }

        private void KeyTabs_AddTabButtonClick(TabView sender, object args)
        {
            _addTabButtonClickCount++;
            AddTabButtonClickCountTextBlock.Text = _addTabButtonClickCount.ToString(CultureInfo.InvariantCulture);
        }

        private void HideKeyTab4CheckBox_CheckChanged(object sender, RoutedEventArgs e)
        {
            KeyTab4.Visibility = HideKeyTab4CheckBox.IsChecked == true ? Visibility.Collapsed : Visibility.Visible;
        }

        private void CloseButtonOnPointerOverCheckBox_CheckChanged(object sender, RoutedEventArgs e)
        {
            KeyTabs.CloseButtonOverlayMode = CloseButtonOnPointerOverCheckBox.IsChecked == true
                ? TabViewCloseButtonOverlayMode.OnPointerOver
                : TabViewCloseButtonOverlayMode.Auto;
        }

        private void RightToLeftCheckBox_CheckChanged(object sender, RoutedEventArgs e)
        {
            KeyTabs.FlowDirection = RightToLeftCheckBox.IsChecked == true ? FlowDirection.RightToLeft : FlowDirection.LeftToRight;
        }

        private void DisableOtherKeyTabsButton_Click(object sender, RoutedEventArgs e)
        {
            KeyTab1.IsEnabled = false;
            KeyTab2.IsEnabled = false;
            KeyTab4.IsEnabled = false;
            KeyTab5.IsEnabled = false;
        }

        // Implements only IEnumerable<object>: no IList, no ICollection.
        private sealed class EnumerableOnlyItems : IEnumerable<object>
        {
            private readonly List<object> _items;

            public EnumerableOnlyItems(IEnumerable<object> items)
            {
                _items = new List<object>(items);
            }

            public IEnumerator<object> GetEnumerator()
            {
                return _items.GetEnumerator();
            }

            IEnumerator IEnumerable.GetEnumerator()
            {
                return _items.GetEnumerator();
            }
        }
    }
}
