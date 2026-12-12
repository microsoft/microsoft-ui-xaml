// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Input;
using MUXControlsTestApp.Utilities;

namespace MUXControlsTestApp
{
    [TopLevelTestPage(Name = "NavigationView 41B Keyboard")]
    public sealed partial class NavigationView41BKeyboardPage : TestPage
    {
        private readonly NavigationViewItem _middle;

        public NavigationView41BKeyboardPage()
        {
            InitializeComponent();
            var nav = new NavigationView
            {
                PaneDisplayMode = NavigationViewPaneDisplayMode.Left,
                SelectionFollowsFocus = NavigationViewSelectionFollowsFocus.Disabled,
                IsSettingsVisible = false,
                IsBackButtonVisible = NavigationViewBackButtonVisible.Collapsed
            };
            var disabledFirst = CreateItem("Disabled first", "NV41BDisabledFirst", enabled: false);
            var parent = CreateItem("Parent with disabled child", "NV41BParent");
            parent.MenuItems.Add(CreateItem("Disabled child", "NV41BDisabledChild", enabled: false));
            parent.IsExpanded = true;
            _middle = CreateItem("Current destination", "NV41BSelected");
            var last = CreateItem("Last enabled destination", "NV41BLast");
            nav.MenuItems.Add(disabledFirst);
            nav.MenuItems.Add(parent);
            nav.MenuItems.Add(_middle);
            nav.MenuItems.Add(last);
            nav.MenuItems.Add(CreateItem("Disabled last", "NV41BDisabledLast", enabled: false));
            nav.SelectedItem = _middle;
            nav.Loaded += DisableDefaultDirectionalFocus;
            Content = nav;
        }

        private void DisableDefaultDirectionalFocus(object sender, RoutedEventArgs args)
        {
            var nav = (NavigationView)sender;
            nav.Loaded -= DisableDefaultDirectionalFocus;
            nav.ApplyTemplate();
            var root = VisualTreeUtils.FindVisualChildByName(nav, "RootGrid");
            var menu = VisualTreeUtils.FindVisualChildByName(nav, "MenuItemsHost") as ItemsRepeater;
            if (root != null && menu != null)
            {
                // Both the template root and the active repeater enable framework directional focus.
                root.XYFocusKeyboardNavigation = XYFocusKeyboardNavigationMode.Disabled;
                menu.XYFocusKeyboardNavigation = XYFocusKeyboardNavigationMode.Disabled;
                AutomationProperties.SetHelpText(_middle,
                    $"Fixture XY: RootGrid={root.XYFocusKeyboardNavigation}; MenuItemsHost={menu.XYFocusKeyboardNavigation}");
            }
        }

        private static NavigationViewItem CreateItem(string label, string automationId, bool enabled = true)
        {
            var item = new NavigationViewItem { Content = label, IsEnabled = enabled };
            AutomationProperties.SetAutomationId(item, automationId);
            return item;
        }
    }
}
