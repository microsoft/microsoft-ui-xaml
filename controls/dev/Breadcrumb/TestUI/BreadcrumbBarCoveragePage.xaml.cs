// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Media;
using Windows.System;
using MUXControlsTestApp.Utilities;

namespace MUXControlsTestApp
{
    // Test page for BreadcrumbBarCoverageInteractionTests: keyboard, gamepad, access key and mouse input on BreadcrumbBar.
    [TopLevelTestPage(Name = "BreadcrumbBarCoverage")]
    public sealed partial class BreadcrumbBarCoveragePage : TestPage
    {
        private readonly HashSet<BreadcrumbBarItem> _trackedDropDownItems = new HashSet<BreadcrumbBarItem>();
        private int _clickCount;
        private int _arrowKeyDownCount;

        public BreadcrumbBarCoveragePage()
        {
            this.InitializeComponent();
            CoverageBreadcrumbBar.ItemsSource = new List<string> { "Root", "Folder", "Sub", "Current" };
            OverflowBreadcrumbBar.ItemsSource = new List<string>
            {
                "Root folder with a long name",
                "Second level with a long name",
                "Third level with a long name",
                "Current",
            };

            // handledEventsToo: the log shows whether a Left/Right KeyDown from CoverageBreadcrumbBar arrived already handled.
            CoverageRootPanel.AddHandler(UIElement.KeyDownEvent, new KeyEventHandler(OnAnyKeyDown), true);
        }

        // Records the last Left/Right KeyDown whose source is inside CoverageBreadcrumbBar as "<count>:<key>:Handled|Unhandled".
        private void OnAnyKeyDown(object sender, KeyRoutedEventArgs e)
        {
            if ((e.Key != VirtualKey.Left && e.Key != VirtualKey.Right) || !IsInside(e.OriginalSource as DependencyObject, CoverageBreadcrumbBar))
            {
                return;
            }

            _arrowKeyDownCount++;
            ArrowKeyDownTextBlock.Text = string.Format(CultureInfo.InvariantCulture, "{0}:{1}:{2}",
                _arrowKeyDownCount, e.Key, e.Handled ? "Handled" : "Unhandled");
        }

        private static bool IsInside(DependencyObject element, DependencyObject ancestor)
        {
            for (var current = element; current != null; current = VisualTreeHelper.GetParent(current))
            {
                if (current == ancestor)
                {
                    return true;
                }
            }
            return false;
        }

        private void OnItemClicked(BreadcrumbBar sender, BreadcrumbBarItemClickedEventArgs args)
        {
            _clickCount++;
            LastClickedItemTextBlock.Text = args.Item?.ToString() ?? string.Empty;
            LastClickedIndexTextBlock.Text = args.Index.ToString(CultureInfo.InvariantCulture);
            ClickCountTextBlock.Text = _clickCount.ToString(CultureInfo.InvariantCulture);
        }

        // Disables (or enables) the container of the third item ("Sub") of CoverageBreadcrumbBar.
        private void OnDisableSubItemChanged(object sender, RoutedEventArgs e)
        {
            var repeater = CoverageBreadcrumbBar.FindVisualChildByName("PART_ItemsRepeater") as ItemsRepeater;
            if (repeater?.TryGetElement(3) is Control subItem)
            {
                subItem.IsEnabled = DisableSubItemCheckBox.IsChecked != true;
            }
        }

        private void OnRightToLeftChanged(object sender, RoutedEventArgs e)
        {
            CoverageBreadcrumbBar.FlowDirection = RightToLeftCheckBox.IsChecked == true ? FlowDirection.RightToLeft : FlowDirection.LeftToRight;
        }

        // Replaces CoverageBreadcrumbBar's four items with two new ones.
        private void OnReplaceItemsSourceClicked(object sender, RoutedEventArgs e)
        {
            CoverageBreadcrumbBar.ItemsSource = new List<string> { "Home", "Docs" };
        }

        // While checked, the framework's arrow-key directional (XY) navigation is off for the items of CoverageBreadcrumbBar, so only
        // the BreadcrumbBar's own handling can move focus with the Left/Right keys. The bar's ItemsRepeater turns XY navigation on
        // for itself (ItemsRepeater.cpp), so the setting has to be changed on the repeater, not on the bar.
        private void OnDisableXYNavigationChanged(object sender, RoutedEventArgs e)
        {
            var repeater = CoverageBreadcrumbBar.FindVisualChildByName("PART_ItemsRepeater") as ItemsRepeater;
            if (repeater != null)
            {
                repeater.XYFocusKeyboardNavigation = DisableXYNavigationCheckBox.IsChecked == true
                    ? XYFocusKeyboardNavigationMode.Disabled
                    : XYFocusKeyboardNavigationMode.Enabled;
                XYNavigationStateTextBlock.Text = repeater.XYFocusKeyboardNavigation.ToString();
            }
        }

        // Describes the element that got focus: "CoverageBreadcrumbBar[<repeater index>]" for its containers (index 0 is the
        // ellipsis, which UIA does not expose while it is hidden) and the element name otherwise.
        private void OnAnyGotFocus(object sender, RoutedEventArgs e)
        {
            var focused = e.OriginalSource as DependencyObject;
            var repeater = CoverageBreadcrumbBar.FindVisualChildByName("PART_ItemsRepeater") as ItemsRepeater;
            string description = (focused as FrameworkElement)?.Name;
            if (repeater != null && focused is UIElement focusedElement && VisualTreeHelper.GetParent(focusedElement) == repeater)
            {
                description = string.Format(CultureInfo.InvariantCulture, "CoverageBreadcrumbBar[{0}]", repeater.GetElementIndex(focusedElement));
            }
            FocusedElementTextBlock.Text = string.IsNullOrEmpty(description) ? focused?.GetType().Name ?? string.Empty : description;
        }

        // Records the common visual state changes of the ellipsis flyout's drop-down items as "<item>:<state>;".
        private void OnTrackedCrumbLoaded(object sender, RoutedEventArgs e)
        {
            DependencyObject current = sender as DependencyObject;
            while (current != null && !(current is BreadcrumbBarItem))
            {
                current = VisualTreeHelper.GetParent(current);
            }

            var item = current as BreadcrumbBarItem;
            if (item == null || _trackedDropDownItems.Contains(item) || VisualTreeHelper.GetChildrenCount(item) == 0)
            {
                return;
            }

            var templateRoot = VisualTreeHelper.GetChild(item, 0) as FrameworkElement;
            if (templateRoot == null)
            {
                return;
            }

            var groups = VisualStateManager.GetVisualStateGroups(templateRoot);
            var itemTypeGroup = groups.FirstOrDefault(g => g.Name == "ItemTypeStates");
            var commonGroup = groups.FirstOrDefault(g => g.Name == "EllipsisDropDownItemCommonStates");
            if (itemTypeGroup?.CurrentState?.Name != "EllipsisDropDown" || commonGroup == null)
            {
                return;
            }

            _trackedDropDownItems.Add(item);
            commonGroup.CurrentStateChanged += (s, args) =>
            {
                DropDownStatesTextBlock.Text += string.Format(CultureInfo.InvariantCulture, "{0}:{1};", item.Content, args.NewState?.Name);
            };

            // Records "<item>:Left|Right|Other;" for every PointerPressed that reaches the drop-down item (handled or not).
            // While CaptureDropDownPointerCheckBox is checked the item also captures the pointer ("<item>:Captured;"), so
            // releasing the button makes it lose the capture ("<item>:CaptureLost;").
            item.AddHandler(UIElement.PointerPressedEvent, new PointerEventHandler((s, args) =>
            {
                var properties = args.GetCurrentPoint(item).Properties;
                string button = properties.IsLeftButtonPressed ? "Left" : properties.IsRightButtonPressed ? "Right" : "Other";
                DropDownPointerPressedTextBlock.Text += string.Format(CultureInfo.InvariantCulture, "{0}:{1};", item.Content, button);
                if (CaptureDropDownPointerCheckBox.IsChecked == true && item.CapturePointer(args.Pointer))
                {
                    DropDownPointerPressedTextBlock.Text += string.Format(CultureInfo.InvariantCulture, "{0}:Captured;", item.Content);
                }
            }), true);
            item.AddHandler(UIElement.PointerCaptureLostEvent, new PointerEventHandler((s, args) =>
            {
                DropDownPointerPressedTextBlock.Text += string.Format(CultureInfo.InvariantCulture, "{0}:CaptureLost;", item.Content);
            }), true);
        }
    }
}
