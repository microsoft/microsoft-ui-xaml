// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;

namespace MUXControlsTestApp
{
    [TopLevelTestPage(Name = "TabView Theme Change")]
    public sealed partial class TabViewThemeChangePage : TestPage
    {
        public TabViewThemeChangePage()
        {
            this.InitializeComponent();
        }

        private void SelectFirstTabButton_Click(object sender, RoutedEventArgs e)
        {
            Tabs.SelectedIndex = 0;
        }

        private void SelectSecondTabButton_Click(object sender, RoutedEventArgs e)
        {
            Tabs.SelectedIndex = 1;
        }

        private void ToggleThemeButton_Click(object sender, RoutedEventArgs e)
        {
            ThemeRoot.RequestedTheme = ThemeRoot.ActualTheme == ElementTheme.Dark ? ElementTheme.Light : ElementTheme.Dark;
        }

        // Reports the width of the SplitView column that hosts the compact pane of the selected tab's
        // NavigationView. In LeftCompact mode with the pane closed it should equal CompactPaneLength.
        private void GetCompactPaneColumnWidthButton_Click(object sender, RoutedEventArgs e)
        {
            var navigationView = Tabs.SelectedIndex == 0 ? FirstNavigationView : SecondNavigationView;
            var splitView = FindDescendant<SplitView>(navigationView, "RootSplitView");
            var splitViewRoot = splitView != null && VisualTreeHelper.GetChildrenCount(splitView) > 0 ? VisualTreeHelper.GetChild(splitView, 0) as Grid : null;
            CompactPaneColumnWidthTextBlock.Text = splitViewRoot != null && splitViewRoot.ColumnDefinitions.Count > 0
                ? splitViewRoot.ColumnDefinitions[0].ActualWidth + ";" + navigationView.CompactPaneLength
                : "not found";
        }

        private static T FindDescendant<T>(DependencyObject root, string name) where T : FrameworkElement
        {
            for (int i = 0; i < VisualTreeHelper.GetChildrenCount(root); i++)
            {
                var child = VisualTreeHelper.GetChild(root, i);
                if (child is T element && element.Name == name)
                {
                    return element;
                }

                var result = FindDescendant<T>(child, name);
                if (result != null)
                {
                    return result;
                }
            }
            return null;
        }
    }
}