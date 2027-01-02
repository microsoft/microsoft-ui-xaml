// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Threading.Tasks;
using Windows.UI;
using Microsoft.UI.Dispatching;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Media;

namespace MUXControlsTestApp
{
    [TopLevelTestPage(Name = "ContentDialog")]
    public sealed partial class ContentDialogPage : TestPage
    {
        private ContentDialog _activePointerPressedDialog;
        private TextBlock _activeDialogFocusStatus;
        private bool _waitingForReentrantLeftPress;
        private bool _reentrantLeftPressObserved;

        public ContentDialogPage()
        {
            this.InitializeComponent();
            this.Unloaded += ContentDialogPage_Unloaded;
        }

        private void ContentDialogPage_Unloaded(object sender, RoutedEventArgs e)
        {
            FocusManager.GotFocus -= FocusManager_GotFocus;
            if (_waitingForReentrantLeftPress)
            {
                DispatcherQueue.EnqueueEventLoopExit();
            }
            _activePointerPressedDialog?.Hide();
            InPlaceDialogHost.Children.Clear();
            _activePointerPressedDialog = null;
            _activeDialogFocusStatus = null;
        }

        private void InnerScrollViewer_PointerPressed(object sender, PointerRoutedEventArgs e)
        {
            // Leave e.Handled = false so RootScrollViewer also processes PointerPressed
            // after the button takes focus.
            var button = MoveFocusToSiblingCheckBox.IsChecked == true ? SiblingButton : InnerScrollViewerChildButton;
            button.Focus(FocusState.Programmatic);
        }

        private void InnerScrollViewerParent_PointerReleased(object sender, PointerRoutedEventArgs e)
        {
            InnerScrollViewerReleaseStatus.Text = "ReachedParent";
        }

        private void FocusFlyoutPanel_PointerPressed(object sender, PointerRoutedEventArgs e)
        {
            // This runs after the ScrollViewer in the panel processed PointerPressed.
            if (MoveFocusToSiblingCheckBox.IsChecked == true)
            {
                var secondButton = (Button)((StackPanel)sender).Children[1];
                secondButton.Focus(FocusState.Programmatic);
            }
        }

        private void RightTapFocusScrollViewer_Holding(object sender, HoldingRoutedEventArgs e)
        {
            if (e.HoldingState == Microsoft.UI.Input.HoldingState.Started && MoveFocusToSiblingCheckBox.IsChecked == true)
            {
                SiblingButton.Focus(FocusState.Programmatic);
            }
        }

        private void RightTapArea_RightTapped(object sender, RightTappedRoutedEventArgs e)
        {
            // Leave e.Handled = false so RightTapFocusScrollViewer::OnRightTappedUnhandled runs
            // immediately after this nested loop exits with the new left press still down.
            _waitingForReentrantLeftPress = true;
            _reentrantLeftPressObserved = false;
            RightTapReentrantStatus.Text = "Waiting";
            bool timedOut = false;
            var timer = DispatcherQueue.CreateTimer();
            timer.Interval = TimeSpan.FromSeconds(10);
            timer.IsRepeating = false;
            timer.Tick += delegate
            {
                timedOut = true;
                DispatcherQueue.EnqueueEventLoopExit();
            };
            timer.Start();
            try
            {
                DispatcherQueue.RunEventLoop(DispatcherRunOptions.QuitOnlyLocalLoop, null);
            }
            finally
            {
                timer.Stop();
                _waitingForReentrantLeftPress = false;
            }
            RightTapReentrantStatus.Text = !timedOut && _reentrantLeftPressObserved ? "Completed" : "TimedOut";
        }

        private void ReentrantLeftPressArea_PointerPressed(object sender, PointerRoutedEventArgs e)
        {
            if (_waitingForReentrantLeftPress)
            {
                _reentrantLeftPressObserved = true;
                DispatcherQueue.EnqueueEventLoopExit();
            }
        }

        private void PointerPressedDialogArea_PointerPressed(object sender, PointerRoutedEventArgs e)
        {
            if (_activePointerPressedDialog != null)
            {
                return;
            }

            if (CapturePointerOnDialogPressCheckBox.IsChecked == true)
            {
                PointerPressedDialogArea.CapturePointer(e.Pointer);
            }

            bool inPlace = ShowInPlaceOnDialogPressCheckBox.IsChecked == true;
            if (DeferPointerPressedDialogCheckBox.IsChecked == true)
            {
                DispatcherQueue.TryEnqueue(() => _ = ShowPointerPressedDialogAsync(inPlace));
            }
            else
            {
                _ = ShowPointerPressedDialogAsync(inPlace);
            }
        }

        private async Task ShowPointerPressedDialogAsync(bool inPlace)
        {
            if (_activePointerPressedDialog != null || this.XamlRoot == null)
            {
                return;
            }

            PointerPressedDialogResult.Text = "Showing";
            PointerPressedDialogLastFocus.Text = "None";

            var openedMarker = new TextBlock { Text = "Opening" };
            AutomationProperties.SetAutomationId(openedMarker, "PointerPressedDialogOpenedMarker");

            var focusStatus = new TextBlock { Text = "Unknown" };
            AutomationProperties.SetAutomationId(focusStatus, "PointerPressedDialogFocusStatus");

            var panel = new StackPanel();
            panel.Children.Add(openedMarker);
            panel.Children.Add(focusStatus);

            var dialog = new ContentDialog
            {
                Title = "PointerPressed Dialog",
                Content = panel,
                CloseButtonText = "Close",
                DefaultButton = ContentDialogButton.Close
            };

            if (inPlace)
            {
                InPlaceDialogHost.Children.Clear();
                InPlaceDialogHost.Children.Add(dialog);
            }
            else
            {
                dialog.XamlRoot = this.XamlRoot;
            }

            _activePointerPressedDialog = dialog;
            _activeDialogFocusStatus = focusStatus;

            dialog.Opened += (s, args) =>
            {
                UpdateFocusStatus(FocusManager.GetFocusedElement(this.XamlRoot));
                openedMarker.Text = "Opened";
            };

            FocusManager.GotFocus += FocusManager_GotFocus;

            try
            {
                var result = inPlace
                    ? await dialog.ShowAsync(ContentDialogPlacement.InPlace)
                    : await dialog.ShowAsync();
                PointerPressedDialogResult.Text = $"Closed:{result}";
            }
            finally
            {
                FocusManager.GotFocus -= FocusManager_GotFocus;
                if (inPlace)
                {
                    InPlaceDialogHost.Children.Remove(dialog);
                }
                if (ReferenceEquals(_activePointerPressedDialog, dialog))
                {
                    _activePointerPressedDialog = null;
                    _activeDialogFocusStatus = null;
                }
            }
        }

        private void FocusManager_GotFocus(object sender, FocusManagerGotFocusEventArgs e)
        {
            if (_activePointerPressedDialog != null)
            {
                UpdateFocusStatus(e.NewFocusedElement);
            }
        }

        private void UpdateFocusStatus(object focusedElement)
        {
            string status;
            if (focusedElement == null)
            {
                status = "Null";
            }
            else if (focusedElement is DependencyObject depObj && IsDescendantOrSelf(depObj, _activePointerPressedDialog))
            {
                status = "InsideDialog";
            }
            else
            {
                status = $"OutsideDialog:{focusedElement.GetType().Name}";
            }

            PointerPressedDialogLastFocus.Text = status;
            if (_activeDialogFocusStatus != null)
            {
                _activeDialogFocusStatus.Text = status;
            }
        }

        private static bool IsDescendantOrSelf(DependencyObject element, DependencyObject ancestor)
        {
            DependencyObject current = element;
            while (current != null)
            {
                if (ReferenceEquals(current, ancestor))
                {
                    return true;
                }
                current = VisualTreeHelper.GetParent(current);
            }
            return false;
        }

        private void ShowDialog_Click(object sender, RoutedEventArgs e)
        {
            var contentDialog = CreateContentDialog();
            contentDialog.XamlRoot = this.XamlRoot;
            _ = contentDialog.ShowAsync();
        }

        private void ShowBorderThickness_Click(object sender, RoutedEventArgs e)
        {
            var dialog = new ContentDialog {
                Title = "Title",
                Content = "I am testing border thickness",
                IsPrimaryButtonEnabled = true,
                BorderThickness = new Thickness(10, 20, 10, 20),
                CloseButtonText = "CloseButton",
                BorderBrush = new SolidColorBrush(Color.FromArgb(255, 255, 0, 0)),
            };
            dialog.XamlRoot = this.XamlRoot;
            _ = dialog.ShowAsync();
        }

        private void ShowInPlaceDialog_Click(object sender, RoutedEventArgs e)
        {
            var contentDialog = CreateContentDialog();
            MainPanel.Children.Add(contentDialog);
            _ = contentDialog.ShowAsync();
        }

        private static ContentDialog CreateContentDialog()
        {
            return new ContentDialog
            {
                Title = "Title",
                Content = "Content",
                IsPrimaryButtonEnabled = true,
                PrimaryButtonText = "PrimaryButton",
                SecondaryButtonText = "SecondaryButton",
                CloseButtonText = "CloseButton"
            };
        }
    }
}
