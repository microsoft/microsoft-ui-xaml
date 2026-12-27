// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Runtime.InteropServices;
using System;

using WEX.Logging.Interop;

using Microsoft.Windows.Apps.Test.Automation;
using Microsoft.Windows.Apps.Test.Foundation;
using Microsoft.Windows.Apps.Test.Foundation.Controls;
using Microsoft.Windows.Apps.Test.Foundation.Patterns;
using Microsoft.Windows.Apps.Test.Foundation.Waiters;

namespace Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.Common
{

    public static class FocusHelper
    {
        public static void SetFocus(UIObject control)
        {
            if (!control.HasKeyboardFocus)
            {
                var uiCondition =
                    string.IsNullOrEmpty(control.AutomationId) ?
                    UICondition.CreateFromName(control.Name) :
                    UICondition.CreateFromId(control.AutomationId);

                using (var focusChangedWaiter = new FocusAcquiredWaiter(uiCondition))
                {
                    control.SetFocus();
                    if (!focusChangedWaiter.TryWait(TimeSpan.FromSeconds(2)))
                    {
                        Wait.ForIdle();
                        if (!control.HasKeyboardFocus)
                        {
                            // Retry once while the existing FocusAcquiredWaiter remains registered
                            // so AdviseEventAdded has completed and any transient UI work has drained.
                            Log.Comment("FocusAcquiredWaiter timed out before focus moved; retrying SetFocus.");
                            control.SetFocus();
                            if (!focusChangedWaiter.TryWait(TimeSpan.FromSeconds(8)))
                            {
                                Wait.ForIdle();
                                if (!control.HasKeyboardFocus)
                                {
                                    throw new WaiterTimedOutException(
                                        string.Format("Timed out waiting on {0}.", focusChangedWaiter));
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
