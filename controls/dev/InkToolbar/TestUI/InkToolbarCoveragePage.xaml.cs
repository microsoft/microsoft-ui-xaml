// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Globalization;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Input;
using Windows.System;

namespace MUXControlsTestApp
{
    // Harness page for InkToolbarCoverageTests (interaction tests): an InkToolbar whose Children holds an
    // app toggle button, so keyboard input on a toolbar toggle button can be tested. It also counts the key
    // presses that bubble out of the stencil dropdown's items unhandled, through an app KeyDown handler on the
    // dropdown's content (obtained with the public FlyoutBase.GetAttachedFlyout / Flyout.Content).
    [TopLevelTestPage(Name = "InkToolbarCoverage")]
    public sealed partial class InkToolbarCoveragePage : TestPage
    {
        private UIElement _hookedContent;
        private int _unhandledArrowKeys;
        private int _unhandledOtherKeys;

        public InkToolbarCoveragePage()
        {
            this.InitializeComponent();
            Loaded += OnLoaded;
        }

        private void OnLoaded(object sender, RoutedEventArgs e)
        {
            if (CoverageInkToolbar.GetMenuButton(InkToolbarMenuKind.Stencil) is InkToolbarStencilButton stencil &&
                FlyoutBase.GetAttachedFlyout(stencil) is Flyout flyout)
            {
                // The dropdown content is built when the stencil button applies its template, so hook it on open.
                flyout.Opened += OnStencilFlyoutOpened;
                UpdateText();
            }
            else
            {
                UnhandledStencilDropDownKeysText.Text = "no-stencil-dropdown";
            }
        }

        private void OnStencilFlyoutOpened(object sender, object e)
        {
            if (sender is Flyout flyout && flyout.Content is UIElement content && content != _hookedContent)
            {
                if (_hookedContent != null)
                {
                    _hookedContent.KeyDown -= OnStencilDropDownContentKeyDown;
                }
                _hookedContent = content;
                // A plain KeyDown handler only sees key presses that no item marked handled.
                content.KeyDown += OnStencilDropDownContentKeyDown;
            }
        }

        private void OnStencilDropDownContentKeyDown(object sender, KeyRoutedEventArgs e)
        {
            switch (e.Key)
            {
                case VirtualKey.Up:
                case VirtualKey.Down:
                case VirtualKey.Left:
                case VirtualKey.Right:
                    _unhandledArrowKeys++;
                    break;
                default:
                    _unhandledOtherKeys++;
                    break;
            }
            UpdateText();
        }

        private void UpdateText()
        {
            UnhandledStencilDropDownKeysText.Text = string.Format(CultureInfo.InvariantCulture,
                "arrows={0};other={1}", _unhandledArrowKeys, _unhandledOtherKeys);
        }
    }
}
