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

        private void Menu1Item_Loaded(object sender, RoutedEventArgs e)
        {
            Menu1Item.Loaded -= Menu1Item_Loaded;

            var flyout = ((UIElement)FindVisualChildByName(Menu1Item, "ContentButton")).ContextFlyout;
            flyout.Opening += (s, args) =>
            {
                if (HideDuringOpeningCheckBox.IsChecked == true)
                {
                    flyout.Hide();
                }
                if (ReapplyTemplateDuringOpeningCheckBox.IsChecked == true)
                {
                    var template = Menu1Item.Template;
                    Menu1Item.Template = null;
                    Menu1Item.ApplyTemplate();
                    Menu1Item.Template = template;
                    Menu1Item.ApplyTemplate();

                    var replacementButton = (FrameworkElement)FindVisualChildByName(Menu1Item, "ContentButton");
                    replacementButton.ContextFlyout.ShowAt(replacementButton);
                }
                if (OpenNextDuringOpeningCheckBox.IsChecked == true)
                {
                    var nextButton = (FrameworkElement)FindVisualChildByName(Menu2Item, "ContentButton");
                    nextButton.ContextFlyout.ShowAt(nextButton);
                }
            };
            // An ordinary close finds the flyout open and goes through.
            flyout.Closing += (s, args) => args.Cancel = CancelHideCheckBox.IsChecked == true && !flyout.IsOpen;
        }
    }
}
