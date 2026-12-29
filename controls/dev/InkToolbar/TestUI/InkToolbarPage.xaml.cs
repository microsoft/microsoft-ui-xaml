// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Input;

namespace MUXControlsTestApp
{
    // Harness page for the InkToolbar interaction tests. The selectors and toggles let the
    // tests exercise InitialControls, Orientation, ButtonFlyoutPlacement, ruler and stencil
    // state, and observe the active tool without needing any product code changes. It also
    // reports which stencil dropdown item last received PointerEntered (the items mark the
    // event handled, so it is observed with handledEventsToo).
    [TopLevelTestPage(Name = "InkToolbar")]
    public sealed partial class InkToolbarPage : TestPage
    {
        private readonly PointerEventHandler _stencilItemPointerEnteredHandler;
        private Panel _hookedStencilItemsPanel;

        public InkToolbarPage()
        {
            this.InitializeComponent();
            _stencilItemPointerEnteredHandler = OnStencilItemPointerEntered;
            TestInkToolbar.ActiveToolChanged += OnActiveToolChanged;
            Loaded += (s, e) =>
            {
                UpdateActiveToolText();
                HookStencilFlyout();
            };
        }

        private void HookStencilFlyout()
        {
            if (TestInkToolbar.GetMenuButton(InkToolbarMenuKind.Stencil) is InkToolbarStencilButton stencil &&
                FlyoutBase.GetAttachedFlyout(stencil) is Flyout flyout)
            {
                flyout.Opened -= OnStencilFlyoutOpened;
                flyout.Opened += OnStencilFlyoutOpened;
            }
        }

        // The dropdown content is built when the stencil button applies its template, so hook its items on open.
        private void OnStencilFlyoutOpened(object sender, object e)
        {
            if (sender is Flyout flyout && flyout.Content is Panel panel && panel != _hookedStencilItemsPanel)
            {
                if (_hookedStencilItemsPanel != null)
                {
                    foreach (UIElement item in _hookedStencilItemsPanel.Children)
                    {
                        item.RemoveHandler(UIElement.PointerEnteredEvent, _stencilItemPointerEnteredHandler);
                    }
                }
                _hookedStencilItemsPanel = panel;
                foreach (UIElement item in panel.Children)
                {
                    item.AddHandler(UIElement.PointerEnteredEvent, _stencilItemPointerEnteredHandler, true);
                }
            }
        }

        private void OnStencilItemPointerEntered(object sender, PointerRoutedEventArgs e)
        {
            if (sender is DependencyObject item)
            {
                LastPointerEnteredStencilItemText.Text = AutomationProperties.GetAutomationId(item);
            }
        }

        private void InitialControlsSelector_SelectionChanged(object sender, SelectionChangedEventArgs e)
        {
            if (TestInkToolbar != null &&
                TryGetSelectedContent(InitialControlsSelector, out string value) &&
                Enum.TryParse(value, out InkToolbarInitialControls parsed))
            {
                TestInkToolbar.InitialControls = parsed;
                StatusText.Text = "InitialControls=" + value;
            }
        }

        private void OrientationSelector_SelectionChanged(object sender, SelectionChangedEventArgs e)
        {
            if (TestInkToolbar != null &&
                TryGetSelectedContent(OrientationSelector, out string value) &&
                Enum.TryParse(value, out Orientation parsed))
            {
                TestInkToolbar.Orientation = parsed;
                OrientationText.Text = value;
            }
        }

        private void FlyoutPlacementSelector_SelectionChanged(object sender, SelectionChangedEventArgs e)
        {
            if (TestInkToolbar != null &&
                TryGetSelectedContent(FlyoutPlacementSelector, out string value) &&
                Enum.TryParse(value, out InkToolbarButtonFlyoutPlacement parsed))
            {
                TestInkToolbar.ButtonFlyoutPlacement = parsed;
                FlyoutPlacementText.Text = value;
            }
        }

        private void RulerCheckBox_Toggled(object sender, RoutedEventArgs e)
        {
            if (TestInkToolbar == null)
            {
                return;
            }

            TestInkToolbar.IsRulerButtonChecked = RulerCheckBox.IsChecked == true;
            StatusText.Text = "Ruler=" + TestInkToolbar.IsRulerButtonChecked;
        }

        private void StencilCheckBox_Toggled(object sender, RoutedEventArgs e)
        {
            if (TestInkToolbar == null)
            {
                return;
            }

            TestInkToolbar.IsStencilButtonChecked = StencilCheckBox.IsChecked == true;
            StatusText.Text = "Stencil=" + TestInkToolbar.IsStencilButtonChecked;
        }

        private void OnActiveToolChanged(InkToolbar sender, object args)
        {
            UpdateActiveToolText();
        }

        private void UpdateActiveToolText()
        {
            var active = TestInkToolbar?.ActiveTool;
            ActiveToolText.Text = active != null ? active.GetType().Name : "None";
        }

        private static bool TryGetSelectedContent(ComboBox comboBox, out string content)
        {
            if (comboBox?.SelectedItem is ComboBoxItem item && item.Content is string s)
            {
                content = s;
                return true;
            }

            content = null;
            return false;
        }
    }
}
