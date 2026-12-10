// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Globalization;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Media;

namespace MUXControlsTestApp
{
    // Harness page for the pen configuration flyout interaction tests. Once the toolbar has loaded it makes
    // the ballpoint pen the active tool, gives it an automation id, and publishes the pen's selected colour
    // index, stroke width and width range, whether its configuration flyout is open, and which flyout part
    // (a colour swatch or the size slider) has keyboard focus, in text blocks the tests read through UIA.
    [TopLevelTestPage(Name = "InkToolbarPenConfiguration")]
    public sealed partial class InkToolbarPenConfigurationPage : TestPage
    {
        private InkToolbarPenButton _pen;
        private FlyoutBase _penFlyout;
        private long _brushIndexToken;
        private long _strokeWidthToken;

        public InkToolbarPenConfigurationPage()
        {
            this.InitializeComponent();
            PenConfigurationInkToolbar.Loaded += OnToolbarLoaded;
            FocusManager.GotFocus += OnFocusManagerGotFocus;
            Unloaded += OnPageUnloaded;
        }

        private void OnToolbarLoaded(object sender, RoutedEventArgs e)
        {
            PenConfigurationInkToolbar.Loaded -= OnToolbarLoaded;

            _pen = PenConfigurationInkToolbar.GetToolButton(InkToolbarTool.BallpointPen) as InkToolbarPenButton;
            if (_pen == null)
            {
                PenSetupText.Text = "Missing ballpoint pen";
                return;
            }

            AutomationProperties.SetAutomationId(_pen, "PenConfigBallpoint");
            PenConfigurationInkToolbar.ActiveTool = _pen;

            _brushIndexToken = _pen.RegisterPropertyChangedCallback(InkToolbarPenButton.SelectedBrushIndexProperty, OnPenPropertyChanged);
            _strokeWidthToken = _pen.RegisterPropertyChangedCallback(InkToolbarPenButton.SelectedStrokeWidthProperty, OnPenPropertyChanged);

            _penFlyout = FlyoutBase.GetAttachedFlyout(_pen);
            if (_penFlyout == null)
            {
                PenSetupText.Text = "Missing flyout";
                return;
            }
            _penFlyout.Opened += OnPenFlyoutOpened;
            _penFlyout.Closed += OnPenFlyoutClosed;

            UpdatePenTexts();
            PenSetupText.Text = "Ready";
        }

        private void OnPageUnloaded(object sender, RoutedEventArgs e)
        {
            FocusManager.GotFocus -= OnFocusManagerGotFocus;
            if (_pen != null)
            {
                _pen.UnregisterPropertyChangedCallback(InkToolbarPenButton.SelectedBrushIndexProperty, _brushIndexToken);
                _pen.UnregisterPropertyChangedCallback(InkToolbarPenButton.SelectedStrokeWidthProperty, _strokeWidthToken);
            }
            if (_penFlyout != null)
            {
                _penFlyout.Opened -= OnPenFlyoutOpened;
                _penFlyout.Closed -= OnPenFlyoutClosed;
            }
        }

        private void OnPenPropertyChanged(DependencyObject sender, DependencyProperty property) => UpdatePenTexts();

        private void OnPenFlyoutOpened(object sender, object e) => PenFlyoutStateText.Text = "Opened";

        private void OnPenFlyoutClosed(object sender, object e) => PenFlyoutStateText.Text = "Closed";

        // Names the newly focused element: "Swatch:<automation id>" for a palette swatch, "Slider" for the size slider.
        private void OnFocusManagerGotFocus(object sender, FocusManagerGotFocusEventArgs e)
        {
            FocusedElementText.Text = Describe(e.NewFocusedElement as DependencyObject);
        }

        private static string Describe(DependencyObject element)
        {
            if (element == null)
            {
                return "None";
            }
            if (element is SelectorItem swatch)
            {
                return "Swatch:" + AutomationProperties.GetAutomationId(swatch);
            }
            for (var current = element; current != null; current = VisualTreeHelper.GetParent(current))
            {
                if (current is FrameworkElement fe && fe.Name == "PenStrokeWidthSlider")
                {
                    return "Slider";
                }
            }
            return element.GetType().Name;
        }

        private void UpdatePenTexts()
        {
            SelectedBrushIndexText.Text = _pen.SelectedBrushIndex.ToString(CultureInfo.InvariantCulture);
            SelectedStrokeWidthText.Text = _pen.SelectedStrokeWidth.ToString("0.###", CultureInfo.InvariantCulture);
            StrokeWidthRangeText.Text = _pen.MinStrokeWidth.ToString("0.###", CultureInfo.InvariantCulture) + "-" +
                _pen.MaxStrokeWidth.ToString("0.###", CultureInfo.InvariantCulture);
        }
    }
}
