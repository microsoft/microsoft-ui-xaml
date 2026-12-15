// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using MUXControlsTestApp.Utilities;
using System;
using System.Collections.Generic;
using System.Threading;
using Windows.Foundation;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation.Provider;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
#if CSWINRT3_0
    using ExpanderExpandingHandler = global::System.EventHandler<Expander, ExpanderExpandingEventArgs>;
    using ExpanderCollapsedHandler = global::System.EventHandler<Expander, ExpanderCollapsedEventArgs>;
#else
    using ExpanderExpandingHandler = global::Windows.Foundation.TypedEventHandler<Expander, ExpanderExpandingEventArgs>;
    using ExpanderCollapsedHandler = global::Windows.Foundation.TypedEventHandler<Expander, ExpanderCollapsedEventArgs>;
#endif

    // Covers Expander behaviors that the existing Expander tests do not reach: the ExpandUp visual state of an upward
    // expanding Expander, and the ExpanderAutomationPeer focus/hit-test overrides when the template has no
    // 'ExpanderToggleButton' part (un-templated Expander or custom template).
    [TestClass]
    public class ExpanderCoverageTests : ApiTestBase
    {
        private const int c_maxWaitDurationInMs = 5000;
        private const string c_expandStatesGroupName = "ExpandStates";
        private const string c_expandDirectionStatesGroupName = "ExpandDirectionStates";

        [TestMethod]
        [TestProperty("Description", "Verifies an Expander with ExpandDirection=Up is in the ExpandUp/Up visual states when expanded at template application and after runtime expansion, and in CollapseDown when collapsed, raising Expanding/Collapsed; a Down Expander uses ExpandDown/CollapseUp.")]
        public void VerifyExpandUpVisualState()
        {
            Expander upExpander = null;
            Expander downExpander = null;
            int expandingCount = 0;
            int collapsedCount = 0;
            ExpanderExpandingHandler onExpanding = (sender, args) => { expandingCount++; };
            ExpanderCollapsedHandler onCollapsed = (sender, args) => { collapsedCount++; };

            StackPanel root = null;
            Log.Comment("Creating an upward and a downward expanded Expander.");
            RunOnUIThreadChecked(() =>
            {
                upExpander = new Expander()
                {
                    Header = "Up",
                    Content = new TextBlock() { Text = "Upward content" },
                    ExpandDirection = ExpandDirection.Up,
                    IsExpanded = true,
                };
                downExpander = new Expander()
                {
                    Header = "Down",
                    Content = new TextBlock() { Text = "Downward content" },
                    ExpandDirection = ExpandDirection.Down,
                    IsExpanded = true,
                };
                root = new StackPanel();
                root.Children.Add(upExpander);
                root.Children.Add(downExpander);
            });

            Log.Comment("Loading the Expanders.");
            LoadAsContent(root);

            try
            {
                RunOnUIThreadChecked(() =>
                {
                    Verify.AreEqual("ExpandUp", GetCurrentStateName(upExpander, c_expandStatesGroupName), "Up Expander expanded at template application");
                    Verify.AreEqual("Up", GetCurrentStateName(upExpander, c_expandDirectionStatesGroupName), "Up direction state");
                    Verify.AreEqual("ExpandDown", GetCurrentStateName(downExpander, c_expandStatesGroupName), "Down Expander expanded at template application");
                    Verify.AreEqual("Down", GetCurrentStateName(downExpander, c_expandDirectionStatesGroupName), "Down direction state");

                    var peer = FrameworkElementAutomationPeer.CreatePeerForElement(upExpander) as ExpanderAutomationPeer;
                    Verify.IsNotNull(peer, "ExpanderAutomationPeer");
                    Verify.AreEqual(ExpandCollapseState.Expanded, (peer as IExpandCollapseProvider)?.ExpandCollapseState, "Peer reports Expanded");

                    upExpander.Expanding += onExpanding;
                    upExpander.Collapsed += onCollapsed;

                    Log.Comment("Collapsing the upward Expander.");
                    upExpander.IsExpanded = false;
                    Verify.AreEqual("CollapseDown", GetCurrentStateName(upExpander, c_expandStatesGroupName), "Up Expander collapsed");
                    Verify.AreEqual(0, expandingCount, "Expanding not raised by collapsing");
                    Verify.AreEqual(1, collapsedCount, "Collapsed raised once");

                    Log.Comment("Expanding the upward Expander at runtime.");
                    upExpander.IsExpanded = true;
                    Verify.AreEqual("ExpandUp", GetCurrentStateName(upExpander, c_expandStatesGroupName), "Up Expander expanded at runtime");
                    Verify.AreEqual("Up", GetCurrentStateName(upExpander, c_expandDirectionStatesGroupName), "Direction state unchanged");
                    Verify.AreEqual(1, expandingCount, "Expanding raised once");
                    Verify.AreEqual(1, collapsedCount, "Collapsed not raised by expanding");
                    Verify.AreEqual(ExpandCollapseState.Expanded, (peer as IExpandCollapseProvider)?.ExpandCollapseState, "Peer reports Expanded again");

                    Log.Comment("Collapsing the downward Expander for comparison.");
                    downExpander.IsExpanded = false;
                    Verify.AreEqual("CollapseUp", GetCurrentStateName(downExpander, c_expandStatesGroupName), "Down Expander collapsed");
                    Verify.AreEqual("ExpandUp", GetCurrentStateName(upExpander, c_expandStatesGroupName), "Other Expander unaffected");
                });
            }
            finally
            {
                RunOnUIThreadChecked(() =>
                {
                    if (upExpander != null)
                    {
                        upExpander.Expanding -= onExpanding;
                        upExpander.Collapsed -= onCollapsed;
                    }
                    Content = null;
                });
                IdleSynchronizer.Wait();
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies ExpanderAutomationPeer.HasKeyboardFocus/IsKeyboardFocusable are false and GetPeerFromPoint returns the Expander peer itself (without moving focus) when the Expander has no 'ExpanderToggleButton' part, for an un-templated Expander and a focusable custom-templated Expander; the default template delegates to the toggle button.")]
        public void VerifyAutomationPeerWithoutToggleButton()
        {
            Expander customExpander = null;
            Expander defaultExpander = null;
            Button contentButton = null;

            Log.Comment("Expander that has not been templated.");
            RunOnUIThreadChecked(() =>
            {
                var untemplatedExpander = new Expander() { Header = "Untemplated", IsTabStop = true };
                var peer = FrameworkElementAutomationPeer.CreatePeerForElement(untemplatedExpander) as ExpanderAutomationPeer;
                if (peer == null)
                {
                    Verify.Fail("CreatePeerForElement returns an ExpanderAutomationPeer");
                    return;
                }
                // GetChildren() is intentionally not called here: ExpanderAutomationPeer::GetChildrenCore computes its result
                // capacity as Size() - 1 of the inner children, which underflows when the Expander has no child peers.
                Verify.IsFalse(peer.HasKeyboardFocus(), "No toggle button: HasKeyboardFocus is false");
                Verify.IsFalse(peer.IsKeyboardFocusable(), "No toggle button: IsKeyboardFocusable is false");
                var peerFromPoint = peer.GetPeerFromPoint(new Point(1, 1));
                Verify.IsTrue(ReferenceEquals(peer, peerFromPoint), "No toggle button: GetPeerFromPoint returns the Expander peer itself");
            });

            StackPanel root = null;
            RunOnUIThreadChecked(() =>
            {
                contentButton = new Button() { Content = "Inner button" };
                customExpander = new Expander()
                {
                    Header = "Custom",
                    Content = contentButton,
                    IsExpanded = true,
                    IsTabStop = true,
                    Template = (ControlTemplate)XamlReader.Load(
                        @"<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                                           xmlns:controls='using:Microsoft.UI.Xaml.Controls'
                                           TargetType='controls:Expander'>
                            <StackPanel>
                                <ContentPresenter Content='{TemplateBinding Header}'/>
                                <ContentPresenter Content='{TemplateBinding Content}'/>
                            </StackPanel>
                          </ControlTemplate>"),
                };
                defaultExpander = new Expander() { Header = "Default", Content = new TextBlock() { Text = "Default content" } };
                root = new StackPanel();
                root.Children.Add(customExpander);
                root.Children.Add(defaultExpander);
            });

            try
            {
                LoadAsContent(root);

                Log.Comment("Loaded Expander whose custom template has no 'ExpanderToggleButton'.");
                RunOnUIThreadChecked(() =>
                {
                    var peer = FrameworkElementAutomationPeer.CreatePeerForElement(customExpander) as ExpanderAutomationPeer;
                    if (peer == null)
                    {
                        Verify.Fail("CreatePeerForElement returns an ExpanderAutomationPeer");
                        return;
                    }

                    var buttonPeer = FrameworkElementAutomationPeer.CreatePeerForElement(contentButton);
                    var children = peer.GetChildren();
                    Verify.IsTrue(children != null && children.Count > 0, "The custom template exposes child peers");
                    Verify.IsTrue(children != null && children.Contains(buttonPeer), "The content button is a child peer");

                    Log.Comment("Focusing the Expander itself: its own peer still reports no keyboard focus without a toggle button.");
                    Verify.IsTrue(customExpander.Focus(FocusState.Keyboard), "The focusable custom Expander takes focus");
                    Verify.IsTrue(ReferenceEquals(customExpander, FocusManager.GetFocusedElement(customExpander.XamlRoot)), "The custom Expander is focused");
                    Verify.IsFalse(peer.HasKeyboardFocus(), "No toggle button: HasKeyboardFocus is false even when the Expander is focused");
                    Verify.IsFalse(peer.IsKeyboardFocusable(), "No toggle button: IsKeyboardFocusable is false even with IsTabStop=true");

                    var peerFromPoint = peer.GetPeerFromPoint(new Point(1, 1));
                    Verify.IsTrue(ReferenceEquals(peer, peerFromPoint), "No toggle button: GetPeerFromPoint returns the Expander peer itself");
                    Verify.IsTrue(ReferenceEquals(customExpander, FocusManager.GetFocusedElement(customExpander.XamlRoot)), "GetPeerFromPoint does not move focus");

                    Log.Comment("Default template: the peer delegates to the 'ExpanderToggleButton' part.");
                    var defaultPeer = FrameworkElementAutomationPeer.CreatePeerForElement(defaultExpander) as ExpanderAutomationPeer;
                    if (defaultPeer == null)
                    {
                        Verify.Fail("CreatePeerForElement returns an ExpanderAutomationPeer for the default template");
                        return;
                    }
                    Verify.IsTrue(defaultPeer.IsKeyboardFocusable(), "Default template: the toggle button is keyboard focusable");
                    Verify.IsFalse(defaultPeer.HasKeyboardFocus(), "Default template: not focused yet");
                    var toggleButtonPeer = defaultPeer.GetPeerFromPoint(new Point(1, 1)) as FrameworkElementAutomationPeer;
                    Verify.IsNotNull(toggleButtonPeer, "Default template: GetPeerFromPoint returns a framework element peer");
                    Verify.IsFalse(ReferenceEquals(defaultPeer, toggleButtonPeer), "Default template: GetPeerFromPoint returns the toggle button's peer");
                    Verify.IsTrue(toggleButtonPeer?.Owner is ToggleButton, "Default template: the returned peer belongs to the ToggleButton");
                    Verify.IsTrue(ReferenceEquals(toggleButtonPeer?.Owner, FocusManager.GetFocusedElement(defaultExpander.XamlRoot)),
                        "Default template: GetPeerFromPoint focuses the toggle button");
                    Verify.IsTrue(defaultPeer.HasKeyboardFocus(), "Default template: focus follows the toggle button");
                });
            }
            finally
            {
                RunOnUIThreadChecked(() => { Content = null; });
                IdleSynchronizer.Wait();
            }
        }

        // Subscribes to Loaded before the element enters the tree (in the same UI-thread step), so the event cannot be missed.
        private void LoadAsContent(FrameworkElement element)
        {
            var loadedEvent = new ManualResetEvent(false);
            RoutedEventHandler onLoaded = (sender, args) => { loadedEvent.Set(); };
            RunOnUIThreadChecked(() =>
            {
                element.Loaded += onLoaded;
                Content = element;
            });
            bool loaded = loadedEvent.WaitOne(c_maxWaitDurationInMs);
            RunOnUIThreadChecked(() => { element.Loaded -= onLoaded; });
            Verify.IsTrue(loaded, "Element loaded");
            IdleSynchronizer.Wait();
        }

        private static string GetCurrentStateName(Control control, string groupName)
        {
            if (VisualTreeHelper.GetChildrenCount(control) == 0)
            {
                Verify.Fail("The control has no template root");
                return null;
            }
            var templateRoot = VisualTreeHelper.GetChild(control, 0) as FrameworkElement;
            if (templateRoot == null)
            {
                Verify.Fail("The control's template root is not a FrameworkElement");
                return null;
            }
            foreach (var group in VisualStateManager.GetVisualStateGroups(templateRoot))
            {
                if (group.Name == groupName)
                {
                    return group.CurrentState?.Name;
                }
            }
            Verify.Fail("Visual state group " + groupName + " not found");
            return null;
        }

        // Runs a test step on the UI thread. An unexpected exception is reported as a test failure instead of escaping the
        // UI thread and terminating the test host.
        private static void RunOnUIThreadChecked(Action action)
        {
            RunOnUIThread.Execute(() =>
            {
                try
                {
                    action();
                }
                catch (Exception e)
                {
                    // Also log the exception as a comment: a Verify.Fail message is not always shown in the TAEF console log.
                    Log.Comment("Unexpected exception on the UI thread: " + e);
                    Verify.Fail("Unexpected exception on the UI thread: " + e);
                }
            });
        }
    }
}
