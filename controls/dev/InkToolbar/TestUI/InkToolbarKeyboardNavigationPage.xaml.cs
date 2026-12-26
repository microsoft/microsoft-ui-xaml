// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Globalization;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Input;

namespace MUXControlsTestApp
{
    // Harness page for InkToolbarKeyboardNavigationTests (interaction tests). The check boxes collapse or disable single
    // buttons of NavToolbar or let its disabled stencil button and app toggle keep accepting focus; NavKeyText and
    // SingleKeyText report the last key that reached NavToolbar or SingleButtonToolbar and whether a button handled it; the
    // stencil state texts report the stencil buttons' checked and three-state values and IsStencilButtonChecked;
    // SingleStencilGlyphText reports the one-stencil button's extension glyph and how often it was shown;
    // RemoveDualStencilDropDownCheckBox removes the two-stencil button's dropdown.
    [TopLevelTestPage(Name = "InkToolbarKeyboardNavigation")]
    public sealed partial class InkToolbarKeyboardNavigationPage : TestPage
    {
        private int _navKeyCount;
        private int _singleKeyCount;
        private int _singleStencilGlyphShownCount;
        private FlyoutBase _dualStencilDropDown;

        public InkToolbarKeyboardNavigationPage()
        {
            this.InitializeComponent();

            NavToolbar.ActiveToolChanged += (s, e) => UpdateNavActiveToolText();
            // handledEventsToo: observe the key presses the toolbar's buttons marked handled as well.
            NavToolbar.AddHandler(UIElement.KeyDownEvent, new KeyEventHandler((s, e) => ReportKey(NavKeyText, ++_navKeyCount, e)), true);
            SingleButtonToolbar.AddHandler(UIElement.KeyDownEvent, new KeyEventHandler((s, e) => ReportKey(SingleKeyText, ++_singleKeyCount, e)), true);

            SingleStencilToolbar.IsStencilButtonCheckedChanged += (s, e) => UpdateStencilTexts();
            DualStencilToolbar.IsStencilButtonCheckedChanged += (s, e) => UpdateStencilTexts();
            SingleStencilButton.Checked += (s, e) => UpdateStencilTexts();
            SingleStencilButton.Unchecked += (s, e) => UpdateStencilTexts();
            DualStencilButton.Checked += (s, e) => UpdateStencilTexts();
            DualStencilButton.Unchecked += (s, e) => UpdateStencilTexts();

            // Count every change of the one-stencil button's extension glyph to shown, so a glyph that is shown and hidden
            // again before the test reads the button is still reported.
            SingleStencilButton.RegisterPropertyChangedCallback(InkToolbarMenuButton.IsExtensionGlyphShownProperty, (s, dp) =>
            {
                if (SingleStencilButton.IsExtensionGlyphShown)
                {
                    _singleStencilGlyphShownCount++;
                }
                UpdateSingleStencilGlyphText();
            });

            Loaded += (s, e) =>
            {
                UpdateNavActiveToolText();
                UpdateStencilTexts();
                UpdateSingleStencilGlyphText();
            };
        }

        // Removes the two-stencil button's dropdown (its attached flyout) while checked, and puts it back when unchecked.
        private void OnRemoveDualStencilDropDownChanged(object sender, RoutedEventArgs e)
        {
            if (DualStencilButton == null)
            {
                return;
            }

            if (RemoveDualStencilDropDownCheckBox.IsChecked == true)
            {
                _dualStencilDropDown = FlyoutBase.GetAttachedFlyout(DualStencilButton);
                FlyoutBase.SetAttachedFlyout(DualStencilButton, null);
            }
            else if (_dualStencilDropDown != null)
            {
                FlyoutBase.SetAttachedFlyout(DualStencilButton, _dualStencilDropDown);
                _dualStencilDropDown = null;
            }
        }

        private void OnSingleStencilProtractorChanged(object sender, RoutedEventArgs e)
        {
            if (SingleStencilButton == null)
            {
                return;
            }

            SingleStencilButton.IsProtractorItemVisible = SingleStencilProtractorCheckBox.IsChecked == true;
            UpdateStencilTexts();
            UpdateSingleStencilGlyphText();
        }

        private void UpdateSingleStencilGlyphText()
        {
            SingleStencilGlyphText.Text = string.Format(CultureInfo.InvariantCulture, "shown={0};timesShown={1}",
                SingleStencilButton.IsExtensionGlyphShown, _singleStencilGlyphShownCount);
        }

        private void OnNavigationSwitchChanged(object sender, RoutedEventArgs e)
        {
            if (NavToolbar == null)
            {
                return;
            }

            SetVisible(NavToolbar.GetToolButton(InkToolbarTool.Pencil), CollapsePencilCheckBox.IsChecked != true);
            SetEnabled(NavToolbar.GetToolButton(InkToolbarTool.BallpointPen), DisableBallpointCheckBox.IsChecked != true);
            SetEnabled(NavToolbar.GetToolButton(InkToolbarTool.Highlighter), DisableHighlighterCheckBox.IsChecked != true);
            SetEnabled(NavToolbar.GetToolButton(InkToolbarTool.Eraser), DisableEraserCheckBox.IsChecked != true);
            var stencil = NavToolbar.GetMenuButton(InkToolbarMenuKind.Stencil);
            SetVisible(stencil, CollapseStencilCheckBox.IsChecked != true);
            SetEnabled(stencil, DisableStencilCheckBox.IsChecked != true);
            SetEnabled(NavCustomToggle, DisableNavToggleCheckBox.IsChecked != true);

            bool focusWhenDisabled = FocusWhenDisabledCheckBox.IsChecked == true;
            if (stencil != null)
            {
                stencil.AllowFocusWhenDisabled = focusWhenDisabled;
            }
            NavCustomToggle.AllowFocusWhenDisabled = focusWhenDisabled;
        }

        private static void SetVisible(UIElement element, bool visible)
        {
            if (element != null)
            {
                element.Visibility = visible ? Visibility.Visible : Visibility.Collapsed;
            }
        }

        private static void SetEnabled(Control control, bool enabled)
        {
            if (control != null)
            {
                control.IsEnabled = enabled;
            }
        }

        private static void ReportKey(TextBlock target, int count, KeyRoutedEventArgs e)
        {
            target.Text = string.Format(CultureInfo.InvariantCulture, "{0}:{1}:{2}",
                count, e.Key, e.Handled ? "handled" : "unhandled");
        }

        private void UpdateNavActiveToolText()
        {
            var active = NavToolbar?.ActiveTool;
            NavActiveToolText.Text = active != null ? active.GetType().Name : "None";
        }

        private void UpdateStencilTexts()
        {
            SingleStencilStateText.Text = DescribeStencil(SingleStencilToolbar, SingleStencilButton);
            DualStencilStateText.Text = DescribeStencil(DualStencilToolbar, DualStencilButton);
        }

        private static string DescribeStencil(InkToolbar toolbar, InkToolbarStencilButton button)
        {
            if (toolbar == null || button == null)
            {
                return "none";
            }
            string buttonState = button.IsChecked.HasValue ? button.IsChecked.Value.ToString(CultureInfo.InvariantCulture) : "null";
            return string.Format(CultureInfo.InvariantCulture, "button={0};toolbar={1};threeState={2}",
                buttonState, toolbar.IsStencilButtonChecked, button.IsThreeState);
        }
    }
}
