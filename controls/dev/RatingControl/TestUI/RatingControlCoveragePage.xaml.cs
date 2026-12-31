// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections.Generic;
using System.Linq;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Media.Imaging;
using Windows.System;

namespace MUXControlsTestApp
{
    // Test page for RatingControlCoverageInteractionTests: reports which images an image RatingControl shows in
    // its foreground while the mouse is over it, and hosts a RatingControl subclass that can mark keys handled.
    [TopLevelTestPage(Name = "RatingControlCoverage")]
    public sealed partial class RatingControlCoveragePage : TestPage
    {
        public RatingControlCoveragePage()
        {
            this.InitializeComponent();

            // handledEventsToo: the rating marks its pointer events handled. These handlers run after the rating has
            // updated its items for the pointer-over state.
            CoverageImageRating.AddHandler(UIElement.PointerMovedEvent, new PointerEventHandler(OnRatingPointerMoved), true);
            CoverageImageRating.AddHandler(UIElement.PointerExitedEvent, new PointerEventHandler(OnRatingPointerExited), true);
        }

        private void OnRatingPointerMoved(object sender, PointerRoutedEventArgs e)
        {
            // The state is written first: the test waits for the image report to change and then reads the state.
            CoverageImageRatingState.Text = DescribeCommonState();
            CoverageImageRatingForeground.Text = DescribeForegroundImages();
        }

        private void OnRatingPointerExited(object sender, PointerRoutedEventArgs e)
        {
            CoverageImageRatingState.Text = DescribeCommonState();
            CoverageImageRatingForeground.Text = "none";
        }

        // Name of the current state of the "CommonStates" group declared on the rating's template root.
        private string DescribeCommonState()
        {
            var root = FindDescendantByName(CoverageImageRating, "LayoutRoot") as FrameworkElement;
            if (root == null)
            {
                return "no template root";
            }

            foreach (var group in VisualStateManager.GetVisualStateGroups(root))
            {
                if (group.Name == "CommonStates")
                {
                    return group.CurrentState?.Name ?? "no current state";
                }
            }
            return "no CommonStates group";
        }

        // Distinct file names of the foreground item images, in item order, e.g. "rating_set.png".
        private string DescribeForegroundImages()
        {
            var panel = FindDescendantByName(CoverageImageRating, "RatingForegroundStackPanel") as Panel;
            if (panel == null)
            {
                return "no foreground panel";
            }

            var names = new List<string>();
            foreach (var child in panel.Children)
            {
                var uri = ((child as Image)?.Source as BitmapImage)?.UriSource;
                string name = uri == null ? "?" : uri.ToString().Substring(uri.ToString().LastIndexOf('/') + 1);
                if (!names.Contains(name))
                {
                    names.Add(name);
                }
            }
            return names.Count == 0 ? "no items" : string.Join(",", names);
        }

        private void OnHandleKeysChanged(object sender, RoutedEventArgs e)
        {
            KeyHandlingRating.HandlePreviewKeyDown = HandlePreviewKeyDownCheckBox.IsChecked == true;
            KeyHandlingRating.HandleKeyDown = HandleKeyDownCheckBox.IsChecked == true;
        }

        private int _shortcutRatingParentKeyDownCount;

        private void OnShortcutRatingParentKeyDown(object sender, KeyRoutedEventArgs e)
        {
            switch (e.Key)
            {
                case VirtualKey.Left:
                case VirtualKey.Right:
                case VirtualKey.Up:
                case VirtualKey.Down:
                case VirtualKey.Home:
                case VirtualKey.End:
                    ShortcutRatingParentKeyDown.Text = $"{++_shortcutRatingParentKeyDownCount}:{e.Key}";
                    break;
            }
        }

        private static DependencyObject FindDescendantByName(DependencyObject root, string name)
        {
            int count = VisualTreeHelper.GetChildrenCount(root);
            for (int i = 0; i < count; i++)
            {
                var child = VisualTreeHelper.GetChild(root, i);
                if (child is FrameworkElement element && element.Name == name)
                {
                    return child;
                }
                var found = FindDescendantByName(child, name);
                if (found != null)
                {
                    return found;
                }
            }
            return null;
        }
    }

    // An app-defined RatingControl that can mark key events handled in its OnPreviewKeyDown / OnKeyDown overrides
    // before passing them on to the RatingControl implementation.
    public sealed class KeyHandlingRatingControl : RatingControl
    {
        public bool HandlePreviewKeyDown { get; set; }
        public bool HandleKeyDown { get; set; }

        protected override void OnPreviewKeyDown(KeyRoutedEventArgs e)
        {
            if (HandlePreviewKeyDown)
            {
                e.Handled = true;
            }
            base.OnPreviewKeyDown(e);
        }

        protected override void OnKeyDown(KeyRoutedEventArgs e)
        {
            if (HandleKeyDown)
            {
                e.Handled = true;
            }
            base.OnKeyDown(e);
        }
    }
}
