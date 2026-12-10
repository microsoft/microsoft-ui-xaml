// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Globalization;
using Microsoft.UI.Input;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Input;

namespace MUXControlsTestApp
{
    // Creates a ScrollControllerPanRequestedEventArgs from the PointerPoint of a real pointer press, the way an IScrollController
    // implementation does, and reports what the event args return.
    public sealed partial class ScrollPresenterPanRequestedEventArgsPage : TestPage
    {
        public ScrollPresenterPanRequestedEventArgsPage()
        {
            InitializeComponent();
        }

        private void PointerSource_PointerPressed(object sender, PointerRoutedEventArgs e)
        {
            try
            {
                PointerPoint pointerPoint = e.GetCurrentPoint(null);
                ScrollControllerPanRequestedEventArgs args = new ScrollControllerPanRequestedEventArgs(pointerPoint);
                PointerPoint storedPointerPoint = args.PointerPoint;

                txtPanRequestedEventArgsResult.Text = storedPointerPoint == null ?
                    "PointerPoint=null" :
                    string.Format(
                        CultureInfo.InvariantCulture,
                        "PointerDeviceType={0}, SamePointerId={1}, SameTimestamp={2}, SamePosition={3}, Handled={4}",
                        storedPointerPoint.PointerDeviceType,
                        storedPointerPoint.PointerId == pointerPoint.PointerId,
                        storedPointerPoint.Timestamp == pointerPoint.Timestamp,
                        storedPointerPoint.Position == pointerPoint.Position,
                        args.Handled);
            }
            catch (Exception ex)
            {
                txtPanRequestedEventArgsResult.Text = "Exception: " + ex.Message;
            }
        }
    }
}
