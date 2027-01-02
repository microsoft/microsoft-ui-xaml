// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using MUXControlsTestApp.Utilities;
using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using System.Runtime.InteropServices;
using System.Threading;
using Microsoft.UI.Composition;
using Microsoft.UI.Text;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation.Provider;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Documents;
using Microsoft.UI.Xaml.Hosting;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    [TestClass]
    public partial class CommandBarFlyoutCoverageTests : ApiTestBase
    {
        private const int NoCloseObservationWindowMs = 500;

        // Scenario: a CommandBarFlyout is open and one of its secondary commands is replaced (SecondaryCommands[0] = x) in four
        //     rounds: AppBarButton -> AppBarButton, AppBarButton -> AppBarToggleButton (checked, then unchecked again),
        //     unchecked AppBarToggleButton -> AppBarSeparator (checked and unchecked afterwards), and AppBarSeparator ->
        //     AppBarToggleButton -> AppBarButton.
        // Expected: the replaced element no longer closes the flyout when it is invoked (its Click/Checked/Unchecked handlers
        //     are detached), the replacement closes it when it is a button or toggle button (not for a separator), a sibling
        //     command stays wired, and the inner CommandBar receives every replacement at the same index.
        // Failure means: CommandBarFlyout's secondary VectorChanged handler (ItemChanged case) leaves stale close handlers on
        //     replaced commands, forgets to wire the new one, or breaks the commands that were not replaced.
        [TestMethod]
        public void VerifyReplacingSecondaryCommandWhileOpenRewiresCloseOnInvoke()
        {
            CommandBarFlyout flyout = null;
            Button target = null;
            AppBarButton original = null;
            AppBarButton sibling = null;

            RunOnUIThread.Execute(() =>
            {
                flyout = new CommandBarFlyout() { Placement = FlyoutPlacementMode.Right };
                flyout.PrimaryCommands.Add(new AppBarButton() { Icon = new SymbolIcon(Symbol.Cut) });
                original = new AppBarButton() { Label = "Original" };
                sibling = new AppBarButton() { Label = "Sibling" };
                flyout.SecondaryCommands.Add(original);
                flyout.SecondaryCommands.Add(sibling);

                target = new Button() { Content = "Click for flyout" };
                Content = target;
                Content.UpdateLayout();
            });

            // Round 1: AppBarButton -> AppBarButton.
            ShowFlyout(flyout, target);
            AppBarButton replacementButton = null;
            RunOnUIThread.Execute(() =>
            {
                replacementButton = new AppBarButton() { Label = "Replacement" };
                flyout.SecondaryCommands[0] = replacementButton;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var commandBar = FindCommandBar(target.XamlRoot);
                Verify.AreEqual(2, commandBar.SecondaryCommands.Count);
                Verify.AreSame(replacementButton, commandBar.SecondaryCommands[0], "The inner CommandBar sees the replacement at index 0.");
                Verify.AreSame(sibling, commandBar.SecondaryCommands[1], "The sibling keeps its position.");
            });
            ExpectFlyoutStaysOpen(flyout, () => InvokeButton(original), "Invoking the replaced AppBarButton");
            ExpectFlyoutCloses(flyout, () => InvokeButton(replacementButton), "Invoking the replacement AppBarButton");

            // Round 2: AppBarButton -> AppBarToggleButton.
            ShowFlyout(flyout, target);
            AppBarToggleButton replacementToggle = null;
            RunOnUIThread.Execute(() =>
            {
                replacementToggle = new AppBarToggleButton() { Label = "Toggle replacement" };
                flyout.SecondaryCommands[0] = replacementToggle;
            });
            IdleSynchronizer.Wait();

            ExpectFlyoutStaysOpen(flyout, () => InvokeButton(replacementButton), "Invoking the AppBarButton that was replaced by a toggle button");
            ExpectFlyoutCloses(flyout, () => ToggleButton(replacementToggle), "Checking the replacement AppBarToggleButton");
            RunOnUIThread.Execute(() => Verify.IsTrue(replacementToggle.IsChecked == true, "The toggle button was checked."));

            // The replacement is hooked for Unchecked as well, not only for Checked.
            ShowFlyout(flyout, target);
            ExpectFlyoutCloses(flyout, () => ToggleButton(replacementToggle), "Unchecking the replacement AppBarToggleButton");
            RunOnUIThread.Execute(() => Verify.IsTrue(replacementToggle.IsChecked == false, "The toggle button was unchecked."));

            // Round 3: UNCHECKED AppBarToggleButton -> AppBarSeparator (not a button: nothing is hooked up for it). Both the
            // Checked and the Unchecked transition of the replaced toggle button must be unhooked.
            ShowFlyout(flyout, target);
            AppBarSeparator separator = null;
            RunOnUIThread.Execute(() =>
            {
                separator = new AppBarSeparator();
                flyout.SecondaryCommands[0] = separator;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var commandBar = FindCommandBar(target.XamlRoot);
                Verify.AreSame(separator, commandBar.SecondaryCommands[0], "The inner CommandBar sees the separator at index 0.");
            });
            ExpectFlyoutStaysOpen(flyout, () => ToggleButton(replacementToggle), "Checking the AppBarToggleButton that was replaced by a separator");
            RunOnUIThread.Execute(() => Verify.IsTrue(replacementToggle.IsChecked == true, "The replaced toggle button was checked."));
            ExpectFlyoutStaysOpen(flyout, () => ToggleButton(replacementToggle), "Unchecking the AppBarToggleButton that was replaced by a separator");
            RunOnUIThread.Execute(() => Verify.IsTrue(replacementToggle.IsChecked == false, "The replaced toggle button was unchecked."));

            // Round 4: AppBarSeparator -> AppBarToggleButton -> AppBarButton. The toggle button that is replaced by a plain
            // button must be unhooked for Checked and Unchecked, and the plain button is hooked for Click.
            AppBarToggleButton transientToggle = null;
            AppBarButton finalButton = null;
            RunOnUIThread.Execute(() =>
            {
                transientToggle = new AppBarToggleButton() { Label = "Transient toggle" };
                finalButton = new AppBarButton() { Label = "Final replacement" };
                flyout.SecondaryCommands[0] = transientToggle;
                flyout.SecondaryCommands[0] = finalButton;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var commandBar = FindCommandBar(target.XamlRoot);
                Verify.AreEqual(2, commandBar.SecondaryCommands.Count);
                Verify.AreSame(finalButton, commandBar.SecondaryCommands[0], "The inner CommandBar sees the final button at index 0.");
            });
            ExpectFlyoutStaysOpen(flyout, () => ToggleButton(transientToggle), "Checking the AppBarToggleButton that was replaced by a button");
            ExpectFlyoutStaysOpen(flyout, () => ToggleButton(transientToggle), "Unchecking the AppBarToggleButton that was replaced by a button");
            RunOnUIThread.Execute(() => Verify.IsTrue(transientToggle.IsChecked == false, "The replaced toggle button was checked and unchecked."));
            ExpectFlyoutCloses(flyout, () => InvokeButton(finalButton), "Invoking the final replacement button");

            // The untouched sibling is still wired after all the replacements.
            ShowFlyout(flyout, target);
            ExpectFlyoutCloses(flyout, () => InvokeButton(sibling), "Invoking the untouched sibling command");
        }

        // Scenario: a CommandBarFlyout is open and an AppBarToggleButton is appended to its secondary commands; the toggle
        //     button is checked and unchecked; then the toggle button is removed again.
        // Expected: each Checked and Unchecked closes the flyout while the toggle button is a command; an appended plain button
        //     closes it when invoked; once either is removed it no longer closes the flyout (neither Click nor Checked nor
        //     Unchecked), the inner CommandBar drops it, and the remaining commands keep closing the flyout.
        // Failure means: CommandBarFlyout's secondary VectorChanged handler does not hook Checked/Unchecked of inserted toggle
        //     buttons (ItemInserted) or keeps handlers of removed commands (ItemRemoved).
        [TestMethod]
        public void VerifyInsertingAndRemovingSecondaryToggleButtonWhileOpenUpdatesCloseOnInvoke()
        {
            CommandBarFlyout flyout = null;
            Button target = null;
            AppBarButton first = null;
            AppBarToggleButton toggle = null;

            RunOnUIThread.Execute(() =>
            {
                flyout = new CommandBarFlyout() { Placement = FlyoutPlacementMode.Right };
                flyout.PrimaryCommands.Add(new AppBarButton() { Icon = new SymbolIcon(Symbol.Cut) });
                first = new AppBarButton() { Label = "First" };
                flyout.SecondaryCommands.Add(first);
                flyout.SecondaryCommands.Add(new AppBarButton() { Label = "Second" });
                toggle = new AppBarToggleButton() { Label = "Toggle" };

                target = new Button() { Content = "Click for flyout" };
                Content = target;
                Content.UpdateLayout();
            });

            ShowFlyout(flyout, target);
            RunOnUIThread.Execute(() => flyout.SecondaryCommands.Add(toggle));
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var commandBar = FindCommandBar(target.XamlRoot);
                Verify.AreEqual(3, commandBar.SecondaryCommands.Count);
                Verify.AreSame(toggle, commandBar.SecondaryCommands[2], "The inner CommandBar sees the appended toggle button.");
            });
            ExpectFlyoutCloses(flyout, () => ToggleButton(toggle), "Checking the inserted toggle button");
            RunOnUIThread.Execute(() => Verify.IsTrue(toggle.IsChecked == true, "The toggle button is checked."));

            ShowFlyout(flyout, target);
            ExpectFlyoutCloses(flyout, () => ToggleButton(toggle), "Unchecking the inserted toggle button");
            RunOnUIThread.Execute(() => Verify.IsTrue(toggle.IsChecked == false, "The toggle button is unchecked."));

            ShowFlyout(flyout, target);
            AppBarButton insertedButton = null;
            RunOnUIThread.Execute(() =>
            {
                insertedButton = new AppBarButton() { Label = "Inserted button" };
                flyout.SecondaryCommands.Add(insertedButton);
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                var commandBar = FindCommandBar(target.XamlRoot);
                Verify.AreEqual(4, commandBar.SecondaryCommands.Count);
                Verify.AreSame(insertedButton, commandBar.SecondaryCommands[3], "The inner CommandBar sees the appended button.");
            });
            ExpectFlyoutCloses(flyout, () => InvokeButton(insertedButton), "Invoking the inserted button");

            ShowFlyout(flyout, target);
            RunOnUIThread.Execute(() => flyout.SecondaryCommands.RemoveAt(3));
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() => Verify.AreEqual(3, FindCommandBar(target.XamlRoot).SecondaryCommands.Count));
            ExpectFlyoutStaysOpen(flyout, () => InvokeButton(insertedButton), "Invoking the removed button");

            RunOnUIThread.Execute(() => flyout.SecondaryCommands.RemoveAt(2));
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var commandBar = FindCommandBar(target.XamlRoot);
                Verify.AreEqual(2, commandBar.SecondaryCommands.Count);
                Verify.AreEqual(2, flyout.SecondaryCommands.Count);
            });
            ExpectFlyoutStaysOpen(flyout, () => ToggleButton(toggle), "Checking the removed toggle button");
            RunOnUIThread.Execute(() => Verify.IsTrue(toggle.IsChecked == true, "The removed toggle button was checked."));
            ExpectFlyoutStaysOpen(flyout, () => ToggleButton(toggle), "Unchecking the removed toggle button");
            RunOnUIThread.Execute(() => Verify.IsTrue(toggle.IsChecked == false, "The removed toggle button was unchecked."));
            ExpectFlyoutCloses(flyout, () => InvokeButton(first), "Invoking a command that was not removed");
        }

        // Scenario: an always-expanded CommandBarFlyout has the primary commands [enabled button, disabled button] and one
        //     secondary command. After it opens, the disabled button is enabled and the flyout is closed and opened again.
        // Expected: while the last primary command is disabled the screen-reader flow goes from the last FOCUSABLE primary
        //     command (the enabled button) to the first secondary command (FlowsTo/FlowsFrom) and the disabled button has no
        //     flow; after enabling it and reopening the flow starts at the now-focusable last button and the first button's
        //     flow is cleared.
        // Failure means: CommandBarFlyoutCommandBar::UpdateFlowsFromAndFlowsTo does not skip non-focusable trailing primary
        //     commands, or leaves stale FlowsTo links, so assistive technology reads the commands in the wrong order.
        [TestMethod]
        public void VerifyFlowsToSkipsNonFocusableTrailingPrimaryCommand()
        {
            CommandBarFlyout flyout = null;
            Button target = null;
            AppBarButton enabledPrimary = null;
            AppBarButton disabledPrimary = null;
            AppBarButton secondary = null;

            RunOnUIThread.Execute(() =>
            {
                flyout = new CommandBarFlyout() { Placement = FlyoutPlacementMode.Right, AlwaysExpanded = true };
                enabledPrimary = new AppBarButton() { Label = "Enabled", Icon = new SymbolIcon(Symbol.Cut) };
                disabledPrimary = new AppBarButton() { Label = "Disabled", Icon = new SymbolIcon(Symbol.Copy), IsEnabled = false };
                secondary = new AppBarButton() { Label = "Secondary" };
                flyout.PrimaryCommands.Add(enabledPrimary);
                flyout.PrimaryCommands.Add(disabledPrimary);
                flyout.SecondaryCommands.Add(secondary);

                target = new Button() { Content = "Click for flyout" };
                Content = target;
                Content.UpdateLayout();
            });

            ShowFlyout(flyout, target);
            RunOnUIThread.Execute(() =>
            {
                var commandBar = FindCommandBar(target.XamlRoot);
                Verify.IsTrue(commandBar.IsOpen, "An always-expanded flyout shows its secondary commands.");
                Verify.AreEqual(Visibility.Collapsed, FindMoreButton(commandBar).Visibility, "An always-expanded flyout has no overflow button.");

                var flowsTo = AutomationProperties.GetFlowsTo(enabledPrimary);
                Verify.AreEqual(1, flowsTo.Count);
                Verify.AreSame(secondary, flowsTo[0], "The enabled primary command flows to the first secondary command.");
                var flowsFrom = AutomationProperties.GetFlowsFrom(secondary);
                Verify.AreEqual(1, flowsFrom.Count);
                Verify.AreSame(enabledPrimary, flowsFrom[0], "The first secondary command flows from the last focusable primary command.");
                Verify.AreEqual(0, AutomationProperties.GetFlowsTo(disabledPrimary).Count, "A disabled command is not an end of the primary list.");

                disabledPrimary.IsEnabled = true;
            });
            CloseFlyout(flyout);

            ShowFlyout(flyout, target);
            RunOnUIThread.Execute(() =>
            {
                var flowsTo = AutomationProperties.GetFlowsTo(disabledPrimary);
                Verify.AreEqual(1, flowsTo.Count);
                Verify.AreSame(secondary, flowsTo[0], "Once enabled, the last primary command flows to the first secondary command.");
                Verify.AreEqual(0, AutomationProperties.GetFlowsTo(enabledPrimary).Count, "The previous end of the primary list no longer flows anywhere.");
                var flowsFrom = AutomationProperties.GetFlowsFrom(secondary);
                Verify.AreEqual(1, flowsFrom.Count);
                Verify.AreSame(disabledPrimary, flowsFrom[0]);
            });
            CloseFlyout(flyout);
        }

        // Scenario: two flyouts (one secondary command, so the overflow button is visible) with the primary commands [button,
        //     AppBarSeparator, button, Collapsed button]. In the first the
        //     separator is a plain one (IsTabStop=false). In the second, after the flyout is open, the buttons are made non-tab-stops
        //     and the separator the ONLY tab stop of the list, and the command list is refreshed by appending a Collapsed separator
        //     (which keeps two visible buttons against one collapsed button). (A separator that is a tab stop when it is appended
        //     cannot be used: EnsureTabStopUniqueness resets it while the first button already owns the tab stop.)
        // Expected: with the plain separator both visible buttons report the same SizeOfSet, which is the two buttons plus the
        //     MoreButton (collapsed commands and plain separators are not counted); the MoreButton reports the same SizeOfSet and
        //     is the last member of the set (PositionInSet == SizeOfSet). With the separator as
        //     the sole tab stop it keeps its tab stop, and both buttons still report the same SizeOfSet, at least that baseline and
        //     at most one more (the separator may or may not be counted).
        // Failure means: EnsureAutomationSetCountAndPosition miscounts the set (counts collapsed commands or plain separators) or
        //     assigns inconsistent SizeOfSet values when a separator is a tab stop; EnsureTabStopUniqueness clears a sole tab stop.
        // Deliberately not asserted: the separator's own SizeOfSet, and whether a tab-stop separator is counted (the code comment
        //     says separators are skipped only when IsTabStop is false but the code never counts one: possible product concern
        //     PC-3, so pinning either value would pin an unclear behaviour). PositionInSet is not asserted because the control
        //     never sets it for primary commands (only for the MoreButton), so there is no exact contract to check for a button.
        [TestMethod]
        public void VerifyPrimaryCommandSetSizeCountsOnlyVisibleCommandsWithTabStopSeparator()
        {
            var sizes = new Dictionary<bool, int[]>();
            int extraMembers = 0;

            foreach (bool separatorIsTabStop in new[] { false, true })
            {
                CommandBarFlyout flyout = null;
                Button target = null;
                AppBarButton firstButton = null;
                AppBarButton lastButton = null;
                AppBarSeparator separator = null;

                RunOnUIThread.Execute(() =>
                {
                    flyout = new CommandBarFlyout() { Placement = FlyoutPlacementMode.Right };
                    firstButton = new AppBarButton() { Label = "First", Icon = new SymbolIcon(Symbol.Cut) };
                    lastButton = new AppBarButton() { Label = "Last", Icon = new SymbolIcon(Symbol.Copy) };
                    separator = new AppBarSeparator();
                    flyout.PrimaryCommands.Add(firstButton);
                    flyout.PrimaryCommands.Add(separator);
                    flyout.PrimaryCommands.Add(lastButton);
                    flyout.PrimaryCommands.Add(new AppBarButton() { Label = "Hidden", Icon = new SymbolIcon(Symbol.Paste), Visibility = Visibility.Collapsed });
                    flyout.SecondaryCommands.Add(new AppBarButton() { Label = "Secondary" });

                    target = new Button() { Content = "Click for flyout" };
                    Content = target;
                    Content.UpdateLayout();
                });

                ShowFlyout(flyout, target);
                RunOnUIThread.Execute(() =>
                {
                    if (separatorIsTabStop)
                    {
                        // Make the separator the only tab stop of the (already created) command bar's list.
                        firstButton.IsTabStop = false;
                        lastButton.IsTabStop = false;
                        separator.IsTabStop = true;
                    }

                    // Appending a (collapsed, plain) separator refreshes the tab stops and the set sizes of the command bar without
                    // changing the number of visible commands: two visible buttons against one collapsed button.
                    flyout.PrimaryCommands.Add(new AppBarSeparator() { Visibility = Visibility.Collapsed });
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    // The MoreButton (the flyout has a secondary command) is the last member of the set.
                    var moreButton = FindMoreButton(FindCommandBar(target.XamlRoot));
                    Verify.AreEqual(Visibility.Visible, moreButton.Visibility, "A flyout with secondary commands shows the overflow button.");
                    extraMembers = 1;
                    sizes[separatorIsTabStop] = new[] { AutomationProperties.GetSizeOfSet(firstButton), AutomationProperties.GetSizeOfSet(lastButton) };
                    Verify.AreEqual(sizes[separatorIsTabStop][0], sizes[separatorIsTabStop][1], "Both visible buttons belong to the same set (separator tab stop: " + separatorIsTabStop + ").");
                    Verify.AreEqual(sizes[separatorIsTabStop][0], AutomationProperties.GetSizeOfSet(moreButton), "The MoreButton belongs to the same set as the buttons (separator tab stop: " + separatorIsTabStop + ").");
                    Verify.AreEqual(sizes[separatorIsTabStop][0], AutomationProperties.GetPositionInSet(moreButton), "The MoreButton is the last member of the set (separator tab stop: " + separatorIsTabStop + ").");
                    Verify.AreEqual(separatorIsTabStop, separator.IsTabStop, "The separator is a tab stop only when it is the sole tab stop (it is not cleared).");
                    Verify.AreEqual(!separatorIsTabStop, firstButton.IsTabStop, "The first button owns the tab stop only while the separator does not.");
                    Verify.IsFalse(lastButton.IsTabStop, "Only one command of the list is a tab stop.");
                });
                CloseFlyout(flyout);
            }

            Verify.AreEqual(2 + extraMembers, sizes[false][0], "Two visible buttons plus the MoreButton: the plain separator and the collapsed button are not counted.");
            Verify.IsGreaterThanOrEqual(sizes[true][0], sizes[false][0], "A tab-stop separator never shrinks the set.");
            Verify.IsLessThanOrEqual(sizes[true][0], sizes[false][0] + 1, "A tab-stop separator adds at most itself to the set.");
        }

        // Scenario: a flyout whose commands all have IsTabStop=false opens: primary [AppBarSeparator, button, button] and
        //     secondary [AppBarSeparator, button, button]; then a second flyout whose primary commands are [disabled button, enabled button].
        // Expected: exactly the first FOCUSABLE command of each list (the first button, not the separator; the enabled button,
        //     not the disabled one before it) becomes the tab stop.
        // Failure means: CommandBarFlyoutCommandBar::EnsureTabStopUniqueness gives the tab stop to a non-focusable command
        //     or to several commands, so Tab navigation into the flyout breaks.
        [TestMethod]
        public void VerifyFirstFocusableCommandBecomesTheTabStopWhenNoneHasOne()
        {
            CommandBarFlyout flyout = null;
            CommandBarFlyout disabledFlyout = null;
            Button target = null;
            AppBarSeparator primarySeparator = null;
            AppBarButton primary1 = null;
            AppBarButton primary2 = null;
            AppBarSeparator secondarySeparator = null;
            AppBarButton secondary1 = null;
            AppBarButton secondary2 = null;
            AppBarButton disabledFirst = null;
            AppBarButton enabledSecond = null;

            RunOnUIThread.Execute(() =>
            {
                flyout = new CommandBarFlyout() { Placement = FlyoutPlacementMode.Right };
                primarySeparator = new AppBarSeparator() { IsTabStop = false };
                primary1 = new AppBarButton() { Label = "Primary 1", Icon = new SymbolIcon(Symbol.Cut), IsTabStop = false };
                primary2 = new AppBarButton() { Label = "Primary 2", Icon = new SymbolIcon(Symbol.Copy), IsTabStop = false };
                secondarySeparator = new AppBarSeparator() { IsTabStop = false };
                secondary1 = new AppBarButton() { Label = "Secondary 1", IsTabStop = false };
                secondary2 = new AppBarButton() { Label = "Secondary 2", IsTabStop = false };
                flyout.PrimaryCommands.Add(primarySeparator);
                flyout.PrimaryCommands.Add(primary1);
                flyout.PrimaryCommands.Add(primary2);
                flyout.SecondaryCommands.Add(secondarySeparator);
                flyout.SecondaryCommands.Add(secondary1);
                flyout.SecondaryCommands.Add(secondary2);

                disabledFlyout = new CommandBarFlyout() { Placement = FlyoutPlacementMode.Right };
                disabledFirst = new AppBarButton() { Label = "Disabled", Icon = new SymbolIcon(Symbol.Cut), IsTabStop = false, IsEnabled = false };
                enabledSecond = new AppBarButton() { Label = "Enabled", Icon = new SymbolIcon(Symbol.Copy), IsTabStop = false };
                disabledFlyout.PrimaryCommands.Add(disabledFirst);
                disabledFlyout.PrimaryCommands.Add(enabledSecond);

                target = new Button() { Content = "Click for flyout" };
                Content = target;
                Content.UpdateLayout();
            });

            ShowFlyout(flyout, target);
            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(primarySeparator.IsTabStop, "A separator is not a focusable command and does not get the tab stop.");
                Verify.IsTrue(primary1.IsTabStop, "The first focusable primary command is the tab stop.");
                Verify.IsFalse(primary2.IsTabStop, "Only one primary command is a tab stop.");
                Verify.IsFalse(secondarySeparator.IsTabStop);
                Verify.IsTrue(secondary1.IsTabStop, "The first focusable secondary command is the tab stop.");
                Verify.IsFalse(secondary2.IsTabStop, "Only one secondary command is a tab stop.");
            });

            // Take every tab stop away after the flyout is open (including the overflow button's), then refresh the list by
            // appending a collapsed command: exactly the first focusable primary command becomes the tab stop again.
            RunOnUIThread.Execute(() =>
            {
                FindMoreButton(FindCommandBar(target.XamlRoot)).IsTabStop = false;
                primary1.IsTabStop = false;
                Verify.IsFalse(primary2.IsTabStop);
                // (IsTabStop=false: a collapsed command that kept the default IsTabStop=true would itself count as an existing tab stop.)
                flyout.PrimaryCommands.Add(new AppBarButton() { Label = "Hidden", Icon = new SymbolIcon(Symbol.Paste), Visibility = Visibility.Collapsed, IsTabStop = false });
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(primarySeparator.IsTabStop, "A separator still does not get the tab stop.");
                Verify.IsTrue(primary1.IsTabStop, "The first focusable primary command is the tab stop again.");
                Verify.IsFalse(primary2.IsTabStop, "Only one primary command becomes the tab stop.");
                Verify.IsFalse(FindMoreButton(FindCommandBar(target.XamlRoot)).IsTabStop, "The overflow button was not given the tab stop.");
            });
            CloseFlyout(flyout);

            ShowFlyout(disabledFlyout, target);
            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(disabledFirst.IsTabStop, "A disabled command is skipped: it does not get the tab stop.");
                Verify.IsTrue(enabledSecond.IsTabStop, "The first enabled command gets the tab stop instead.");
            });
            CloseFlyout(disabledFlyout);
        }

        // Scenario: a CommandBarFlyoutCommandBar in the tree gets SystemBackdrop A, then B, then null, then A again.
        // Expected: each backdrop is connected to two distinct targets when it is set (the bar and its overflow popup); replacing
        //     or clearing it disconnects each of the targets it was connected to exactly once, and the old backdrop is
        //     disconnected before the new one connects; nothing is disconnected twice or left connected; the property always
        //     reads back the last value.
        // Failure means: CommandBarFlyoutCommandBar::OnPropertyChanged leaks the old backdrop's targets, disconnects one target
        //     twice, or keeps stale backdrop links when SystemBackdrop is replaced or removed.
        // (The recording backdrop receives managed wrappers of the native backdrop-link targets. Their finalizer releases the
        //     native objects on the finalizer thread, which fail-fasts the test host in Microsoft.UI.Input.dll (0xC0000409) at
        //     the next garbage collection or class cleanup, so the wrappers are kept alive for the process lifetime.)
        [TestMethod]
        public void VerifySystemBackdropReplacementDisconnectsPreviousBackdrop()
        {
            var log = new List<string>();
            RecordingBackdrop backdropA = null;
            RecordingBackdrop backdropB = null;
            CommandBarFlyoutCommandBar commandBar = null;

            RunOnUIThread.Execute(() =>
            {
                backdropA = new RecordingBackdrop("A", log);
                backdropB = new RecordingBackdrop("B", log);
                commandBar = new CommandBarFlyoutCommandBar();
                Content = commandBar;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    commandBar.SystemBackdrop = backdropA;
                    Verify.AreSame(backdropA, commandBar.SystemBackdrop);
                    Verify.AreEqual("A:connected,A:connected", string.Join(",", log), "Setting a backdrop connects its two targets.");
                    Verify.AreEqual(2, backdropA.Connected.Distinct().Count(), "The two connected targets are different objects.");
                    Verify.AreEqual(0, backdropA.Disconnected.Count, "Nothing is disconnected yet.");
                    log.Clear();

                    commandBar.SystemBackdrop = backdropB;
                    Verify.AreSame(backdropB, commandBar.SystemBackdrop);
                    Verify.AreEqual("A:disconnected,A:disconnected,B:connected,B:connected", string.Join(",", log), "The old backdrop is disconnected before the new one connects.");
                    VerifyEveryConnectedTargetDisconnectedOnce(backdropA, 2);
                    Verify.AreEqual(2, backdropB.Connected.Distinct().Count());
                    Verify.AreEqual(0, backdropB.Disconnected.Count, "The new backdrop stays connected.");
                    log.Clear();

                    commandBar.SystemBackdrop = null;
                    Verify.IsNull(commandBar.SystemBackdrop);
                    Verify.AreEqual("B:disconnected,B:disconnected", string.Join(",", log), "Clearing the backdrop disconnects it.");
                    VerifyEveryConnectedTargetDisconnectedOnce(backdropB, 2);
                    VerifyEveryConnectedTargetDisconnectedOnce(backdropA, 2);
                    log.Clear();

                    commandBar.SystemBackdrop = backdropA;
                    Verify.AreSame(backdropA, commandBar.SystemBackdrop);
                    Verify.AreEqual("A:connected,A:connected", string.Join(",", log), "A backdrop can be set again after the previous one was cleared.");
                    Verify.AreEqual(4, backdropA.Connected.Count, "A was connected to two more targets.");
                    Verify.AreEqual(2, backdropA.Disconnected.Count, "A's second connection is not disconnected yet.");
                    VerifyEveryConnectedTargetDisconnectedOnce(backdropA, 2);

                    // Clearing the backdrop releases the backdrop links, so setting a backdrop again connects it to NEW targets
                    // (a fresh link per connect after a clear), never to the targets that were already disconnected.
                    for (int newTarget = 2; newTarget < 4; newTarget++)
                    {
                        for (int oldTarget = 0; oldTarget < 2; oldTarget++)
                        {
                            Verify.IsFalse(ReferenceEquals(backdropA.Connected[newTarget], backdropA.Connected[oldTarget]),
                                "Connect #" + newTarget + " after the clear reuses the target of connect #" + oldTarget + " from before the clear.");
                        }
                    }
                    Verify.IsFalse(ReferenceEquals(backdropA.Connected[2], backdropA.Connected[3]), "The two new targets are different objects.");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() => commandBar.SystemBackdrop = null);
                IdleSynchronizer.Wait();
            }
        }

        // Checks that the first `count` targets the backdrop was connected to were each disconnected exactly once, and that
        // nothing else was disconnected.
        private static void VerifyEveryConnectedTargetDisconnectedOnce(RecordingBackdrop backdrop, int count)
        {
            Verify.AreEqual(count, backdrop.Disconnected.Count, "Number of disconnects of " + backdrop.Name);
            for (int i = 0; i < count; i++)
            {
                object connectedTarget = backdrop.Connected[i];
                Verify.AreEqual(1, backdrop.Disconnected.Count(t => ReferenceEquals(t, connectedTarget)), "Connected target #" + i + " of " + backdrop.Name + " is disconnected exactly once.");
            }
        }

        // Scenario: a TextCommandBarFlyout is shown for a plain Button (not a text control), so it has no commands; then one
        //     is shown for the same Button after an Opening handler adds a primary command.
        // Expected: the first flyout opens and closes itself (Opened and Closed each raised once, IsOpen false) because it has
        //     nothing to show; the second one stays open.
        // Failure means: TextCommandBarFlyout's Opened handler no longer hides a flyout without commands, leaving a
        //     light-dismiss layer with no visible UI, or hides a flyout that has commands.
        [TestMethod]
        public void VerifyTextCommandBarFlyoutWithoutCommandsClosesItself()
        {
            TextCommandBarFlyout emptyFlyout = null;
            TextCommandBarFlyout flyoutWithCommand = null;
            Button target = null;
            var closed = new AutoResetEvent(false);
            int openedCount = 0;
            int closedCount = 0;
            EventHandler<object> onOpened = (s, a) => openedCount++;
            EventHandler<object> onClosed = (s, a) => { closedCount++; closed.Set(); };

            RunOnUIThread.Execute(() =>
            {
                emptyFlyout = new TextCommandBarFlyout();
                flyoutWithCommand = new TextCommandBarFlyout();
                flyoutWithCommand.Opening += (s, a) => flyoutWithCommand.PrimaryCommands.Add(new AppBarButton() { Label = "Custom" });
                target = new Button() { Content = "Not a text control" };
                Content = target;
                Content.UpdateLayout();

                emptyFlyout.Opened += onOpened;
                emptyFlyout.Closed += onClosed;
                emptyFlyout.ShowAt(target);
            });

            try
            {
                TestUtilities.WaitForEvent(closed);
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    emptyFlyout.Opened -= onOpened;
                    emptyFlyout.Closed -= onClosed;
                });
            }
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(1, openedCount, "The flyout opened once.");
                Verify.AreEqual(1, closedCount, "The flyout closed itself once.");
                Verify.IsFalse(emptyFlyout.IsOpen);
            });

            ShowFlyout(flyoutWithCommand, target);
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(flyoutWithCommand.IsOpen, "A TextCommandBarFlyout with a command stays open.");
                Verify.AreEqual(1, flyoutWithCommand.PrimaryCommands.Count);
            });
            CloseFlyout(flyoutWithCommand);
        }

        // Scenario: a TextCommandBarFlyout is shown for the overflow element of a RichTextBlock whose text does not fit in
        //     the RichTextBlock, in Standard show mode (so the flyout stays open with only its secondary Select All command);
        //     its Select All command is invoked.
        // Expected: the flyout offers Select All for the overflow (it delegates to its content source), invoking it selects
        //     all the text of the RichTextBlock, and the flyout closes. A RichTextBlockOverflow without a content source
        //     has no commands and closes itself.
        // Failure means: TextCommandBarFlyout::ExecuteSelectAllCommand does not forward Select All from a
        //     RichTextBlockOverflow to its content source.
        [TestMethod]
        public void VerifySelectAllOnRichTextBlockOverflowSelectsSourceText()
        {
            const string text = "This is a very, very long string that cannot possibly fit within the RichTextBlock's bounds, so it overflows.";
            RichTextBlock richTextBlock = null;
            RichTextBlockOverflow overflow = null;
            RichTextBlockOverflow orphanOverflow = null;
            TextCommandBarFlyout flyout = null;
            TextCommandBarFlyout orphanFlyout = null;

            RunOnUIThread.Execute(() =>
            {
                richTextBlock = new RichTextBlock() { Width = 100, Height = 50, IsTextSelectionEnabled = true };
                var paragraph = new Paragraph();
                paragraph.Inlines.Add(new Run() { Text = text });
                richTextBlock.Blocks.Add(paragraph);
                overflow = new RichTextBlockOverflow() { Width = 100, Height = 50 };
                richTextBlock.OverflowContentTarget = overflow;
                orphanOverflow = new RichTextBlockOverflow() { Width = 100, Height = 50 };

                var panel = new StackPanel();
                panel.Children.Add(richTextBlock);
                panel.Children.Add(overflow);
                panel.Children.Add(orphanOverflow);
                Content = panel;
                Content.UpdateLayout();

                flyout = new TextCommandBarFlyout();
                orphanFlyout = new TextCommandBarFlyout();
                Verify.AreEqual(string.Empty, richTextBlock.SelectedText);
            });
            IdleSynchronizer.Wait();

            ShowFlyout(flyout, overflow, FlyoutShowMode.Standard);
            AppBarButton selectAll = null;
            RunOnUIThread.Execute(() =>
            {
                selectAll = flyout.PrimaryCommands.Concat(flyout.SecondaryCommands).OfType<AppBarButton>()
                    .Single(b => b.Command is StandardUICommand c && c.Kind == StandardUICommandKind.SelectAll);
            });
            ExpectFlyoutCloses(flyout, () => InvokeButton(selectAll), "Invoking Select All");
            RunOnUIThread.Execute(() =>
            {
                // Selecting the whole RichTextBlock includes the paragraph mark after the last run.
                Verify.AreEqual(text, richTextBlock.SelectedText.TrimEnd('\r', '\n'), "Select All on the overflow selects the whole text of its RichTextBlock.");
            });

            var orphanClosed = new AutoResetEvent(false);
            EventHandler<object> onOrphanClosed = (s, a) => orphanClosed.Set();
            RunOnUIThread.Execute(() =>
            {
                orphanFlyout.Closed += onOrphanClosed;
                orphanFlyout.ShowAt(orphanOverflow);
            });
            try
            {
                TestUtilities.WaitForEvent(orphanClosed);
            }
            finally
            {
                RunOnUIThread.Execute(() => orphanFlyout.Closed -= onOrphanClosed);
            }
            RunOnUIThread.Execute(() => Verify.IsFalse(orphanFlyout.IsOpen, "An overflow without a content source has no commands to show."));
        }

        // Scenario: with the test window maximized and the test frame's lab-dimension cap (1024x664 page presenter) lifted, so
        //     the page content spans the whole window, an always-expanded CommandBarFlyout with no primary commands and eight
        //     secondary commands is shown for a Button anchored at the bottom edge of the content (the bottom of the display
        //     work area), and then one for a Button anchored at the top edge.
        // Expected: at the bottom the overflow popup cannot fit below its anchor and is placed above it (a TopEdgeAligned
        //     placement), the command bar is in the ExpandedUp expansion state and the ExpandedUpWithoutPrimaryCommands state; at
        //     the top it is placed below (BottomEdgeAligned) with ExpandedDown and ExpandedDownWithoutPrimaryCommands.
        // Failure means: CommandBarFlyoutCommandBar::UpdateVisualState does not follow the overflow popup's actual placement
        //     when there are no primary commands, so the overflow animates and clips in the wrong direction.
        // (Geometry is deterministic on any display: the precondition asserts that the bottom anchor touches the bottom of the
        //     XamlRoot, i.e. of the maximized window, which leaves no room below it but more than a screenful above; the cap is
        //     restored afterwards.)
        [TestMethod]
        public void VerifyOverflowDirectionFollowsPlacementWithoutPrimaryCommands()
        {
            var previousWindowState = EnsureTestWindowIsMaximized();
            bool? capWasEnabled = null;

            try
            {
                capWasEnabled = SetTestFrameLabDimensionCap(false);

                foreach (bool anchorAtBottom in new[] { true, false })
                {
                    CommandBarFlyout flyout = null;
                    Button target = null;

                    RunOnUIThread.Execute(() =>
                    {
                        flyout = new CommandBarFlyout() { Placement = FlyoutPlacementMode.Bottom, AlwaysExpanded = true };
                        for (int i = 0; i < 8; i++)
                        {
                            flyout.SecondaryCommands.Add(new AppBarButton() { Label = "Item " + i });
                        }

                        var grid = new Grid();
                        target = new Button()
                        {
                            Content = "Anchor",
                            HorizontalAlignment = HorizontalAlignment.Left,
                            VerticalAlignment = anchorAtBottom ? VerticalAlignment.Bottom : VerticalAlignment.Top
                        };
                        grid.Children.Add(target);
                        Content = grid;
                        Content.UpdateLayout();
                    });
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        var bounds = target.TransformToVisual(null).TransformBounds(new global::Windows.Foundation.Rect(0, 0, target.ActualWidth, target.ActualHeight));
                        double rootHeight = target.XamlRoot.Size.Height;
                        Log.Comment("Anchor bounds {0},{1} {2}x{3}; XamlRoot height {4}", bounds.X, bounds.Y, bounds.Width, bounds.Height, rootHeight);
                        if (anchorAtBottom)
                        {
                            Verify.IsGreaterThanOrEqual(bounds.Y + bounds.Height, rootHeight - 2, "Precondition: the anchor touches the bottom of the window.");
                        }
                        else
                        {
                            Verify.IsLessThanOrEqual(bounds.Y, 40.0, "Precondition: the anchor is at the top of the window content.");
                        }
                    });

                    ShowFlyout(flyout, target);
                    RunOnUIThread.Execute(() =>
                    {
                        var commandBar = FindCommandBar(target.XamlRoot);
                        Verify.IsTrue(commandBar.IsOpen);
                        Verify.AreEqual(0, commandBar.PrimaryCommands.Count);

                        var overflowPopup = TestUtilities.FindDescendents<Popup>(commandBar).Single(popup => popup.Name == "OverflowPopup");
                        var placement = overflowPopup.ActualPlacement;
                        var states = GetCurrentVisualStateNames(commandBar);
                        Log.Comment("Anchor at bottom: {0}; overflow placement: {1}; states: {2}", anchorAtBottom, placement, string.Join(",", states));

                        if (anchorAtBottom)
                        {
                            Verify.IsTrue(placement == PopupPlacementMode.TopEdgeAlignedLeft || placement == PopupPlacementMode.TopEdgeAlignedRight, "The overflow opens above its anchor.");
                            Verify.IsTrue(states.Contains("ExpandedUp"));
                            Verify.IsTrue(states.Contains("ExpandedUpWithoutPrimaryCommands"));
                            Verify.IsFalse(states.Contains("ExpandedDownWithoutPrimaryCommands"));
                        }
                        else
                        {
                            Verify.IsTrue(placement == PopupPlacementMode.BottomEdgeAlignedLeft || placement == PopupPlacementMode.BottomEdgeAlignedRight, "The overflow opens below its anchor.");
                            Verify.IsTrue(states.Contains("ExpandedDown"));
                            Verify.IsTrue(states.Contains("ExpandedDownWithoutPrimaryCommands"));
                            Verify.IsFalse(states.Contains("ExpandedUpWithoutPrimaryCommands"));
                        }
                    });
                    CloseFlyout(flyout);
                }
            }
            finally
            {
                if (capWasEnabled.HasValue)
                {
                    SetTestFrameLabDimensionCap(capWasEnabled.Value);
                }
                RestoreTestWindowState(previousWindowState);
            }
        }

        // Scenario: with system animations and the default style's expand animations on, the test window maximized and the
        //     test frame's lab-dimension cap lifted, a CommandBarFlyout with primary and secondary commands is shown for a Button
        //     anchored at the bottom edge of the content and its overflow is opened (CommandBar.IsOpen, like the "..." button).
        //     While it is open, a secondary command gets a longer label, which resizes the overflow.
        // Expected: the overflow opens above the primary commands (ExpandedUpWithPrimaryCommands) and the FlyoutPresenter has
        //     its shadow back; after the resize the FlyoutPresenter still has that same shadow.
        // Failure means: the shadow CommandBarFlyout removes for the expand animation is not put back when
        //     CommandBarFlyoutCommandBar::UpdateVisualState expands without that animation, so nothing shadows the flyout's
        //     bottom edge; or every later relayout replaces the shadow.
        [TestMethod]
        public void VerifyFlyoutShadowAfterOverflowExpandsUp()
        {
            const uint SPI_GETCLIENTAREAANIMATION = 0x1042;
            const uint SPI_SETCLIENTAREAANIMATION = 0x1043;
            const uint SPIF_SENDCHANGE = 0x2;

            var previousWindowState = EnsureTestWindowIsMaximized();
            bool? capWasEnabled = null;
            bool? disableLongAnimations = null;
            int originalAnimations = 0;
            bool animationsChanged = false;
            CommandBarFlyout flyout = null;
            Button target = null;
            AppBarButton secondaryCommand = null;
            CommandBarFlyoutCommandBar commandBar = null;
            FlyoutPresenter presenter = null;
            FrameworkElement overflowRoot = null;
            Shadow expandedShadow = null;
            double overflowWidth = 0;

            try
            {
                // The flyout only removes its shadow for the expand animation when system animations are on. Verify failures
                // only log in MUXControlsTestApp, so stop here rather than run, and later restore, with a guessed setting.
                bool read = SystemParametersInfoGet(SPI_GETCLIENTAREAANIMATION, 0, ref originalAnimations, 0);
                if (!read || !SystemParametersInfoSet(SPI_SETCLIENTAREAANIMATION, 0, new IntPtr(1), SPIF_SENDCHANGE))
                {
                    string message = $"SystemParametersInfo({(read ? "SPI_SETCLIENTAREAANIMATION" : "SPI_GETCLIENTAREAANIMATION")}) failed: {Marshal.GetLastWin32Error()}";
                    Verify.Fail(message);
                    throw new InvalidOperationException(message);
                }
                animationsChanged = true;
                Verify.IsTrue(new global::Windows.UI.ViewManagement.UISettings().AnimationsEnabled, "Precondition: system animations are on.");

                capWasEnabled = SetTestFrameLabDimensionCap(false);
                RunOnUIThread.Execute(() =>
                {
                    // The test app's long-animation overrides drop the expand storyboards.
                    disableLongAnimations = MUXControlsTestApp.App.DisableLongAnimations;
                    MUXControlsTestApp.App.DisableLongAnimations = false;

                    flyout = new CommandBarFlyout() { Placement = FlyoutPlacementMode.Bottom };
                    flyout.PrimaryCommands.Add(new AppBarButton() { Icon = new SymbolIcon(Symbol.Cut) });
                    flyout.PrimaryCommands.Add(new AppBarButton() { Icon = new SymbolIcon(Symbol.Copy) });
                    secondaryCommand = new AppBarButton() { Label = "Undo" };
                    flyout.SecondaryCommands.Add(secondaryCommand);
                    flyout.SecondaryCommands.Add(new AppBarButton() { Label = "Redo" });
                    flyout.SecondaryCommands.Add(new AppBarButton() { Label = "Select all" });

                    var grid = new Grid();
                    target = new Button() { Content = "Anchor", HorizontalAlignment = HorizontalAlignment.Left, VerticalAlignment = VerticalAlignment.Bottom };
                    grid.Children.Add(target);
                    Content = grid;
                    Content.UpdateLayout();
                });
                IdleSynchronizer.Wait();

                ShowFlyout(flyout, target);
                RunOnUIThread.Execute(() =>
                {
                    commandBar = FindCommandBar(target.XamlRoot);
                    presenter = VisualTreeHelper.GetOpenPopupsForXamlRoot(target.XamlRoot)
                        .SelectMany(popup => TestUtilities.FindDescendents<FlyoutPresenter>(popup)).Distinct().Single();
                    Verify.IsNotNull(presenter.Shadow, "The collapsed flyout has a shadow.");
                    commandBar.IsOpen = true;
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    var overflowPopup = TestUtilities.FindDescendents<Popup>(commandBar).Single(popup => popup.Name == "OverflowPopup");
                    var states = GetCurrentVisualStateNames(commandBar);
                    Log.Comment("Overflow placement: {0}; states: {1}", overflowPopup.ActualPlacement, string.Join(",", states));
                    Verify.IsTrue(overflowPopup.ActualPlacement == PopupPlacementMode.TopEdgeAlignedLeft || overflowPopup.ActualPlacement == PopupPlacementMode.TopEdgeAlignedRight,
                        "Precondition: the overflow opens above the primary commands.");
                    Verify.IsTrue(states.Contains("ExpandedUpWithPrimaryCommands"), "Precondition: the command bar is expanded up with primary commands.");
                    Verify.IsNotNull(presenter.Shadow, "The flyout expanded up has a shadow.");

                    expandedShadow = presenter.Shadow;
                    overflowRoot = (FrameworkElement)overflowPopup.Child;
                    overflowWidth = overflowRoot.ActualWidth;
                    secondaryCommand.Label = "Undo the last change to the document";
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Overflow width: {0} -> {1}", overflowWidth, overflowRoot.ActualWidth);
                    Verify.IsGreaterThan(overflowRoot.ActualWidth, overflowWidth, "Precondition: the open overflow was resized.");
                    Verify.AreSame(expandedShadow, presenter.Shadow, "Resizing the open overflow keeps the flyout's shadow.");
                });
            }
            finally
            {
                try
                {
                    try
                    {
                        bool isOpen = false;
                        if (flyout != null)
                        {
                            RunOnUIThread.Execute(() => isOpen = flyout.IsOpen);
                        }
                        if (isOpen)
                        {
                            CloseFlyout(flyout);
                        }
                    }
                    finally
                    {
                        if (disableLongAnimations.HasValue)
                        {
                            RunOnUIThread.Execute(() => MUXControlsTestApp.App.DisableLongAnimations = disableLongAnimations.Value);
                        }
                        if (capWasEnabled.HasValue)
                        {
                            SetTestFrameLabDimensionCap(capWasEnabled.Value);
                        }
                        RestoreTestWindowState(previousWindowState);
                    }
                }
                finally
                {
                    // Own scope, so a failing UI-thread cleanup above can't leave system animations on for later tests.
                    if (animationsChanged)
                    {
                        Verify.IsTrue(SystemParametersInfoSet(SPI_SETCLIENTAREAANIMATION, 0, new IntPtr(originalAnimations), SPIF_SENDCHANGE),
                            "The system animation setting is restored.");
                    }
                }
            }
        }

        // Scenario: two CommandBarFlyoutCommandBars with a primary and a secondary command get a SystemBackdrop before they are
        //     templated; on the second one the backdrop is cleared again before it enters the tree. Both are put in the tree
        //     and expanded (IsOpen = true, which opens the overflow popup).
        // Expected: the bar whose backdrop is still set hosts a backdrop placement visual in its primary-items backdrop root
        //     and, once expanded, in its overflow-popup backdrop root; the bar whose backdrop was cleared hosts neither.
        // Failure means: CommandBarFlyoutCommandBar::OnPropertyChanged keeps the backdrop links of a cleared SystemBackdrop,
        //     so the bar keeps showing (and later reconnects) a system backdrop the app removed.
        [TestMethod]
        public void VerifyClearedSystemBackdropLeavesNoBackdropVisual()
        {
            foreach (bool keepBackdrop in new[] { true, false })
            {
                var log = new List<string>();
                RecordingBackdrop backdrop = null;
                CommandBarFlyoutCommandBar commandBar = null;

                RunOnUIThread.Execute(() =>
                {
                    backdrop = new RecordingBackdrop(keepBackdrop ? "Kept" : "Cleared", log);
                    commandBar = new CommandBarFlyoutCommandBar();
                    commandBar.PrimaryCommands.Add(new AppBarButton() { Label = "Primary", Icon = new SymbolIcon(Symbol.Cut) });
                    commandBar.SecondaryCommands.Add(new AppBarButton() { Label = "Secondary" });
                    commandBar.SystemBackdrop = backdrop;
                    if (!keepBackdrop)
                    {
                        commandBar.SystemBackdrop = null;
                    }

                    Content = commandBar;
                    Content.UpdateLayout();
                });
                IdleSynchronizer.Wait();

                try
                {
                    RunOnUIThread.Execute(() =>
                    {
                        var primaryBackdropRoot = FindNamedDescendant<FrameworkElement>(commandBar, "PrimaryItemsSystemBackdropRoot");
                        Verify.AreEqual(keepBackdrop, ElementCompositionPreview.GetElementChildVisual(primaryBackdropRoot) != null,
                            "The primary items host a backdrop placement visual only while a SystemBackdrop is set (backdrop kept: " + keepBackdrop + ").");
                        commandBar.IsOpen = true;
                    });
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        Verify.IsTrue(commandBar.IsOpen, "The command bar is expanded.");
                        var overflowBackdropRoot = FindNamedDescendant<FrameworkElement>(commandBar, "OverflowPopupSystemBackdropRoot");
                        Verify.AreEqual(keepBackdrop, ElementCompositionPreview.GetElementChildVisual(overflowBackdropRoot) != null,
                            "The open overflow hosts a backdrop placement visual only while a SystemBackdrop is set (backdrop kept: " + keepBackdrop + ").");
                        Verify.AreEqual(keepBackdrop ? 2 : 0, backdrop.Connected.Count, "Only a backdrop that is still set is connected when the bar loads.");
                        commandBar.IsOpen = false;
                    });
                    IdleSynchronizer.Wait();
                }
                finally
                {
                    RunOnUIThread.Execute(() => commandBar.SystemBackdrop = null);
                    IdleSynchronizer.Wait();
                }
            }
        }

        // Scenario: CommandBarFlyoutCommandBars use an app template whose primary items area is empty (zero width), whose
        //     overflow content root is a fixed-size Border (120x40, then 200x60 with MaxWidth = 150) and whose MoreButton is
        //     declared with IsTabStop="True". The bars have no primary commands; their template settings are read while
        //     collapsed and while expanded.
        // Expected: the template settings describe the measured parts: ExpandedWidth is the overflow width capped by MaxWidth;
        //     because the collapsed (primary) width is zero the bar is always shown at its expanded width, so CurrentWidth equals
        //     ExpandedWidth and every width-expansion offset is 0 in both states; the open animation starts half the width to
        //     the left and the close animation ends one full width to the left; the overflow expands up by its full height
        //     (animations start half way) or down from the top of the bar (there are no primary commands); the clip rects
        //     cover the expanded width (overflow clip: its height + 2 for the border). The MoreButton of the template is not a
        //     tab stop once the bar is templated.
        // Failure means: CommandBarFlyoutCommandBar::UpdateTemplateSettings computes animation offsets or clips that do not
        //     match the template's parts (e.g. it animates a width change for a bar that has no collapsed width), or
        //     OnApplyTemplate leaves the MoreButton as an extra tab stop.
        [TestMethod]
        public void VerifyFlyoutTemplateSettingsDescribeCustomTemplateParts()
        {
            foreach (var shape in new[] { new { Width = 120.0, Height = 40.0, MaxWidth = double.PositiveInfinity }, new { Width = 200.0, Height = 60.0, MaxWidth = 150.0 } })
            {
                CommandBarFlyoutCommandBar commandBar = null;
                Exception templateException = null;
                double expectedWidth = Math.Min(shape.Width, shape.MaxWidth);

                RunOnUIThread.Execute(() =>
                {
                    try
                    {
                        commandBar = new CommandBarFlyoutCommandBar() { Template = CreateTemplateWithFixedOverflowSize(shape.Width, shape.Height) };
                        if (!double.IsInfinity(shape.MaxWidth))
                        {
                            commandBar.MaxWidth = shape.MaxWidth;
                        }
                        commandBar.SecondaryCommands.Add(new AppBarButton() { Label = "Secondary" });
                        Content = commandBar;
                        Content.UpdateLayout();
                    }
                    catch (Exception e)
                    {
                        templateException = e;
                    }
                });
                IdleSynchronizer.Wait();
                Verify.IsNull(templateException, "Templating the command bar with an app template does not throw: " + templateException);

                foreach (bool expanded in new[] { false, true })
                {
                    RunOnUIThread.Execute(() =>
                    {
                        commandBar.IsOpen = expanded;
                    });
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        string state = " (" + shape.Width + "x" + shape.Height + ", expanded: " + expanded + ")";
                        Verify.IsFalse(FindNamedDescendant<Button>(commandBar, "MoreButton").IsTabStop, "The template's MoreButton is not a tab stop" + state);

                        var settings = commandBar.FlyoutTemplateSettings;
                        Verify.AreEqual(expectedWidth, settings.ExpandedWidth, "ExpandedWidth" + state);
                        Verify.AreEqual(expectedWidth, settings.CurrentWidth, "A bar without a collapsed width is shown at its expanded width" + state);
                        Verify.AreEqual(0.0, settings.WidthExpansionDelta, "WidthExpansionDelta" + state);
                        Verify.AreEqual(0.0, settings.WidthExpansionAnimationStartPosition, "WidthExpansionAnimationStartPosition" + state);
                        Verify.AreEqual(0.0, settings.WidthExpansionAnimationEndPosition, "WidthExpansionAnimationEndPosition" + state);
                        Verify.AreEqual(0.0, settings.WidthExpansionMoreButtonAnimationStartPosition, "WidthExpansionMoreButtonAnimationStartPosition" + state);
                        Verify.AreEqual(0.0, settings.WidthExpansionMoreButtonAnimationEndPosition, "WidthExpansionMoreButtonAnimationEndPosition" + state);
                        Verify.AreEqual(-expectedWidth / 2, settings.OpenAnimationStartPosition, "OpenAnimationStartPosition" + state);
                        Verify.AreEqual(0.0, settings.OpenAnimationEndPosition, "OpenAnimationEndPosition" + state);
                        Verify.AreEqual(-expectedWidth, settings.CloseAnimationEndPosition, "CloseAnimationEndPosition" + state);

                        Verify.AreEqual(-shape.Height, settings.ExpandUpOverflowVerticalPosition, "ExpandUpOverflowVerticalPosition" + state);
                        Verify.AreEqual(shape.Height / 2, settings.ExpandUpAnimationStartPosition, "ExpandUpAnimationStartPosition" + state);
                        Verify.AreEqual(0.0, settings.ExpandUpAnimationEndPosition, "ExpandUpAnimationEndPosition" + state);
                        Verify.AreEqual(shape.Height, settings.ExpandUpAnimationHoldPosition, "ExpandUpAnimationHoldPosition" + state);
                        Verify.AreEqual(-shape.Height / 2, settings.ExpandDownAnimationStartPosition, "ExpandDownAnimationStartPosition" + state);
                        Verify.AreEqual(0.0, settings.ExpandDownAnimationEndPosition, "ExpandDownAnimationEndPosition" + state);
                        Verify.AreEqual(-shape.Height, settings.ExpandDownAnimationHoldPosition, "ExpandDownAnimationHoldPosition" + state);
                        Verify.AreEqual(0.0, settings.ExpandDownOverflowVerticalPosition, "Without primary commands the overflow expands down from the top" + state);

                        VerifyRect(new global::Windows.Foundation.Rect(0, 0, expectedWidth, 0), settings.ContentClipRect, "ContentClipRect" + state);
                        VerifyRect(new global::Windows.Foundation.Rect(0, 0, expectedWidth, shape.Height + 2), settings.OverflowContentClipRect, "OverflowContentClipRect" + state);
                    });
                }

                RunOnUIThread.Execute(() => commandBar.IsOpen = false);
                IdleSynchronizer.Wait();
            }
        }

        // Scenario: the attached property CommandBarFlyoutCommandBarAutomationProperties.ControlType (which the
        //     CommandBarFlyout styles use to make commands MenuItems) is read and set on a Button in the tree.
        // Expected: it defaults to Custom; setting it reads back through GetControlType and the DependencyProperty, and is
        //     forwarded to AutomationProperties.AutomationControlType, which the element's automation peer reports.
        // Failure means: the attached property does not store its value or does not forward it, so commands in a
        //     CommandBarFlyout report the wrong control type to assistive technology.
        [TestMethod]
        public void VerifyControlTypeAttachedPropertyIsForwardedToAutomation()
        {
            RunOnUIThread.Execute(() =>
            {
                var button = new Button() { Content = "Command" };
                Content = button;
                Content.UpdateLayout();

                Verify.AreEqual(AutomationControlType.Custom, CommandBarFlyoutCommandBarAutomationProperties.GetControlType(button), "The default control type is Custom.");

                foreach (var controlType in new[] { AutomationControlType.MenuItem, AutomationControlType.Menu })
                {
                    CommandBarFlyoutCommandBarAutomationProperties.SetControlType(button, controlType);
                    Verify.AreEqual(controlType, CommandBarFlyoutCommandBarAutomationProperties.GetControlType(button), "GetControlType reads back " + controlType);
                    Verify.AreEqual(controlType, (AutomationControlType)button.GetValue(CommandBarFlyoutCommandBarAutomationProperties.ControlTypeProperty), "The DependencyProperty holds " + controlType);
                    Verify.AreEqual(controlType, AutomationProperties.GetAutomationControlType(button), "The value is forwarded to AutomationProperties.AutomationControlType: " + controlType);
                    Verify.AreEqual(controlType, FrameworkElementAutomationPeer.CreatePeerForElement(button).GetAutomationControlType(), "The automation peer reports " + controlType);
                }
            });
        }

        // Scenario: a TextCommandBarFlyout for a RichEditBox whose document has typed (undoable) text. While the flyout opens an
        //     app moves the Undo command from the secondary to the primary commands and invokes it there; then it does the
        //     same with Redo, then with Select All.
        // Expected: each command executes on the RichEditBox (the typing is undone, then redone, then the whole document is
        //     selected) and, because it was executed from the primary commands, the flyout rebuilds its command set for the
        //     new text state: the moved command is back among the secondary commands, Redo is offered after Undo, Undo after
        //     Redo, and Copy after Select All.
        // Failure means: TextCommandBarFlyout's Execute*Command does not refresh the commands after a primary command ran, so
        //     the flyout keeps offering commands that no longer apply (or hides ones that now do).
        [TestMethod]
        public void VerifyTextCommandExecutedFromPrimaryCommandsRefreshesTheCommands()
        {
            const string typedText = "Typed";
            RichEditBox richEditBox = null;
            TextCommandBarFlyout flyout = null;

            RunOnUIThread.Execute(() =>
            {
                richEditBox = new RichEditBox() { Width = 300, Height = 100 };
                Content = richEditBox;
                Content.UpdateLayout();
                richEditBox.Document.Selection.TypeText(typedText);
                Verify.IsTrue(richEditBox.Document.CanUndo(), "Precondition: typing can be undone.");
                flyout = new TextCommandBarFlyout();
            });
            IdleSynchronizer.Wait();

            ExecuteTextCommandFromPrimaryCommands(flyout, richEditBox, StandardUICommandKind.Undo);
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(string.Empty, GetDocumentText(richEditBox), "Undo removed the typed text.");
                Verify.IsNotNull(FindCommand(flyout.SecondaryCommands, StandardUICommandKind.Redo), "Redo is offered after Undo ran.");
            });
            CloseFlyout(flyout);

            ExecuteTextCommandFromPrimaryCommands(flyout, richEditBox, StandardUICommandKind.Redo);
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(typedText, GetDocumentText(richEditBox), "Redo restored the typed text.");
                Verify.IsNotNull(FindCommand(flyout.SecondaryCommands, StandardUICommandKind.Undo), "Undo is offered again after Redo ran.");
            });
            CloseFlyout(flyout);

            RunOnUIThread.Execute(() =>
            {
                richEditBox.Document.Selection.SetRange(0, 0);
                Verify.AreEqual(0, richEditBox.Document.Selection.Length, "Precondition: nothing is selected.");
            });
            ExecuteTextCommandFromPrimaryCommands(flyout, richEditBox, StandardUICommandKind.SelectAll);
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(typedText, richEditBox.Document.Selection.Text.TrimEnd('\r', '\n'), "Select All selected the whole text.");
                Verify.IsNotNull(FindCommand(flyout.SecondaryCommands.Concat(flyout.PrimaryCommands), StandardUICommandKind.Copy), "Copy is offered once text is selected.");
            });
            CloseFlyout(flyout);
        }

        // Scenario: a TextCommandBarFlyout for a RichEditBox whose whole text is selected. While the flyout opens an app puts
        //     Copy into the primary commands and invokes it there; then Cut; then (with nothing selected) Paste.
        // Expected: Copy keeps the text and the rebuilt command set offers Paste (the clipboard now has text); Cut removes the
        //     text and the rebuilt set no longer offers Copy (nothing is selected) but still offers Paste; after Paste the
        //     command set is rebuilt as well (Paste is back where the flyout puts it, not among the primary commands).
        // Failure means: TextCommandBarFlyout::ExecuteCut/Copy/PasteCommand do not refresh the commands after running from the
        //     primary commands (the path touch input uses), so the flyout shows stale clipboard commands.
        [TestMethod]
        public void VerifyClipboardCommandExecutedFromPrimaryCommandsRefreshesTheCommands()
        {
            const string typedText = "Clipboard";
            RichEditBox richEditBox = null;
            TextCommandBarFlyout flyout = null;

            RunOnUIThread.Execute(() =>
            {
                richEditBox = new RichEditBox() { Width = 300, Height = 100 };
                Content = richEditBox;
                Content.UpdateLayout();
                richEditBox.Document.Selection.TypeText(typedText);
                richEditBox.Document.Selection.Expand(TextRangeUnit.Story);
                flyout = new TextCommandBarFlyout();
            });
            IdleSynchronizer.Wait();

            ExecuteTextCommandFromPrimaryCommands(flyout, richEditBox, StandardUICommandKind.Copy);
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(typedText, GetDocumentText(richEditBox), "Copy keeps the text.");
                Verify.IsNotNull(FindCommand(flyout.SecondaryCommands.Concat(flyout.PrimaryCommands), StandardUICommandKind.Paste), "Paste is offered once the clipboard has text.");
            });
            CloseFlyout(flyout);

            ExecuteTextCommandFromPrimaryCommands(flyout, richEditBox, StandardUICommandKind.Cut);
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(string.Empty, GetDocumentText(richEditBox), "Cut removed the selected text.");
                Verify.IsNull(FindCommand(flyout.SecondaryCommands.Concat(flyout.PrimaryCommands), StandardUICommandKind.Copy), "Copy is no longer offered: nothing is selected.");
                Verify.IsNotNull(FindCommand(flyout.SecondaryCommands.Concat(flyout.PrimaryCommands), StandardUICommandKind.Paste), "Paste is still offered.");
            });
            CloseFlyout(flyout);

            // (What the paste inserts depends on the system clipboard delivering its content to the app, which is not
            // deterministic on the test machines, so only the command refresh is checked for Paste.)
            ExecuteTextCommandFromPrimaryCommands(flyout, richEditBox, StandardUICommandKind.Paste);
            CloseFlyout(flyout);
        }

        // Scenario: a TextBox (spell checking off, so the system does not repopulate it) has app items in its proofing menu: a
        //     MenuFlyoutItem, a ToggleMenuFlyoutItem and a MenuFlyoutSubItem that contains another ToggleMenuFlyoutItem. A
        //     TextCommandBarFlyout is shown for it in Standard mode; then the nested toggle item is invoked, and in a second
        //     round the top-level toggle item.
        // Expected: the flyout offers the proofing menu as a secondary command and opens it automatically; invoking a toggle
        //     item of the proofing menu, also one inside a sub menu, toggles it and closes the TextCommandBarFlyout.
        // Failure means: TextCommandBarFlyout::UpdateButtons does not hook Click of ToggleMenuFlyoutItems or of items in
        //     proofing sub menus, so the text flyout stays open after the user picked a proofing option.
        [TestMethod]
        public void VerifyProofingMenuToggleItemsCloseTheTextCommandBarFlyout()
        {
            TextBox textBox = null;
            TextCommandBarFlyout flyout = null;
            MenuFlyout proofingMenu = null;
            ToggleMenuFlyoutItem topLevelToggle = null;
            ToggleMenuFlyoutItem nestedToggle = null;
            var proofingOpened = new AutoResetEvent(false);
            var proofingClosed = new AutoResetEvent(false);
            EventHandler<object> onProofingOpened = (s, a) => proofingOpened.Set();
            EventHandler<object> onProofingClosed = (s, a) => proofingClosed.Set();

            RunOnUIThread.Execute(() =>
            {
                textBox = new TextBox() { Text = "Some text", IsSpellCheckEnabled = false, Width = 300 };
                Content = textBox;
                Content.UpdateLayout();

                proofingMenu = textBox.ProofingMenuFlyout as MenuFlyout;
                Verify.IsNotNull(proofingMenu, "A TextBox has a proofing MenuFlyout.");
                proofingMenu.Opened += onProofingOpened;
                proofingMenu.Closed += onProofingClosed;
                topLevelToggle = new ToggleMenuFlyoutItem() { Text = "Top-level option" };
                nestedToggle = new ToggleMenuFlyoutItem() { Text = "Nested option" };
                var subItem = new MenuFlyoutSubItem() { Text = "More options" };
                subItem.Items.Add(nestedToggle);
                proofingMenu.Items.Add(new MenuFlyoutItem() { Text = "Suggestion" });
                proofingMenu.Items.Add(topLevelToggle);
                proofingMenu.Items.Add(subItem);

                flyout = new TextCommandBarFlyout();
            });
            IdleSynchronizer.Wait();

            try
            {
                foreach (var toggle in new[] { nestedToggle, topLevelToggle })
                {
                    proofingOpened.Reset();
                    proofingClosed.Reset();
                    ShowFlyout(flyout, textBox, FlyoutShowMode.Standard);
                    RunOnUIThread.Execute(() =>
                    {
                        var proofingButton = flyout.SecondaryCommands.OfType<AppBarButton>().SingleOrDefault(button => button.Flyout == proofingMenu);
                        Verify.IsNotNull(proofingButton, "The proofing menu is offered as a secondary command.");
                    });
                    Verify.IsTrue(proofingOpened.WaitOne(TestUtilities.DefaultWaitMs), "The proofing menu opens with the text flyout.");
                    IdleSynchronizer.Wait();

                    bool wasChecked = false;
                    RunOnUIThread.Execute(() => wasChecked = toggle.IsChecked);
                    ExpectFlyoutCloses(flyout, () => ((IToggleProvider)FrameworkElementAutomationPeer.CreatePeerForElement(toggle).GetPattern(PatternInterface.Toggle)).Toggle(), "Invoking the proofing toggle item '" + (toggle == nestedToggle ? "nested" : "top-level") + "'");
                    RunOnUIThread.Execute(() => Verify.AreEqual(!wasChecked, toggle.IsChecked, "The proofing toggle item was toggled."));
                    Verify.IsTrue(proofingClosed.WaitOne(TestUtilities.DefaultWaitMs), "The proofing menu closes with the text flyout.");
                    IdleSynchronizer.Wait();
                }
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    proofingMenu.Opened -= onProofingOpened;
                    proofingMenu.Closed -= onProofingClosed;
                    proofingMenu.Hide();
                    flyout.Hide();
                    proofingMenu.Items.Clear();
                });
                IdleSynchronizer.Wait();
            }
        }

        // Scenario: a secondary command of a CommandBarFlyout has a MenuFlyout with a plain item, a toggle item, a sub menu, a
        //     split item with an entry of its own, and an item that the app adds in the menu's Opening event. The flyout and the
        //     menu (and the sub menu, for its entries) are opened and one of these items is invoked, one per round. More
        //     rounds invoke the plain item while the app adds another command in its Click handler, while its menu is closed
        //     (like its keyboard accelerator does) after the app added another command, and in an always-expanded flyout. In the
        //     last round, the app has replaced the menu since the flyout was shown before.
        // Expected: every one of these items closes the whole flyout, same as a secondary command without a menu.
        // Failure means: CommandBarFlyout does not hook the items in the menus of its secondary commands, so the flyout just
        //     collapses to its primary commands, or stays fully expanded, after the user picked an item (issue 9761).
        [TestMethod]
        public void VerifyInvokingMenuItemOfSecondaryCommandClosesFlyout()
        {
            CommandBarFlyout flyout = null;
            Button target = null;
            AppBarButton menuButton = null;
            MenuFlyoutSubItem subItem = null;
            var items = new List<MenuFlyoutItem>();
            var itemNames = new[] { "plain item", "toggle item", "sub menu entry", "split item", "split item entry", "item added in Opening" };

            RunOnUIThread.Execute(() =>
            {
                items.Add(new MenuFlyoutItem());
                items.Add(new ToggleMenuFlyoutItem());
                items.Add(new MenuFlyoutItem());
                items.Add(new SplitMenuFlyoutItem());
                items.Add(new MenuFlyoutItem());
                items.Add(new MenuFlyoutItem());
                for (int i = 0; i < items.Count; i++)
                {
                    items[i].Text = itemNames[i];
                }

                subItem = new MenuFlyoutSubItem() { Text = "Sub menu" };
                subItem.Items.Add(items[2]);
                ((SplitMenuFlyoutItem)items[3]).Items.Add(items[4]);

                var menu = new MenuFlyout();
                menu.Items.Add(items[0]);
                menu.Items.Add(items[1]);
                menu.Items.Add(subItem);
                menu.Items.Add(items[3]);
                menu.Opening += (s, a) =>
                {
                    if (!menu.Items.Contains(items[5]))
                    {
                        menu.Items.Add(items[5]);
                    }
                };

                menuButton = new AppBarButton() { Label = "Menu", Flyout = menu };
                flyout = new CommandBarFlyout() { Placement = FlyoutPlacementMode.Right };
                flyout.PrimaryCommands.Add(new AppBarButton() { Icon = new SymbolIcon(Symbol.Cut) });
                flyout.SecondaryCommands.Add(menuButton);

                target = new Button() { Content = "Click for flyout" };
                Content = target;
                Content.UpdateLayout();
            });

            for (int i = 0; i < items.Count; i++)
            {
                FrameworkElement parentItem = i == 2 ? subItem : i == 4 ? items[3] : null;
                VerifyMenuItemClosesFlyout(items[i], itemNames[i], parentItem == null ? null : () => ExpandMenuItem(parentItem));
            }

            RoutedEventHandler addCommand = (s, a) => flyout.SecondaryCommands.Add(new AppBarButton() { Label = "Added" });
            RunOnUIThread.Execute(() => items[0].Click += addCommand);
            VerifyMenuItemClosesFlyout(items[0], "plain item that adds another command");

            RunOnUIThread.Execute(() => items[0].Click -= addCommand);
            ShowFlyout(flyout, target, FlyoutShowMode.Standard);
            RunOnUIThread.Execute(() => flyout.SecondaryCommands.Add(new AppBarButton() { Label = "Added" }));
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() => Verify.IsTrue(flyout.IsOpen && !menuButton.Flyout.IsOpen, "Precondition: the flyout is open and the menu is closed."));
            ExpectFlyoutCloses(flyout, () => InvokeMenuItem(items[0]), "Invoking an item of a closed menu after another command was added");
            EnsureFlyoutIsClosed(flyout);

            RunOnUIThread.Execute(() => flyout.AlwaysExpanded = true);
            VerifyMenuItemClosesFlyout(items[0], "plain item in an always-expanded flyout");

            MenuFlyoutItem replacementItem = null;
            RunOnUIThread.Execute(() =>
            {
                replacementItem = new MenuFlyoutItem() { Text = "Replacement" };
                var replacementMenu = new MenuFlyout();
                replacementMenu.Items.Add(replacementItem);
                menuButton.Flyout = replacementMenu;
            });
            VerifyMenuItemClosesFlyout(replacementItem, "item of a replaced menu");

            void VerifyMenuItemClosesFlyout(MenuFlyoutItem item, string name, Action actionWhileMenuIsOpen = null)
            {
                ShowFlyout(flyout, target, FlyoutShowMode.Standard);
                OpenMenu(menuButton);
                RunOnUIThread.Execute(() => actionWhileMenuIsOpen?.Invoke());
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() => Verify.IsTrue(flyout.IsOpen && menuButton.Flyout.IsOpen && item.IsLoaded, "Precondition: the flyout, the menu and the item are shown."));

                ExpectFlyoutCloses(flyout, () => InvokeMenuItem(item), "Invoking the " + name + " in the menu of a secondary command");
                EnsureFlyoutIsClosed(flyout);
            }
        }

        // Scenario: a CommandBarFlyout has a secondary command with a MenuFlyout and two primary commands, one with a MenuFlyout
        //     of its own and one that shares the menu of the secondary command. An item is invoked in the menu of each primary
        //     command. The menu of the secondary command is opened and dismissed without invoking an item, and its item is
        //     invoked while the flyout is closed. In an always-expanded flyout, the app then cancels the menu's Closing event
        //     while the item is invoked twice, and dismisses the menu afterwards. Last, the secondary command is removed from
        //     the open flyout and the item is invoked again.
        // Expected: the flyout stays open in all cases where it was open, and Closing is not raised while it is closed. The
        //     menu whose Closing event is canceled stays open as well.
        // Failure means: CommandBarFlyout closes when a menu merely closes, closes for primary commands, tries to close when it
        //     is not open, ignores that the app keeps the menu open, or keeps the handlers on the items of removed commands.
        [TestMethod]
        public void VerifyFlyoutStaysOpenWhenMenuOfSecondaryCommandDoesNotCloseIt()
        {
            CommandBarFlyout flyout = null;
            Button target = null;
            AppBarButton primaryButton = null;
            AppBarButton sharingPrimaryButton = null;
            AppBarButton secondaryButton = null;
            MenuFlyoutItem primaryItem = null;
            MenuFlyoutItem secondaryItem = null;

            RunOnUIThread.Execute(() =>
            {
                primaryItem = new MenuFlyoutItem() { Text = "Primary item" };
                var primaryMenu = new MenuFlyout();
                primaryMenu.Items.Add(primaryItem);
                primaryButton = new AppBarButton() { Icon = new SymbolIcon(Symbol.Cut), Flyout = primaryMenu };

                secondaryItem = new MenuFlyoutItem() { Text = "Secondary item" };
                var secondaryMenu = new MenuFlyout();
                secondaryMenu.Items.Add(secondaryItem);
                secondaryButton = new AppBarButton() { Label = "Menu", Flyout = secondaryMenu };
                sharingPrimaryButton = new AppBarButton() { Icon = new SymbolIcon(Symbol.Copy), Flyout = secondaryMenu };

                flyout = new CommandBarFlyout() { Placement = FlyoutPlacementMode.Right };
                flyout.PrimaryCommands.Add(primaryButton);
                flyout.PrimaryCommands.Add(sharingPrimaryButton);
                flyout.SecondaryCommands.Add(secondaryButton);
                flyout.SecondaryCommands.Add(new AppBarButton() { Label = "Other" });

                target = new Button() { Content = "Click for flyout" };
                Content = target;
                Content.UpdateLayout();
            });

            ShowFlyout(flyout, target, FlyoutShowMode.Standard);
            OpenMenu(primaryButton);
            ExpectFlyoutStaysOpen(flyout, () => InvokeMenuItem(primaryItem), "Invoking an item in the menu of a primary command");
            OpenMenu(sharingPrimaryButton);
            ExpectFlyoutStaysOpen(flyout, () => InvokeMenuItem(secondaryItem), "Invoking an item in the menu that a primary command shares with a secondary command");

            OpenMenu(secondaryButton);
            ExpectFlyoutStaysOpen(flyout, () => secondaryButton.Flyout.Hide(), "Dismissing the menu of a secondary command");
            CloseFlyout(flyout);

            RunOnUIThread.Execute(() =>
            {
                bool closingRaised = false;
                global::Windows.Foundation.TypedEventHandler<FlyoutBase, FlyoutBaseClosingEventArgs> onClosing = (s, a) => closingRaised = true;
                flyout.Closing += onClosing;
                InvokeMenuItem(secondaryItem);
                flyout.Closing -= onClosing;
                Verify.IsFalse(closingRaised, "Invoking the menu item while the flyout is closed does not raise Closing.");
            });

            RunOnUIThread.Execute(() => flyout.AlwaysExpanded = true);
            ShowFlyout(flyout, target, FlyoutShowMode.Standard);
            OpenMenu(secondaryButton);
            global::Windows.Foundation.TypedEventHandler<FlyoutBase, FlyoutBaseClosingEventArgs> onMenuClosing = (s, a) => a.Cancel = true;
            RunOnUIThread.Execute(() => secondaryButton.Flyout.Closing += onMenuClosing);
            for (int i = 0; i < 2; i++)
            {
                ExpectFlyoutStaysOpen(flyout, () => InvokeMenuItem(secondaryItem), "Invoking an item while the app cancels the menu's Closing event");
                RunOnUIThread.Execute(() => Verify.IsTrue(secondaryButton.Flyout.IsOpen, "The menu whose Closing event is canceled stays open."));
            }
            RunOnUIThread.Execute(() => secondaryButton.Flyout.Closing -= onMenuClosing);
            ExpectFlyoutStaysOpen(flyout, () => secondaryButton.Flyout.Hide(), "Dismissing the menu after the app kept it open");

            OpenMenu(secondaryButton);
            RunOnUIThread.Execute(() => flyout.SecondaryCommands.Remove(secondaryButton));
            IdleSynchronizer.Wait();
            ExpectFlyoutStaysOpen(flyout, () => InvokeMenuItem(secondaryItem), "Invoking the menu item of a removed command");
            CloseFlyout(flyout);
        }

        // Scenario: a CommandBarFlyout that was shown once and is closed shares the MenuFlyout of its secondary command with the
        //     app. The app shows the menu for a button of its own, and its Opened handler, which was attached first, releases
        //     the last reference to the flyout.
        // Expected: the flyout is destroyed right there, and the menu opens as usual.
        // Failure means: CommandBarFlyout's own Opened handler, which is still called for this event, uses the destroyed
        //     flyout. The test app then crashes.
        [TestMethod]
        public void VerifyMenuOpenedHandlerCanReleaseClosedFlyout()
        {
            VerifyMenuHandlerCanReleaseClosedFlyout(releaseInClick: false);
        }

        // Same as VerifyMenuOpenedHandlerCanReleaseClosedFlyout, but the app releases the flyout in the Click handler of the
        // menu item.
        [TestMethod]
        public void VerifyMenuItemClickHandlerCanReleaseClosedFlyout()
        {
            VerifyMenuHandlerCanReleaseClosedFlyout(releaseInClick: true);
        }

        private void VerifyMenuHandlerCanReleaseClosedFlyout(bool releaseInClick)
        {
            Button target = null;
            AppBarButton menuButton = null;
            MenuFlyout menu = null;
            MenuFlyoutItem item = null;
            IntPtr flyoutReference = IntPtr.Zero;
            int remainingReferences = -1;
            Action releaseFlyout = null;

            RunOnUIThread.Execute(() =>
            {
                item = new MenuFlyoutItem() { Text = "Item" };
                menu = new MenuFlyout();
                menu.Items.Add(item);

                releaseFlyout = () =>
                {
                    if (flyoutReference == IntPtr.Zero)
                    {
                        return;
                    }
                    remainingReferences = global::System.Runtime.InteropServices.Marshal.Release(flyoutReference);
                    flyoutReference = IntPtr.Zero;
                };
                if (releaseInClick)
                {
                    item.Click += (s, a) => releaseFlyout();
                }
                else
                {
                    menu.Opened += (s, a) => releaseFlyout();
                }

                menuButton = new AppBarButton() { Label = "Menu", Flyout = menu };
                target = new Button() { Content = "Click for flyout" };
                Content = target;
                Content.UpdateLayout();
            });

            flyoutReference = ShowAndCloseNewFlyout(menuButton, target);
            try
            {
                WaitUntilOnlyReference(flyoutReference);

                ShowFlyout(menu, target, FlyoutShowMode.Standard);
                if (releaseInClick)
                {
                    RunOnUIThread.Execute(() => InvokeMenuItem(item));
                    IdleSynchronizer.Wait();
                }

                Verify.AreEqual(0, remainingReferences, "The app's handler released the last reference to the flyout.");
                EnsureFlyoutIsClosed(menu);
            }
            finally
            {
                // Does nothing unless the test failed before its handler was called.
                RunOnUIThread.Execute(releaseFlyout);
            }
        }

        // Returns a reference to the native flyout. The managed wrapper stays behind in this method, so that it can be collected.
        [global::System.Runtime.CompilerServices.MethodImpl(global::System.Runtime.CompilerServices.MethodImplOptions.NoInlining)]
        private IntPtr ShowAndCloseNewFlyout(AppBarButton secondaryCommand, FrameworkElement target)
        {
            CommandBarFlyout flyout = null;
            IntPtr reference = IntPtr.Zero;

            RunOnUIThread.Execute(() =>
            {
                flyout = new CommandBarFlyout() { Placement = FlyoutPlacementMode.Right };
                flyout.PrimaryCommands.Add(new AppBarButton() { Icon = new SymbolIcon(Symbol.Cut) });
                flyout.SecondaryCommands.Add(secondaryCommand);
            });
            ShowFlyout(flyout, target, FlyoutShowMode.Standard);
            CloseFlyout(flyout);

            RunOnUIThread.Execute(() =>
            {
                var iidIUnknown = new Guid("00000000-0000-0000-C000-000000000046");
                int hr = ((WinRT.IWinRTObject)flyout).NativeObject.TryAs(iidIUnknown, out reference);
                Verify.AreEqual(0, hr, "IUnknown of the flyout");
            });
            return reference;
        }

        // Collects garbage until nothing but the given reference keeps the native object alive.
        private static void WaitUntilOnlyReference(IntPtr reference)
        {
            int references = 0;
            for (int attempt = 0; attempt < 20 && references != 1; attempt++)
            {
                GC.Collect();
                GC.WaitForPendingFinalizers();
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    global::System.Runtime.InteropServices.Marshal.AddRef(reference);
                    references = global::System.Runtime.InteropServices.Marshal.Release(reference);
                });
            }
            Verify.AreEqual(1, references, "Precondition: only the test holds the flyout.");
        }

        private static ControlTemplate CreateTemplateWithFixedOverflowSize(double width, double height)
        {
            return (ControlTemplate)XamlReader.Load(string.Format(CultureInfo.InvariantCulture,
                @"<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                                   xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                                   xmlns:primitives='using:Microsoft.UI.Xaml.Controls.Primitives'
                                   TargetType='primitives:CommandBarFlyoutCommandBar'>
                    <Grid>
                        <Grid x:Name='PrimaryItemsRoot' />
                        <Button x:Name='MoreButton' IsTabStop='True' Content='More' />
                        <Popup x:Name='OverflowPopup'>
                            <Grid x:Name='OverflowContentRoot'>
                                <Border Width='{0}' Height='{1}' />
                            </Grid>
                        </Popup>
                    </Grid>
                </ControlTemplate>", width, height));
        }

        // Opens the flyout for the target; while it opens, moves the command of the given kind (offered by the flyout in its
        // secondary or primary commands) to the end of the primary commands and adds a sentinel command; then invokes it there
        // and waits until idle. Verifies that the flyout stays open, that running the command rebuilt the command set (the
        // sentinel is gone, wherever the flyout originally placed the command) and, for a command that the flyout itself put
        // in the secondary commands, that the rebuilt command set has it back there instead of in the primary commands.
        private void ExecuteTextCommandFromPrimaryCommands(TextCommandBarFlyout flyout, FrameworkElement target, StandardUICommandKind kind)
        {
            string openingError = null;
            bool wasSecondary = false;
            AppBarButton sentinel = null;
            EventHandler<object> onOpening = (s, a) =>
            {
                // An exception escaping this handler would take down the test host: record the problem, verify on the test thread.
                var command = FindCommand(flyout.SecondaryCommands, kind);
                wasSecondary = command != null;
                if (wasSecondary)
                {
                    flyout.SecondaryCommands.Remove(command);
                    flyout.PrimaryCommands.Add(command);
                }
                else if (FindCommand(flyout.PrimaryCommands, kind) == null)
                {
                    openingError = kind + " is not offered by the flyout.";
                }
                sentinel = new AppBarButton() { Label = "Sentinel" };
                flyout.PrimaryCommands.Add(sentinel);
            };

            RunOnUIThread.Execute(() => flyout.Opening += onOpening);
            try
            {
                ShowFlyout(flyout, target);
            }
            finally
            {
                RunOnUIThread.Execute(() => flyout.Opening -= onOpening);
            }
            Verify.IsNull(openingError, "Precondition: " + openingError);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(sentinel != null && flyout.PrimaryCommands.Contains(sentinel), "Precondition: the sentinel command is a primary command.");
                InvokeButton(FindCommand(flyout.PrimaryCommands, kind));
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(flyout.IsOpen, "Running " + kind + " from the primary commands does not close the flyout.");
                Verify.IsFalse(flyout.PrimaryCommands.Contains(sentinel), "Running " + kind + " from the primary commands rebuilds the commands, removing the sentinel command.");
                if (wasSecondary)
                {
                    Verify.IsNull(FindCommand(flyout.PrimaryCommands, kind), kind + " is no longer a primary command after the commands were rebuilt.");
                }
            });
        }
        private static AppBarButton FindCommand(IEnumerable<ICommandBarElement> commands, StandardUICommandKind kind)
        {
            return commands.OfType<AppBarButton>().SingleOrDefault(button => button.Command is StandardUICommand c && c.Kind == kind);
        }

        private static string GetDocumentText(RichEditBox richEditBox)
        {
            richEditBox.Document.GetText(TextGetOptions.None, out string text);
            return text.TrimEnd('\r', '\n');
        }

        private static T FindNamedDescendant<T>(DependencyObject root, string name) where T : FrameworkElement
        {
            var element = TestUtilities.FindDescendents<T>(root).SingleOrDefault(e => e.Name == name);
            Verify.IsNotNull(element, "Template part " + name + " exists.");
            return element;
        }

        private static void VerifyRect(global::Windows.Foundation.Rect expected, global::Windows.Foundation.Rect actual, string message)
        {
            Verify.AreEqual(expected, actual, message);
        }

        // Turns the TestFrame's "inner frame in lab dimensions" cap (max 1024x664 for the page presenter) on or off and returns
        // its previous state (null if the toggle could not be found).
        private static bool? SetTestFrameLabDimensionCap(bool enabled)
        {
            bool? previous = null;
            RunOnUIThread.Execute(() =>
            {
                var frame = MUXControlsTestApp.App.CurrentWindow.Content as MUXControlsTestApp.TestFrame;
                Verify.IsNotNull(frame, "The test window hosts a TestFrame.");
                var toggle = TestUtilities.FindDescendents<ToggleButton>(frame).Single(button => button.Name == "InnerFrameInLabDimensions");
                previous = toggle.IsChecked == true;
                toggle.IsChecked = enabled;
            });
            IdleSynchronizer.Wait();
            return previous;
        }

        private static CommandBarFlyoutCommandBar FindCommandBar(XamlRoot xamlRoot)
        {
            return VisualTreeHelper.GetOpenPopupsForXamlRoot(xamlRoot)
                .SelectMany(popup => TestUtilities.FindDescendents<CommandBarFlyoutCommandBar>(popup))
                .Distinct()
                .Single();
        }

        private static List<string> GetCurrentVisualStateNames(FrameworkElement templateOwner)
        {
            var stateNames = new List<string>();
            var root = (FrameworkElement)VisualTreeHelper.GetChild(templateOwner, 0);
            foreach (var group in VisualStateManager.GetVisualStateGroups(root))
            {
                if (group.CurrentState != null)
                {
                    stateNames.Add(group.CurrentState.Name);
                }
            }
            return stateNames;
        }

        private static Button FindMoreButton(CommandBarFlyoutCommandBar commandBar)
        {
            return TestUtilities.FindDescendents<Button>(commandBar).Single(button => button.Name == "MoreButton");
        }

        private static void InvokeButton(AppBarButton button)
        {
            ((IInvokeProvider)new AppBarButtonAutomationPeer(button)).Invoke();
        }

        private static void ToggleButton(AppBarToggleButton button)
        {
            ((IToggleProvider)new AppBarToggleButtonAutomationPeer(button)).Toggle();
        }

        private static void InvokeMenuItem(MenuFlyoutItem item)
        {
            var peer = FrameworkElementAutomationPeer.CreatePeerForElement(item);
            if (item is ToggleMenuFlyoutItem)
            {
                ((IToggleProvider)peer.GetPattern(PatternInterface.Toggle)).Toggle();
            }
            else
            {
                ((IInvokeProvider)peer.GetPattern(PatternInterface.Invoke)).Invoke();
            }
        }

        private static void ExpandMenuItem(FrameworkElement item)
        {
            ((IExpandCollapseProvider)FrameworkElementAutomationPeer.CreatePeerForElement(item).GetPattern(PatternInterface.ExpandCollapse)).Expand();
        }

        // Opens the menu of a command in an open flyout, the way a click on the command does.
        private static void OpenMenu(AppBarButton button)
        {
            var opened = new AutoResetEvent(false);
            EventHandler<object> onOpened = (sender, args) => opened.Set();

            RunOnUIThread.Execute(() =>
            {
                button.Flyout.Opened += onOpened;
                InvokeButton(button);
            });

            try
            {
                TestUtilities.WaitForEvent(opened);
            }
            finally
            {
                RunOnUIThread.Execute(() => button.Flyout.Opened -= onOpened);
            }
            IdleSynchronizer.Wait();
        }

        // Verify failures do not end a test in this app, so a flyout that failed to close must not block the next round.
        private void EnsureFlyoutIsClosed(FlyoutBase flyout)
        {
            bool isOpen = false;
            RunOnUIThread.Execute(() => isOpen = flyout.IsOpen);
            if (isOpen)
            {
                CloseFlyout(flyout);
            }
        }

        // Maximizes the test window and returns its previous state (for RestoreTestWindowState).
        private static Microsoft.UI.Windowing.OverlappedPresenterState EnsureTestWindowIsMaximized()
        {
            Microsoft.UI.Windowing.OverlappedPresenter presenter = null;
            var previousState = Microsoft.UI.Windowing.OverlappedPresenterState.Maximized;
            RunOnUIThread.Execute(() =>
            {
                presenter = MUXControlsTestApp.App.CurrentWindow.AppWindow.Presenter as Microsoft.UI.Windowing.OverlappedPresenter;
                Verify.IsNotNull(presenter, "The test window uses an OverlappedPresenter.");
                previousState = presenter.State;
                if (previousState != Microsoft.UI.Windowing.OverlappedPresenterState.Maximized)
                {
                    presenter.Maximize();
                }
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() => Verify.AreEqual(Microsoft.UI.Windowing.OverlappedPresenterState.Maximized, presenter.State, "The test window is maximized."));
            return previousState;
        }

        private static void RestoreTestWindowState(Microsoft.UI.Windowing.OverlappedPresenterState previousState)
        {
            if (previousState == Microsoft.UI.Windowing.OverlappedPresenterState.Maximized)
            {
                return;
            }

            RunOnUIThread.Execute(() =>
            {
                var presenter = (Microsoft.UI.Windowing.OverlappedPresenter)MUXControlsTestApp.App.CurrentWindow.AppWindow.Presenter;
                if (previousState == Microsoft.UI.Windowing.OverlappedPresenterState.Minimized)
                {
                    presenter.Minimize();
                }
                else
                {
                    presenter.Restore();
                }
            });
            IdleSynchronizer.Wait();
        }

        private void ShowFlyout(FlyoutBase flyout, FrameworkElement target, FlyoutShowMode showMode = FlyoutShowMode.Transient)
        {
            Log.Comment("Opening flyout...");
            var opened = new AutoResetEvent(false);
            EventHandler<object> onOpened = (sender, args) => opened.Set();

            RunOnUIThread.Execute(() =>
            {
                flyout.Opened += onOpened;
                flyout.ShowAt(target, new FlyoutShowOptions { ShowMode = showMode });
            });

            try
            {
                TestUtilities.WaitForEvent(opened);
            }
            finally
            {
                RunOnUIThread.Execute(() => flyout.Opened -= onOpened);
            }
            IdleSynchronizer.Wait();
        }

        private void CloseFlyout(FlyoutBase flyout)
        {
            Log.Comment("Closing flyout...");
            var closed = new AutoResetEvent(false);
            EventHandler<object> onClosed = (sender, args) => closed.Set();

            RunOnUIThread.Execute(() =>
            {
                flyout.Closed += onClosed;
                flyout.Hide();
            });

            try
            {
                TestUtilities.WaitForEvent(closed);
            }
            finally
            {
                RunOnUIThread.Execute(() => flyout.Closed -= onClosed);
            }
            IdleSynchronizer.Wait();
        }

        private void ExpectFlyoutCloses(FlyoutBase flyout, Action action, string description)
        {
            Log.Comment(description + " should close the flyout.");
            var closed = new AutoResetEvent(false);
            EventHandler<object> onClosed = (sender, args) => closed.Set();

            RunOnUIThread.Execute(() =>
            {
                flyout.Closed += onClosed;
                action();
            });

            try
            {
                Verify.IsTrue(closed.WaitOne(TestUtilities.DefaultWaitMs), description + " should close the flyout.");
            }
            finally
            {
                RunOnUIThread.Execute(() => flyout.Closed -= onClosed);
            }
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() => Verify.IsFalse(flyout.IsOpen));
        }

        private void ExpectFlyoutStaysOpen(FlyoutBase flyout, Action action, string description)
        {
            Log.Comment(description + " should not close the flyout.");
            var closed = new AutoResetEvent(false);
            EventHandler<object> onClosed = (sender, args) => closed.Set();

            RunOnUIThread.Execute(() =>
            {
                flyout.Closed += onClosed;
                action();
            });

            try
            {
                Verify.IsFalse(closed.WaitOne(NoCloseObservationWindowMs), description + " should not close the flyout.");
            }
            finally
            {
                RunOnUIThread.Execute(() => flyout.Closed -= onClosed);
            }
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() => Verify.IsTrue(flyout.IsOpen, "The flyout is still open."));
        }

        [DllImport("user32.dll", EntryPoint = "SystemParametersInfoW", SetLastError = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        private static extern bool SystemParametersInfoGet(uint action, uint param, ref int value, uint winIni);

        [DllImport("user32.dll", EntryPoint = "SystemParametersInfoW", SetLastError = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        private static extern bool SystemParametersInfoSet(uint action, uint param, IntPtr value, uint winIni);

        private partial class RecordingBackdrop : SystemBackdrop
        {
            private readonly List<string> _log;

            public RecordingBackdrop(string name, List<string> log)
            {
                Name = name;
                _log = log;
            }

            public string Name { get; }

            public List<object> Connected { get; } = new List<object>();

            public List<object> Disconnected { get; } = new List<object>();

            // The targets are managed wrappers of native backdrop link targets. Their finalizer would release the native
            // objects on the finalizer thread, which crashes the test host (0xC0000409 in Microsoft.UI.Input.dll), so they are
            // kept alive for the lifetime of the test process.
            private static readonly List<object> s_keepAlive = new List<object>();

            protected override void OnTargetConnected(ICompositionSupportsSystemBackdrop connectedTarget, XamlRoot xamlRoot)
            {
                lock (s_keepAlive) { s_keepAlive.Add(connectedTarget); }
                _log.Add(Name + ":connected");
                Connected.Add(connectedTarget);
            }

            protected override void OnTargetDisconnected(ICompositionSupportsSystemBackdrop disconnectedTarget)
            {
                // A target can be disconnected without having been connected to this backdrop (e.g. a backdrop that is set
                // and cleared before the bar loads), so it can be a new wrapper: keep it alive as well.
                lock (s_keepAlive) { s_keepAlive.Add(disconnectedTarget); }
                _log.Add(Name + ":disconnected");
                Disconnected.Add(disconnectedTarget);
            }
        }
    }
}
