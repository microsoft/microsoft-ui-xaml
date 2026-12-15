// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;

namespace MUXControlsTestApp
{
    // Harness page for the InkToolbar tool-button interaction tests. Once the toolbar has loaded it gives
    // the eraser an access key and automation ids to the eraser and stencil buttons, and publishes the
    // stencil checked state, IsStencilButtonChecked, the active tool and whether the eraser/stencil
    // dropdowns are open in text blocks that the tests read through UI Automation.
    [TopLevelTestPage(Name = "InkToolbarToolButtons")]
    public sealed partial class InkToolbarToolButtonsPage : TestPage
    {
        public const string EraserAccessKey = "X";

        private InkToolbarStencilButton _stencil;
        private FlyoutBase _stencilFlyout;
        private FlyoutBase _eraserFlyout;

        public InkToolbarToolButtonsPage()
        {
            this.InitializeComponent();
            ToolButtonsInkToolbar.Loaded += OnToolbarLoaded;
            ToolButtonsInkToolbar.ActiveToolChanged += OnActiveToolChanged;
            ToolButtonsInkToolbar.IsStencilButtonCheckedChanged += OnIsStencilButtonCheckedChanged;
            Unloaded += OnPageUnloaded;
        }

        private void OnToolbarLoaded(object sender, RoutedEventArgs e)
        {
            ToolButtonsInkToolbar.Loaded -= OnToolbarLoaded;

            var eraser = ToolButtonsInkToolbar.GetToolButton(InkToolbarTool.Eraser);
            _stencil = ToolButtonsInkToolbar.GetMenuButton(InkToolbarMenuKind.Stencil) as InkToolbarStencilButton;
            if (eraser == null || _stencil == null)
            {
                SetupText.Text = "Missing " + (eraser == null ? "eraser" : "stencil");
                return;
            }

            eraser.AccessKey = EraserAccessKey;
            AutomationProperties.SetAutomationId(eraser, "ToolButtonsEraser");
            AutomationProperties.SetAutomationId(_stencil, "ToolButtonsStencil");

            _stencil.Checked += OnStencilCheckStateChanged;
            _stencil.Unchecked += OnStencilCheckStateChanged;
            _stencil.Indeterminate += OnStencilCheckStateChanged;

            _stencilFlyout = FlyoutBase.GetAttachedFlyout(_stencil);
            _eraserFlyout = FlyoutBase.GetAttachedFlyout(eraser);
            if (_stencilFlyout != null)
            {
                _stencilFlyout.Opened += OnStencilFlyoutOpened;
                _stencilFlyout.Closed += OnStencilFlyoutClosed;
            }
            if (_eraserFlyout != null)
            {
                _eraserFlyout.Opened += OnEraserFlyoutOpened;
                _eraserFlyout.Closed += OnEraserFlyoutClosed;
            }

            UpdateActiveToolText();
            UpdateStencilCheckedText();
            UpdateIsStencilButtonCheckedText();
            SetupText.Text = (_stencilFlyout != null && _eraserFlyout != null) ? "Ready" : "Missing flyout";
        }

        private void OnPageUnloaded(object sender, RoutedEventArgs e)
        {
            ToolButtonsInkToolbar.ActiveToolChanged -= OnActiveToolChanged;
            ToolButtonsInkToolbar.IsStencilButtonCheckedChanged -= OnIsStencilButtonCheckedChanged;
            if (_stencil != null)
            {
                _stencil.Checked -= OnStencilCheckStateChanged;
                _stencil.Unchecked -= OnStencilCheckStateChanged;
                _stencil.Indeterminate -= OnStencilCheckStateChanged;
            }
            if (_stencilFlyout != null)
            {
                _stencilFlyout.Opened -= OnStencilFlyoutOpened;
                _stencilFlyout.Closed -= OnStencilFlyoutClosed;
            }
            if (_eraserFlyout != null)
            {
                _eraserFlyout.Opened -= OnEraserFlyoutOpened;
                _eraserFlyout.Closed -= OnEraserFlyoutClosed;
            }
        }

        private void OnActiveToolChanged(InkToolbar sender, object args) => UpdateActiveToolText();

        private void OnIsStencilButtonCheckedChanged(InkToolbar sender, InkToolbarIsStencilButtonCheckedChangedEventArgs args) => UpdateIsStencilButtonCheckedText();

        private void OnStencilCheckStateChanged(object sender, RoutedEventArgs e) => UpdateStencilCheckedText();

        private void OnStencilFlyoutOpened(object sender, object e) => StencilFlyoutStateText.Text = "Opened";

        private void OnStencilFlyoutClosed(object sender, object e) => StencilFlyoutStateText.Text = "Closed";

        private void OnEraserFlyoutOpened(object sender, object e) => EraserFlyoutStateText.Text = "Opened";

        private void OnEraserFlyoutClosed(object sender, object e) => EraserFlyoutStateText.Text = "Closed";

        private void UpdateActiveToolText()
        {
            var active = ToolButtonsInkToolbar.ActiveTool;
            ActiveToolText.Text = active != null ? active.GetType().Name : "None";
        }

        private void UpdateStencilCheckedText()
        {
            var isChecked = _stencil?.IsChecked;
            StencilCheckedText.Text = isChecked.HasValue ? (isChecked.Value ? "True" : "False") : "Indeterminate";
        }

        private void UpdateIsStencilButtonCheckedText()
        {
            IsStencilButtonCheckedText.Text = ToolButtonsInkToolbar.IsStencilButtonChecked ? "True" : "False";
        }
    }
}
