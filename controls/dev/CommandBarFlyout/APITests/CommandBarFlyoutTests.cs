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
using Windows.UI;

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
                var transition = new ScalarTransition();
                cbfcb.OpacityTransition = transition;

                // cbfcb isn't in the tree yet. Setting this shouldn't crash. The parser will do this (set properties before inserting into tree).
                cbfcb.SystemBackdrop = dba;
                Verify.AreEqual(dba, cbfcb.SystemBackdrop);
                Verify.AreEqual(transition, cbfcb.OpacityTransition);

                // dbfcb shouldn't crash when it's destroyed.
                cbfcb = null;
                GC.Collect();
                GC.WaitForPendingFinalizers();
                GC.Collect();
            });

            IdleSynchronizer.Wait();
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that a reopened TextCommandBarFlyout's commands follow a theme change made on the target's ancestor while the flyout was closed (GitHub #5750).")]
        public void VerifyTextCommandBarFlyoutCommandsFollowThemeChangeWhileClosed()
        {
            TextCommandBarFlyout flyout = null;
            TextBox target = null;
            Grid themeRoot = null;

            RunOnUIThread.Execute(() =>
            {
                flyout = new TextCommandBarFlyout() { Placement = FlyoutPlacementMode.Bottom };
                target = new TextBox() { Text = "Lorem ipsum ergo sum", Width = 300 };
                themeRoot = new Grid() { RequestedTheme = ElementTheme.Light };
                themeRoot.Children.Add(target);
                Content = themeRoot;
                Content.UpdateLayout();
            });

            VerifyCommandBarFlyoutCommandsFollowThemeChangeWhileClosed(flyout, target, themeRoot);
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that a reopened CommandBarFlyout's secondary commands follow a theme change made on the target's ancestor while the flyout was closed.")]
        public void VerifyCommandBarFlyoutCommandsFollowThemeChangeWhileClosed()
        {
            CommandBarFlyout flyout = null;
            Button target = null;
            Grid themeRoot = null;

            SetupCommandBarFlyoutTest(out flyout, out target);

            RunOnUIThread.Execute(() =>
            {
                themeRoot = new Grid() { RequestedTheme = ElementTheme.Light };
                Content = null;
                themeRoot.Children.Add(target);
                Content = themeRoot;
                Content.UpdateLayout();
            });

            VerifyCommandBarFlyoutCommandsFollowThemeChangeWhileClosed(flyout, target, themeRoot);
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that an open CommandBarFlyout's expanded secondary commands follow a theme change made on the target's ancestor.")]
        public void VerifyCommandBarFlyoutCommandsFollowThemeChangeWhileOpen()
        {
            CommandBarFlyout flyout = null;
            Button target = null;
            Grid themeRoot = null;

            SetupCommandBarFlyoutTest(out flyout, out target);

            RunOnUIThread.Execute(() =>
            {
                themeRoot = new Grid() { RequestedTheme = ElementTheme.Light };
                Content = null;
                themeRoot.Children.Add(target);
                Content = themeRoot;
                Content.UpdateLayout();
            });

            OpenFlyoutStandard(flyout, target);
            VerifyCommandsTheme(flyout, ElementTheme.Light);

            Log.Comment("Switching the target's ancestor to the Dark theme while the flyout and its overflow are open.");
            RunOnUIThread.Execute(() =>
            {
                themeRoot.RequestedTheme = ElementTheme.Dark;
            });
            IdleSynchronizer.Wait();

            VerifyCommandsTheme(flyout, ElementTheme.Dark);
            CloseFlyout(flyout);
        }

        private void VerifyCommandBarFlyoutCommandsFollowThemeChangeWhileClosed(CommandBarFlyout flyout, FrameworkElement target, Grid themeRoot)
        {
            Log.Comment("Opening the flyout for the first time in the Light theme.");
            OpenFlyoutStandard(flyout, target);
            VerifyCommandsTheme(flyout, ElementTheme.Light);
            CloseFlyout(flyout);

            Log.Comment("Switching the target's ancestor to the Dark theme while the flyout is closed.");
            RunOnUIThread.Execute(() =>
            {
                themeRoot.RequestedTheme = ElementTheme.Dark;
            });
            IdleSynchronizer.Wait();

            Log.Comment("Reopening the flyout: every command must now use the Dark theme.");
            OpenFlyoutStandard(flyout, target);
            VerifyCommandsTheme(flyout, ElementTheme.Dark);
            CloseFlyout(flyout);

            Log.Comment("Switching back to the Light theme while the flyout is closed.");
            RunOnUIThread.Execute(() =>
            {
                themeRoot.RequestedTheme = ElementTheme.Light;
            });
            IdleSynchronizer.Wait();

            OpenFlyoutStandard(flyout, target);
            VerifyCommandsTheme(flyout, ElementTheme.Light);
            CloseFlyout(flyout);
        }

        private void VerifyCommandsTheme(CommandBarFlyout flyout, ElementTheme expectedTheme)
        {
            RunOnUIThread.Execute(() =>
            {
                Verify.IsGreaterThan(flyout.SecondaryCommands.Count, 0, "The flyout should have at least one secondary command.");

                var commands = flyout.PrimaryCommands.Concat(flyout.SecondaryCommands).OfType<ButtonBase>().ToList();
                foreach (ButtonBase command in commands)
                {
                    string name = (command as AppBarButton)?.Label ?? (command as AppBarToggleButton)?.Label ?? command.GetType().Name;
                    string location = flyout.SecondaryCommands.Contains((ICommandBarElement)command) ? "secondary" : "primary";
                    var foregroundBrush = command.Foreground as SolidColorBrush;
                    Verify.IsNotNull(foregroundBrush);
                    Color foreground = foregroundBrush.Color;
                    Log.Comment("{0} command '{1}': ActualTheme={2}, Foreground={3}", location, name, command.ActualTheme, foreground);

                    if (command.ActualTheme != expectedTheme)
                    {
                        for (DependencyObject current = command; current != null; current = VisualTreeHelper.GetParent(current) ?? (current as FrameworkElement)?.Parent)
                        {
                            var currentAsFE = current as FrameworkElement;
                            Log.Comment("  ancestor {0} '{1}': ActualTheme={2}, RequestedTheme={3}",
                                current.GetType().Name, currentAsFE?.Name, currentAsFE?.ActualTheme, currentAsFE?.RequestedTheme);
                        }
                    }

                    Verify.AreEqual(expectedTheme, command.ActualTheme, string.Format("{0} command '{1}' should use the target's theme.", location, name));

                    bool isLightForeground = (foreground.R + foreground.G + foreground.B) / 3 > 0x80;
                    Verify.AreEqual(expectedTheme == ElementTheme.Dark, isLightForeground,
                        string.Format("{0} command '{1}' foreground {2} should be readable in the {3} theme.", location, name, foreground, expectedTheme));
                }
            });
        }

        private void OpenFlyoutStandard(CommandBarFlyout flyout, FrameworkElement target)
        {
            AutoResetEvent openedEvent = new AutoResetEvent(false);
            EventHandler<object> openedHandler = (sender, args) => openedEvent.Set();

            RunOnUIThread.Execute(() =>
            {
                flyout.Opened += openedHandler;
                flyout.ShowAt(target, new FlyoutShowOptions { ShowMode = FlyoutShowMode.Standard });
            });

            TestUtilities.WaitForEvent(openedEvent);
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                flyout.Opened -= openedHandler;
            });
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
