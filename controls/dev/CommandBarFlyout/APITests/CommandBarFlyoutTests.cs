// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using MUXControlsTestApp.Utilities;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Threading;
using Windows.Foundation.Metadata;
using Windows.System;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Media;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    [TestClass]
    public class CommandBarFlyoutTests : ApiTestBase
    {
        [TestMethod]
        [TestProperty("Description", "Verifies the CommandBarFlyout's default properties.")]
        public void VerifyFlyoutDefaultPropertyValues()
        {
            RunOnUIThread.Execute(() =>
            {
                CommandBarFlyout commandBarFlyout = new CommandBarFlyout();
                Verify.IsNotNull(commandBarFlyout);

                Verify.IsNotNull(commandBarFlyout.PrimaryCommands);
                Verify.AreEqual(0, commandBarFlyout.PrimaryCommands.Count);
                Verify.IsNotNull(commandBarFlyout.SecondaryCommands);
                Verify.AreEqual(0, commandBarFlyout.SecondaryCommands.Count);
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that setting commands on CommandBarFlyout causes them to propagate down to its CommandBar.")]
        public void VerifyFlyoutCommandsArePropagatedToTheCommandBar()
        {
            CommandBarFlyout commandBarFlyout = null;
            Button commandBarFlyoutTarget = null;

            SetupCommandBarFlyoutTest(out commandBarFlyout, out commandBarFlyoutTarget);
            OpenFlyout(commandBarFlyout, commandBarFlyoutTarget);

            RunOnUIThread.Execute(() =>
            {
                Popup flyoutPopup = VisualTreeHelper.GetOpenPopupsForXamlRoot(commandBarFlyout.XamlRoot).Last();
                CommandBar commandBar = TestUtilities.FindDescendents<CommandBar>(flyoutPopup).Single();

                Verify.AreEqual(commandBarFlyout.PrimaryCommands.Count, commandBar.PrimaryCommands.Count);

                for (int i = 0; i < commandBarFlyout.PrimaryCommands.Count; i++)
                {
                    Verify.AreEqual(commandBarFlyout.PrimaryCommands[i], commandBar.PrimaryCommands[i]);
                }

                Verify.AreEqual(commandBarFlyout.SecondaryCommands.Count, commandBar.SecondaryCommands.Count);

                for (int i = 0; i < commandBarFlyout.SecondaryCommands.Count; i++)
                {
                    Verify.AreEqual(commandBarFlyout.SecondaryCommands[i], commandBar.SecondaryCommands[i]);
                }
            });

            CloseFlyout(commandBarFlyout);
        }

        private enum CommandBarSizingOptions
        {
            PrimaryItemsLarger,
            SecondaryItemsLarger,
            SecondaryItemsMaxWidth,
            SecondaryItemsMaxHeight,
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that the overflow popup sizes itself to be the size of the main command bar if the primary items section width is larger than the secondary items section width.")]
        public void VerifyCommandBarSizingPrimaryItemsLarger()
        {
            VerifyCommandBarSizing(CommandBarSizingOptions.PrimaryItemsLarger);
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that the main command bar sizes itself to be the size of the overflow popup when open if the primary items section width is smaller than the secondary items section width.")]
        public void VerifyCommandBarSizingSecondaryItemsLarger()
        {
            VerifyCommandBarSizing(CommandBarSizingOptions.SecondaryItemsLarger);
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that the command bar and overflow popup do not size themselves to be larger than the max width if a very wide AppBarButton is present.")]
        public void VerifyCommandBarSizingSecondaryItemsMaxWidth()
        {
            VerifyCommandBarSizing(CommandBarSizingOptions.SecondaryItemsMaxWidth);
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that the overflow popup does not size itself to be larger than its max height if a sufficiently large number of AppBarButtons are present.")]
        public void VerifyCommandBarSizingSecondaryItemsMaxHeight()
        {
            VerifyCommandBarSizing(CommandBarSizingOptions.SecondaryItemsMaxHeight);
        }

        private void VerifyCommandBarSizing(CommandBarSizingOptions sizingOptions)
        {
            CommandBarFlyout commandBarFlyout = null;
            Button commandBarFlyoutTarget = null;

            SetupCommandBarFlyoutTest(out commandBarFlyout, out commandBarFlyoutTarget);

            RunOnUIThread.Execute(() =>
            {
                switch (sizingOptions)
                {
                    case CommandBarSizingOptions.SecondaryItemsLarger:
                        commandBarFlyout.SecondaryCommands.Add(new AppBarButton() { Label = "Item with a label wider than primary items" });
                        break;
                    case CommandBarSizingOptions.SecondaryItemsMaxWidth:
                        commandBarFlyout.SecondaryCommands.Add(new AppBarButton() { Label = "Item with a really really really long label that will not fit in the space provided" });
                        break;
                    case CommandBarSizingOptions.SecondaryItemsMaxHeight:
                        for (int i = 0; i < 20; i++)
                        {
                            commandBarFlyout.SecondaryCommands.Add(new AppBarButton() { Label = "Do another thing" });
                        }
                        break;
                }
            });

            OpenFlyout(commandBarFlyout, commandBarFlyoutTarget);

            CommandBar commandBar = null;

            RunOnUIThread.Execute(() =>
            {
                Popup flyoutPopup = VisualTreeHelper.GetOpenPopupsForXamlRoot(commandBarFlyout.XamlRoot).Last();
                commandBar = TestUtilities.FindDescendents<CommandBar>(flyoutPopup).Single();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                // Pre-RS5, CommandBarFlyouts always open expanded, so to put us in a known good state,
                // we'll collapse the flyout before we do anything else.
                commandBar.IsOpen = false;
            });

            IdleSynchronizer.Wait();

            double originalWidth = 0;
            double originalHeight = 0;

            RunOnUIThread.Execute(() =>
            {
                Popup flyoutPopup = VisualTreeHelper.GetOpenPopupsForXamlRoot(commandBar.XamlRoot).Last();
                commandBar = TestUtilities.FindDescendents<CommandBar>(flyoutPopup).Single();

                originalWidth = commandBar.ActualWidth;
                originalHeight = commandBar.ActualHeight;

                commandBar.IsOpen = true;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                CommandBarOverflowPresenter overflowPresenter = TestUtilities.FindDescendents<CommandBarOverflowPresenter>(commandBar).Single();

                if (sizingOptions == CommandBarSizingOptions.PrimaryItemsLarger ||
                    sizingOptions == CommandBarSizingOptions.SecondaryItemsMaxHeight)
                {
                    Verify.AreEqual(originalWidth, commandBar.ActualWidth);
                    Verify.AreEqual(originalWidth, overflowPresenter.ActualWidth);
                }
                else
                {
                    Verify.IsLessThan(originalWidth, commandBar.ActualWidth);
                    Verify.AreEqual(overflowPresenter.ActualWidth, commandBar.ActualWidth);
                }

                Verify.AreEqual(originalHeight, commandBar.ActualHeight);

                if (sizingOptions == CommandBarSizingOptions.SecondaryItemsMaxWidth)
                {
                    Verify.AreEqual(commandBar.MaxWidth, commandBar.ActualWidth);
                }
                else if (sizingOptions == CommandBarSizingOptions.SecondaryItemsMaxHeight)
                {
                    Verify.AreEqual(overflowPresenter.MaxHeight, overflowPresenter.ActualHeight);
                }

                commandBar.IsOpen = false;
            });

            IdleSynchronizer.Wait();
            CloseFlyout(commandBarFlyout);
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that the overflow popup does not size itself to be larger than its max height if a sufficiently large number of AppBarButtons are present.")]
        public void VerifyPrimaryCommandsCanOverflowToSecondaryItemsControl()
        {
            CommandBarFlyout flyout = null;
            Button flyoutTarget = null;

            RunOnUIThread.Execute(() =>
            {
                flyout = new CommandBarFlyout() { Placement = FlyoutPlacementMode.Right };

                flyout.PrimaryCommands.Add(new AppBarButton());
                flyout.PrimaryCommands.Add(new AppBarButton());
                flyout.PrimaryCommands.Add(new AppBarButton());
                flyout.PrimaryCommands.Add(new AppBarButton());
                flyout.PrimaryCommands.Add(new AppBarButton());
                flyout.PrimaryCommands.Add(new AppBarButton());
                flyout.PrimaryCommands.Add(new AppBarButton());
                flyout.PrimaryCommands.Add(new AppBarButton());
                flyout.PrimaryCommands.Add(new AppBarButton());
                flyout.PrimaryCommands.Add(new AppBarButton());
                flyout.PrimaryCommands.Add(new AppBarButton());
                flyout.PrimaryCommands.Add(new AppBarButton());
                flyout.PrimaryCommands.Add(new AppBarButton());
                flyout.PrimaryCommands.Add(new AppBarButton());
                flyout.PrimaryCommands.Add(new AppBarButton());
                flyout.PrimaryCommands.Add(new AppBarButton());
                flyout.PrimaryCommands.Add(new AppBarButton());
                flyout.PrimaryCommands.Add(new AppBarButton());
                flyout.PrimaryCommands.Add(new AppBarButton());
                flyout.PrimaryCommands.Add(new AppBarButton());

                flyout.SecondaryCommands.Add(new AppBarButton() { Label = "Item 21" });
                flyout.SecondaryCommands.Add(new AppBarButton() { Label = "Item 22" });
                flyout.SecondaryCommands.Add(new AppBarButton() { Label = "Item 23" });
                flyout.SecondaryCommands.Add(new AppBarButton() { Label = "Item 24" });
                flyout.SecondaryCommands.Add(new AppBarButton() { Label = "Item 25" });

                flyoutTarget = new Button() { Content = "Click for flyout" };
                Content = flyoutTarget;
                Content.UpdateLayout();
            });

            OpenFlyout(flyout, flyoutTarget);

            RunOnUIThread.Execute(() =>
            {
                Popup flyoutPopup = VisualTreeHelper.GetOpenPopupsForXamlRoot(flyoutTarget.XamlRoot).Last();
                CommandBar commandBar = TestUtilities.FindDescendents<CommandBar>(flyoutPopup).Single();

                IList<ItemsControl> itemsControls = TestUtilities.FindDescendents<ItemsControl>(commandBar);

                Log.Comment("We expect there to be 2 ItemsControls inside the CommandBar; {0} were found.", itemsControls.Count);
                Verify.AreEqual(2, itemsControls.Count);

                ItemsControl primaryItemsControl = itemsControls[0];
                ItemsControl secondaryItemsControl = itemsControls[1];

                Log.Comment("We expect there to be 9 items located inside the primary ItemsControl; {0} were found.", primaryItemsControl.Items.Count);
                Verify.AreEqual(9, primaryItemsControl.Items.Count);
                Log.Comment("We expect there to be 17 items located inside the secondary ItemsControl (16 + autogenerated separator); {0} were found.", secondaryItemsControl.Items.Count);
                Verify.AreEqual(17, secondaryItemsControl.Items.Count);
            });

            CloseFlyout(flyout);
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that labels cause primary commmands to be wider than without, and to have their labels be visible.")]
        public void VerifyPrimaryCommandLabelsAffectLayout()
        {
            CommandBarFlyout flyout = null;
            Button flyoutTarget = null;
            AppBarButton button1 = null;
            AppBarButton button2 = null;

            RunOnUIThread.Execute(() =>
            {
                flyout = new CommandBarFlyout() { Placement = FlyoutPlacementMode.Right };

                button1 = new AppBarButton();
                button2 = new AppBarButton();

                flyout.PrimaryCommands.Add(button1);
                flyout.PrimaryCommands.Add(button2);

                flyoutTarget = new Button() { Content = "Click for flyout" };
                Content = flyoutTarget;
                Content.UpdateLayout();
            });

            OpenFlyout(flyout, flyoutTarget);

            double originalWidth = 0;
            double originalHeight = 0;

            CommandBar commandBar = null;
            TextBlock button1TextLabel = null;
            TextBlock button2TextLabel = null;

            RunOnUIThread.Execute(() =>
            {
                button1TextLabel = TestUtilities.FindDescendents<TextBlock>(button1).Where(textBlock => textBlock.Name == "TextLabel").Single();
                button2TextLabel = TestUtilities.FindDescendents<TextBlock>(button2).Where(textBlock => textBlock.Name == "TextLabel").Single();

                Log.Comment("We expect the TextLabel template parts to be collapsed when the Label property is empty.");
                Verify.AreEqual(Visibility.Collapsed, button1TextLabel.Visibility);
                Verify.AreEqual(Visibility.Collapsed, button2TextLabel.Visibility);

                Popup flyoutPopup = VisualTreeHelper.GetOpenPopupsForXamlRoot(flyoutTarget.XamlRoot).Last();
                commandBar = TestUtilities.FindDescendents<CommandBar>(flyoutPopup).Single();

                originalWidth = commandBar.ActualWidth;
                originalHeight = commandBar.ActualHeight;
            });

            CloseFlyout(flyout);

            RunOnUIThread.Execute(() =>
            {
                button1.Label = "Item 1";
            });

            OpenFlyout(flyout, flyoutTarget);

            double finalWidth = 0;
            double finalHeight = 0;

            RunOnUIThread.Execute(() =>
            {
                Log.Comment("We expect the TextLabel template parts to be visible when the Label property is set.");
                Verify.AreEqual(Visibility.Visible, button1TextLabel.Visibility);
                Verify.AreEqual(Visibility.Visible, button2TextLabel.Visibility);

                finalWidth = commandBar.ActualWidth;
                finalHeight = commandBar.ActualHeight;

                Log.Comment("We also expect the width and height of the AppBarButtons to be larger when the Label property is set on at least one primary command.");
                Verify.IsGreaterThan(finalWidth, originalWidth);
                Verify.IsGreaterThan(finalHeight, originalHeight);
            });

            CloseFlyout(flyout);

            RunOnUIThread.Execute(() =>
            {
                button2.Label = "Item 2";
            });

            OpenFlyout(flyout, flyoutTarget);

            RunOnUIThread.Execute(() =>
            {
                Log.Comment("Having all labels set should not make things any wider or taller than only some labels set.");
                Verify.AreEqual(Math.Round(finalWidth), Math.Round(commandBar.ActualWidth));
                Verify.AreEqual(Math.Round(finalHeight), Math.Round(commandBar.ActualHeight));
            });

            CloseFlyout(flyout);
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that CommandBarFlyoutCommandBar can set its SystemBackdrop without being parented to the tree.")]
        public void VerifyDisconnectedFlyoutCommandBar()
        {
            CommandBarFlyoutCommandBar cbfcb = null;
            DesktopAcrylicBackdrop dba = null;

            RunOnUIThread.Execute(() =>
            {
                cbfcb = new CommandBarFlyoutCommandBar();
                dba = new DesktopAcrylicBackdrop();

                // cbfcb isn't in the tree yet. Setting this shouldn't crash. The parser will do this (set properties before inserting into tree).
                cbfcb.SystemBackdrop = dba;

                // dbfcb shouldn't crash when it's destroyed.
                cbfcb = null;
                GC.Collect();
                GC.WaitForPendingFinalizers();
                GC.Collect();
            });

            IdleSynchronizer.Wait();
        }

        [TestMethod]
        public void LifecycleRegression_HideBeforeOpenedAndReopen()
        {
            SetupCommandBarFlyoutTest(out CommandBarFlyout flyout, out Button target);
            IdleSynchronizer.Wait();
            int openedCount = 0;
            int closedCount = 0;

            using (var closedEvent = new AutoResetEvent(false))
            {
                RunOnUIThread.Execute(() =>
                {
                    flyout.Opened += (sender, args) => ++openedCount;
                    flyout.Closed += (sender, args) =>
                    {
                        ++closedCount;
                        closedEvent.Set();
                    };
                    Verify.IsTrue(target.Focus(FocusState.Keyboard));
                    flyout.ShowAt(target, new FlyoutShowOptions { ShowMode = FlyoutShowMode.Standard });
                    Verify.AreEqual(1, VisualTreeHelper.GetOpenPopupsForXamlRoot(target.XamlRoot).Count);
                    flyout.Hide();
                });

                TestUtilities.WaitForEvent(closedEvent);
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(0, openedCount);
                    Verify.AreEqual(1, closedCount);
                    Verify.AreEqual(0, VisualTreeHelper.GetOpenPopupsForXamlRoot(target.XamlRoot).Count);
                    Verify.AreEqual(target, FocusManager.GetFocusedElement(target.XamlRoot));
                });

                OpenFlyout(flyout, target);
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(1, openedCount);
                    Verify.AreEqual(1, closedCount);
                    Verify.IsTrue(((FrameworkElement)flyout.PrimaryCommands[0]).IsLoaded);
                });
                CloseFlyout(flyout);
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(1, openedCount);
                    Verify.AreEqual(2, closedCount);
                    Verify.AreEqual(0, VisualTreeHelper.GetOpenPopupsForXamlRoot(target.XamlRoot).Count);
                });
            }
        }

        [TestMethod]
        public void LifecycleRegression_ReplacementCommandReceivesFocusAndInvokesAfterReopen()
        {
            SetupCommandBarFlyoutTest(out CommandBarFlyout flyout, out Button target);
            OpenFlyout(flyout, target);
            CloseFlyout(flyout);

            AppBarButton replacement = null;
            using (var opened = new AutoResetEvent(false))
            using (var invoked = new AutoResetEvent(false))
            {
                RunOnUIThread.Execute(() =>
                {
                    replacement = new AppBarButton { Label = "Replacement command", Icon = new SymbolIcon(Symbol.Accept) };
                    replacement.Click += (sender, args) =>
                    {
                        target.Content = "Replacement executed";
                        invoked.Set();
                    };
                    flyout.PrimaryCommands.Clear();
                    flyout.PrimaryCommands.Add(replacement);
                    flyout.Opened += (sender, args) => opened.Set();
                    flyout.ShowAt(target, new FlyoutShowOptions { ShowMode = FlyoutShowMode.Standard });
                });
                Verify.IsTrue(opened.WaitOne(TimeSpan.FromSeconds(5)), "The flyout should reopen with the replacement command.");
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(replacement, FocusManager.GetFocusedElement(target.XamlRoot),
                        "Standard-mode re-entry should focus the current first command, not a detached command.");
                    var peer = Microsoft.UI.Xaml.Automation.Peers.FrameworkElementAutomationPeer.CreatePeerForElement(replacement);
                    var invoke = peer.GetPattern(Microsoft.UI.Xaml.Automation.Peers.PatternInterface.Invoke)
                        as Microsoft.UI.Xaml.Automation.Provider.IInvokeProvider;
                    Verify.IsNotNull(invoke);
                    invoke.Invoke();
                });
                Verify.IsTrue(invoked.WaitOne(TimeSpan.FromSeconds(5)), "The replacement command should remain invokable.");
                RunOnUIThread.Execute(() => Verify.AreEqual("Replacement executed", target.Content));
                CloseFlyout(flyout);
            }
        }

        private void SetupCommandBarFlyoutTest(out CommandBarFlyout flyout, out Button flyoutTarget)
        {
            CommandBarFlyout commandBarFlyout = null;
            Button commandBarFlyoutTarget = null;

            RunOnUIThread.Execute(() =>
            {
                commandBarFlyout = new CommandBarFlyout() { Placement = FlyoutPlacementMode.Right };

                commandBarFlyout.PrimaryCommands.Add(new AppBarButton() { Icon = new SymbolIcon(Symbol.Cut) });
                commandBarFlyout.PrimaryCommands.Add(new AppBarButton() { Icon = new SymbolIcon(Symbol.Copy) });
                commandBarFlyout.PrimaryCommands.Add(new AppBarButton() { Icon = new SymbolIcon(Symbol.Paste) });
                commandBarFlyout.PrimaryCommands.Add(new AppBarButton() { Icon = new SymbolIcon(Symbol.Bold) });
                commandBarFlyout.PrimaryCommands.Add(new AppBarButton() { Icon = new SymbolIcon(Symbol.Italic) });
                commandBarFlyout.PrimaryCommands.Add(new AppBarButton() { Icon = new SymbolIcon(Symbol.Underline) });

                AppBarButton undoButton = new AppBarButton() { Label = "Undo", Icon = new SymbolIcon(Symbol.Undo) };
                commandBarFlyout.SecondaryCommands.Add(undoButton);
                AppBarButton redoButton = new AppBarButton() { Label = "Redo", Icon = new SymbolIcon(Symbol.Redo) };
                commandBarFlyout.SecondaryCommands.Add(redoButton);
                AppBarButton selectAllButton = new AppBarButton() { Label = "Select all" };
                commandBarFlyout.SecondaryCommands.Add(selectAllButton);

                undoButton.KeyboardAccelerators.Add(new KeyboardAccelerator() { Key = VirtualKey.Z, Modifiers = VirtualKeyModifiers.Control });
                redoButton.KeyboardAccelerators.Add(new KeyboardAccelerator() { Key = VirtualKey.Y, Modifiers = VirtualKeyModifiers.Control });
                selectAllButton.KeyboardAccelerators.Add(new KeyboardAccelerator() { Key = VirtualKey.A, Modifiers = VirtualKeyModifiers.Control });

                commandBarFlyoutTarget = new Button() { Content = "Click for flyout" };
                Content = commandBarFlyoutTarget;
                Content.UpdateLayout();
            });

            flyout = commandBarFlyout;
            flyoutTarget = commandBarFlyoutTarget;
        }

        private void OpenFlyout(CommandBarFlyout flyout, Button flyoutTarget)
        {
            Log.Comment("Opening flyout...");
            AutoResetEvent openedEvent = new AutoResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                flyout.Opened += (sender, args) => openedEvent.Set();
                flyout.ShowAt(flyoutTarget, new FlyoutShowOptions { ShowMode = FlyoutShowMode.Transient });
            });

            TestUtilities.WaitForEvent(openedEvent);
            IdleSynchronizer.Wait();
            Log.Comment("Flyout opened.");
        }

        private void CloseFlyout(CommandBarFlyout flyout)
        {
            Log.Comment("Closing flyout...");
            AutoResetEvent closedEvent = new AutoResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                flyout.Closed += (sender, args) => closedEvent.Set();
                flyout.Hide();
            });

            TestUtilities.WaitForEvent(closedEvent);
            IdleSynchronizer.Wait();
            Log.Comment("Flyout closed.");
        }
    }
}
