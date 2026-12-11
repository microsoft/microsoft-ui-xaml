// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Globalization;
using System.Numerics;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Input;

namespace MUXControlsTestApp
{
    // Hosts a ColorPickerSlider that is NOT inside a ColorPicker, to exercise the slider's behavior without a parent, a
    // ColorSpectrum whose minimal template never lets it build a colour map, and a spectrum prepared for a large hue step
    // into a colour name whose hue range wraps around 0.
    [TopLevelTestPage(Name = "ColorPickerSliderCoverage")]
    public sealed partial class ColorPickerSliderCoveragePage : TestPage
    {
        private const float WrapSaturationAndValue = 0.4f;

        private int m_mapLessSpectrumColorChanges;
        private bool m_preparingWrapScenario;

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

        private void MapLessSpectrum_ColorChanged(ColorSpectrum sender, ColorChangedEventArgs e)
        {
            m_mapLessSpectrumColorChanges++;
            Windows.UI.Color color = e.NewColor;
            MapLessSpectrumText.Text = string.Format(CultureInfo.InvariantCulture, "changes={0};color=#{1:X2}{2:X2}{3:X2}{4:X2}",
                m_mapLessSpectrumColorChanges, color.A, color.R, color.G, color.B);
        }

        // Uses WrapSpectrum's own colour names (the content of its ColorNameToolTip) at saturation and value 40% to find
        // the colour name of hue 0 and how far it extends: 0..lower above 0 and upper..359 below 360. Then selects the hue
        // just before that range (upper - 1) and reports "name=..;upper=..;lower=..;start=..".
        private void PrepareWrapScenarioButton_Click(object sender, RoutedEventArgs e)
        {
            m_preparingWrapScenario = true;
            try
            {
                string wrapName = GetWrapSpectrumNameAt(0);
                int lower = 0;
                while (lower < 359 && GetWrapSpectrumNameAt(lower + 1) == wrapName)
                {
                    lower++;
                }

                int upper = 360;
                while (upper - 1 > lower && GetWrapSpectrumNameAt(upper - 1) == wrapName)
                {
                    upper--;
                }

                int start = upper - 1;
                GetWrapSpectrumNameAt(start);
                WrapScenarioText.Text = string.Format(CultureInfo.InvariantCulture, "name={0};upper={1};lower={2};start={3}", wrapName, upper, lower, start);
            }
            finally
            {
                m_preparingWrapScenario = false;
            }

            WrapResultText.Text = "none";
        }

        private string GetWrapSpectrumNameAt(int hue)
        {
            WrapSpectrum.HsvColor = new Vector4(hue, WrapSaturationAndValue, WrapSaturationAndValue, 1);
            return GetColorName(WrapSpectrum);
        }

        // ColorSpectrum shows the display name of its colour in the ColorNameToolTip of its selection ellipse.
        private static string GetColorName(ColorSpectrum spectrum)
        {
            var selectionEllipse = FindVisualChildByName(spectrum, "SelectionEllipse");
            var toolTip = selectionEllipse == null ? null : ToolTipService.GetToolTip(selectionEllipse) as ToolTip;
            return toolTip?.Content as string ?? "?";
        }

        private void WrapSpectrum_ColorChanged(ColorSpectrum sender, ColorChangedEventArgs e)
        {
            if (m_preparingWrapScenario)
            {
                return;
            }

            // ColorSpectrum raises ColorChanged before it updates the colour-name tooltip, so read the name afterwards.
            Vector4 hsv = sender.HsvColor;
            DispatcherQueue.TryEnqueue(() =>
            {
                WrapResultText.Text = string.Format(CultureInfo.InvariantCulture, "hue={0};saturation={1};value={2};name={3}",
                    (int)Math.Round(hsv.X), (int)Math.Round(hsv.Y * 100), (int)Math.Round(hsv.Z * 100), GetColorName(sender));
            });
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
