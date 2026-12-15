// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Threading;
using Common;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation.Provider;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Media;
using MUXControlsTestApp.Utilities;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
#if CSWINRT3_0
    using SplitButtonClickHandler = global::System.EventHandler<SplitButton, SplitButtonClickEventArgs>;
#else
    using SplitButtonClickHandler = global::Windows.Foundation.TypedEventHandler<SplitButton, SplitButtonClickEventArgs>;
#endif

    // API tests for SplitButton / ToggleSplitButton automation and visual state paths that the original SplitButtonTests do
    // not exercise: ToggleSplitButton expand/collapse through UIA, the SplitButton invoke fallback, the pattern sets of both
    // peers and the visual state refresh on a flyout placement change.
    [TestClass]
    public partial class SplitButtonCoverageTests : ApiTestBase
    {
        private const int c_MaxWaitDurationInMs = 5000;

        // Scenario: a checked ToggleSplitButton with a Flyout is expanded and collapsed through its automation peer, then the
        //   same while unchecked; a ToggleSplitButton without a Flyout is expanded and collapsed too.
        // Expected: the peer offers ExpandCollapse and Toggle but not Invoke; ExpandCollapseState goes Collapsed -> Expanded ->
        //   Collapsed with one Opened and one Closed event per cycle; while open the checked button shows CheckedFlyoutOpen and
        //   the unchecked one FlyoutOpen; expanding never changes IsChecked; without a Flyout, Expand/Collapse open no popup and
        //   leave the button collapsed and unchecked (all read after the UI thread went idle).
        // A failure means: UIA clients cannot open/close a ToggleSplitButton's flyout or see a wrong state or visual.
        [TestMethod]
        [TestProperty("Description", "Verifies ToggleSplitButtonAutomationPeer ExpandCollapse/Toggle patterns, Expand/Collapse and the checked flyout-open visual state.")]
        public void VerifyToggleSplitButtonExpandCollapseProviderAndCheckedFlyoutState()
        {
            ToggleSplitButton toggleSplitButton = null;
            ToggleSplitButton toggleSplitButtonWithoutFlyout = null;
            Flyout flyout = null;
            IExpandCollapseProvider expandCollapseProvider = null;
            IToggleProvider toggleProvider = null;
            IExpandCollapseProvider providerWithoutFlyout = null;
            int openPopupCountBefore = -1;
            int openedCount = 0;
            int closedCount = 0;
            var openedEvent = new AutoResetEvent(false);
            var closedEvent = new AutoResetEvent(false);
            EventHandler<object> openedHandler = (object sender, object args) => { openedCount++; openedEvent.Set(); };
            EventHandler<object> closedHandler = (object sender, object args) => { closedCount++; closedEvent.Set(); };

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    flyout = new Flyout() { Content = new TextBlock() { Text = "Flyout content" } };
                    flyout.Opened += openedHandler;
                    flyout.Closed += closedHandler;
                    toggleSplitButton = new ToggleSplitButton() { Content = "Toggle", Flyout = flyout, IsChecked = true };
                    toggleSplitButtonWithoutFlyout = new ToggleSplitButton() { Content = "No flyout" };

                    var panel = new StackPanel();
                    panel.Children.Add(toggleSplitButton);
                    panel.Children.Add(toggleSplitButtonWithoutFlyout);
                    Content = panel;
                    Content.UpdateLayout();
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    AutomationPeer peer = FrameworkElementAutomationPeer.CreatePeerForElement(toggleSplitButton);
                    Verify.IsTrue(peer is ToggleSplitButtonAutomationPeer, "ToggleSplitButton creates a ToggleSplitButtonAutomationPeer.");
                    expandCollapseProvider = peer.GetPattern(PatternInterface.ExpandCollapse) as IExpandCollapseProvider;
                    toggleProvider = peer.GetPattern(PatternInterface.Toggle) as IToggleProvider;
                    Verify.IsNotNull(expandCollapseProvider, "ToggleSplitButton offers ExpandCollapse.");
                    Verify.IsNotNull(toggleProvider, "ToggleSplitButton offers Toggle.");
                    Verify.IsNull(peer.GetPattern(PatternInterface.Invoke), "ToggleSplitButton does not offer Invoke (Toggle replaces it).");
                    Verify.IsNull(peer.GetPattern(PatternInterface.Value), "ToggleSplitButton does not offer Value.");

                    Verify.AreEqual(ExpandCollapseState.Collapsed, expandCollapseProvider.ExpandCollapseState);
                    Verify.AreEqual(ToggleState.On, toggleProvider.ToggleState);
                    VerifyIsCheckedNotOpenState(toggleSplitButton);

                    Log.Comment("Expanding the checked ToggleSplitButton.");
                    expandCollapseProvider.Expand();
                });
                WaitForEvent("Waiting for the flyout Opened event", openedEvent);
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(1, openedCount);
                    Verify.AreEqual(ExpandCollapseState.Expanded, expandCollapseProvider.ExpandCollapseState);
                    Verify.IsTrue(flyout.IsOpen);
                    Verify.AreEqual("CheckedFlyoutOpen", GetCommonStateName(toggleSplitButton), "A checked button with an open flyout shows CheckedFlyoutOpen.");
                    Verify.IsTrue(toggleSplitButton.IsChecked, "Expanding does not toggle.");

                    Log.Comment("Collapsing the checked ToggleSplitButton.");
                    expandCollapseProvider.Collapse();
                });
                WaitForEvent("Waiting for the flyout Closed event", closedEvent);
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(1, closedCount);
                    Verify.AreEqual(ExpandCollapseState.Collapsed, expandCollapseProvider.ExpandCollapseState);
                    Verify.IsFalse(flyout.IsOpen);
                    VerifyIsCheckedNotOpenState(toggleSplitButton);
                    Verify.IsTrue(toggleSplitButton.IsChecked, "Collapsing does not toggle.");
                    Verify.AreEqual(ToggleState.On, toggleProvider.ToggleState);

                    Log.Comment("Unchecking and expanding again.");
                    toggleSplitButton.IsChecked = false;
                    expandCollapseProvider.Expand();
                });
                WaitForEvent("Waiting for the second flyout Opened event", openedEvent);
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(2, openedCount);
                    Verify.AreEqual(ExpandCollapseState.Expanded, expandCollapseProvider.ExpandCollapseState);
                    Verify.AreEqual("FlyoutOpen", GetCommonStateName(toggleSplitButton), "An unchecked button with an open flyout shows FlyoutOpen.");
                    Verify.IsFalse(toggleSplitButton.IsChecked);
                    expandCollapseProvider.Collapse();
                });
                WaitForEvent("Waiting for the second flyout Closed event", closedEvent);
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(2, closedCount);
                    Verify.AreEqual(ExpandCollapseState.Collapsed, expandCollapseProvider.ExpandCollapseState);

                    Log.Comment("Expanding a ToggleSplitButton without a Flyout.");
                    openPopupCountBefore = VisualTreeHelper.GetOpenPopupsForXamlRoot(toggleSplitButtonWithoutFlyout.XamlRoot).Count;
                    AutomationPeer peerWithoutFlyout = FrameworkElementAutomationPeer.CreatePeerForElement(toggleSplitButtonWithoutFlyout);
                    providerWithoutFlyout = peerWithoutFlyout.GetPattern(PatternInterface.ExpandCollapse) as IExpandCollapseProvider;
                    Verify.IsNotNull(providerWithoutFlyout);
                    providerWithoutFlyout.Expand();
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    // Read after the UI thread went idle: a flyout opening would only be reported asynchronously (Opened).
                    Verify.AreEqual(ExpandCollapseState.Collapsed, providerWithoutFlyout.ExpandCollapseState, "Without a Flyout, Expand leaves the button collapsed.");
                    Verify.AreEqual(openPopupCountBefore, VisualTreeHelper.GetOpenPopupsForXamlRoot(toggleSplitButtonWithoutFlyout.XamlRoot).Count,
                        "Without a Flyout, Expand opens no popup.");
                    Verify.IsFalse(toggleSplitButtonWithoutFlyout.IsChecked, "Expand does not toggle the button.");

                    Log.Comment("Collapsing the ToggleSplitButton without a Flyout.");
                    providerWithoutFlyout.Collapse();
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(ExpandCollapseState.Collapsed, providerWithoutFlyout.ExpandCollapseState, "Without a Flyout, Collapse keeps the button collapsed.");
                    Verify.AreEqual(openPopupCountBefore, VisualTreeHelper.GetOpenPopupsForXamlRoot(toggleSplitButtonWithoutFlyout.XamlRoot).Count);
                    Verify.IsFalse(toggleSplitButtonWithoutFlyout.IsChecked, "Collapse does not toggle the button.");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    if (flyout != null)
                    {
                        flyout.Hide();
                        flyout.Opened -= openedHandler;
                        flyout.Closed -= closedHandler;
                    }
                    Content = null;
                });
                IdleSynchronizer.Wait();
                openedEvent.Dispose();
                closedEvent.Dispose();
            }
        }

        // Scenario: a templated SplitButton with a Flyout (and no Command) is invoked through its own automation peer, the way
        //   a UIA client invokes it; the test creates no automation peers for the inner buttons.
        // Expected: the SplitButton peer offers Invoke and ExpandCollapse but not Toggle or Value; the invoke raises Click
        //   exactly once and does not open the flyout. This holds whether or not an automation peer already exists for the
        //   inner PrimaryButton: without one, SplitButton::Invoke raises Click itself (fallback path).
        // A failure means: a UIA Invoke on a SplitButton is lost, duplicated, or opens the flyout.
        [TestMethod]
        [TestProperty("Description", "Verifies SplitButtonAutomationPeer pattern support and that a UIA Invoke raises Click exactly once.")]
        public void VerifySplitButtonAutomationInvokeRaisesClickOnce()
        {
            SplitButton splitButton = null;
            Flyout flyout = null;
            int clickCount = 0;
            IExpandCollapseProvider expandCollapseProvider = null;
            SplitButtonClickHandler clickHandler = (SplitButton sender, SplitButtonClickEventArgs args) => { clickCount++; };
            bool isClickHandlerAttached = false;

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    flyout = new Flyout() { Content = new TextBlock() { Text = "Flyout content" } };
                    splitButton = new SplitButton() { Content = "Split", Flyout = flyout };
                    splitButton.Click += clickHandler;
                    isClickHandlerAttached = true;
                    Content = splitButton;
                    Content.UpdateLayout();
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Button primaryButton = VisualTreeUtils.FindVisualChildByName(splitButton, "PrimaryButton") as Button;
                    Verify.IsNotNull(primaryButton, "The SplitButton template has a PrimaryButton.");

                    AutomationPeer peer = FrameworkElementAutomationPeer.CreatePeerForElement(splitButton);
                    Verify.IsTrue(peer is SplitButtonAutomationPeer, "SplitButton creates a SplitButtonAutomationPeer.");
                    expandCollapseProvider = peer.GetPattern(PatternInterface.ExpandCollapse) as IExpandCollapseProvider;
                    Verify.IsNotNull(expandCollapseProvider, "SplitButton offers ExpandCollapse.");
                    Verify.IsNull(peer.GetPattern(PatternInterface.Toggle), "SplitButton does not offer Toggle.");
                    Verify.IsNull(peer.GetPattern(PatternInterface.Value), "SplitButton does not offer Value.");
                    IInvokeProvider invokeProvider = peer.GetPattern(PatternInterface.Invoke) as IInvokeProvider;
                    Verify.IsNotNull(invokeProvider, "SplitButton offers Invoke.");

                    // Diagnostic only (not asserted): whether the environment already created a PrimaryButton peer. Without one,
                    // the invoke below takes SplitButton::Invoke's fallback path.
                    Log.Comment("Diagnostic: PrimaryButton automation peer exists before the invoke = " + (FrameworkElementAutomationPeer.FromElement(primaryButton) != null));

                    invokeProvider.Invoke();

                    // Click is raised synchronously by both the PrimaryButton invoke path and the SplitButton fallback path.
                    Verify.AreEqual(1, clickCount, "Invoke raises Click exactly once.");
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    // A flyout opening is reported asynchronously, so these are read after the UI thread went idle.
                    Verify.AreEqual(1, clickCount, "No further Click is raised after the invoke completed.");
                    Verify.IsFalse(flyout.IsOpen, "Invoke does not open the flyout.");
                    Verify.AreEqual(ExpandCollapseState.Collapsed, expandCollapseProvider.ExpandCollapseState, "Invoke leaves the SplitButton collapsed.");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    if (isClickHandlerAttached && splitButton != null)
                    {
                        splitButton.Click -= clickHandler;
                        isClickHandlerAttached = false;
                    }
                    Content = null;
                });
                IdleSynchronizer.Wait();
            }
        }

        // Scenario: a templated SplitButton with a Flyout is disabled and its Flyout.Placement is changed; then it is enabled
        //   and the placement changed back.
        // Expected: after the placement change the SplitButton shows its Disabled visual state; after re-enabling and another
        //   placement change it leaves the Disabled state. The placements are applied.
        // A failure means: the SplitButton does not re-evaluate its visual state when its flyout's placement changes.
        [TestMethod]
        [TestProperty("Description", "Verifies a Flyout.Placement change re-evaluates the SplitButton visual state.")]
        public void VerifyFlyoutPlacementChangeRefreshesVisualState()
        {
            SplitButton splitButton = null;
            Flyout flyout = null;

            RunOnUIThread.Execute(() =>
            {
                flyout = new Flyout() { Content = new TextBlock() { Text = "Flyout content" }, Placement = FlyoutPlacementMode.Bottom };
                splitButton = new SplitButton() { Content = "Split", Flyout = flyout };
                Content = splitButton;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreNotEqual("Disabled", GetCommonStateName(splitButton), "An enabled SplitButton is not in the Disabled state.");

                splitButton.IsEnabled = false;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                // Diagnostic only (not asserted): the state before the placement change.
                Log.Comment("Diagnostic: CommonStates after IsEnabled=false = " + GetCommonStateName(splitButton));

                Log.Comment("Changing Flyout.Placement while the SplitButton is disabled.");
                flyout.Placement = FlyoutPlacementMode.Top;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(FlyoutPlacementMode.Top, flyout.Placement);
                Verify.AreEqual("Disabled", GetCommonStateName(splitButton), "After the placement change the disabled SplitButton shows Disabled.");

                splitButton.IsEnabled = true;
                flyout.Placement = FlyoutPlacementMode.Bottom;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(FlyoutPlacementMode.Bottom, flyout.Placement);
                string stateName = GetCommonStateName(splitButton);
                Log.Comment("CommonStates after re-enabling: " + stateName);
                Verify.AreNotEqual("Disabled", stateName, "After re-enabling and a placement change the SplitButton leaves Disabled.");

                Content = null;
            });
            IdleSynchronizer.Wait();
        }

        // The SplitButton template root holds the SplitButton's own CommonStates group (the inner buttons have their own).
        private static string GetCommonStateName(SplitButton splitButton)
        {
            Verify.AreEqual(1, VisualTreeHelper.GetChildrenCount(splitButton));
            FrameworkElement templateRoot = VisualTreeHelper.GetChild(splitButton, 0) as FrameworkElement;
            Verify.IsNotNull(templateRoot);

            foreach (VisualStateGroup group in VisualStateManager.GetVisualStateGroups(templateRoot))
            {
                if (group.Name == "CommonStates")
                {
                    return group.CurrentState?.Name;
                }
            }

            Verify.Fail("CommonStates group not found on the SplitButton template root.");
            return null;
        }

        // The test content may sit under the mouse cursor of the test machine, so a closed checked button may legitimately
        // show one of its pointer-over states. API tests never press the mouse.
        private static void VerifyIsCheckedNotOpenState(ToggleSplitButton toggleSplitButton)
        {
            string stateName = GetCommonStateName(toggleSplitButton);
            Log.Comment("CommonStates: " + stateName);
            Verify.IsTrue(stateName == "Checked" || stateName == "CheckedPrimaryPointerOver" || stateName == "CheckedSecondaryPointerOver",
                "A checked ToggleSplitButton with a closed flyout shows Checked or a checked pointer-over state, actual: " + stateName);
        }

        private static void WaitForEvent(string logComment, EventWaitHandle eventWaitHandle)
        {
            Log.Comment(logComment);
            Verify.IsTrue(eventWaitHandle.WaitOne(TimeSpan.FromMilliseconds(c_MaxWaitDurationInMs)), logComment + " timed out.");
        }
    }
}
