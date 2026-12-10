// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Globalization;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;

namespace MUXControlsTestApp
{
    // Test page for SplitButtonCoverageInteractionTests: a checked ToggleSplitButton with a Flyout. The ToggleSplitButton's
    // CommonStates visual state and the flyout Opened/Closed counts are exposed through UIA-readable TextBlocks.
    [TopLevelTestPage(Name = "SplitButtonCoverage", Icon = "SplitButton.png")]
    public sealed partial class SplitButtonCoveragePage : TestPage
    {
        private int _flyoutOpenedCount = 0;
        private int _flyoutClosedCount = 0;
        private VisualStateGroup _commonStatesGroup = null;

        public SplitButtonCoveragePage()
        {
            this.InitializeComponent();
            this.Loaded += SplitButtonCoveragePage_Loaded;
            this.Unloaded += SplitButtonCoveragePage_Unloaded;
        }

        private void SplitButtonCoveragePage_Loaded(object sender, RoutedEventArgs e)
        {
            if (_commonStatesGroup != null ||
                VisualTreeHelper.GetChildrenCount(CoverageToggleSplitButton) == 0 ||
                !(VisualTreeHelper.GetChild(CoverageToggleSplitButton, 0) is FrameworkElement templateRoot))
            {
                return;
            }

            // The template root holds the ToggleSplitButton's own CommonStates group (the inner buttons have their own).
            foreach (VisualStateGroup group in VisualStateManager.GetVisualStateGroups(templateRoot))
            {
                if (group.Name == "CommonStates")
                {
                    _commonStatesGroup = group;
                    group.CurrentStateChanged += CommonStates_CurrentStateChanged;
                    ToggleSplitButtonStateTextBlock.Text = group.CurrentState?.Name ?? string.Empty;
                    break;
                }
            }
        }

        private void SplitButtonCoveragePage_Unloaded(object sender, RoutedEventArgs e)
        {
            if (_commonStatesGroup != null)
            {
                _commonStatesGroup.CurrentStateChanged -= CommonStates_CurrentStateChanged;
                _commonStatesGroup = null;
            }
        }

        private void CommonStates_CurrentStateChanged(object sender, VisualStateChangedEventArgs e)
        {
            ToggleSplitButtonStateTextBlock.Text = e.NewState?.Name ?? string.Empty;
        }

        private void CoverageFlyout_Opened(object sender, object e)
        {
            FlyoutOpenedCountTextBlock.Text = (++_flyoutOpenedCount).ToString(CultureInfo.InvariantCulture);
        }

        private void CoverageFlyout_Closed(object sender, object e)
        {
            FlyoutClosedCountTextBlock.Text = (++_flyoutClosedCount).ToString(CultureInfo.InvariantCulture);
        }
    }
}
