// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Globalization;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Input;

namespace MUXControlsTestApp
{
    // Hosts a ColorPickerSlider that is NOT inside a ColorPicker, to exercise the slider's behavior without a parent.
    [TopLevelTestPage(Name = "ColorPickerSliderCoverage")]
    public sealed partial class ColorPickerSliderCoveragePage : TestPage
    {
        public ColorPickerSliderCoveragePage()
        {
            this.InitializeComponent();

            // Record what happens to a Right key press by the time it reaches the page (including handled events).
            this.AddHandler(UIElement.KeyDownEvent, new KeyEventHandler(OnAnyKeyDown), true /* handledEventsToo */);
        }

        private void NudgeNewParentedSliderButton_Click(object sender, RoutedEventArgs e)
        {
            // Creates a brand-new ColorPicker and changes the value of its third-dimension slider from code in the same
            // handler. FrameworkElementAutomationPeer.FromElement creates a peer on demand for every visible element, so the
            // only way to reach ColorPickerSlider::OnValueChangedEvent without a peer is a slider that is Collapsed
            // (UIElement::GetOrCreateAutomationPeer returns no peer for a collapsed element). The page records whether a UI
            // Automation property-changed listener exists at that moment, whether the slider had a peer, and the value.
            var picker = new ColorPicker();
            ParentedPickerHost.Children.Clear();
            ParentedPickerHost.Children.Add(picker);
            picker.UpdateLayout();

            var slider = FindVisualChildByName(picker, "ThirdDimensionSlider") as ColorPickerSlider;
            if (slider == null)
            {
                ParentedSliderResultText.Text = "slider not found";
                return;
            }

            slider.Visibility = Visibility.Collapsed;
            string peerBefore = FrameworkElementAutomationPeer.FromElement(slider) == null ? "none" : "exists";
            bool listener = AutomationPeer.ListenerExists(AutomationEvents.PropertyChanged);
            slider.Value = 40;
            ParentedSliderResultText.Text = "peer=" + peerBefore + ";listener=" + listener.ToString() + ";value=" + ((int)Math.Round(slider.Value)).ToString(CultureInfo.InvariantCulture);
        }

        private void StandaloneSlider_ValueChanged(object sender, RangeBaseValueChangedEventArgs e)
        {
            SliderValueText.Text = "Value: " + ((int)Math.Round(e.NewValue)).ToString(CultureInfo.InvariantCulture);
        }

        private void OnAnyKeyDown(object sender, KeyRoutedEventArgs e)
        {
            if (e.Key == Windows.System.VirtualKey.Right)
            {
                LastRightKeyText.Text = "Right handled=" + e.Handled.ToString();
            }
        }
    }
}
