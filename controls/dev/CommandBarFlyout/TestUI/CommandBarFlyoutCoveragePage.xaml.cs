// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Media;

namespace MUXControlsTestApp
{
    [TopLevelTestPage(Name = "CommandBarFlyoutCoverage", Icon = "CommandBarFlyout.png")]
    public sealed partial class CommandBarFlyoutCoveragePage : TestPage
    {
        private readonly CommandBarFlyout flyout;

        public CommandBarFlyoutCoveragePage()
        {
            this.InitializeComponent();

            var innerButton = new Button() { Content = "Inner button" };
            AutomationProperties.SetAutomationId(innerButton, "ContainerButton");

            var firstButton = new AppBarButton() { Label = "First primary", Icon = new SymbolIcon(Symbol.Favorite) };
            AutomationProperties.SetAutomationId(firstButton, "FirstPrimaryButton");

            var secondaryButton = new AppBarButton() { Label = "Secondary command" };
            AutomationProperties.SetAutomationId(secondaryButton, "SecondaryButton");

            flyout = new CommandBarFlyout() { Placement = FlyoutPlacementMode.Bottom };
            flyout.PrimaryCommands.Add(firstButton);
            flyout.PrimaryCommands.Add(new AppBarElementContainer() { Content = innerButton });
            flyout.SecondaryCommands.Add(secondaryButton);

            // Records whether the arrow keys are marked Handled by the time they have bubbled through the command bar up to the
            // flyout presenter (handledEventsToo, so a key that the command bar marked Handled is still reported).
            flyout.Opened += (sender, args) =>
            {
                if (presenterHooked)
                {
                    return;
                }

                DependencyObject parent = VisualTreeHelper.GetParent(innerButton);
                while (parent != null && !(parent is FlyoutPresenter))
                {
                    parent = VisualTreeHelper.GetParent(parent);
                }

                if (parent is FlyoutPresenter presenter)
                {
                    presenterHooked = true;
                    presenter.AddHandler(UIElement.KeyDownEvent, new KeyEventHandler(OnPresenterKeyDown), true /*handledEventsToo*/);
                }
                else
                {
                    KeyHandledTextBlock.Text = "no-presenter";
                }
            };
        }

        private void OnPresenterKeyDown(object sender, KeyRoutedEventArgs e)
        {
            if (e.Key == Windows.System.VirtualKey.Down || e.Key == Windows.System.VirtualKey.Up)
            {
                KeyHandledTextBlock.Text = e.Key + ":" + e.Handled;
            }
        }

        private bool presenterHooked;

        private void OnShowFlyoutClicked(object sender, RoutedEventArgs e)
        {
            flyout.ShowAt(ShowFlyoutButton, new FlyoutShowOptions() { ShowMode = FlyoutShowMode.Standard });
        }
    }
}
