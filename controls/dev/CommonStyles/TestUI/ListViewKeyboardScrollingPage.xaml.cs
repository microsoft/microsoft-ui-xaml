// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections.ObjectModel;
using System.Globalization;
using System.Linq;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Data;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Media;
using MUXControlsTestApp.Utilities;
using Windows.Foundation;
using Windows.System;

namespace MUXControlsTestApp
{
    [TopLevelTestPage(Name = "ListView Keyboard Scrolling")]
    public sealed partial class ListViewKeyboardScrollingPage : TestPage
    {
        private ListView _keyboardScrollingList;
        private ScrollViewer _scrollViewer;
        private readonly KeyEventHandler _keyDownHandler;
        private double _lastOffset;
        private int _offsetChanges;
        private bool _cancelFocusChanges;
        private bool _redirectFocusChanges;
        private bool _disableFocusScrollingDuringFocus;
        private int _bringRequests;
        private int _ancestorRequests;
        private int _viewChangingEvents;
        private int _viewChangedEvents;
        private int _selectionChanges;
        private int _focusChanges;
        private int _preparedContainers;
        private int _navigationKeyCount;
        private double? _resetDiagnosticsAtOffset;
        private bool _scrollAwayOnSelectionChanged;
        private bool _cancelFocusEntryInScroller;
        private bool _collapseNestedButtonOnFocus;
        private int _selectionScrollAction;
        private int _scrollLayoutAction;

        private bool HasNestedFocusTarget =>
            NestedFocusTarget.IsChecked == true || NestedScrollViewerFocusTarget.IsChecked == true;

        private double CurrentOffset => _scrollViewer == null ? 0 :
            (VerticalScrolling.IsChecked == true ? _scrollViewer.VerticalOffset : _scrollViewer.HorizontalOffset);

        public ListViewKeyboardScrollingPage()
        {
            InitializeComponent();
            _keyDownHandler = new KeyEventHandler(OnKeyboardScrollKeyDown);
            _keyboardScrollingList = CreateKeyboardScrollingList();
            KeyboardScrollingListHost.Child = _keyboardScrollingList;
            Loaded += OnLoaded;
            Unloaded += OnUnloaded;
            GotFocus += OnPageGotFocus;
            KeyboardScrollingRoot.BringIntoViewRequested += OnRootBringIntoViewRequested;
            UpdateKeyboardScrollSnapshot();
        }

        private ListView CreateKeyboardScrollingList()
        {
            var list = (ListView)((DataTemplate)Resources["KeyboardScrollingListTemplate"]).LoadContent();
            list.PreviewKeyDown += KeyboardScrollingList_PreviewKeyDown;
            list.AddHandler(UIElement.KeyDownEvent, _keyDownHandler, true);
            list.ItemsSource = Enumerable.Range(1, 39).Select(value => value.ToString()).ToList();
            list.ChoosingGroupHeaderContainer += OnChoosingGroupHeaderContainer;
            list.ContainerContentChanging += OnContainerContentChanging;
            list.SelectionChanged += OnSelectionChanged;
            list.GettingFocus += OnListGettingFocus;
            list.BringIntoViewRequested += OnListBringIntoViewRequested;
            list.LayoutUpdated += OnListLayoutUpdated;
            return list;
        }

        private void DetachKeyboardScrollingList()
        {
            if (_scrollViewer != null)
            {
                _scrollViewer.ViewChanged -= OnViewChanged;
                _scrollViewer.GettingFocus -= OnScrollViewerGettingFocus;
                _scrollViewer.ViewChanging -= OnViewChanging;
                _scrollViewer = null;
            }

            if (_keyboardScrollingList != null)
            {
                _keyboardScrollingList.PreviewKeyDown -= KeyboardScrollingList_PreviewKeyDown;
                _keyboardScrollingList.RemoveHandler(UIElement.KeyDownEvent, _keyDownHandler);
                _keyboardScrollingList.ChoosingGroupHeaderContainer -= OnChoosingGroupHeaderContainer;
                _keyboardScrollingList.ContainerContentChanging -= OnContainerContentChanging;
                _keyboardScrollingList.SelectionChanged -= OnSelectionChanged;
                _keyboardScrollingList.GettingFocus -= OnListGettingFocus;
                _keyboardScrollingList.BringIntoViewRequested -= OnListBringIntoViewRequested;
                _keyboardScrollingList.LayoutUpdated -= OnListLayoutUpdated;
                _keyboardScrollingList = null;
            }
        }

        private void AttachScrollViewer(ListView list)
        {
            _scrollViewer = list.FindVisualChildByType<ScrollViewer>();
            _scrollViewer.ViewChanged += OnViewChanged;
            // Runs before ListViewBase's own GettingFocus handling, which is registered on the list itself.
            _scrollViewer.GettingFocus += OnScrollViewerGettingFocus;
            _scrollViewer.ViewChanging += OnViewChanging;
        }

        private void OnLoaded(object sender, RoutedEventArgs args)
        {
            if (_scrollViewer == null && _keyboardScrollingList != null)
            {
                AttachScrollViewer(_keyboardScrollingList);
            }
        }

        private void OnUnloaded(object sender, RoutedEventArgs args)
        {
            DetachKeyboardScrollingList();
        }

        private void OnChoosingGroupHeaderContainer(ListViewBase sender, ChoosingGroupHeaderContainerEventArgs args)
        {
            if (!ReferenceEquals(sender, _keyboardScrollingList))
            {
                return;
            }

            if (VaryHeaderHeights.IsChecked == true)
            {
                var header = args.GroupHeaderContainer ?? new ListViewHeaderItem();
                header.Height = 50 + 30 * args.GroupIndex;
                args.GroupHeaderContainer = header;
            }
            else
            {
                args.GroupHeaderContainer?.ClearValue(FrameworkElement.HeightProperty);
            }
        }

        private void OnContainerContentChanging(ListViewBase sender, ContainerContentChangingEventArgs args)
        {
            if (!ReferenceEquals(sender, _keyboardScrollingList))
            {
                return;
            }

            if (!args.InRecycleQueue && args.Phase == 0)
            {
                _preparedContainers++;
                KeyboardScrollPreparedContainers.Text = _preparedContainers.ToString(CultureInfo.InvariantCulture);
                KeyboardScrollPreparedIndices.Text +=
                    $"{(KeyboardScrollPreparedIndices.Text.Length == 0 ? "" : ",")}{args.ItemIndex}";
            }
        }

        private void OnSelectionChanged(object sender, SelectionChangedEventArgs args)
        {
            if (!ReferenceEquals(sender, _keyboardScrollingList))
            {
                return;
            }

            _selectionChanges++;
            KeyboardScrollSelectionChanges.Text = _selectionChanges.ToString(CultureInfo.InvariantCulture);
            KeyboardScrollSelectedIndex.Text = _keyboardScrollingList.SelectedIndex.ToString(CultureInfo.InvariantCulture);
            KeyboardScrollSelectedCount.Text = _keyboardScrollingList.SelectedItems.Count.ToString(CultureInfo.InvariantCulture);
            UpdateKeyboardScrollSnapshot();
            if (_scrollAwayOnSelectionChanged)
            {
                // Recycles the containers near the start of the list while keyboard navigation is still in progress.
                _keyboardScrollingList.ScrollIntoView(_keyboardScrollingList.Items[_keyboardScrollingList.Items.Count - 1]);
                _keyboardScrollingList.UpdateLayout();
            }
            int action = _selectionScrollAction;
            _selectionScrollAction = 0;
            if (action == 1)
            {
                _keyboardScrollingList.ScrollIntoView(_keyboardScrollingList.Items.Last());
            }
            else if (action == 2)
            {
                ((ItemsWrapGrid)_keyboardScrollingList.ItemsPanelRoot).ItemHeight = 200;
            }
            else if (action == 3)
            {
                int targetIndex = _keyboardScrollingList.Items.IndexOf(_keyboardScrollingList.SelectedItems.Last());
                _scrollViewer.ChangeView(null, targetIndex * 150 + 15, null, true);
                _keyboardScrollingList.UpdateLayout();
            }
        }

        private void OnListGettingFocus(UIElement sender, GettingFocusEventArgs args)
        {
            if (!ReferenceEquals(sender, _keyboardScrollingList))
            {
                return;
            }

            if (CommitLayoutDuringFocus.IsChecked == true)
            {
                _keyboardScrollingList.UpdateLayout();
            }
            if (_cancelFocusChanges)
            {
                args.Cancel = true;
            }
            else if (_redirectFocusChanges)
            {
                args.TrySetNewFocusedElement(RedirectFocusTarget);
            }

            if (_disableFocusScrollingDuringFocus)
            {
                _scrollViewer.BringIntoViewOnFocusChange = false;
            }
        }

        private void RefreshFocusedElementState()
        {
            if (_keyboardScrollingList == null)
            {
                return;
            }

            var focusedElement = FocusManager.GetFocusedElement(XamlRoot);
            var item = focusedElement as ListViewItem;
            if (focusedElement is Button button && HasNestedFocusTarget)
            {
                item = _keyboardScrollingList.ContainerFromItem(button.DataContext) as ListViewItem;
            }
            if (item != null)
            {
                KeyboardScrollFocusedIndex.Text = _keyboardScrollingList.IndexFromContainer(item).ToString(CultureInfo.InvariantCulture);
                KeyboardScrollFocusedKind.Text = focusedElement is Button ? "Button" : "Item";
                UpdateFocusedBounds();
            }
            else if (focusedElement is ListViewHeaderItem)
            {
                KeyboardScrollFocusedIndex.Text = "-1";
                KeyboardScrollFocusedKind.Text = "Header";
                UpdateFocusedBounds();
            }
            else
            {
                KeyboardScrollFocusedIndex.Text = "-1";
                KeyboardScrollFocusedKind.Text = "Other";
            }
        }

        private void OnPageGotFocus(object sender, RoutedEventArgs args)
        {
            if (_keyboardScrollingList == null)
            {
                return;
            }

            var focusedElement = FocusManager.GetFocusedElement(XamlRoot);
            KeyboardScrollFocusSequence.Text +=
                $"{(KeyboardScrollFocusSequence.Text.Length == 0 ? "" : ",")}{focusedElement?.GetType().Name}" +
                (focusedElement is ListViewItem focusedItem ? $":{_keyboardScrollingList.IndexFromContainer(focusedItem)}" : "");
            var item = focusedElement as ListViewItem;
            if (focusedElement is Button button && HasNestedFocusTarget)
            {
                item = _keyboardScrollingList.ContainerFromItem(button.DataContext) as ListViewItem;
            }
            if (item != null)
            {
                _focusChanges++;
                KeyboardScrollFocusChanges.Text = _focusChanges.ToString(CultureInfo.InvariantCulture);
                KeyboardScrollOffsetAtFocus.Text = CurrentOffset.ToString(CultureInfo.InvariantCulture);
                Rect bounds = item.TransformToVisual(_keyboardScrollingList).TransformBounds(
                    new Rect(0, 0, item.ActualWidth, item.ActualHeight));
                KeyboardScrollTopAtFocus.Text = bounds.Y.ToString(CultureInfo.InvariantCulture);
            }
            else if (focusedElement is ListViewHeaderItem)
            {
                _focusChanges++;
                KeyboardScrollFocusChanges.Text = _focusChanges.ToString(CultureInfo.InvariantCulture);
            }
            RefreshFocusedElementState();
            UpdateKeyboardScrollSnapshot();
        }

        private void OnListBringIntoViewRequested(UIElement sender, BringIntoViewRequestedEventArgs args)
        {
            if (ReferenceEquals(sender, _keyboardScrollingList) && args.TargetElement == _scrollViewer)
            {
                _bringRequests++;
                KeyboardScrollBringRequests.Text = _bringRequests.ToString(CultureInfo.InvariantCulture);
            }
        }

        private void OnRootBringIntoViewRequested(UIElement sender, BringIntoViewRequestedEventArgs args)
        {
            if (args.TargetElement == KeyboardScrollingOuterScroller)
            {
                _ancestorRequests++;
                KeyboardScrollAncestorRequests.Text = _ancestorRequests.ToString(CultureInfo.InvariantCulture);
            }
        }

        private void OnScrollViewerGettingFocus(UIElement sender, GettingFocusEventArgs args)
        {
            if (ReferenceEquals(sender, _scrollViewer))
            {
                if (_cancelFocusEntryInScroller)
                {
                    args.Cancel = true;
                }
                if (_collapseNestedButtonOnFocus)
                {
                    _collapseNestedButtonOnFocus = false;
                    _scrollLayoutAction = 3;
                }
            }
        }

        private void OnViewChanging(object sender, ScrollViewerViewChangingEventArgs args)
        {
            if (ReferenceEquals(sender, _scrollViewer))
            {
                _viewChangingEvents++;
                KeyboardScrollViewChangingEvents.Text = _viewChangingEvents.ToString(CultureInfo.InvariantCulture);
            }
        }

        private void OnListLayoutUpdated(object sender, object args)
        {
            int action = _scrollLayoutAction;
            _scrollLayoutAction = 0;
            if (action != 0 && _keyboardScrollingList != null)
            {
                if (action == 1)
                {
                    ((ObservableCollection<string>)_keyboardScrollingList.ItemsSource).RemoveAt(3);
                }
                else if (action == 2)
                {
                    ((ObservableCollection<string>)_keyboardScrollingList.ItemsSource).Insert(0, "Inserted");
                }
                else if (action == 3)
                {
                    var button = (_keyboardScrollingList.ContainerFromIndex(10) as ListViewItem)?.FindVisualChildByType<Button>();
                    if (button != null)
                    {
                        button.Visibility = Visibility.Collapsed;
                    }
                }
            }
        }

        private void OnViewChanged(object sender, ScrollViewerViewChangedEventArgs args)
        {
            if (!ReferenceEquals(sender, _scrollViewer))
            {
                return;
            }

            _viewChangedEvents++;
            KeyboardScrollViewChangedEvents.Text = _viewChangedEvents.ToString(CultureInfo.InvariantCulture);
            double offset = CurrentOffset;
            if (Math.Abs(offset - _lastOffset) > 0.01)
            {
                _offsetChanges++;
                _lastOffset = offset;
                KeyboardScrollOffset.Text = offset.ToString(CultureInfo.InvariantCulture);
                KeyboardScrollChanges.Text = _offsetChanges.ToString(CultureInfo.InvariantCulture);
                KeyboardScrollOffsetHistory.Text +=
                    $"{(KeyboardScrollOffsetHistory.Text.Length == 0 ? "" : ",")}{offset.ToString(CultureInfo.InvariantCulture)}";
                UpdateFocusedBounds();
                UpdateKeyboardScrollSnapshot();
            }

            if (_resetDiagnosticsAtOffset.HasValue && !args.IsIntermediate &&
                Math.Abs(offset - _resetDiagnosticsAtOffset.Value) < 0.01)
            {
                _resetDiagnosticsAtOffset = null;
                ResetScrollDiagnostics();
            }
        }

        private void UpdateKeyboardScrollSnapshot()
        {
            KeyboardScrollSnapshot.Text = string.Join("|",
                KeyboardScrollSelectedIndex.Text,
                KeyboardScrollOffset.Text,
                KeyboardScrollChanges.Text,
                KeyboardScrollChangesAtKeyDown.Text,
                KeyboardScrollOffsetAtKeyDown.Text,
                KeyboardScrollFocusedKind.Text,
                KeyboardScrollFocusedIndex.Text,
                KeyboardScrollFocusedTop.Text,
                KeyboardScrollKeysProcessed.Text);
        }

        private void ResetScrollDiagnostics()
        {
            _offsetChanges = 0;
            _bringRequests = 0;
            _ancestorRequests = 0;
            _viewChangingEvents = 0;
            _viewChangedEvents = 0;
            _selectionChanges = 0;
            _focusChanges = 0;
            _preparedContainers = 0;
            KeyboardScrollChanges.Text = "0";
            KeyboardScrollBringRequests.Text = "0";
            KeyboardScrollAncestorRequests.Text = "0";
            KeyboardScrollViewChangingEvents.Text = "0";
            KeyboardScrollViewChangedEvents.Text = "0";
            KeyboardScrollSelectionChanges.Text = "0";
            KeyboardScrollFocusChanges.Text = "0";
            KeyboardScrollPreparedContainers.Text = "0";
            KeyboardScrollPreparedIndices.Text = "";
            KeyboardScrollFocusSequence.Text = "";
            KeyboardScrollOffsetAtFocus.Text = "";
            KeyboardScrollOffsetHistory.Text = "";
            if (_keyboardScrollingList != null)
            {
                KeyboardScrollFirstContainerRealizedNow.Text =
                    (_keyboardScrollingList.ContainerFromIndex(0) != null).ToString();
                KeyboardScrollLastContainerRealizedNow.Text =
                    (_keyboardScrollingList.ContainerFromIndex(_keyboardScrollingList.Items.Count - 1) != null).ToString();
            }
            UpdateKeyboardScrollSnapshot();
        }

        private void UpdateFocusedBounds()
        {
            if (_keyboardScrollingList != null &&
                FocusManager.GetFocusedElement(XamlRoot) is FrameworkElement element &&
                (element is ListViewItem || element is ListViewHeaderItem))
            {
                Rect bounds = element.TransformToVisual(_keyboardScrollingList).TransformBounds(
                    new Rect(0, 0, element.ActualWidth, element.ActualHeight));
                KeyboardScrollFocusedTop.Text = bounds.Y.ToString(CultureInfo.InvariantCulture);
                UpdateKeyboardScrollSnapshot();
            }
        }

        private void KeyboardScrollingList_PreviewKeyDown(object sender, KeyRoutedEventArgs args)
        {
            if (IsNavigationKey(args.Key))
            {
                _navigationKeyCount++;
                ResetScrollDiagnostics();
                _scrollLayoutAction = ScrollLayoutAction.SelectedIndex;
                if (ProbeLayout.IsChecked == true)
                {
                    LayoutProbe.ResetAndInvalidate();
                }
            }
        }

        private void OnKeyboardScrollKeyDown(object sender, KeyRoutedEventArgs args)
        {
            if (IsNavigationKey(args.Key))
            {
                KeyboardScrollLayoutAtKeyDown.Text = LayoutProbe.MeasureCalls.ToString(CultureInfo.InvariantCulture);
                KeyboardScrollOffsetAtKeyDown.Text = CurrentOffset.ToString(CultureInfo.InvariantCulture);
                KeyboardScrollChangesAtKeyDown.Text = _offsetChanges.ToString(CultureInfo.InvariantCulture);
                KeyboardScrollKeysProcessed.Text = _navigationKeyCount.ToString(CultureInfo.InvariantCulture);
                // FocusManager updates synchronously during key handling, while GotFocus is queued asynchronously.
                // Refresh focused index/kind/bounds here so KeyboardScrollSnapshot never pairs the new offset
                // with stale focus state from the previous key press.
                RefreshFocusedElementState();
                UpdateKeyboardScrollSnapshot();
            }
        }

        private static bool IsNavigationKey(VirtualKey key) =>
            key == VirtualKey.Left || key == VirtualKey.Right || key == VirtualKey.Up || key == VirtualKey.Down ||
            key == VirtualKey.PageUp || key == VirtualKey.PageDown || key == VirtualKey.Home || key == VirtualKey.End;

        private void CacheLength_SelectionChanged(object sender, SelectionChangedEventArgs args)
        {
            if (_keyboardScrollingList?.ItemsPanelRoot is ItemsWrapGrid panel)
            {
                panel.CacheLength = CacheLength.SelectedIndex == 0 ? 0 : 2;
            }
        }

        private void ResetKeyboardScrolling_Click(object sender, RoutedEventArgs args)
        {
            // Move focus outside the old ListView before swapping it so removal cannot shift focus into the new one.
            RedirectFocusTarget.Focus(FocusState.Programmatic);

            _cancelFocusChanges = false;
            _redirectFocusChanges = false;
            _disableFocusScrollingDuringFocus = false;
            _resetDiagnosticsAtOffset = null;
            _scrollAwayOnSelectionChanged = false;
            _cancelFocusEntryInScroller = false;
            _collapseNestedButtonOnFocus = false;
            _selectionScrollAction = 0;
            _scrollLayoutAction = 0;
            _lastOffset = 0;
            _navigationKeyCount = 0;

            DetachKeyboardScrollingList();

            bool vertical = VerticalScrolling.IsChecked == true;
            // Recreate the ListView on reset so looped test cases get fresh ListView/ScrollViewer/ItemsWrapGrid
            // isolation without navigating away from and back to the page on every iteration.
            var list = CreateKeyboardScrollingList();
            list.Width = vertical ? ZoomContent.IsChecked == true ? 300 : 200 :
                PartialViewport.IsChecked == true ? 550 : 600;
            list.Height = vertical ? PartialViewport.IsChecked == true ? 250 : 300 : 150;
            list.SelectionMode = ExtendedSelection.IsChecked == true ?
                ListViewSelectionMode.Extended : ListViewSelectionMode.Single;
            ScrollViewer.SetHorizontalScrollMode(list, vertical ? ScrollMode.Disabled : ScrollMode.Auto);
            ScrollViewer.SetVerticalScrollMode(list, vertical ? ScrollMode.Auto : ScrollMode.Disabled);
            ScrollViewer.SetHorizontalScrollBarVisibility(list, vertical ? ScrollBarVisibility.Disabled : ScrollBarVisibility.Hidden);
            ScrollViewer.SetVerticalScrollBarVisibility(list, vertical ? ScrollBarVisibility.Hidden : ScrollBarVisibility.Disabled);
            list.ItemTemplate = NestedScrollViewerFocusTarget.IsChecked == true ?
                (DataTemplate)Resources["KeyboardScrollNestedScrollViewerButton"] :
                NestedFocusTarget.IsChecked == true ?
                    (DataTemplate)Resources["KeyboardScrollNestedButton"] : null;
            if (LargeFocusMargin.IsChecked == true || ScaleItems.IsChecked == true || ItemMargin.SelectedIndex > 0)
            {
                var style = new Style(typeof(ListViewItem));
                if (LargeFocusMargin.IsChecked == true)
                {
                    style.Setters.Add(new Setter(Control.FocusVisualMarginProperty, new Thickness(-40)));
                }
                if (ScaleItems.IsChecked == true)
                {
                    style.Setters.Add(new Setter(UIElement.RenderTransformProperty,
                        new ScaleTransform { ScaleX = vertical ? 1 : 0.5, ScaleY = vertical ? 0.5 : 1 }));
                }
                if (ItemMargin.SelectedIndex > 0)
                {
                    // The panel's slot stays one cell. A negative trailing margin lets the item extend 20 pixels past it;
                    // a positive leading margin insets it by 10.
                    bool extends = ItemMargin.SelectedIndex == 1;
                    double cell = vertical ? 100 : 200;
                    double size = extends ? cell + 20 : cell - 10;
                    style.Setters.Add(new Setter(vertical ? FrameworkElement.HeightProperty : FrameworkElement.WidthProperty, size));
                    style.Setters.Add(new Setter(FrameworkElement.MarginProperty, extends ?
                        (vertical ? new Thickness(0, 0, 0, -20) : new Thickness(0, 0, -20, 0)) :
                        (vertical ? new Thickness(0, 10, 0, 0) : new Thickness(10, 0, 0, 0))));
                }
                list.ItemContainerStyle = style;
            }
            if (LocalTabNavigation.IsChecked == true)
            {
                list.TabNavigation = KeyboardNavigationMode.Local;
            }
            if (ListHeaderFooter.IsChecked == true)
            {
                list.Header = new Border { Width = 60, Height = 60 };
                list.Footer = new Border { Width = 60, Height = 60 };
            }

            _keyboardScrollingList = list;
            KeyboardScrollingListHost.Child = list;
            KeyboardScrollingOuterScroller.ChangeView(0, 0, null, true);
            list.UpdateLayout();

            var panel = (ItemsWrapGrid)list.ItemsPanelRoot;
            panel.Orientation = vertical ? Orientation.Horizontal : Orientation.Vertical;
            panel.AreStickyGroupHeadersEnabled = DisableStickyHeaders.IsChecked != true;
            panel.ItemHeight = 100;
            panel.CacheLength = CacheLength.SelectedIndex == 0 ? 0 : 2;

            AttachScrollViewer(list);
            _scrollViewer.BringIntoViewOnFocusChange = DisableFocusScrolling.IsChecked != true;

            var items = Enumerable.Range(1, 39).Select(value => value.ToString()).ToList();
            if (GroupedItems.IsChecked == true)
            {
                var source = new CollectionViewSource
                {
                    IsSourceGrouped = true,
                    Source = new[] { items.Take(13).ToList(), items.Skip(13).Take(13).ToList(), items.Skip(26).ToList() }
                };
                list.ItemsSource = source.View;
                var headerStyle = new Style(typeof(ListViewHeaderItem));
                headerStyle.Setters.Add(new Setter(FrameworkElement.HeightProperty, 50.0));
                headerStyle.Setters.Add(new Setter(FrameworkElement.WidthProperty, vertical ? 200.0 : 80.0));
                headerStyle.Setters.Add(new Setter(FrameworkElement.MarginProperty, new Thickness(0)));
                headerStyle.Setters.Add(new Setter(Control.PaddingProperty, new Thickness(0)));
                list.GroupStyle.Add(new GroupStyle
                {
                    HeaderTemplate = (DataTemplate)Resources["KeyboardScrollGroupHeader"],
                    HeaderContainerStyle = headerStyle
                });
            }
            else if (ScrollLayoutAction.SelectedIndex == 1 || ScrollLayoutAction.SelectedIndex == 2)
            {
                list.ItemsSource = new ObservableCollection<string>(items);
            }

            if (ZoomContent.IsChecked == true)
            {
                _scrollViewer.ZoomMode = ZoomMode.Enabled;
                _scrollViewer.ChangeView(null, null, 1.5f, true);
            }

            KeyboardScrollOffset.Text = "0";
            KeyboardScrollOffsetAtKeyDown.Text = "0";
            KeyboardScrollChangesAtKeyDown.Text = "0";
            KeyboardScrollLayoutAtKeyDown.Text = "0";
            KeyboardScrollSelectedIndex.Text = "-1";
            KeyboardScrollSelectedCount.Text = "0";
            KeyboardScrollFocusedIndex.Text = "-1";
            KeyboardScrollFocusedKind.Text = "Other";
            KeyboardScrollFocusedTop.Text = "0";
            KeyboardScrollTopAtFocus.Text = "";
            KeyboardScrollExpectedNestedOffset.Text = "";
            KeyboardScrollKeysProcessed.Text = "0";
            ResetScrollDiagnostics();

            int index = CancelFocusChanges.IsChecked == true || RedirectFocusChanges.IsChecked == true ||
                DisableFocusScrollingDuringFocus.IsChecked == true ||
                ScrollLayoutAction.SelectedIndex == 1 || ScrollLayoutAction.SelectedIndex == 2 ? 2 : 0;
            list.SelectedIndex = index;
            list.ScrollIntoView(list.Items[index]);
            list.UpdateLayout();
            ((ListViewItem)list.ContainerFromIndex(index)).Focus(FocusState.Keyboard);
            KeyboardScrollLastContainerRealized.Text =
                (list.ContainerFromIndex(38) != null).ToString();
            _cancelFocusChanges = CancelFocusChanges.IsChecked == true;
            _redirectFocusChanges = RedirectFocusChanges.IsChecked == true;
            _disableFocusScrollingDuringFocus = DisableFocusScrollingDuringFocus.IsChecked == true;
            _scrollAwayOnSelectionChanged = ScrollAwayOnSelectionChanged.IsChecked == true;
            _selectionScrollAction = SelectionScrollAction.SelectedIndex;
            _navigationKeyCount = 0;
            KeyboardScrollKeysProcessed.Text = "0";
            UpdateKeyboardScrollSnapshot();
        }

        private void PublicScrollIntoView_Click(object sender, RoutedEventArgs args)
        {
            _keyboardScrollingList.ScrollIntoView(_keyboardScrollingList.Items[10]);
        }

        // Mirrors an app that selects an item and positions the viewport itself, before focus enters the list.
        private void PrepareFocusEntry_Click(object sender, RoutedEventArgs args)
        {
            Control anchor = sender == PrepareFocusEntryAfter ? AfterListFocusTarget : RedirectFocusTarget;
            if (HasNestedFocusTarget)
            {
                _keyboardScrollingList.SingleSelectionFollowsFocus = true;
                _keyboardScrollingList.ScrollIntoView(_keyboardScrollingList.Items[10]);
                _keyboardScrollingList.UpdateLayout();
                var button = ((ListViewItem)_keyboardScrollingList.ContainerFromIndex(10)).FindVisualChildByType<Button>();
                // Use Programmatic focus so FocusManager does not queue an async BringIntoViewRequested with the
                // button's 80-pixel FocusVisualMargin that can later override the test's initial scroll offset.
                button.Focus(FocusState.Programmatic);
                Rect bounds = button.TransformToVisual(_keyboardScrollingList).TransformBounds(
                    new Rect(0, 0, button.ActualWidth, button.ActualHeight));
                KeyboardScrollExpectedNestedOffset.Text =
                    (FocusEntryPosition.SelectedIndex == 1 ?
                        bounds.Bottom + CurrentOffset + 80 - _keyboardScrollingList.Height :
                        bounds.Y + CurrentOffset - 80)
                    .ToString(CultureInfo.InvariantCulture);
            }
            anchor.Focus(FocusState.Keyboard);

            bool vertical = VerticalScrolling.IsChecked == true;
            double itemSize = vertical ? 100 : 200;
            double viewportSize = vertical ? _keyboardScrollingList.Height : _keyboardScrollingList.Width;
            int position = FocusEntryPosition.SelectedIndex;
            double offset =
                position == 0 ? 10 * itemSize :
                position == 1 ? 11 * itemSize - viewportSize :
                position == 2 ? 0 :
                position == 3 ? 15 * itemSize :
                position == 4 ? 10.5 * itemSize :
                9 * itemSize;

            _keyboardScrollingList.SelectedIndex = 10;
            if (Math.Abs(CurrentOffset - offset) < 0.01)
            {
                ResetScrollDiagnostics();
            }
            else
            {
                _resetDiagnosticsAtOffset = offset;
                // Animated, like an app reacting to a selection change.
                _scrollViewer.ChangeView(vertical ? null : offset, vertical ? offset : null, null,
                    HasNestedFocusTarget);
            }
            _cancelFocusEntryInScroller = CancelFocusEntryInScroller.IsChecked == true;
            _collapseNestedButtonOnFocus = ScrollLayoutAction.SelectedIndex == 3;
        }

        private void PrepareStickyHeader_Click(object sender, RoutedEventArgs args)
        {
            ((ListViewItem)_keyboardScrollingList.ContainerFromIndex(0)).Focus(FocusState.Keyboard);
            _scrollViewer.ChangeView(null, 150, null, true);
        }
    }

    public sealed class KeyboardScrollingLayoutProbe : Grid
    {
        public int MeasureCalls { get; private set; }

        public void ResetAndInvalidate()
        {
            MeasureCalls = 0;
            InvalidateMeasure();
        }

        protected override Size MeasureOverride(Size availableSize)
        {
            MeasureCalls++;
            return base.MeasureOverride(availableSize);
        }
    }
}
