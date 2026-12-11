// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Globalization;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Input;
using MUXControlsTestApp.Utilities;
using Windows.Foundation;

namespace MUXControlsTestApp
{
    // Page used by AnnotatedScrollBarCoverageInteractionTests. It hosts an AnnotatedScrollBar attached to a ScrollView's
    // ScrollPresenter as its VerticalScrollController and reports the control's events and state in read-only TextBoxes:
    // Scrolling (kind/offset), DetailLabelRequested, the detail label ToolTip (open state, content, template kind,
    // PlacementRect), IScrollController.IsScrollingWithMouseChanged/CanScrollChanged, IsEnabled and PART_VerticalGrid
    // pointer captures. Check boxes select the detail label template kind, disable the control from the first Drag
    // Scrolling event and detach the controller from the ScrollPresenter.
    public sealed partial class AnnotatedScrollBarCoveragePage : TestPage
    {
        private ScrollPresenter _scrollPresenter = null;
        private IScrollController _scrollController = null;
        private ToolTip _detailLabelToolTip = null;
        private UIElement _verticalGrid = null;
        private readonly CoverageDetailLabelTemplateSelector _detailLabelTemplateSelector = new CoverageDetailLabelTemplateSelector();
        private int _scrollingCount = 0;
        private int _detailLabelRequestedCount = 0;
        private bool _disabledDuringDrag = false;
        private bool _isScrollToRequestedJournaled = false;
        private string _isScrollingWithMouseChanges = string.Empty;
        private string _scrollingKinds = string.Empty;
        private readonly System.Collections.Generic.List<string> _eventLog = new System.Collections.Generic.List<string>();
        private readonly System.Collections.Generic.List<Tuple<RoutedEvent, PointerEventHandler>> _gridPointerHandlers = new System.Collections.Generic.List<Tuple<RoutedEvent, PointerEventHandler>>();
        private const int c_maxEventLogEntries = 80;

        public AnnotatedScrollBarCoveragePage()
        {
            this.InitializeComponent();

            _detailLabelTemplateSelector.Template = Resources["CoverageDetailLabelSelectorTemplate"] as DataTemplate;
            _detailLabelTemplateSelector.SelectTemplateCalled += () =>
            {
                txtSelectorCallCount.Text = _detailLabelTemplateSelector.CallCount.ToString(CultureInfo.InvariantCulture);
            };

            Loaded += AnnotatedScrollBarCoveragePage_Loaded;
            Unloaded += AnnotatedScrollBarCoveragePage_Unloaded;

            chkUseDetailLabelTemplateSelector.Checked += (sender, args) => { pageAnnotatedScrollBar.DetailLabelTemplate = _detailLabelTemplateSelector; };
            chkUseDetailLabelTemplateSelector.Unchecked += (sender, args) => { pageAnnotatedScrollBar.DetailLabelTemplate = Resources["CoverageDetailLabelTemplate"] as DataTemplate; };
            // While attached, the page also listens to the controller's ScrollToRequested (next to the ScrollPresenter) to
            // journal the requested offsets; detaching removes both listeners so the controller has none.
            chkDetachController.Checked += (sender, args) =>
            {
                if (_scrollPresenter != null) { _scrollPresenter.VerticalScrollController = null; }
                SetScrollToRequestedJournaling(false);
            };
            chkDetachController.Unchecked += (sender, args) =>
            {
                if (_scrollPresenter != null) { _scrollPresenter.VerticalScrollController = _scrollController; }
                SetScrollToRequestedJournaling(true);
            };
            btnEnable.Click += (sender, args) =>
            {
                _disabledDuringDrag = false;
                pageAnnotatedScrollBar.IsEnabled = true;
            };
            btnResetCounters.Click += (sender, args) =>
            {
                _scrollingCount = 0;
                _detailLabelRequestedCount = 0;
                _isScrollingWithMouseChanges = string.Empty;
                _scrollingKinds = string.Empty;
                _eventLog.Clear();
                _detailLabelTemplateSelector.CallCount = 0;
                txtScrollingCount.Text = "0";
                txtLastScrollingKind.Text = "None";
                txtLastScrollingOffset.Text = "0";
                txtDetailLabelRequestedCount.Text = "0";
                txtIsScrollingWithMouseChanges.Text = string.Empty;
                txtSelectorCallCount.Text = "0";
                txtScrollingKinds.Text = string.Empty;
                txtEventLog.Text = string.Empty;
            };
        }

        private void AnnotatedScrollBarCoveragePage_Loaded(object sender, RoutedEventArgs e)
        {
            _scrollController = pageAnnotatedScrollBar.ScrollController;
            _scrollPresenter = pageScrollView.GetValue(ScrollView.ScrollPresenterProperty) as ScrollPresenter;
            if (_scrollPresenter != null)
            {
                _scrollPresenter.VerticalScrollController = _scrollController;
            }

            pageAnnotatedScrollBar.DetailLabelTemplate = Resources["CoverageDetailLabelTemplate"] as DataTemplate;
            pageAnnotatedScrollBar.Scrolling += PageAnnotatedScrollBar_Scrolling;
            pageAnnotatedScrollBar.DetailLabelRequested += PageAnnotatedScrollBar_DetailLabelRequested;
            pageAnnotatedScrollBar.IsEnabledChanged += PageAnnotatedScrollBar_IsEnabledChanged;
            _scrollController.IsScrollingWithMouseChanged += ScrollController_IsScrollingWithMouseChanged;
            _scrollController.CanScrollChanged += ScrollController_CanScrollChanged;
            SetScrollToRequestedJournaling(true);
            pageScrollView.ViewChanged += PageScrollView_ViewChanged;

            _verticalGrid = pageAnnotatedScrollBar.FindVisualChildByName("PART_VerticalGrid");
            if (_verticalGrid != null)
            {
                // Journal of the pointer events PART_VerticalGrid receives (handledEventsToo), interleaved with the
                // control's DetailLabelRequested/Scrolling events and the ToolTip Opened/Closed events.
                AddGridPointerHandler(UIElement.PointerEnteredEvent, "Enter");
                AddGridPointerHandler(UIElement.PointerMovedEvent, "Move");
                AddGridPointerHandler(UIElement.PointerExitedEvent, "Exit");
                AddGridPointerHandler(UIElement.PointerPressedEvent, "Press");
                AddGridPointerHandler(UIElement.PointerReleasedEvent, "Release");
                AddGridPointerHandler(UIElement.PointerCaptureLostEvent, "CaptureLost");
            }
            var toolTipRail = pageAnnotatedScrollBar.FindVisualChildByName("PART_ToolTipRail");
            _detailLabelToolTip = toolTipRail == null ? null : ToolTipService.GetToolTip(toolTipRail) as ToolTip;
            if (_detailLabelToolTip != null)
            {
                _detailLabelToolTip.Opened += DetailLabelToolTip_Opened;
                _detailLabelToolTip.Closed += DetailLabelToolTip_Closed;
            }

            txtCanScroll.Text = _scrollController.CanScroll.ToString();
        }

        private void AnnotatedScrollBarCoveragePage_Unloaded(object sender, RoutedEventArgs e)
        {
            pageAnnotatedScrollBar.Scrolling -= PageAnnotatedScrollBar_Scrolling;
            pageAnnotatedScrollBar.DetailLabelRequested -= PageAnnotatedScrollBar_DetailLabelRequested;
            pageAnnotatedScrollBar.IsEnabledChanged -= PageAnnotatedScrollBar_IsEnabledChanged;
            pageScrollView.ViewChanged -= PageScrollView_ViewChanged;
            if (_scrollController != null)
            {
                _scrollController.IsScrollingWithMouseChanged -= ScrollController_IsScrollingWithMouseChanged;
                _scrollController.CanScrollChanged -= ScrollController_CanScrollChanged;
                SetScrollToRequestedJournaling(false);
            }
            if (_detailLabelToolTip != null)
            {
                _detailLabelToolTip.Opened -= DetailLabelToolTip_Opened;
                _detailLabelToolTip.Closed -= DetailLabelToolTip_Closed;
            }
            if (_scrollPresenter != null)
            {
                _scrollPresenter.VerticalScrollController = null;
            }
            if (_verticalGrid != null)
            {
                foreach (var handler in _gridPointerHandlers)
                {
                    _verticalGrid.RemoveHandler(handler.Item1, handler.Item2);
                }
            }
            _gridPointerHandlers.Clear();
        }

        private void AddGridPointerHandler(RoutedEvent routedEvent, string kind)
        {
            PointerEventHandler handler = (sender, args) =>
            {
                double y = args.GetCurrentPoint(_verticalGrid).Position.Y;
                AppendEvent(kind + "@" + Math.Round(y, 2).ToString(CultureInfo.InvariantCulture));
            };
            _verticalGrid.AddHandler(routedEvent, handler, true);
            _gridPointerHandlers.Add(Tuple.Create(routedEvent, handler));
        }

        private void SetScrollToRequestedJournaling(bool journal)
        {
            if (_scrollController == null || journal == _isScrollToRequestedJournaled)
            {
                return;
            }
            if (journal)
            {
                _scrollController.ScrollToRequested += ScrollController_ScrollToRequested;
            }
            else
            {
                _scrollController.ScrollToRequested -= ScrollController_ScrollToRequested;
            }
            _isScrollToRequestedJournaled = journal;
        }

        private void ScrollController_ScrollToRequested(IScrollController sender, ScrollControllerScrollToRequestedEventArgs args)
        {
            AppendEvent("ScrollTo@" + args.Offset.ToString(CultureInfo.InvariantCulture));
        }

        private void AppendEvent(string entry)
        {
            _eventLog.Add(entry);
            if (_eventLog.Count > c_maxEventLogEntries)
            {
                _eventLog.RemoveAt(0);
            }
            txtEventLog.Text = string.Join(";", _eventLog);
        }

        private void PageAnnotatedScrollBar_Scrolling(AnnotatedScrollBar sender, AnnotatedScrollBarScrollingEventArgs args)
        {
            _scrollingCount++;
            txtScrollingCount.Text = _scrollingCount.ToString(CultureInfo.InvariantCulture);
            txtLastScrollingKind.Text = args.ScrollingEventKind.ToString();
            txtLastScrollingOffset.Text = args.ScrollOffset.ToString(CultureInfo.InvariantCulture);
            _scrollingKinds += (_scrollingKinds.Length == 0 ? string.Empty : ",") + args.ScrollingEventKind.ToString();
            txtScrollingKinds.Text = _scrollingKinds;
            AppendEvent("Scrolling:" + args.ScrollingEventKind.ToString() + "@" + args.ScrollOffset.ToString(CultureInfo.InvariantCulture));

            if (chkDisableOnDrag.IsChecked == true &&
                args.ScrollingEventKind == AnnotatedScrollBarScrollingEventKind.Drag &&
                !_disabledDuringDrag)
            {
                _disabledDuringDrag = true;
                txtCapturesBeforeDisable.Text = GetVerticalGridPointerCaptureCount().ToString(CultureInfo.InvariantCulture);
                sender.IsEnabled = false;
            }
        }

        private void PageAnnotatedScrollBar_DetailLabelRequested(AnnotatedScrollBar sender, AnnotatedScrollBarDetailLabelRequestedEventArgs args)
        {
            _detailLabelRequestedCount++;
            txtDetailLabelRequestedCount.Text = _detailLabelRequestedCount.ToString(CultureInfo.InvariantCulture);
            AppendEvent("Requested");

            if (chkDetailLabelContent.IsChecked == true)
            {
                args.Content = "Detail " + Math.Round(args.ScrollOffset).ToString(CultureInfo.InvariantCulture);
            }
        }

        private void PageAnnotatedScrollBar_IsEnabledChanged(object sender, DependencyPropertyChangedEventArgs args)
        {
            txtIsEnabled.Text = pageAnnotatedScrollBar.IsEnabled.ToString();
            if (!pageAnnotatedScrollBar.IsEnabled)
            {
                txtCapturesAfterDisable.Text = GetVerticalGridPointerCaptureCount().ToString(CultureInfo.InvariantCulture);
            }
        }

        private void ScrollController_IsScrollingWithMouseChanged(IScrollController sender, object args)
        {
            _isScrollingWithMouseChanges += (_isScrollingWithMouseChanges.Length == 0 ? string.Empty : ",") + sender.IsScrollingWithMouse.ToString();
            txtIsScrollingWithMouseChanges.Text = _isScrollingWithMouseChanges;
        }

        private void ScrollController_CanScrollChanged(IScrollController sender, object args)
        {
            txtCanScroll.Text = sender.CanScroll.ToString();
        }

        private void PageScrollView_ViewChanged(ScrollView sender, object args)
        {
            txtScrollViewOffset.Text = sender.VerticalOffset.ToString(CultureInfo.InvariantCulture);
        }

        private void DetailLabelToolTip_Opened(object sender, RoutedEventArgs e)
        {
            txtToolTipIsOpen.Text = "True";
            AppendEvent("Opened");

            var tooltipContentPresenter = _detailLabelToolTip.Content as ContentPresenter;
            txtToolTipContent.Text = tooltipContentPresenter?.Content as string ?? string.Empty;
            if (tooltipContentPresenter == null)
            {
                txtToolTipTemplateKind.Text = "NoPresenter";
            }
            else if (tooltipContentPresenter.ContentTemplateSelector != null)
            {
                txtToolTipTemplateKind.Text = ReferenceEquals(tooltipContentPresenter.ContentTemplateSelector, _detailLabelTemplateSelector) && tooltipContentPresenter.ContentTemplate == null
                    ? "Selector" : "UnexpectedSelector";
            }
            else if (ReferenceEquals(tooltipContentPresenter.ContentTemplate, Resources["CoverageDetailLabelTemplate"]))
            {
                txtToolTipTemplateKind.Text = "Template";
            }
            else
            {
                txtToolTipTemplateKind.Text = tooltipContentPresenter.ContentTemplate == null ? "None" : "OtherTemplate";
            }

            Rect? placementRect = _detailLabelToolTip.PlacementRect;
            txtToolTipPlacementRect.Text = placementRect.HasValue
                ? string.Format(CultureInfo.InvariantCulture, "{0},{1},{2},{3}", placementRect.Value.X, placementRect.Value.Y, placementRect.Value.Width, placementRect.Value.Height)
                : "null";
        }

        private void DetailLabelToolTip_Closed(object sender, RoutedEventArgs e)
        {
            txtToolTipIsOpen.Text = "False";
            AppendEvent("Closed");
        }

        private int GetVerticalGridPointerCaptureCount()
        {
            return _verticalGrid?.PointerCaptures?.Count ?? 0;
        }

        // Selects a DataTemplate for detail label content and counts the calls.
        private sealed partial class CoverageDetailLabelTemplateSelector : DataTemplateSelector
        {
            public DataTemplate Template { get; set; }
            public int CallCount { get; set; }
            public event Action SelectTemplateCalled;

            protected override DataTemplate SelectTemplateCore(object item)
            {
                return OnSelectTemplate();
            }

            protected override DataTemplate SelectTemplateCore(object item, DependencyObject container)
            {
                return OnSelectTemplate();
            }

            private DataTemplate OnSelectTemplate()
            {
                CallCount++;
                SelectTemplateCalled?.Invoke();
                return Template;
            }
        }
    }
}
