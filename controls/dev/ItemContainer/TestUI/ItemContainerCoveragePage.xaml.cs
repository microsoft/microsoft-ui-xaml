// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Globalization;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Media;

namespace MUXControlsTestApp
{
    // Test page for ItemContainerCoverageInteractionTests:
    // - EventsItemContainer: selected/deselected through UIA while the test listens for SelectionItem automation events;
    //   MultipleModeCheckBox switches it to MultiSelectMode=Multiple.
    // - CaptureItemContainer: its CaptureBorder child captures the pointer on a left-button press (and releases the capture
    //   when ReleaseCaptureButton is invoked); the container's CombinedStates visual state, the number of lost captures and
    //   the ItemInvoked events (trigger and OriginalSource name) are exposed through UIA-readable TextBlocks;
    //   CaptureContainerEnabledCheckBox toggles its IsEnabled, and the PointerExited events it receives (including handled
    //   ones) are counted.
    // - OuterItemContainer / InnerItemContainer: an ItemContainer nested in another one; both CombinedStates visual states
    //   are exposed through UIA-readable TextBlocks.
    [TopLevelTestPage(Name = "ItemContainerCoverage", Icon = "ItemContainer.png")]
    public sealed partial class ItemContainerCoveragePage : TestPage
    {
        private int _captureLostCount = 0;
        private VisualStateGroup _combinedStatesGroup = null;
        private VisualStateGroup _outerCombinedStatesGroup = null;
        private VisualStateGroup _innerCombinedStatesGroup = null;
        private int _pointerExitedCount = 0;
        private PointerEventHandler _pointerExitedHandler = null;

        public ItemContainerCoveragePage()
        {
            this.InitializeComponent();
            _pointerExitedHandler = new PointerEventHandler(CaptureItemContainer_PointerExited);
            this.Loaded += ItemContainerCoveragePage_Loaded;
            this.Unloaded += ItemContainerCoveragePage_Unloaded;
        }

        private void ItemContainerCoveragePage_Loaded(object sender, RoutedEventArgs e)
        {
#if MUX_PRERELEASE
            CaptureItemContainer.ItemInvoked -= CaptureItemContainer_ItemInvoked;
            CaptureItemContainer.ItemInvoked += CaptureItemContainer_ItemInvoked;
#endif
            CaptureItemContainer.RemoveHandler(UIElement.PointerExitedEvent, _pointerExitedHandler);
            CaptureItemContainer.AddHandler(UIElement.PointerExitedEvent, _pointerExitedHandler, true /*handledEventsToo*/);

            if (_outerCombinedStatesGroup == null)
            {
                _outerCombinedStatesGroup = FindCombinedStatesGroup(OuterItemContainer);
                if (_outerCombinedStatesGroup != null)
                {
                    _outerCombinedStatesGroup.CurrentStateChanged += OuterCombinedStates_CurrentStateChanged;
                    OuterContainerStateTextBlock.Text = _outerCombinedStatesGroup.CurrentState?.Name ?? string.Empty;
                }
            }

            if (_innerCombinedStatesGroup == null)
            {
                _innerCombinedStatesGroup = FindCombinedStatesGroup(InnerItemContainer);
                if (_innerCombinedStatesGroup != null)
                {
                    _innerCombinedStatesGroup.CurrentStateChanged += InnerCombinedStates_CurrentStateChanged;
                    InnerContainerStateTextBlock.Text = _innerCombinedStatesGroup.CurrentState?.Name ?? string.Empty;
                }
            }

            if (_combinedStatesGroup != null)
            {
                return;
            }

            _combinedStatesGroup = FindCombinedStatesGroup(CaptureItemContainer);
            if (_combinedStatesGroup != null)
            {
                _combinedStatesGroup.CurrentStateChanged += CombinedStates_CurrentStateChanged;
                CaptureContainerStateTextBlock.Text = _combinedStatesGroup.CurrentState?.Name ?? string.Empty;
            }
        }

        private void ItemContainerCoveragePage_Unloaded(object sender, RoutedEventArgs e)
        {
#if MUX_PRERELEASE
            CaptureItemContainer.ItemInvoked -= CaptureItemContainer_ItemInvoked;
#endif
            CaptureItemContainer.RemoveHandler(UIElement.PointerExitedEvent, _pointerExitedHandler);

            if (_combinedStatesGroup != null)
            {
                _combinedStatesGroup.CurrentStateChanged -= CombinedStates_CurrentStateChanged;
                _combinedStatesGroup = null;
            }

            if (_outerCombinedStatesGroup != null)
            {
                _outerCombinedStatesGroup.CurrentStateChanged -= OuterCombinedStates_CurrentStateChanged;
                _outerCombinedStatesGroup = null;
            }

            if (_innerCombinedStatesGroup != null)
            {
                _innerCombinedStatesGroup.CurrentStateChanged -= InnerCombinedStates_CurrentStateChanged;
                _innerCombinedStatesGroup = null;
            }
        }

        // The template root of a templated ItemContainer holds its CombinedStates visual state group.
        private static VisualStateGroup FindCombinedStatesGroup(ItemContainer itemContainer)
        {
            if (VisualTreeHelper.GetChildrenCount(itemContainer) == 0 ||
                !(VisualTreeHelper.GetChild(itemContainer, 0) is FrameworkElement templateRoot))
            {
                return null;
            }

            foreach (VisualStateGroup group in VisualStateManager.GetVisualStateGroups(templateRoot))
            {
                if (group.Name == "CombinedStates")
                {
                    return group;
                }
            }

            return null;
        }

        private void CombinedStates_CurrentStateChanged(object sender, VisualStateChangedEventArgs e)
        {
            CaptureContainerStateTextBlock.Text = e.NewState?.Name ?? string.Empty;
        }

        private void OuterCombinedStates_CurrentStateChanged(object sender, VisualStateChangedEventArgs e)
        {
            OuterContainerStateTextBlock.Text = e.NewState?.Name ?? string.Empty;
        }

        private void InnerCombinedStates_CurrentStateChanged(object sender, VisualStateChangedEventArgs e)
        {
            InnerContainerStateTextBlock.Text = e.NewState?.Name ?? string.Empty;
        }

        private void MultipleModeCheckBox_Checked(object sender, RoutedEventArgs e)
        {
#if MUX_PRERELEASE
            EventsItemContainer.MultiSelectMode = ItemContainerMultiSelectMode.Multiple;
#endif
        }

        private void MultipleModeCheckBox_Unchecked(object sender, RoutedEventArgs e)
        {
#if MUX_PRERELEASE
            EventsItemContainer.MultiSelectMode = ItemContainerMultiSelectMode.Auto;
#endif
        }

        private void CaptureBorder_PointerPressed(object sender, PointerRoutedEventArgs e)
        {
            // Only the left button is captured so that other buttons reach the ItemContainer without a capture.
            // The event is not marked handled, so it keeps bubbling to the ItemContainer.
            if (e.GetCurrentPoint(CaptureBorder).Properties.IsLeftButtonPressed)
            {
                CaptureBorder.CapturePointer(e.Pointer);
            }
        }

        private void CaptureBorder_PointerCaptureLost(object sender, PointerRoutedEventArgs e)
        {
            _captureLostCount++;
            CaptureLostCountTextBlock.Text = _captureLostCount.ToString(CultureInfo.InvariantCulture);
        }

        private void CaptureContainerEnabledCheckBox_Checked(object sender, RoutedEventArgs e)
        {
            if (CaptureItemContainer != null)
            {
                CaptureItemContainer.IsEnabled = true;
            }
        }

        private void CaptureContainerEnabledCheckBox_Unchecked(object sender, RoutedEventArgs e)
        {
            if (CaptureItemContainer != null)
            {
                CaptureItemContainer.IsEnabled = false;
            }
        }

        private void CaptureItemContainer_PointerExited(object sender, PointerRoutedEventArgs e)
        {
            _pointerExitedCount++;
            CaptureContainerPointerExitedCountTextBlock.Text = _pointerExitedCount.ToString(CultureInfo.InvariantCulture);
        }

        private void ReleaseCaptureButton_Click(object sender, RoutedEventArgs e)
        {
            CaptureBorder.ReleasePointerCaptures();
        }

#if MUX_PRERELEASE
        private void CaptureItemContainer_ItemInvoked(ItemContainer sender, ItemContainerInvokedEventArgs args)
        {
            // Pointer press/release invokes go to ItemInvokedLogTextBlock; gesture and keyboard invokes (Tap, DoubleTap, ...)
            // that a click may also produce go to OtherItemInvokedLogTextBlock so the pointer sequence stays deterministic.
            string originalSourceName = (args.OriginalSource as FrameworkElement)?.Name ?? "null";
            string entry = args.InteractionTrigger.ToString() + ":" + originalSourceName + ";";

            if (args.InteractionTrigger == ItemContainerInteractionTrigger.PointerPressed ||
                args.InteractionTrigger == ItemContainerInteractionTrigger.PointerReleased)
            {
                ItemInvokedLogTextBlock.Text += entry;
            }
            else
            {
                OtherItemInvokedLogTextBlock.Text += entry;
            }
        }
#endif
    }
}
