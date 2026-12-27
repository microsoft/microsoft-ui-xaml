// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Microsoft.UI.Composition.SystemBackdrops;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;

namespace MUXControlsTestApp
{
    [TopLevelTestPage(Name = "DesktopAcrylicBackdrop")]
    public sealed partial class DesktopAcrylicBackdropPage : TestPage
    {
        private DesktopAcrylicBackdrop activeBackdrop;
        private Window secondaryWindow;

        public DesktopAcrylicBackdropPage()
        {
            this.InitializeComponent();
            activeBackdrop = HostDesktopAcrylicBackdrop;
            UpdateKindDisplay();
        }

        private void DefaultKindButton_Click(object sender, RoutedEventArgs e)
        {
            SetBackdropKind(DesktopAcrylicKind.Default);
        }

        private void BaseKindButton_Click(object sender, RoutedEventArgs e)
        {
            SetBackdropKind(DesktopAcrylicKind.Base);
        }

        private void ThinKindButton_Click(object sender, RoutedEventArgs e)
        {
            SetBackdropKind(DesktopAcrylicKind.Thin);
        }

        private void ParseThinMarkupButton_Click(object sender, RoutedEventArgs e)
        {
#if MUX_PRERELEASE
            var parsedBackdrop = XamlReader.Load(
                "<DesktopAcrylicBackdrop xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Kind='Thin' />") as DesktopAcrylicBackdrop;

            if (parsedBackdrop != null)
            {
                activeBackdrop = parsedBackdrop;
                AcrylicBackdropHost.SystemBackdrop = activeBackdrop;
                if (secondaryWindow != null)
                {
                    secondaryWindow.SystemBackdrop = activeBackdrop;
                }
                UpdateKindDisplay();
                StatusTextBlock.Text = "Loaded DesktopAcrylicBackdrop from XAML with Kind=Thin";
            }
#else
            StatusTextBlock.Text = "Kind is only available in prerelease builds";
#endif
        }

        private void OpenWindowButton_Click(object sender, RoutedEventArgs e)
        {
            if (secondaryWindow != null)
            {
                secondaryWindow.Activate();
                return;
            }

            var windowBackdrop = new DesktopAcrylicBackdrop();
#if MUX_PRERELEASE
            windowBackdrop.Kind = activeBackdrop.Kind;
#endif
            var kindText = new TextBlock
            {
                HorizontalAlignment = HorizontalAlignment.Center,
                VerticalAlignment = VerticalAlignment.Center
            };

            void UpdateWindowText()
            {
#if MUX_PRERELEASE
                kindText.Text = $"Window DesktopAcrylicBackdrop Kind: {windowBackdrop.Kind}";
#else
                kindText.Text = "Window DesktopAcrylicBackdrop";
#endif
            }

            var panel = new StackPanel
            {
                HorizontalAlignment = HorizontalAlignment.Center,
                VerticalAlignment = VerticalAlignment.Center,
                Spacing = 12
            };
            panel.Children.Add(kindText);

            var buttonRow = new StackPanel { Orientation = Orientation.Horizontal, Spacing = 8, HorizontalAlignment = HorizontalAlignment.Center };
            foreach (DesktopAcrylicKind kind in new[] { DesktopAcrylicKind.Default, DesktopAcrylicKind.Base, DesktopAcrylicKind.Thin })
            {
                var capturedKind = kind;
                var button = new Button { Content = capturedKind.ToString() };
                button.Click += (s, args) =>
                {
#if MUX_PRERELEASE
                    windowBackdrop.Kind = capturedKind;
#endif
                    UpdateWindowText();
                };
                buttonRow.Children.Add(button);
            }
            panel.Children.Add(buttonRow);
            UpdateWindowText();

            secondaryWindow = new Window
            {
                Title = "DesktopAcrylicBackdrop Test Window",
                SystemBackdrop = windowBackdrop,
                Content = panel
            };
            secondaryWindow.Closed += (s, args) =>
            {
                secondaryWindow = null;
                StatusTextBlock.Text = "Closed backdrop window";
            };
            secondaryWindow.Activate();
            StatusTextBlock.Text = "Opened backdrop window";
        }

        private void SetBackdropKind(DesktopAcrylicKind kind)
        {
#if MUX_PRERELEASE
            activeBackdrop.Kind = kind;
            StatusTextBlock.Text = $"Updated Kind to {kind}";
#else
            StatusTextBlock.Text = "Kind is only available in prerelease builds";
#endif
            UpdateKindDisplay();
        }

        private void UpdateKindDisplay()
        {
#if MUX_PRERELEASE
            string kindName = activeBackdrop.Kind.ToString();
            CurrentKindTextBlock.Text = $"Kind: {kindName}";
            BackdropKindOverlayText.Text = kindName;
#else
            CurrentKindTextBlock.Text = "Kind: N/A (final release)";
            BackdropKindOverlayText.Text = "N/A";
#endif
        }
    }
}
