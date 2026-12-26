// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Input;

namespace MUXControlsTestApp
{
    [TopLevelTestPage(Name = "MenuBarCoverage", Icon = "MenuBar.png")]
    public sealed partial class MenuBarCoveragePage : TestPage
    {
        public MenuBarCoveragePage()
        {
            this.InitializeComponent();
        }

        private void SubLeaf_GotFocus(object sender, RoutedEventArgs e)
        {
            if (CancelFocusMoveCheckBox.IsChecked == true)
            {
                FocusMoveTarget.Focus(FocusState.Programmatic);
            }
        }

        private void FocusMoveTarget_GettingFocus(UIElement sender, GettingFocusEventArgs args)
        {
            if (CancelFocusMoveCheckBox.IsChecked == true && args.TryCancel())
            {
                FocusMoveStatus.Text = "Canceled";
            }
        }
    }
}
