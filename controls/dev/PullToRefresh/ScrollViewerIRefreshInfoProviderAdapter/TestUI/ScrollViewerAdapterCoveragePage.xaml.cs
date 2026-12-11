// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Globalization;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Controls;

namespace MUXControlsTestApp
{
    // Hosts a RefreshContainer around a scrollable ScrollViewer, created for the pull direction of the clicked button.
    // The page reports the number of refreshes, the ScrollViewer's offsets and the visualizer's states so that touch
    // gestures can be verified through UIA.
    [TopLevelTestPage(Name = "ScrollViewerAdapterCoverage", Icon = "ScrollViewer.png")]
    public sealed partial class ScrollViewerAdapterCoveragePage : TestPage
    {
        // Offsets beyond the end are clamped to it.
        private const double c_farEnd = 100000.0;

        private int refreshCount;

        public ScrollViewerAdapterCoveragePage()
        {
            this.InitializeComponent();

            TopToBottomButton.Click += (s, e) => Configure(RefreshPullDirection.TopToBottom, Scenario.Pull);
            BottomToTopButton.Click += (s, e) => Configure(RefreshPullDirection.BottomToTop, Scenario.Pull);
            LeftToRightButton.Click += (s, e) => Configure(RefreshPullDirection.LeftToRight, Scenario.Pull);
            RightToLeftButton.Click += (s, e) => Configure(RefreshPullDirection.RightToLeft, Scenario.Pull);
            ScrollAwayButton.Click += (s, e) => Configure(RefreshPullDirection.TopToBottom, Scenario.ScrollAwayWhenPullStarts);
            ScrolledAwayButton.Click += (s, e) => Configure(RefreshPullDirection.TopToBottom, Scenario.StartScrolledAway);
        }

        private enum Scenario
        {
            // Starts at the edge that the pull starts from, with the other axis at its far end so that a pull can only
            // be recognized by looking at its own axis.
            Pull,

            // As Pull, and the page scrolls the ScrollViewer as soon as the pull is under way.
            ScrollAwayWhenPullStarts,

            // Starts scrolled away from the edge that the pull starts from.
            StartScrolledAway,
        }

        private void Configure(RefreshPullDirection direction, Scenario scenario)
        {
            var scrollViewer = new ScrollViewer
            {
                HorizontalScrollMode = ScrollMode.Enabled,
                VerticalScrollMode = ScrollMode.Enabled,
                HorizontalScrollBarVisibility = ScrollBarVisibility.Auto,
                VerticalScrollBarVisibility = ScrollBarVisibility.Auto,
                Content = new Border { Width = 1200, Height = 1200, Background = new Microsoft.UI.Xaml.Media.SolidColorBrush(Microsoft.UI.Colors.LightSteelBlue) },
            };
            AutomationProperties.SetAutomationId(scrollViewer, "PullScrollViewer");

            var container = new RefreshContainer
            {
                Width = 700,
                Height = 520,
                HorizontalAlignment = HorizontalAlignment.Left,
                VerticalAlignment = VerticalAlignment.Top,
                PullDirection = direction,
                Content = scrollViewer,
            };

            container.RefreshRequested += (s, e) =>
            {
                refreshCount++;
                RefreshCount.Text = refreshCount.ToString(CultureInfo.InvariantCulture);
            };

            scrollViewer.ViewChanged += (s, e) =>
            {
                VerticalOffset.Text = scrollViewer.VerticalOffset.ToString("0", CultureInfo.InvariantCulture);
                HorizontalOffset.Text = scrollViewer.HorizontalOffset.ToString("0", CultureInfo.InvariantCulture);
            };

            scrollViewer.Loaded += (s, e) =>
            {
                // BottomToTop and RightToLeft pulls start from the far end of their axis, TopToBottom and LeftToRight
                // pulls from its start; the other axis is scrolled to its far end or its start, whichever differs.
                bool verticalPull = direction == RefreshPullDirection.TopToBottom || direction == RefreshPullDirection.BottomToTop;
                bool pullStartsAtFarEnd = direction == RefreshPullDirection.BottomToTop || direction == RefreshPullDirection.RightToLeft;
                double pullAxisOffset = pullStartsAtFarEnd ? c_farEnd : 0.0;
                double otherAxisOffset = pullStartsAtFarEnd ? 0.0 : c_farEnd;
                double verticalOffset = verticalPull ? pullAxisOffset : otherAxisOffset;
                double horizontalOffset = verticalPull ? otherAxisOffset : pullAxisOffset;

                if (scenario == Scenario.StartScrolledAway)
                {
                    verticalOffset = 100.0;
                    horizontalOffset = 0.0;
                }

                scrollViewer.ChangeView(horizontalOffset, verticalOffset, null, true);
            };

            container.Loaded += (s, e) =>
            {
                container.Visualizer.RefreshStateChanged += (v, args) =>
                {
                    StateLog.Text += args.NewState + ">";

                    // Scrolling away from the start while a pull is under way ends the pull. The scroll is repeated
                    // once the first one was applied: the adapter checks the offset the ScrollViewer has at that time.
                    if (args.NewState == RefreshVisualizerState.Interacting && scenario == Scenario.ScrollAwayWhenPullStarts)
                    {
                        scrollViewer.ChangeView(null, 50.0, null, true);
                    }
                };
            };

            scrollViewer.ViewChanged += (s, e) =>
            {
                if (scenario == Scenario.ScrollAwayWhenPullStarts && scrollViewer.VerticalOffset == 50.0)
                {
                    // Records that the first scroll alone (still within the threshold at the time) did not end the pull.
                    StateLog.Text += "[offset 50: " + container.Visualizer.State + "]";
                    scrollViewer.ChangeView(null, 100.0, null, true);
                }
            };

            StateLog.Text = "";
            Host.Children.Clear();
            Host.Children.Add(container);
        }
    }
}
