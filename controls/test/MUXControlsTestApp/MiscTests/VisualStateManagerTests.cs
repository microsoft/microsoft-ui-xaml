// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Linq;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;
using MUXControlsTestApp.Utilities;
using WEX.Logging.Interop;
using WEX.TestExecution;
using WEX.TestExecution.Markup;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    [TestClass]
    public class VisualStateManagerTests : ApiTestBase
    {
        [TestMethod]
        public void RepeatingEmptyStateCompletesItsActiveTransition()
        {
            ContentControl control = null;
            FrameworkElement marker = null;
            bool probeCompletedImmediately = false;
            bool skippedByPolicy = false;
            try
            {
                RunOnUIThread.Execute(() =>
                {
                    control = LoadControl();
                    // Inspect the animated element, not the group: enumerating the states would fault in the XBF.
                    marker = control.FindVisualChildByName("Marker");
                    if (marker == null)
                    {
                        return;
                    }
                    // This independent, nonempty state uses a generated transition, not the explicit
                    // transition under test. It observes WinUI's effective policy, including test overrides.
                    Verify.IsTrue(VisualStateManager.GoToState(control, "A", false));
                    Verify.IsTrue(VisualStateManager.GoToState(control, "PolicyProbe", true));
                });
                // A failed Verify only logs on the UI thread. Checking here stops the test.
                Verify.IsTrue(marker != null, "The template must contain the marker.");
                Verify.IsTrue(RunOnUIThread.WaitForTick(DefaultWaitTimeInMS), "The policy probe must produce a frame.");
                RunOnUIThread.Execute(() =>
                {
                    probeCompletedImmediately = marker.Opacity == 0.5;
                    Verify.IsTrue(VisualStateManager.GoToState(control, "A", false));
                    Verify.IsTrue(VisualStateManager.GoToState(control, "B", true));
                });
                Verify.IsTrue(RunOnUIThread.WaitForTick(DefaultWaitTimeInMS), "The transition must produce a frame.");
                RunOnUIThread.Execute(() =>
                {
                    if (probeCompletedImmediately && marker.Width == 96.0)
                    {
                        skippedByPolicy = true;
                        return;
                    }
                    Verify.AreEqual(24.0, marker.Width, "The one-hour transition must still be active.");
                    Verify.IsTrue(VisualStateManager.GoToState(control, "B", false));
                });
                if (skippedByPolicy)
                {
                    Log.Result(TestResult.Skipped, "WinUI completed the independent transition immediately; there is no active transition to interrupt.");
                    return;
                }
                Verify.IsTrue(RunOnUIThread.WaitForTick(DefaultWaitTimeInMS), "The repeated request must produce a frame.");
                RunOnUIThread.Execute(() => Verify.AreEqual(96.0, marker.Width, "The request must snap the transition to its end."));
            }
            finally
            {
                RunOnUIThread.Execute(() => Content = null);
            }
        }

        [TestMethod]
        public void RepeatingMaterializedStateReadsItsCurrentSetters()
        {
            FrameworkElement marker = null;
            try
            {
                RunOnUIThread.Execute(() =>
                {
                    var control = LoadControl();
                    marker = control.FindVisualChildByName("Marker");
                    if (marker == null)
                    {
                        return;
                    }
                    Verify.IsTrue(VisualStateManager.GoToState(control, "B", false));
                    var root = (FrameworkElement)VisualTreeHelper.GetChild(control, 0);
                    var state = VisualStateManager.GetVisualStateGroups(root).Single().States.Single(s => s.Name == "B");
                    state.Setters.Add(new Setter
                    {
                        Target = new TargetPropertyPath { Target = marker, Path = new PropertyPath("Width") },
                        Value = 48.0
                    });
                    Verify.AreEqual(96.0, marker.Width);
                    Verify.IsTrue(VisualStateManager.GoToState(control, "B", false));
                });
                Verify.IsTrue(marker != null, "The template must contain the marker.");
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() => Verify.AreEqual(48.0, marker.Width));
            }
            finally
            {
                RunOnUIThread.Execute(() => Content = null);
            }
        }

        private ContentControl LoadControl()
        {
            var resources = new ResourceDictionary { Source = new Uri("ms-appx:///MiscTests/VisualStateTransition.xaml") };
            var control = new ContentControl { Template = (ControlTemplate)resources["LongTransition"] };
            Content = control;
            control.ApplyTemplate();
            return control;
        }
    }
}
