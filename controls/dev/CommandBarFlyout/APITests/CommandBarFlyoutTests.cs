// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using MUXControlsTestApp.Utilities;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Threading;
using Windows.Foundation;
using Windows.Foundation.Collections;
using Windows.Foundation.Metadata;
using Windows.System;
using Windows.UI;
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

        [TestMethod]
        [TestProperty("Description", "Verifies that a realized CommandBarFlyout overflow follows changes to the command bar theme.")]
        public void VerifyFlyoutCommandBarThemeChanges()
        {
            VerifyFlyoutThemeChanges(changeTargetTheme: false);
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that a realized CommandBarFlyout overflow follows changes to its target's theme.")]
        public void VerifyFlyoutTargetThemeChanges()
        {
            VerifyFlyoutThemeChanges(changeTargetTheme: true);
        }

        private void VerifyFlyoutThemeChanges(bool changeTargetTheme)
        {
            CommandBarFlyout flyout;
            Button target;
            CommandBarFlyoutCommandBar commandBar = null;
            Grid primaryContent = null;
            Grid overflowRoot = null;
            Grid overflowContent = null;
            AppBarButton primaryCommand = null;
            AppBarButton secondaryCommand = null;
            bool disableLongAnimations = false;

            SetupCommandBarFlyoutTest(out flyout, out target);
            RunOnUIThread.Execute(() =>
            {
                disableLongAnimations = MUXControlsTestApp.App.DisableLongAnimations;
                MUXControlsTestApp.App.DisableLongAnimations = false;
                target.Flyout = flyout;
                target.RequestedTheme = ElementTheme.Light;
                primaryCommand = (AppBarButton)flyout.PrimaryCommands[0];
                secondaryCommand = (AppBarButton)flyout.SecondaryCommands[0];
            });

            try
            {
                OpenFlyout(flyout, target);
                RunOnUIThread.Execute(() =>
                {
                    commandBar = VisualTreeHelper.GetOpenPopupsForXamlRoot(target.XamlRoot)
                        .SelectMany(popup => TestUtilities.FindDescendents<CommandBarFlyoutCommandBar>(popup)).Single();

                    // Use solid theme resources to distinguish brush updates from the system backdrop.
                    commandBar.SystemBackdrop = null;
                    foreach (var theme in new[] { ElementTheme.Light, ElementTheme.Dark })
                    {
                        var resources = new ResourceDictionary();
                        resources["CommandBarFlyoutBackground"] = new SolidColorBrush(
                            theme == ElementTheme.Light ? Colors.White : Colors.Black);
                        resources["CommandBarFlyoutAppBarButtonForeground"] = new SolidColorBrush(
                            theme == ElementTheme.Light ? Colors.Blue : Colors.Yellow);
                        commandBar.Resources.ThemeDictionaries[theme.ToString()] = resources;
                    }

                    commandBar.IsOpen = true;
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    var templateRoot = (FrameworkElement)VisualTreeHelper.GetChild(commandBar, 0);
                    primaryContent = (Grid)templateRoot.FindName("ContentRoot");
                    overflowRoot = (Grid)templateRoot.FindName("OuterOverflowContentRootV2");
                    overflowContent = (Grid)templateRoot.FindName("OverflowContentRoot");
                });

                foreach (var theme in new[] { ElementTheme.Dark, ElementTheme.Light, ElementTheme.Dark })
                {
                    if (theme == ElementTheme.Light)
                    {
                        RunOnUIThread.Execute(() => commandBar.IsOpen = false);
                        IdleSynchronizer.Wait();
                    }
                    RunOnUIThread.Execute(() =>
                    {
                        if (changeTargetTheme)
                        {
                            target.RequestedTheme = theme;
                        }
                        else
                        {
                            commandBar.RequestedTheme = theme;
                        }
                    });
                    IdleSynchronizer.Wait();
                    RunOnUIThread.Execute(() => commandBar.IsOpen = true);
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        Log.Comment("Verifying open primary and overflow content in " + theme);
                        Log.Comment("Actual themes: command bar=" + commandBar.ActualTheme +
                            ", primary=" + primaryCommand.ActualTheme + ", overflow=" + overflowRoot.ActualTheme +
                            ", secondary=" + secondaryCommand.ActualTheme);
                        Verify.AreEqual(theme, commandBar.ActualTheme);
                        Verify.AreEqual(theme, primaryCommand.ActualTheme);
                        Verify.AreEqual(theme, overflowRoot.ActualTheme);
                        Verify.AreEqual(theme, secondaryCommand.ActualTheme);

                        var background = theme == ElementTheme.Light ? Colors.White : Colors.Black;
                        var foreground = theme == ElementTheme.Light ? Colors.Blue : Colors.Yellow;
                        Verify.AreEqual(background, ((SolidColorBrush)primaryContent.Background).Color);
                        Verify.AreEqual(background, ((SolidColorBrush)overflowContent.Background).Color);
                        Verify.AreEqual(foreground, ((SolidColorBrush)primaryCommand.Foreground).Color);
                        Verify.AreEqual(foreground, ((SolidColorBrush)secondaryCommand.Foreground).Color);
                        var secondaryLabel = TestUtilities.FindDescendents<TextBlock>(secondaryCommand)
                            .Single(textBlock => textBlock.Name == "TextLabel");
                        Verify.AreEqual(foreground, ((SolidColorBrush)secondaryLabel.Foreground).Color);

                        commandBar.IsOpen = false;
                    });
                    IdleSynchronizer.Wait();
                    RunOnUIThread.Execute(() => commandBar.IsOpen = true);
                    IdleSynchronizer.Wait();
                    RunOnUIThread.Execute(() =>
                    {
                        Verify.AreEqual(theme, overflowRoot.ActualTheme);
                        Verify.AreEqual(theme, secondaryCommand.ActualTheme);
                    });
                }
            }
            finally
            {
                try
                {
                    bool isOpen = false;
                    RunOnUIThread.Execute(() => isOpen = flyout.IsOpen);
                    if (isOpen)
                    {
                        CloseFlyout(flyout);
                    }
                }
                finally
                {
                    RunOnUIThread.Execute(() => MUXControlsTestApp.App.DisableLongAnimations = disableLongAnimations);
                }
            }
        }

        // Scenario: open a CommandBarFlyout (6 primary, 3 secondary commands), then, while it is open, replace primary
        //           command 0 and secondary command 2 (the last) with new buttons through the indexer, remove primary
        //           command 1 and secondary command 0, and finally remove the new secondary button again.
        // Expected: after each edit the inner CommandBar's PrimaryCommands and SecondaryCommands hold exactly the flyout's
        //           commands in the same order: a replaced command is gone and its replacement is at the same index, a
        //           removed command is gone and the later ones moved up, and the counts follow the flyout's counts. Each removal
        //           changes the CommandBar's collection with exactly one ItemRemoved at the removed index; each replacement
        //           reports an ItemChanged at the replaced index; no edit resets the CommandBar's collection.
        // A failure means: SharedHelpers::ForwardVectorChange no longer forwards ItemChanged/ItemRemoved changes, so an
        //           open CommandBarFlyout shows stale or missing commands after the app edits its command lists.
        [TestMethod]
        [TestProperty("Description", "Verifies replacing and removing commands of an open CommandBarFlyout is propagated to its CommandBar.")]
        public void VerifyFlyoutCommandReplacementsAndRemovalsArePropagatedToTheCommandBar()
        {
            CommandBarFlyout commandBarFlyout = null;
            Button commandBarFlyoutTarget = null;

            SetupCommandBarFlyoutTest(out commandBarFlyout, out commandBarFlyoutTarget);
            OpenFlyout(commandBarFlyout, commandBarFlyoutTarget);

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    try
                    {
                        Popup flyoutPopup = VisualTreeHelper.GetOpenPopupsForXamlRoot(commandBarFlyout.XamlRoot).Last();
                        CommandBar commandBar = TestUtilities.FindDescendents<CommandBar>(flyoutPopup).Single();
                        VerifyCommandsMatch(commandBarFlyout, commandBar, 6, 3, "After opening");

                        // The CommandBar's own collection changes, as "Primary:<CollectionChange>@<Index>" / "Secondary:...".
                        var commandBarEvents = new List<string>();
                        VectorChangedEventHandler<ICommandBarElement> onPrimaryChanged = (sender, args) => commandBarEvents.Add("Primary:" + args.CollectionChange + "@" + args.Index);
                        VectorChangedEventHandler<ICommandBarElement> onSecondaryChanged = (sender, args) => commandBarEvents.Add("Secondary:" + args.CollectionChange + "@" + args.Index);
                        commandBar.PrimaryCommands.VectorChanged += onPrimaryChanged;
                        commandBar.SecondaryCommands.VectorChanged += onSecondaryChanged;
                        void VerifyCommandBarEvents(string expected, string when)
                        {
                            Verify.AreEqual(expected, string.Join(",", commandBarEvents), when + ": exactly this change of the CommandBar's commands (no reset, no extra events)");
                            commandBarEvents.Clear();
                        }

                        // A replacement may be reported by the CommandBar's collection with more than one event, so only the
                        // forwarded change itself is required: an ItemChanged at the replaced index, and no reset.
                        void VerifyCommandBarReplacementEvents(string expectedChange, string when)
                        {
                            string events = string.Join(",", commandBarEvents);
                            Verify.IsTrue(commandBarEvents.Contains(expectedChange), when + ": the CommandBar's commands report " + expectedChange + " (events: " + events + ")");
                            Verify.IsFalse(commandBarEvents.Any(change => change.Contains(":Reset@")), when + ": the CommandBar's commands are not reset (events: " + events + ")");
                            commandBarEvents.Clear();
                        }

                        try
                        {
                            var oldPrimary0 = commandBarFlyout.PrimaryCommands[0];
                            var newPrimary0 = new AppBarButton() { Label = "New primary", Icon = new SymbolIcon(Symbol.Add) };
                            commandBarFlyout.PrimaryCommands[0] = newPrimary0;
                            VerifyCommandBarReplacementEvents("Primary:ItemChanged@0", "After replacing primary command 0");
                            VerifyCommandsMatch(commandBarFlyout, commandBar, 6, 3, "After replacing primary command 0");
                            Verify.AreEqual(newPrimary0, commandBar.PrimaryCommands[0], "The replacement is the CommandBar's primary command 0");
                            Verify.IsFalse(commandBar.PrimaryCommands.Contains(oldPrimary0), "The replaced primary command is no longer in the CommandBar");

                            var oldSecondary2 = commandBarFlyout.SecondaryCommands[2];
                            var newSecondary2 = new AppBarButton() { Label = "New secondary" };
                            commandBarFlyout.SecondaryCommands[2] = newSecondary2;
                            VerifyCommandBarReplacementEvents("Secondary:ItemChanged@2", "After replacing the last secondary command");
                            VerifyCommandsMatch(commandBarFlyout, commandBar, 6, 3, "After replacing the last secondary command");
                            Verify.AreEqual(newSecondary2, commandBar.SecondaryCommands[2], "The replacement is the CommandBar's secondary command 2");
                            Verify.IsFalse(commandBar.SecondaryCommands.Contains(oldSecondary2), "The replaced secondary command is no longer in the CommandBar");

                            var removedPrimary1 = commandBarFlyout.PrimaryCommands[1];
                            var primary2 = commandBarFlyout.PrimaryCommands[2];
                            commandBarFlyout.PrimaryCommands.RemoveAt(1);
                            VerifyCommandBarEvents("Primary:ItemRemoved@1", "After removing primary command 1");
                            VerifyCommandsMatch(commandBarFlyout, commandBar, 5, 3, "After removing primary command 1");
                            Verify.IsFalse(commandBar.PrimaryCommands.Contains(removedPrimary1), "The removed primary command is no longer in the CommandBar");
                            Verify.AreEqual(primary2, commandBar.PrimaryCommands[1], "The next primary command moved up to index 1");

                            var removedSecondary0 = commandBarFlyout.SecondaryCommands[0];
                            commandBarFlyout.SecondaryCommands.RemoveAt(0);
                            VerifyCommandBarEvents("Secondary:ItemRemoved@0", "After removing secondary command 0");
                            VerifyCommandsMatch(commandBarFlyout, commandBar, 5, 2, "After removing secondary command 0");
                            Verify.IsFalse(commandBar.SecondaryCommands.Contains(removedSecondary0), "The removed secondary command is no longer in the CommandBar");
                            Verify.AreEqual(newSecondary2, commandBar.SecondaryCommands[1], "The new secondary command moved up to index 1");

                            commandBarFlyout.SecondaryCommands.RemoveAt(1);
                            VerifyCommandBarEvents("Secondary:ItemRemoved@1", "After removing the new secondary command");
                            VerifyCommandsMatch(commandBarFlyout, commandBar, 5, 1, "After removing the new secondary command");
                            Verify.IsFalse(commandBar.SecondaryCommands.Contains(newSecondary2), "The removed replacement is no longer in the CommandBar");
                        }
                        finally
                        {
                            commandBar.PrimaryCommands.VectorChanged -= onPrimaryChanged;
                            commandBar.SecondaryCommands.VectorChanged -= onSecondaryChanged;
                        }
                    }
                    catch (Exception e)
                    {
                        Verify.Fail("Unexpected exception on the UI thread: " + e);
                    }
                });
                IdleSynchronizer.Wait();
            }
            finally
            {
                CloseFlyout(commandBarFlyout);
            }
        }

        // Scenario: show a CommandBarFlyout (6 primary, 3 secondary commands) once and close it, so its CommandBar and the
        //           CommandBar's primary and overflow ItemsControls exist (GH #8359: apps that rebuild a context menu each time
        //           it opens). Then add 20 secondary commands one at a time, insert one in the middle, remove one and
        //           replace one.
        // Expected: each edit changes the overflow ItemsControl's items only at the edited index (an add or an insert is one
        //           ItemInserted, a removal is one ItemRemoved), the primary ItemsControl's items don't change, and in the end
        //           the overflow ItemsControl holds exactly the flyout's secondary commands, in order, all in the overflow.
        // A failure means: CommandBar rebuilds its item lists for every secondary-command change (clears and re-adds every
        //           primary and secondary command), so adding N secondary commands does O(N^2) ItemsControl work.
        [TestMethod]
        [TestProperty("Description", "Verifies adding a secondary command to a CommandBarFlyout changes only that item in the CommandBar's ItemsControls.")]
        public void VerifyAddingSecondaryCommandsDoesNotRebuildTheCommandBarItems()
        {
            CommandBarFlyout commandBarFlyout = null;
            Button commandBarFlyoutTarget = null;
            CommandBar commandBar = null;
            ItemsControl primaryItemsControl = null;
            ItemsControl secondaryItemsControl = null;

            SetupCommandBarFlyoutTest(out commandBarFlyout, out commandBarFlyoutTarget);
            OpenFlyout(commandBarFlyout, commandBarFlyoutTarget);

            RunOnUIThread.Execute(() =>
            {
                Popup flyoutPopup = VisualTreeHelper.GetOpenPopupsForXamlRoot(commandBarFlyout.XamlRoot).Last();
                commandBar = TestUtilities.FindDescendents<CommandBar>(flyoutPopup).Single();
                IList<ItemsControl> itemsControls = TestUtilities.FindDescendents<ItemsControl>(commandBar);
                Verify.AreEqual(2, itemsControls.Count, "The CommandBar has a primary and an overflow ItemsControl");
                primaryItemsControl = itemsControls[0];
                secondaryItemsControl = itemsControls[1];
            });

            CloseFlyout(commandBarFlyout);

            RunOnUIThread.Execute(() =>
            {
                // The ItemsControls' item changes, as "Primary:<CollectionChange>@<Index>" / "Secondary:...".
                var itemEvents = new List<string>();
                VectorChangedEventHandler<object> onPrimaryItemsChanged = (sender, args) => itemEvents.Add("Primary:" + args.CollectionChange + "@" + args.Index);
                VectorChangedEventHandler<object> onSecondaryItemsChanged = (sender, args) => itemEvents.Add("Secondary:" + args.CollectionChange + "@" + args.Index);
                primaryItemsControl.Items.VectorChanged += onPrimaryItemsChanged;
                secondaryItemsControl.Items.VectorChanged += onSecondaryItemsChanged;

                try
                {
                    void VerifyItemEvents(string expected, string when)
                    {
                        Verify.AreEqual(expected, string.Join(",", itemEvents), when + ": only this change of the CommandBar's items (" + itemEvents.Count + " changes)");
                        itemEvents.Clear();
                    }

                    for (int i = 0; i < 20; i++)
                    {
                        int existingCount = commandBarFlyout.SecondaryCommands.Count;
                        commandBarFlyout.SecondaryCommands.Add(new AppBarButton() { Label = "Added " + i });
                        VerifyItemEvents("Secondary:ItemInserted@" + existingCount, "After adding a secondary command to " + existingCount + " secondary commands");
                    }

                    commandBarFlyout.SecondaryCommands.Insert(1, new AppBarButton() { Label = "Inserted" });
                    VerifyItemEvents("Secondary:ItemInserted@1", "After inserting a secondary command at index 1");

                    commandBarFlyout.SecondaryCommands.RemoveAt(0);
                    VerifyItemEvents("Secondary:ItemRemoved@0", "After removing secondary command 0");

                    var replacement = new AppBarButton() { Label = "Replacement" };
                    commandBarFlyout.SecondaryCommands[2] = replacement;
                    string replaceEvents = string.Join(",", itemEvents);
                    Verify.IsFalse(itemEvents.Any(change => change.StartsWith("Primary:") || change.Contains(":Reset@")), "After replacing secondary command 2: the primary items don't change and nothing is reset (events: " + replaceEvents + ")");
                    Verify.IsTrue(itemEvents.Count <= 2, "After replacing secondary command 2: at most a removal and an insertion (events: " + replaceEvents + ")");
                    itemEvents.Clear();

                    VerifyCommandsMatch(commandBarFlyout, commandBar, 6, 23, "After the edits");
                    Verify.AreEqual(commandBarFlyout.SecondaryCommands.Count, secondaryItemsControl.Items.Count, "The overflow ItemsControl holds every secondary command");
                    for (int i = 0; i < commandBarFlyout.SecondaryCommands.Count; i++)
                    {
                        Verify.AreEqual(commandBarFlyout.SecondaryCommands[i], secondaryItemsControl.Items[i], "Overflow item " + i + " is secondary command " + i);
                        Verify.IsTrue(((AppBarButton)commandBarFlyout.SecondaryCommands[i]).IsInOverflow, "Secondary command " + i + " is in the overflow");
                    }
                    Verify.AreEqual(6, primaryItemsControl.Items.Count, "The primary ItemsControl still holds the 6 primary commands");
                }
                finally
                {
                    primaryItemsControl.Items.VectorChanged -= onPrimaryItemsChanged;
                    secondaryItemsControl.Items.VectorChanged -= onSecondaryItemsChanged;
                }
            });

            // The commands added while the flyout was closed show up in its overflow when it opens again.
            OpenFlyout(commandBarFlyout, commandBarFlyoutTarget);
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(commandBarFlyout.SecondaryCommands.Count, secondaryItemsControl.Items.Count, "After reopening: the overflow ItemsControl holds every secondary command");
                Verify.AreEqual(commandBarFlyout.SecondaryCommands.Last(), secondaryItemsControl.Items.Last(), "After reopening: the last secondary command is the last overflow item");
            });
            CloseFlyout(commandBarFlyout);
        }

        private static void VerifyCommandsMatch(CommandBarFlyout flyout, CommandBar commandBar, int expectedPrimaryCount, int expectedSecondaryCount, string when)
        {
            Verify.AreEqual(expectedPrimaryCount, flyout.PrimaryCommands.Count, when + ": flyout primary command count");
            Verify.AreEqual(expectedSecondaryCount, flyout.SecondaryCommands.Count, when + ": flyout secondary command count");
            Verify.AreEqual(flyout.PrimaryCommands.Count, commandBar.PrimaryCommands.Count, when + ": CommandBar primary command count");
            Verify.AreEqual(flyout.SecondaryCommands.Count, commandBar.SecondaryCommands.Count, when + ": CommandBar secondary command count");
            for (int i = 0; i < Math.Min(flyout.PrimaryCommands.Count, commandBar.PrimaryCommands.Count); i++)
            {
                Verify.AreEqual(flyout.PrimaryCommands[i], commandBar.PrimaryCommands[i], when + ": primary command " + i);
            }
            for (int i = 0; i < Math.Min(flyout.SecondaryCommands.Count, commandBar.SecondaryCommands.Count); i++)
            {
                Verify.AreEqual(flyout.SecondaryCommands[i], commandBar.SecondaryCommands[i], when + ": secondary command " + i);
            }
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

                // Adding a secondary command while primary commands are in the overflow keeps them there, after the separator.
                flyout.SecondaryCommands.Add(new AppBarButton() { Label = "Item 26" });
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Popup flyoutPopup = VisualTreeHelper.GetOpenPopupsForXamlRoot(flyoutTarget.XamlRoot).Last();
                CommandBar commandBar = TestUtilities.FindDescendents<CommandBar>(flyoutPopup).Single();
                IList<ItemsControl> itemsControls = TestUtilities.FindDescendents<ItemsControl>(commandBar);
                ItemsControl primaryItemsControl = itemsControls[0];
                ItemsControl secondaryItemsControl = itemsControls[1];

                Log.Comment("After adding a secondary command: {0} primary items, {1} overflow items.", primaryItemsControl.Items.Count, secondaryItemsControl.Items.Count);
                Verify.AreEqual(9, primaryItemsControl.Items.Count);
                Verify.AreEqual(18, secondaryItemsControl.Items.Count);
                Verify.AreEqual(flyout.SecondaryCommands.Last(), secondaryItemsControl.Items.Last(), "The added secondary command is the last overflow item");
                Verify.IsTrue(secondaryItemsControl.Items[11] is AppBarSeparator, "The separator still sits between the moved primary commands and the secondary commands");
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

        // Scenario: with the usual and the performance styles, open a CommandBarFlyout that has AppBarButtons and an
        //           AppBarToggleButton with icons in its overflow menu.
        // Expected: the icon of each command is in the vertical middle of its menu item.
        // A failure means: the icon of a toggle command sits at the top edge of its menu item, higher than its label and
        //           the icons of the other commands.
        [TestMethod]
        [TestProperty("Description", "Verifies that the icons of secondary commands are vertically centered in the overflow menu.")]
        [TestProperty("Data:XamlOptionalChanges", "{DefaultStyleOptimizations:false,DefaultStyleOptimizations:true}")]
        [TestProperty("IsolationLevel", "Method")] // This test switches the app's styles, so it's isolated from other tests.
        public void VerifySecondaryCommandIconsAreVerticallyCentered()
        {
            CommandBarFlyout flyout = null;
            Button flyoutTarget = null;
            AppBarButton button = null;
            AppBarToggleButton toggleButton = null;

            SetupCommandBarFlyoutTest(out flyout, out flyoutTarget);

            RunOnUIThread.Execute(() =>
            {
                button = (AppBarButton)flyout.SecondaryCommands[0];
                toggleButton = new AppBarToggleButton() { Label = "Pin", Icon = new SymbolIcon(Symbol.Pin) };
                flyout.SecondaryCommands.Add(toggleButton);
                flyout.AlwaysExpanded = true;
            });

            OpenFlyout(flyout, flyoutTarget);

            RunOnUIThread.Execute(() =>
            {
                var styles = Application.Current.Resources.MergedDictionaries.OfType<XamlControlsResources>().First().Source;

                VerifyIconIsCentered(button, button.Icon);
                VerifyIconIsCentered(toggleButton, toggleButton.Icon);

                void VerifyIconIsCentered(Control command, IconElement icon)
                {
                    string commandType = command.GetType().Name;

                    if (!icon.IsLoaded)
                    {
                        Verify.Fail($"The icon of the {commandType} should be shown in the overflow menu.");
                        return;
                    }

                    Rect bounds = icon.TransformToVisual(command).TransformBounds(new Rect(0, 0, icon.ActualWidth, icon.ActualHeight));
                    double distance = Math.Abs((bounds.Top + bounds.Bottom) / 2 - command.ActualHeight / 2);
                    Verify.IsLessThanOrEqual(distance, 1.0,
                        $"The icon of the {commandType} should be in the middle of its menu item. It goes from {bounds.Top} to {bounds.Bottom} in an item that is {command.ActualHeight} high, with {styles}");
                }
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
