// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Input;

namespace MUXControlsTestApp
{
    // Hosts a NumberBox and records whether a PageDown key press is already handled when it reaches the page.
    [TopLevelTestPage(Name = "NumberBoxKeyCoverage")]
    public sealed partial class NumberBoxKeyCoveragePage : TestPage
    {
        public NumberBoxKeyCoveragePage()
        {
            this.InitializeComponent();

            // handledEventsToo: the page also sees key events that the NumberBox has already marked as handled.
            this.AddHandler(UIElement.KeyDownEvent, new KeyEventHandler(OnAnyKeyDown), true);
        }

        private void OnAnyKeyDown(object sender, KeyRoutedEventArgs e)
        {
            if (e.OriginalKey == Windows.System.VirtualKey.PageDown)
            {
                LastPageDownText.Text = "PageDown handled=" + e.Handled.ToString();
            }
        }
    }
}
