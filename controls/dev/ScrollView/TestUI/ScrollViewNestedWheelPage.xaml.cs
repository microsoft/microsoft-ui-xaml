// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Windows.UI.ViewManagement;

using ScrollView = Microsoft.UI.Xaml.Controls.ScrollView;

namespace MUXControlsTestApp
{
    // Hosts a horizontal-only ScrollView inside a vertical ScrollView to test mouse wheel input over the inner one.
    public sealed partial class ScrollViewNestedWheelPage : TestPage
    {
        public ScrollViewNestedWheelPage()
        {
            this.InitializeComponent();

            outerScrollView.ViewChanged += (ScrollView sender, object args) => UpdateOffsets();
            innerScrollView.ViewChanged += (ScrollView sender, object args) => UpdateOffsets();
            innerScrollView.ExtentChanged += (ScrollView sender, object args) => UpdateOffsets();
            Loaded += ScrollViewNestedWheelPage_Loaded;
        }

        private void ScrollViewNestedWheelPage_Loaded(object sender, RoutedEventArgs e)
        {
            // ScrollView has no automation peer; the tests find and target the inner ScrollPresenter instead.
            AutomationProperties.SetAutomationId(innerScrollView.ScrollPresenter, "innerScrollPresenter");
            AutomationProperties.SetAutomationId(outerScrollView.ScrollPresenter, "outerScrollPresenter");
            UpdateOffsets();
            UpdateAnimationsEnabled();
        }

        private void ChkRightToLeft_IsCheckedChanged(object sender, RoutedEventArgs e)
        {
            outerScrollView.FlowDirection = chkRightToLeft.IsChecked == true ? FlowDirection.RightToLeft : FlowDirection.LeftToRight;
            UpdateOffsets();
        }

        private void BtnGetAnimationsEnabled_Click(object sender, RoutedEventArgs e)
        {
            UpdateAnimationsEnabled();
        }

        private void UpdateAnimationsEnabled()
        {
            txtAnimationsEnabled.Text = new UISettings().AnimationsEnabled.ToString();
        }

        private void UpdateOffsets()
        {
            txtOuterVerticalOffset.Text = outerScrollView.VerticalOffset.ToString();
            txtInnerHorizontalOffset.Text = innerScrollView.HorizontalOffset.ToString();
            txtInnerScrollableWidth.Text = innerScrollView.ScrollableWidth.ToString();
        }
    }
}
