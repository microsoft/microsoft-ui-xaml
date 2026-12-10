// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Private.Controls;

namespace MUXControlsTestApp
{
    /// <summary>
    /// Hosts a SwipeControl whose template makes the InputEater part hit-testable, and reports every Tapped event
    /// that reaches the surrounding panel (including handled ones) as "count:source:handled|unhandled:open|closed".
    /// </summary>
    [TopLevelTestPage(Name = "SwipeControlCoverage")]
    public sealed partial class SwipeControlCoveragePage : TestPage
    {
        private int _tapCount;

        public SwipeControlCoveragePage()
        {
            this.InitializeComponent();
            TapObserver.AddHandler(UIElement.TappedEvent, new TappedEventHandler(OnObservedTapped), handledEventsToo: true);
        }

        private void OnObservedTapped(object sender, TappedRoutedEventArgs e)
        {
            _tapCount++;
            var sourceName = (e.OriginalSource as FrameworkElement)?.Name ?? string.Empty;
            var isOpen = SwipeTestHooks.GetIsOpen(RetemplatedSwipeControl);
            TapResult.Text = _tapCount + ":" + sourceName + ":" + (e.Handled ? "handled" : "unhandled") + ":" + (isOpen ? "open" : "closed");
        }
    }
}
