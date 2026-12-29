// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Globalization;
using Microsoft.UI.Composition;
using Microsoft.UI.Private.Controls;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Hosting;
using MUXControlsTestApp.Utilities;

namespace MUXControlsTestApp
{
    // Hosts a RefreshContainer around a scrollable ScrollViewer, created for the pull direction of the clicked button.
    // The page reports the number of refreshes, the ScrollViewer's offsets and the visualizer's states so that touch
    // gestures can be verified through UIA. While the visualizer is Interacting or Pending, every rendered frame samples
    // the translation that the ScrollViewer adapter's animations give the visualizer and the content along the pull
    // axis, so that their range during a pull can be verified after the gesture.
    [TopLevelTestPage(Name = "ScrollViewerAdapterCoverage", Icon = "ScrollViewer.png")]
    public sealed partial class ScrollViewerAdapterCoveragePage : TestPage
    {
        // Offsets beyond the end are clamped to it.
        private const double c_farEnd = 100000.0;

        private int refreshCount;

        private RefreshContainer sampledContainer;
        private Visual sampledVisualizerVisual;
        private Visual sampledContentVisual;
        private string sampledPropertyName;
        private float minVisualizerTranslation;
        private float maxVisualizerTranslation;
        private float minContentTranslation;
        private float maxContentTranslation;
        private bool hasSamples;

        public ScrollViewerAdapterCoveragePage()
        {
            this.InitializeComponent();

            TopToBottomButton.Click += (s, e) => Configure(RefreshPullDirection.TopToBottom, Scenario.Pull);
            BottomToTopButton.Click += (s, e) => Configure(RefreshPullDirection.BottomToTop, Scenario.Pull);
            LeftToRightButton.Click += (s, e) => Configure(RefreshPullDirection.LeftToRight, Scenario.Pull);
            RightToLeftButton.Click += (s, e) => Configure(RefreshPullDirection.RightToLeft, Scenario.Pull);
            ScrollAwayButton.Click += (s, e) => Configure(RefreshPullDirection.TopToBottom, Scenario.ScrollAwayWhenPullStarts);
            ScrolledAwayButton.Click += (s, e) => Configure(RefreshPullDirection.TopToBottom, Scenario.StartScrolledAway);

            Loaded += (s, e) => Microsoft.UI.Xaml.Media.CompositionTarget.Rendering += OnRendering;
            Unloaded += (s, e) =>
            {
                Microsoft.UI.Xaml.Media.CompositionTarget.Rendering -= OnRendering;
                StopSampling();
            };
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
                StartSampling(container, scrollViewer, direction);

                bool scrolledAway = false;
                container.Visualizer.RefreshStateChanged += (v, args) =>
                {
                    StateLog.Text += args.NewState + ">";

                    // Scrolling away from the start while a pull is under way ends the pull. The scroll starts on the
                    // first state that shows a pull (a pull may jump straight from Idle to Pending) and is repeated once
                    // the first one was applied: the adapter checks the offset the ScrollViewer has at that time.
                    if (!scrolledAway && scenario == Scenario.ScrollAwayWhenPullStarts &&
                        (args.NewState == RefreshVisualizerState.Interacting || args.NewState == RefreshVisualizerState.Pending))
                    {
                        scrolledAway = true;
                        scrollViewer.ChangeView(null, 50.0, null, true);
                    }
                };
            };

            bool readInteractingAtFirstScroll = false;
            bool readInteractingAtSecondScroll = false;
            scrollViewer.ViewChanged += (s, e) =>
            {
                if (scenario == Scenario.ScrollAwayWhenPullStarts && scrollViewer.VerticalOffset == 50.0)
                {
                    // Records that the first scroll alone (still within the threshold at the time) did not end the pull.
                    StateLog.Text += "[offset 50: " + container.Visualizer.State + "]";
                    if (!readInteractingAtFirstScroll)
                    {
                        readInteractingAtFirstScroll = true;
                        AppendInteractingForRefreshReading(container, "50");
                    }
                    scrollViewer.ChangeView(null, 100.0, null, true);
                }
                else if (scenario == Scenario.ScrollAwayWhenPullStarts && scrollViewer.VerticalOffset == 100.0 && !readInteractingAtSecondScroll)
                {
                    readInteractingAtSecondScroll = true;
                    AppendInteractingForRefreshReading(container, "100");
                }
            };

            StateLog.Text = "";
            InteractingAtScrollAway.Text = "";
            Host.Children.Clear();
            Host.Children.Add(container);
        }

        // Both scroll-away steps run right after the pull started, long before the touch gesture ends, so these readings are
        // taken while the contact is still held.
        private void AppendInteractingForRefreshReading(RefreshContainer container, string offset)
        {
            IRefreshInfoProvider provider = ((IRefreshVisualizerPrivate)container.Visualizer).InfoProvider;
            string interacting = provider == null ? "None" : provider.IsInteractingForRefresh.ToString(CultureInfo.InvariantCulture);
            InteractingAtScrollAway.Text += offset + ":" + interacting + ";";
        }

        private void StartSampling(RefreshContainer container, ScrollViewer scrollViewer, RefreshPullDirection direction)
        {
            StopSampling();

            bool verticalPull = direction == RefreshPullDirection.TopToBottom || direction == RefreshPullDirection.BottomToTop;
            sampledContainer = container;
            sampledPropertyName = verticalPull ? "Translation.Y" : "Translation.X";

            // The adapter's animations target the visual of the container's visualizer and of the ScrollViewer's content.
            sampledVisualizerVisual = ElementCompositionPreview.GetElementVisual(container.Visualizer);
            sampledContentVisual = ElementCompositionPreview.GetElementVisual((UIElement)scrollViewer.Content);
            CompositionPropertySpy.StartSpyingScalarProperty(sampledVisualizerVisual, sampledPropertyName, float.NaN);
            CompositionPropertySpy.StartSpyingScalarProperty(sampledContentVisual, sampledPropertyName, float.NaN);

            hasSamples = false;
            VisualizerSize.Text = "";
            VisualizerTranslation.Text = "";
            ContentTranslation.Text = "";
            InteractingForRefresh.Text = "";
        }

        private void StopSampling()
        {
            if (sampledContainer != null)
            {
                CompositionPropertySpy.StopSpyingProperty(sampledVisualizerVisual, sampledPropertyName);
                CompositionPropertySpy.StopSpyingProperty(sampledContentVisual, sampledPropertyName);
                sampledContainer = null;
            }
        }

        private void OnRendering(object sender, object e)
        {
            // An exception escaping a Rendering handler would end the test app: report it on the page instead.
            try
            {
                RefreshVisualizer visualizer = sampledContainer?.Visualizer;
                if (visualizer == null)
                {
                    return;
                }

                IRefreshInfoProvider provider = ((IRefreshVisualizerPrivate)visualizer).InfoProvider;
                string interacting = provider == null ? "None" : provider.IsInteractingForRefresh.ToString(CultureInfo.InvariantCulture);
                if (InteractingForRefresh.Text != interacting)
                {
                    InteractingForRefresh.Text = interacting;
                }

                if (visualizer.State != RefreshVisualizerState.Interacting && visualizer.State != RefreshVisualizerState.Pending)
                {
                    return;
                }

                if (CompositionPropertySpy.TryGetScalar(sampledVisualizerVisual, sampledPropertyName, out float visualizerTranslation) != CompositionGetValueStatus.Succeeded ||
                    CompositionPropertySpy.TryGetScalar(sampledContentVisual, sampledPropertyName, out float contentTranslation) != CompositionGetValueStatus.Succeeded ||
                    float.IsNaN(visualizerTranslation) || float.IsNaN(contentTranslation))
                {
                    return;
                }

                if (!hasSamples)
                {
                    hasSamples = true;
                    minVisualizerTranslation = maxVisualizerTranslation = visualizerTranslation;
                    minContentTranslation = maxContentTranslation = contentTranslation;
                    bool verticalPull = sampledPropertyName == "Translation.Y";
                    VisualizerSize.Text = (verticalPull ? visualizer.ActualHeight : visualizer.ActualWidth).ToString("0.##", CultureInfo.InvariantCulture);
                }

                minVisualizerTranslation = Math.Min(minVisualizerTranslation, visualizerTranslation);
                maxVisualizerTranslation = Math.Max(maxVisualizerTranslation, visualizerTranslation);
                minContentTranslation = Math.Min(minContentTranslation, contentTranslation);
                maxContentTranslation = Math.Max(maxContentTranslation, contentTranslation);
                VisualizerTranslation.Text = FormatRange(minVisualizerTranslation, maxVisualizerTranslation);
                ContentTranslation.Text = FormatRange(minContentTranslation, maxContentTranslation);
            }
            catch (Exception ex)
            {
                InteractingForRefresh.Text = "Error: " + ex.Message;
            }
        }

        private static string FormatRange(float min, float max)
        {
            return min.ToString("0.##", CultureInfo.InvariantCulture) + ";" + max.ToString("0.##", CultureInfo.InvariantCulture);
        }
    }
}
