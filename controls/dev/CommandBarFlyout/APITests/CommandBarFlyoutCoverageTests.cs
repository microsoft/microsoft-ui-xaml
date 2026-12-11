// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using MUXControlsTestApp.Utilities;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Threading;
using Microsoft.UI.Composition;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation.Provider;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Documents;
using Microsoft.UI.Xaml.Input;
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
            EnsureTestWindowIsMaximized();
            bool? capWasEnabled = SetTestFrameLabDimensionCap(false);

            try
            {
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
            }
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

        private static void EnsureTestWindowIsMaximized()
        {
            Microsoft.UI.Windowing.OverlappedPresenter presenter = null;
            RunOnUIThread.Execute(() =>
            {
                presenter = MUXControlsTestApp.App.CurrentWindow.AppWindow.Presenter as Microsoft.UI.Windowing.OverlappedPresenter;
                Verify.IsNotNull(presenter, "The test window uses an OverlappedPresenter.");
                if (presenter.State != Microsoft.UI.Windowing.OverlappedPresenterState.Maximized)
                {
                    presenter.Maximize();
                }
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() => Verify.AreEqual(Microsoft.UI.Windowing.OverlappedPresenterState.Maximized, presenter.State, "The test window is maximized."));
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
                _log.Add(Name + ":disconnected");
                Disconnected.Add(disconnectedTarget);
            }
        }
    }
}
