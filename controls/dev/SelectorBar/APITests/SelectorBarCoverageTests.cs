// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Threading;
using Common;
using Microsoft.UI.Private.Controls;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Shapes;
using MUXControlsTestApp.Utilities;
using Windows.UI;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    // API tests for SelectorBar selection paths that the original SelectorBarTests do not exercise: focusing a SelectorBar that
    // has no selection, assigning SelectedItem before the template is applied, the throw for a SelectedItem outside Items, collapsed
    // items at the start, the item colors in contrast themes, and the SelectorBarItem automation name fallbacks.
    [TestClass]
    public partial class SelectorBarCoverageTests : ApiTestBase
    {
        private const int c_MaxWaitDurationInMs = 5000;

        // Scenario: a focusable SelectorBar (IsTabStop=true) with no selection and items that are, in order, disabled,
        //   collapsed, not a tab stop, disabled but AllowFocusWhenDisabled, and plain (with text and an icon), receives keyboard
        //   focus. Diagnostic SelectorBar logging is on for the run, like the ItemsView/ScrollView logging in SelectorBarTests.
        // Expected: the SelectorBar selects the first focusable item (the AllowFocusWhenDisabled one), raises SelectionChanged
        //   once, and the inner ItemsView selects the same item; focusing again keeps that selection; the plain item's icon is
        //   shown in its template.
        // A failure means: a SelectorBar entered with the keyboard stays without selection or selects an item that cannot take focus.
        [TestMethod]
        [TestProperty("Description", "Verifies focusing a SelectorBar without selection selects its first focusable item.")]
        public void VerifyFocusWithoutSelectionSelectsFirstFocusableItem()
        {
            using (PrivateLoggingHelper privateSelectorBarLoggingHelper = new PrivateLoggingHelper("SelectorBar"))
            {
                SelectorBar selectorBar = null;
                SelectorBarEventTracker tracker = null;
                Button otherButton = null;
                SelectorBarItem disabledItem = null;
                SelectorBarItem collapsedItem = null;
                SelectorBarItem notTabStopItem = null;
                SelectorBarItem focusableWhenDisabledItem = null;
                SelectorBarItem plainItem = null;

                try
                {
                    RunOnUIThread.Execute(() =>
                    {
                        disabledItem = new SelectorBarItem() { Text = "Disabled", IsEnabled = false };
                        collapsedItem = new SelectorBarItem() { Text = "Collapsed", Visibility = Visibility.Collapsed };
                        notTabStopItem = new SelectorBarItem() { Text = "NotTabStop", IsTabStop = false };
                        focusableWhenDisabledItem = new SelectorBarItem() { Text = "FocusableWhenDisabled", IsEnabled = false, AllowFocusWhenDisabled = true };
                        plainItem = new SelectorBarItem() { Text = "Plain", Icon = new SymbolIcon(Symbol.Home) };

                        selectorBar = CreateSelectorBar(disabledItem, collapsedItem, notTabStopItem, focusableWhenDisabledItem, plainItem);
                        selectorBar.IsTabStop = true;
                        tracker = new SelectorBarEventTracker(selectorBar);

                        otherButton = new Button() { Content = "Other" };
                        var panel = new StackPanel();
                        panel.Children.Add(otherButton);
                        panel.Children.Add(selectorBar);
                        Content = panel;
                    });
                    WaitForEvent("Waiting for the SelectorBar Loaded event", tracker.LoadedEvent);
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        ItemsView itemsView = SelectorBarTestHooks.GetItemsViewPart(selectorBar);
                        Verify.IsNotNull(itemsView);
                        Verify.IsNull(selectorBar.SelectedItem, "No item is selected initially.");
                        Verify.AreEqual(-1, itemsView.CurrentItemIndex, "The inner ItemsView has no current item before focus.");
                        Verify.AreEqual(0, itemsView.SelectedItems.Count);
                        Verify.AreEqual(0, tracker.SelectionChangedCount);

                        Log.Comment("Focusing the SelectorBar itself.");
                        Verify.IsTrue(selectorBar.Focus(FocusState.Keyboard), "A SelectorBar with IsTabStop=true can take focus.");
                    });
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        ItemsView itemsView = SelectorBarTestHooks.GetItemsViewPart(selectorBar);
                        Verify.AreSame(focusableWhenDisabledItem, selectorBar.SelectedItem,
                            "The first item that is visible, a tab stop and enabled or focusable when disabled gets selected.");
                        Verify.IsTrue(focusableWhenDisabledItem.IsSelected);
                        Verify.IsFalse(disabledItem.IsSelected, "A disabled item is skipped.");
                        Verify.IsFalse(collapsedItem.IsSelected, "A collapsed item is skipped.");
                        Verify.IsFalse(notTabStopItem.IsSelected, "An item that is not a tab stop is skipped.");
                        Verify.IsFalse(plainItem.IsSelected, "Only the first focusable item is selected.");
                        Verify.AreEqual(1, tracker.SelectionChangedCount, "Selecting on focus raises SelectionChanged once.");
                        Verify.AreSame(focusableWhenDisabledItem, itemsView.SelectedItem, "The inner ItemsView selects the same item.");
                        Verify.AreEqual(1, itemsView.SelectedItems.Count);

                        Log.Comment("Moving focus away and back to the SelectorBar.");
                        Verify.IsTrue(otherButton.Focus(FocusState.Keyboard));
                    });
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        Verify.IsTrue(selectorBar.Focus(FocusState.Keyboard));
                    });
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        Verify.AreSame(focusableWhenDisabledItem, selectorBar.SelectedItem, "Focusing again keeps the existing selection.");
                        Verify.AreEqual(1, tracker.SelectionChangedCount, "Focusing again does not raise SelectionChanged.");
                        Verify.IsNotNull(Microsoft.UI.Xaml.Media.VisualTreeHelper.GetParent(plainItem.Icon), "The plain item's icon is shown in its template.");
                    });
                }
                finally
                {
                    CleanUp(tracker);
                }
            }
        }

        // Scenario: a focusable SelectorBar (IsTabStop=true) with no selection whose first item is a plain, focusable item
        //   (followed by another plain item) receives keyboard focus.
        // Expected: the first item is selected (the search starts at index 0), SelectionChanged is raised once and the inner
        //   ItemsView selects the same item; the second item stays unselected.
        // A failure means: a SelectorBar entered with the keyboard skips its first item.
        [TestMethod]
        [TestProperty("Description", "Verifies focusing a SelectorBar without selection selects its first item when that item is focusable.")]
        public void VerifyFocusWithoutSelectionSelectsItemZeroWhenFocusable()
        {
            SelectorBar selectorBar = null;
            SelectorBarEventTracker tracker = null;
            SelectorBarItem[] items = null;

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    items = new SelectorBarItem[]
                    {
                        new SelectorBarItem() { Text = "First" },
                        new SelectorBarItem() { Text = "Second" }
                    };
                    selectorBar = CreateSelectorBar(items);
                    selectorBar.IsTabStop = true;
                    tracker = new SelectorBarEventTracker(selectorBar);
                    Content = selectorBar;
                });
                WaitForEvent("Waiting for the SelectorBar Loaded event", tracker.LoadedEvent);
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsNull(selectorBar.SelectedItem, "No item is selected initially.");
                    Verify.AreEqual(0, tracker.SelectionChangedCount);
                    Verify.IsTrue(selectorBar.Focus(FocusState.Keyboard), "A SelectorBar with IsTabStop=true can take focus.");
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    ItemsView itemsView = SelectorBarTestHooks.GetItemsViewPart(selectorBar);
                    Verify.AreSame(items[0], selectorBar.SelectedItem, "The focusable first item is selected.");
                    Verify.IsTrue(items[0].IsSelected);
                    Verify.IsFalse(items[1].IsSelected, "Only the first item is selected.");
                    Verify.AreEqual(1, tracker.SelectionChangedCount, "Selecting on focus raises SelectionChanged once.");
                    Verify.AreSame(items[0], itemsView.SelectedItem, "The inner ItemsView selects the first item.");
                    Verify.AreEqual(1, itemsView.SelectedItems.Count);
                });
            }
            finally
            {
                CleanUp(tracker);
            }
        }

        // Scenario: a focusable SelectorBar whose items are all unable to take focus (disabled, collapsed, not a tab stop)
        //   receives keyboard focus without a selection.
        // Expected: no item gets selected, SelectionChanged is not raised and the inner ItemsView keeps an empty selection.
        // A failure means: a SelectorBar selects an item that cannot take focus.
        [TestMethod]
        [TestProperty("Description", "Verifies focusing a SelectorBar whose items cannot take focus leaves the selection empty.")]
        public void VerifyFocusWithoutFocusableItemsLeavesNoSelection()
        {
            SelectorBar selectorBar = null;
            SelectorBarEventTracker tracker = null;
            SelectorBarItem[] items = null;

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    items = new SelectorBarItem[]
                    {
                        new SelectorBarItem() { Text = "Disabled", IsEnabled = false },
                        new SelectorBarItem() { Text = "Collapsed", Visibility = Visibility.Collapsed },
                        new SelectorBarItem() { Text = "NotTabStop", IsTabStop = false }
                    };
                    selectorBar = CreateSelectorBar(items);
                    selectorBar.IsTabStop = true;
                    tracker = new SelectorBarEventTracker(selectorBar);
                    Content = selectorBar;
                });
                WaitForEvent("Waiting for the SelectorBar Loaded event", tracker.LoadedEvent);
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsNull(selectorBar.SelectedItem);
                    Verify.IsTrue(selectorBar.Focus(FocusState.Keyboard), "A SelectorBar with IsTabStop=true can take focus.");
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    ItemsView itemsView = SelectorBarTestHooks.GetItemsViewPart(selectorBar);
                    Verify.AreSame(selectorBar, FocusManager.GetFocusedElement(selectorBar.XamlRoot), "The SelectorBar keeps the focus.");
                    Verify.IsNull(selectorBar.SelectedItem, "No focusable item, so nothing is selected.");
                    foreach (SelectorBarItem item in items)
                    {
                        Verify.IsFalse(item.IsSelected, item.Text + " stays unselected.");
                    }
                    Verify.AreEqual(0, tracker.SelectionChangedCount, "SelectionChanged is not raised.");
                    Verify.AreEqual(0, itemsView.SelectedItems.Count, "The inner ItemsView keeps an empty selection.");
                });
            }
            finally
            {
                CleanUp(tracker);
            }
        }

        // Scenario: SelectorBar.SelectedItem is assigned to its third item before the SelectorBar is added to the tree.
        // Expected: SelectionChanged is raised once by the assignment; after the template is applied the third item is the only
        //   selected item and the inner ItemsView selects it, without another SelectionChanged.
        // A failure means: a SelectedItem set in code or markup before loading is not shown by the SelectorBar.
        [TestMethod]
        [TestProperty("Description", "Verifies a SelectedItem assigned before template application is applied to the inner ItemsView.")]
        public void VerifySelectedItemSetBeforeTemplateSelectsItemsViewItem()
        {
            SelectorBar selectorBar = null;
            SelectorBarEventTracker tracker = null;
            SelectorBarItem[] items = null;

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    items = new SelectorBarItem[]
                    {
                        new SelectorBarItem() { Text = "First" },
                        new SelectorBarItem() { Text = "Second" },
                        new SelectorBarItem() { Text = "Third" }
                    };
                    selectorBar = CreateSelectorBar(items);
                    tracker = new SelectorBarEventTracker(selectorBar);

                    AssignValidSelectedItem(selectorBar, items[2]);
                    Verify.AreSame(items[2], selectorBar.SelectedItem);
                    Verify.AreEqual(1, tracker.SelectionChangedCount, "Assigning SelectedItem raises SelectionChanged.");
                    Verify.IsNull(SelectorBarTestHooks.GetItemsViewPart(selectorBar), "The template is not applied yet.");

                    Content = selectorBar;
                });
                WaitForEvent("Waiting for the SelectorBar Loaded event", tracker.LoadedEvent);
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    ItemsView itemsView = SelectorBarTestHooks.GetItemsViewPart(selectorBar);
                    Verify.IsNotNull(itemsView);
                    Verify.AreSame(items[2], selectorBar.SelectedItem, "SelectedItem is kept through template application.");
                    Verify.IsFalse(items[0].IsSelected);
                    Verify.IsFalse(items[1].IsSelected);
                    Verify.IsTrue(items[2].IsSelected, "The pre-assigned item is shown as selected.");
                    Verify.AreSame(items[2], itemsView.SelectedItem, "The inner ItemsView selects the pre-assigned item.");
                    Verify.AreEqual(1, itemsView.SelectedItems.Count);
                    Verify.AreEqual(1, tracker.SelectionChangedCount, "Applying the template does not raise another SelectionChanged.");
                });
            }
            finally
            {
                CleanUp(tracker);
            }
        }

        // Scenario: the selected item is removed from Items, first in a SelectorBar that is shown, then in one that is not shown yet.
        // Expected: both times SelectedItem is null and SelectionChanged is raised as soon as the item is gone. The SelectorBar shows
        //   the other items, and none of them is selected.
        // A failure means: a SelectorBar keeps a selected item that it no longer has, and showing that SelectorBar ends the app.
        [TestMethod]
        [TestProperty("Description", "Verifies removing the selected item clears the selection, also before the SelectorBar is shown.")]
        public void VerifyRemovingSelectedItemClearsSelection()
        {
            VerifyLosingSelectedItemClearsSelection(expectedItemCount: 2, selectorBar => selectorBar.Items.RemoveAt(0));
        }

        // The same when another item takes the place of the selected one.
        [TestMethod]
        [TestProperty("Description", "Verifies replacing the selected item clears the selection, also before the SelectorBar is shown.")]
        public void VerifyReplacingSelectedItemClearsSelection()
        {
            VerifyLosingSelectedItemClearsSelection(expectedItemCount: 3, selectorBar => selectorBar.Items[0] = new SelectorBarItem() { Text = "Other" });
        }

        // The same when Items is cleared and gets another item.
        [TestMethod]
        [TestProperty("Description", "Verifies clearing Items clears the selection, also before the SelectorBar is shown.")]
        public void VerifyClearingItemsClearsSelection()
        {
            VerifyLosingSelectedItemClearsSelection(expectedItemCount: 1, selectorBar =>
            {
                selectorBar.Items.Clear();
                selectorBar.Items.Add(new SelectorBarItem() { Text = "Other" });
            });
        }

        // The same when the selected item moves to another place, which takes it out for a moment.
        [TestMethod]
        [TestProperty("Description", "Verifies moving the selected item clears the selection, also before the SelectorBar is shown.")]
        public void VerifyMovingSelectedItemClearsSelection()
        {
            VerifyLosingSelectedItemClearsSelection(expectedItemCount: 3, selectorBar =>
            {
                SelectorBarItem item = selectorBar.Items[0];
                selectorBar.Items.RemoveAt(0);
                selectorBar.Items.Add(item);
            });
        }

        private void VerifyLosingSelectedItemClearsSelection(int expectedItemCount, Action<SelectorBar> changeItems)
        {
            foreach (bool isShown in new bool[] { true, false })
            {
                string context = isShown ? "SelectorBar that is shown: " : "SelectorBar that is not shown yet: ";
                SelectorBar selectorBar = null;
                SelectorBarEventTracker tracker = null;

                Action changeItemsAndVerifySelection = () =>
                {
                    changeItems(selectorBar);
                    Verify.IsNull(selectorBar.SelectedItem, context + "SelectedItem is null right after its item has left Items.");
                    Verify.AreEqual(2, tracker.SelectionChangedCount, context + "SelectionChanged is raised for selecting the item and for losing it.");
                };

                try
                {
                    RunOnUIThread.Execute(() =>
                    {
                        selectorBar = CreateSelectorBar(
                            new SelectorBarItem() { Text = "First" },
                            new SelectorBarItem() { Text = "Second" },
                            new SelectorBarItem() { Text = "Third" });
                        tracker = new SelectorBarEventTracker(selectorBar);
                        AssignValidSelectedItem(selectorBar, selectorBar.Items[0]);

                        if (!isShown)
                        {
                            changeItemsAndVerifySelection();
                        }

                        Content = selectorBar;
                    });
                    WaitForEvent("Waiting for the SelectorBar Loaded event", tracker.LoadedEvent);
                    IdleSynchronizer.Wait();

                    if (isShown)
                    {
                        RunOnUIThread.Execute(changeItemsAndVerifySelection);
                        IdleSynchronizer.Wait();
                    }

                    RunOnUIThread.Execute(() =>
                    {
                        VerifyItemsShownAndNotSelected(selectorBar, expectedItemCount);
                        Verify.IsNull(selectorBar.SelectedItem, context + "SelectedItem stays null.");
                        Verify.AreEqual(2, tracker.SelectionChangedCount, context + "SelectionChanged is not raised again.");
                    });
                }
                finally
                {
                    CleanUp(tracker);
                }
            }
        }

        // Scenario: before a SelectorBar is shown, its SelectedItem is set to an item that is not in Items. The exception is caught.
        // Expected: SelectionChanged is not raised. The SelectorBar shows its items, and none of them is selected. One of them can be
        //   selected as usual.
        // A failure means: an exception that the app has handled ends it when the SelectorBar is shown.
        [TestMethod]
        [TestProperty("Description", "Verifies a SelectorBar can be shown after a SelectedItem that is not in Items was rejected.")]
        public void VerifySelectorBarIsShownAfterRejectedSelectedItem()
        {
            VerifySelectorBarIsShownAfterRejectedItem((selectorBar, foreignItem) =>
            {
                Verify.Throws<ArgumentException>(() => selectorBar.SelectedItem = foreignItem, "An item that is not in Items is rejected.");
            });
        }

        // The same when a binding sets the item. The binding keeps the exception to itself.
        [TestMethod]
        [TestProperty("Description", "Verifies a SelectorBar can be shown after a bound SelectedItem that is not in Items was rejected.")]
        public void VerifySelectorBarIsShownAfterRejectedBoundSelectedItem()
        {
            VerifySelectorBarIsShownAfterRejectedItem((selectorBar, foreignItem) =>
            {
                selectorBar.SetBinding(SelectorBar.SelectedItemProperty, new Microsoft.UI.Xaml.Data.Binding());
                selectorBar.DataContext = foreignItem;
            });
        }

        private void VerifySelectorBarIsShownAfterRejectedItem(Action<SelectorBar, SelectorBarItem> selectForeignItem)
        {
            SelectorBar selectorBar = null;
            SelectorBarEventTracker tracker = null;

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    selectorBar = CreateSelectorBar(new SelectorBarItem() { Text = "First" }, new SelectorBarItem() { Text = "Second" });
                    tracker = new SelectorBarEventTracker(selectorBar);
                    selectForeignItem(selectorBar, new SelectorBarItem() { Text = "Foreign" });
                    Content = selectorBar;
                });
                WaitForEvent("Waiting for the SelectorBar Loaded event", tracker.LoadedEvent);
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    VerifyItemsShownAndNotSelected(selectorBar, expectedItemCount: 2);
                    Verify.AreEqual(0, tracker.SelectionChangedCount, "SelectionChanged is raised neither for the rejected item nor when the SelectorBar is shown.");
                    AssignValidSelectedItem(selectorBar, selectorBar.Items[1]);
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(selectorBar.Items[1].IsSelected, "An item that is in Items can be selected afterwards.");
                });
            }
            finally
            {
                CleanUp(tracker);
            }
        }

        private static void VerifyItemsShownAndNotSelected(SelectorBar selectorBar, int expectedItemCount)
        {
            Verify.AreEqual(expectedItemCount, selectorBar.Items.Count, "The SelectorBar has all the items that it should show.");
            foreach (SelectorBarItem item in selectorBar.Items)
            {
                Verify.IsTrue(item.ActualWidth > 0, "The item '" + item.Text + "' is shown.");
                Verify.IsFalse(item.IsSelected, "The item '" + item.Text + "' is not selected.");
            }
        }

        // Scenario: SelectedItem is bound, and the binding gets its value before that item is in Items, so the item is rejected. Then
        //   Items is cleared and filled, and the SelectorBar is shown.
        // Expected: the bound item is selected.
        // A failure means: a SelectorBar loses a bound selection when its items come later than the value of the binding.
        [TestMethod]
        [TestProperty("Description", "Verifies an item that is bound to SelectedItem before it is in Items is selected when the SelectorBar is shown.")]
        public void VerifySelectedItemBoundBeforeItemsAreFilledIsSelected()
        {
            SelectorBar selectorBar = null;
            SelectorBarEventTracker tracker = null;
            SelectorBarItem[] items = null;

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    items = new SelectorBarItem[]
                    {
                        new SelectorBarItem() { Text = "First" },
                        new SelectorBarItem() { Text = "Second" }
                    };
                    selectorBar = CreateSelectorBar();
                    tracker = new SelectorBarEventTracker(selectorBar);
                    selectorBar.SetBinding(SelectorBar.SelectedItemProperty, new Microsoft.UI.Xaml.Data.Binding());
                    selectorBar.DataContext = items[1];

                    selectorBar.Items.Clear();
                    foreach (SelectorBarItem item in items)
                    {
                        selectorBar.Items.Add(item);
                    }

                    Content = selectorBar;
                });
                WaitForEvent("Waiting for the SelectorBar Loaded event", tracker.LoadedEvent);
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreSame(items[1], selectorBar.SelectedItem, "The bound item is selected.");
                    Verify.IsTrue(items[1].IsSelected, "The bound item is shown as selected.");
                    Verify.IsFalse(items[0].IsSelected, "The other item is not selected.");
                });
            }
            finally
            {
                CleanUp(tracker);
            }
        }

        // Scenario: a SelectorBar whose first item is collapsed before it is loaded, followed by three visible items, the last one
        //   with IsSelected=true (issue 10589).
        // Expected: the three visible items are shown, the SelectorBar is as wide as those items, and the last one is selected.
        // A failure means: a SelectorBar with a collapsed first item stays empty.
        [TestMethod]
        [TestProperty("Data:XamlOptionalChanges", "{DefaultStyleOptimizations:false,DefaultStyleOptimizations:true}")]
        [TestProperty("Description", "Verifies a SelectorBar shows its other items when its first item is collapsed before loading.")]
        public void VerifyCollapsedFirstItemDoesNotHideOtherItems()
        {
            SelectorBar selectorBar = null;
            SelectorBarEventTracker tracker = null;
            SelectorBarItem[] items = null;

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    items = new SelectorBarItem[]
                    {
                        new SelectorBarItem() { Text = "Cut", Icon = new SymbolIcon(Symbol.Cut), Visibility = Visibility.Collapsed },
                        new SelectorBarItem() { Text = "Remote", Icon = new SymbolIcon(Symbol.Remote) },
                        new SelectorBarItem() { Text = "Shared", Icon = new SymbolIcon(Symbol.Share) },
                        new SelectorBarItem() { Text = "Favorites", Icon = new SymbolIcon(Symbol.Favorite), IsSelected = true }
                    };
                    selectorBar = CreateSelectorBar(items);
                    tracker = new SelectorBarEventTracker(selectorBar);
                    Content = selectorBar;
                });
                WaitForEvent("Waiting for the SelectorBar Loaded event", tracker.LoadedEvent);
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    VerifyShownItems(selectorBar, items[1], items[2], items[3]);
                    Verify.AreSame(items[3], selectorBar.SelectedItem, "The item with IsSelected=true is selected.");
                });
            }
            finally
            {
                CleanUp(tracker);
            }
        }

        // Scenario: all items of a SelectorBar are collapsed when it is loaded, then its second item is made visible.
        // Expected: the second item is shown and the SelectorBar is as wide as that item.
        // A failure means: a SelectorBar that was empty at load stays empty when an item is shown later.
        [TestMethod]
        [TestProperty("Data:XamlOptionalChanges", "{DefaultStyleOptimizations:false,DefaultStyleOptimizations:true}")]
        [TestProperty("Description", "Verifies a SelectorBar loaded with only collapsed items shows an item that is made visible later.")]
        public void VerifyItemShownAfterLoadingWithAllItemsCollapsed()
        {
            SelectorBar selectorBar = null;
            SelectorBarEventTracker tracker = null;
            SelectorBarItem[] items = null;

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    items = new SelectorBarItem[]
                    {
                        new SelectorBarItem() { Text = "First", Visibility = Visibility.Collapsed },
                        new SelectorBarItem() { Text = "Second", Visibility = Visibility.Collapsed },
                        new SelectorBarItem() { Text = "Third", Visibility = Visibility.Collapsed }
                    };
                    selectorBar = CreateSelectorBar(items);
                    tracker = new SelectorBarEventTracker(selectorBar);
                    Content = selectorBar;
                });
                WaitForEvent("Waiting for the SelectorBar Loaded event", tracker.LoadedEvent);
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    items[1].Visibility = Visibility.Visible;
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    VerifyShownItems(selectorBar, items[1]);
                });
            }
            finally
            {
                CleanUp(tracker);
            }
        }

        // Scenario: a SelectorBar that is shown gets a new template while its second item is selected.
        // Expected: the new template shows all items, the second one stays selected, and SelectionChanged is not raised.
        // A failure means: another template for a SelectorBar that is shown ends the app.
        [TestMethod]
        [TestProperty("Description", "Verifies a SelectorBar that is shown keeps its items and its selection with a new template.")]
        public void VerifyNewTemplateKeepsItemsAndSelection()
        {
            VerifyTemplateChangeKeepsItemsAndSelection(focusSelectedItem: false, SetNewTemplate);
        }

        // The same when the selected item has the focus, as after a click.
        [TestMethod]
        [TestProperty("Description", "Verifies a SelectorBar with a focused item keeps its items and its selection with a new template.")]
        public void VerifyNewTemplateKeepsFocusedItemAndSelection()
        {
            VerifyTemplateChangeKeepsItemsAndSelection(focusSelectedItem: true, SetNewTemplate);
        }

        // The same when the template comes with a style, after another style whose template has no place for the items.
        [TestMethod]
        [TestProperty("Description", "Verifies a SelectorBar that is shown keeps its items and its selection with a style that has a new template.")]
        public void VerifyStyleWithNewTemplateKeepsItemsAndSelection()
        {
            VerifyTemplateChangeKeepsItemsAndSelection(focusSelectedItem: false, selectorBar =>
            {
                ControlTemplate template = selectorBar.Template;
                SetStyleWithTemplate(selectorBar, (ControlTemplate)XamlReader.Load(
                    "<ControlTemplate TargetType='SelectorBar' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><Grid/></ControlTemplate>"));
                selectorBar.UpdateLayout();

                SetStyleWithTemplate(selectorBar, template);
            });
        }

        // Setting the same template again changes nothing, so it is taken away first. The SelectorBar then gets new parts.
        private static void SetNewTemplate(SelectorBar selectorBar)
        {
            ControlTemplate template = selectorBar.Template;
            selectorBar.Template = null;
            selectorBar.Template = template;
        }

        private static void SetStyleWithTemplate(SelectorBar selectorBar, ControlTemplate template)
        {
            var style = new Style(typeof(SelectorBar));
            style.Setters.Add(new Setter(Control.TemplateProperty, template));
            selectorBar.Style = style;
        }

        private void VerifyTemplateChangeKeepsItemsAndSelection(bool focusSelectedItem, Action<SelectorBar> changeTemplate)
        {
            SelectorBar selectorBar = null;
            SelectorBarEventTracker tracker = null;
            SelectorBarItem[] items = null;
            DependencyObject oldTemplateRoot = null;

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    items = new SelectorBarItem[]
                    {
                        new SelectorBarItem() { Text = "First" },
                        new SelectorBarItem() { Text = "Second" },
                        new SelectorBarItem() { Text = "Third" }
                    };
                    selectorBar = CreateSelectorBar(items);
                    tracker = new SelectorBarEventTracker(selectorBar);
                    AssignValidSelectedItem(selectorBar, items[1]);
                    Content = selectorBar;
                });
                WaitForEvent("Waiting for the SelectorBar Loaded event", tracker.LoadedEvent);
                IdleSynchronizer.Wait();

                if (focusSelectedItem)
                {
                    RunOnUIThread.Execute(() =>
                    {
                        Verify.IsTrue(items[1].Focus(FocusState.Keyboard), "Precondition: the selected item takes the focus.");
                    });
                    IdleSynchronizer.Wait();
                }

                RunOnUIThread.Execute(() =>
                {
                    oldTemplateRoot = Microsoft.UI.Xaml.Media.VisualTreeHelper.GetChild(selectorBar, 0);
                    changeTemplate(selectorBar);
                    selectorBar.UpdateLayout();
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreNotSame(oldTemplateRoot, Microsoft.UI.Xaml.Media.VisualTreeHelper.GetChild(selectorBar, 0), "Precondition: the SelectorBar has new parts.");
                    VerifyShownItems(selectorBar, items);
                    Verify.AreSame(items[1], selectorBar.SelectedItem, "The second item stays selected.");
                    Verify.IsTrue(items[1].IsSelected, "The second item is shown as selected.");
                    Verify.AreEqual(1, tracker.SelectionChangedCount, "SelectionChanged was only raised for selecting the second item.");

                    AssignValidSelectedItem(selectorBar, items[2]);
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(items[2].IsSelected, "Another item can be selected with the new template.");
                    Verify.IsFalse(items[1].IsSelected, "The second item is not selected any more.");
                });
            }
            finally
            {
                CleanUp(tracker);
            }
        }

        // Scenario: a SelectorBar with a custom template whose ItemsView does not set a Layout, so that it gets the StackLayout from
        //   the default ItemsView style, is loaded next to an ItemsView with that same StackLayout.
        // Expected: the shared StackLayout still virtualizes.
        // A failure means: loading such a SelectorBar makes other ItemsViews create all their items.
        [TestMethod]
        [TestProperty("Description", "Verifies a SelectorBar does not turn off virtualization in the StackLayout that ItemsViews share by default.")]
        public void VerifySharedDefaultLayoutKeepsVirtualizing()
        {
            VerifySharedLayoutKeepsVirtualizing(useLayoutResource: false);
        }

        // Scenario: the same with a StackLayout from a resource that the custom template and another ItemsView both use.
        // Expected: the shared StackLayout still virtualizes.
        // A failure means: loading such a SelectorBar makes the other ItemsView create all its items.
        [TestMethod]
        [TestProperty("Description", "Verifies a SelectorBar does not turn off virtualization in a StackLayout resource that another list uses.")]
        public void VerifySharedLayoutResourceKeepsVirtualizing()
        {
            VerifySharedLayoutKeepsVirtualizing(useLayoutResource: true);
        }

        private void VerifySharedLayoutKeepsVirtualizing(bool useLayoutResource)
        {
            const string layoutResourceKey = "SelectorBarTestLayout";
            SelectorBar selectorBar = null;
            SelectorBarEventTracker tracker = null;
            ItemsView otherItemsView = null;

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    otherItemsView = new ItemsView();
                    if (useLayoutResource)
                    {
                        otherItemsView.Layout = new StackLayout() { Orientation = Orientation.Horizontal };
                        Application.Current.Resources[layoutResourceKey] = otherItemsView.Layout;
                    }

                    string layoutAttribute = useLayoutResource ? "Layout='{StaticResource " + layoutResourceKey + "}'" : string.Empty;
                    selectorBar = CreateSelectorBar(new SelectorBarItem() { Text = "First" });
                    selectorBar.Template = (ControlTemplate)XamlReader.Load(
                        @"<ControlTemplate TargetType='SelectorBar' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>
                            <ItemsView x:Name='PART_ItemsView' ItemsSource='{TemplateBinding Items}' " + layoutAttribute + @"/>
                        </ControlTemplate>");
                    tracker = new SelectorBarEventTracker(selectorBar);

                    var panel = new StackPanel();
                    panel.Children.Add(selectorBar);
                    panel.Children.Add(otherItemsView);
                    Content = panel;
                });
                WaitForEvent("Waiting for the SelectorBar Loaded event", tracker.LoadedEvent);
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    var sharedLayout = otherItemsView.Layout as StackLayout;
                    Verify.IsNotNull(sharedLayout);
                    Verify.AreSame(sharedLayout, SelectorBarTestHooks.GetItemsViewPart(selectorBar).Layout, "Precondition: both lists use the same StackLayout.");
                    Verify.IsTrue(sharedLayout.IsVirtualizationEnabled, "The shared StackLayout still virtualizes.");
                });
            }
            finally
            {
                CleanUp(tracker);
                RunOnUIThread.Execute(() => Application.Current.Resources.Remove(layoutResourceKey));
            }
        }

        // Scenario: an item that has the resources of the HighContrast theme dictionary, and an item without them whose app sets its
        //   own SelectorBarItemPillFill, go through the states for hover, pressed, selected and disabled. The states are set directly,
        //   so the test needs no mouse and does not change the theme of the machine.
        // Expected: in a contrast theme a hovered or pressed item shows HighlightText on Highlight, only a disabled item is gray, and
        //   the pill never has the color of its background. Without a contrast theme there is no highlight, and the app's own pill
        //   color stays in all enabled states.
        // A failure means: in a contrast theme an item looks disabled while the mouse is over it, or its pill cannot be seen.
        [TestMethod]
        [TestProperty("Data:XamlOptionalChanges", "{DefaultStyleOptimizations:false,DefaultStyleOptimizations:true}")]
        [TestProperty("Description", "Verifies that a hovered or pressed SelectorBarItem has the selection colors in a contrast theme and that only a disabled one is gray.")]
        public void VerifyItemColorsInContrastThemes()
        {
            const string highlight = "SystemColorHighlightColor";
            const string highlightText = "SystemColorHighlightTextColor";
            const string grayText = "SystemColorGrayTextColor";
            string transparent = Colors.Transparent.ToString();
            // The colors in a contrast theme, null where a state has nothing to check. The order matters for the last two: an item
            // that is selected and disabled has both states.
            var states = new (string Name, string Text, string Background, string Pill)[]
            {
                ("UnselectedPointerOver", highlightText, highlight, null),
                ("UnselectedPressed", highlightText, highlight, null),
                ("SelectedPointerOver", highlightText, highlight, highlightText),
                ("SelectedPressed", highlightText, highlight, highlightText),
                ("SelectedNormal", null, transparent, highlight),
                ("Disabled", grayText, transparent, grayText)
            };
            Color appPillColor = Colors.Red;
            SelectorBarItem contrastItem = null;
            SelectorBarItem appItem = null;
            SelectorBarEventTracker tracker = null;
            XamlControlsResources resources = null;

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    contrastItem = new SelectorBarItem() { Text = "Shared", Icon = new SymbolIcon(Symbol.Share) };
                    SelectorBar contrastSelectorBar = CreateSelectorBar(contrastItem);
                    resources = new XamlControlsResources();
                    foreach (var entry in (ResourceDictionary)resources.ThemeDictionaries["HighContrast"])
                    {
                        if (entry.Key is string key && key.StartsWith("SelectorBarItem", StringComparison.Ordinal))
                        {
                            // Where a brush is needed, XAML makes one from a color.
                            contrastSelectorBar.Resources[key] = entry.Value is Color color ? new SolidColorBrush(color) : entry.Value;
                        }
                    }

                    appItem = new SelectorBarItem() { Text = "Favorites" };
                    SelectorBar appSelectorBar = CreateSelectorBar(appItem);
                    appSelectorBar.Resources["SelectorBarItemPillFill"] = new SolidColorBrush(appPillColor);
                    tracker = new SelectorBarEventTracker(appSelectorBar);

                    // The mouse of the test machine must not change the states.
                    var panel = new StackPanel() { IsHitTestVisible = false };
                    panel.Children.Add(contrastSelectorBar);
                    panel.Children.Add(appSelectorBar);
                    Content = panel;
                });
                WaitForEvent("Waiting for the SelectorBar Loaded event", tracker.LoadedEvent);
                IdleSynchronizer.Wait();

                foreach (var state in states)
                {
                    RunOnUIThread.Execute(() =>
                    {
                        Verify.IsTrue(VisualStateManager.GoToState(contrastItem, state.Name, false), "The item has the state " + state.Name + ".");
                        Verify.IsTrue(VisualStateManager.GoToState(appItem, state.Name, false), "The app's item has the state " + state.Name + ".");
                    });
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        if (state.Text != null)
                        {
                            Verify.AreEqual(state.Text, GetColorName(resources, GetPart<TextBlock>(contrastItem, "PART_TextVisual")?.Foreground), state.Name + ": text in a contrast theme");
                            Verify.AreEqual(state.Text, GetColorName(resources, contrastItem.Icon.Foreground), state.Name + ": icon in a contrast theme");
                        }
                        Verify.AreEqual(state.Background, GetColorName(resources, GetPart<Grid>(contrastItem, "PART_ContainerRoot")?.Background), state.Name + ": background in a contrast theme");
                        Verify.AreNotEqual(highlight, GetColorName(resources, GetPart<Grid>(appItem, "PART_ContainerRoot")?.Background), state.Name + ": background without a contrast theme");
                        if (state.Pill != null)
                        {
                            Verify.AreEqual(state.Pill, GetColorName(resources, GetPart<Rectangle>(contrastItem, "PART_SelectionVisual")?.Fill), state.Name + ": pill in a contrast theme");
                            if (state.Name != "Disabled")
                            {
                                Verify.AreEqual(appPillColor.ToString(), GetColorName(resources, GetPart<Rectangle>(appItem, "PART_SelectionVisual")?.Fill), state.Name + ": pill with the app's own color");
                            }
                        }
                    });
                }
            }
            finally
            {
                CleanUp(tracker);
            }
        }

        // Scenario: a loaded SelectorBar with its first item selected gets a SelectedItem that is not in Items, then null, then
        //   its second item.
        // Expected: assigning the foreign item throws an ArgumentException, raises no SelectionChanged, and leaves the first item
        //   and the inner ItemsView selection unaffected (the test does not check what SelectedItem reads back after the throw);
        //   assigning null then raises SelectionChanged and clears the inner ItemsView selection, and the second item selects
        //   normally.
        // A failure means: SelectorBar no longer throws for a SelectedItem outside Items, or the throw disturbs the shown selection.
        [TestMethod]
        [TestProperty("Description", "Verifies assigning a SelectedItem that is not in Items throws ArgumentException and leaves the shown selection unaffected.")]
        public void VerifySettingSelectedItemNotInItemsThrows()
        {
            SelectorBar selectorBar = null;
            SelectorBarEventTracker tracker = null;
            SelectorBarItem[] items = null;

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    items = new SelectorBarItem[]
                    {
                        new SelectorBarItem() { Text = "First" },
                        new SelectorBarItem() { Text = "Second" }
                    };
                    selectorBar = CreateSelectorBar(items);
                    tracker = new SelectorBarEventTracker(selectorBar);
                    Content = selectorBar;
                });
                WaitForEvent("Waiting for the SelectorBar Loaded event", tracker.LoadedEvent);
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(0, tracker.SelectionChangedCount, "Loading without a selection raises no SelectionChanged.");
                    AssignValidSelectedItem(selectorBar, items[0]);
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    ItemsView itemsView = SelectorBarTestHooks.GetItemsViewPart(selectorBar);
                    Verify.AreEqual(1, tracker.SelectionChangedCount);
                    Verify.AreSame(items[0], itemsView.SelectedItem);

                    var foreignItem = new SelectorBarItem() { Text = "Foreign" };
                    Log.Comment("Assigning a SelectorBarItem that is not an element of Items.");
                    // Any exception is caught here so that a wrong exception type fails this assertion instead of escaping the UI callback.
                    Exception thrown = null;
                    try
                    {
                        selectorBar.SelectedItem = foreignItem;
                    }
                    catch (Exception e)
                    {
                        thrown = e;
                    }
                    Verify.IsNotNull(thrown, "Assigning a SelectedItem that is not in Items throws.");
                    Verify.IsTrue(thrown is ArgumentException,
                        "Assigning a SelectedItem that is not in Items throws ArgumentException (E_INVALIDARG), actual: " + (thrown == null ? "no exception" : thrown.GetType().FullName + " 0x" + thrown.HResult.ToString("X8") + " " + thrown.Message));
                    Verify.AreEqual(unchecked((int)0x80070057), thrown == null ? 0 : thrown.HResult, "The exception carries E_INVALIDARG.");

                    Verify.AreEqual(1, tracker.SelectionChangedCount, "The throwing assignment does not raise SelectionChanged.");
                    Verify.IsTrue(items[0].IsSelected, "The first item stays selected.");
                    Verify.IsFalse(items[1].IsSelected);
                    Verify.IsFalse(foreignItem.IsSelected, "The foreign item is not selected.");
                    Verify.AreSame(items[0], itemsView.SelectedItem, "The inner ItemsView still selects the first item.");
                    Verify.AreEqual(1, itemsView.SelectedItems.Count);

                    Log.Comment("Assigning null to SelectedItem.");
                    AssignValidSelectedItem(selectorBar, null);
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    ItemsView itemsView = SelectorBarTestHooks.GetItemsViewPart(selectorBar);
                    Verify.IsNull(selectorBar.SelectedItem);
                    Verify.AreEqual(2, tracker.SelectionChangedCount, "Assigning null raises SelectionChanged.");
                    Verify.IsFalse(items[0].IsSelected);
                    Verify.AreEqual(0, itemsView.SelectedItems.Count, "Assigning null clears the inner ItemsView selection.");

                    AssignValidSelectedItem(selectorBar, items[1]);
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    ItemsView itemsView = SelectorBarTestHooks.GetItemsViewPart(selectorBar);
                    Verify.AreSame(items[1], selectorBar.SelectedItem);
                    Verify.AreEqual(3, tracker.SelectionChangedCount);
                    Verify.IsTrue(items[1].IsSelected);
                    Verify.IsFalse(items[0].IsSelected);
                    Verify.AreSame(items[1], itemsView.SelectedItem);
                });
            }
            finally
            {
                CleanUp(tracker);
            }
        }

        // Scenario: automation peers of SelectorBarItems that have, respectively, AutomationProperties.Name and Text, only Text,
        //   only a Child whose string representation is known, a Child without one, and nothing.
        // Expected: the name falls back from AutomationProperties.Name to Text to the Child's string representation to the
        //   localized SelectorBarItem control name; the localized control type is the word for the role, for every item and for a
        //   plain ItemContainer.
        // A failure means: screen readers announce a SelectorBarItem with the wrong or an empty name or control type.
        [TestMethod]
        [TestProperty("Description", "Verifies SelectorBarItemAutomationPeer name fallbacks and its localized control type.")]
        public void VerifySelectorBarItemAutomationPeerNameFallbacksAndControlType()
        {
            RunOnUIThread.Execute(() =>
            {
                var namedItem = new SelectorBarItem() { Text = "TextValue" };
                AutomationProperties.SetName(namedItem, "NameValue");
                var textItem = new SelectorBarItem() { Text = "TextValue" };
                var stringableChildItem = new SelectorBarItem() { Child = new StringRepresentableGrid("ChildValue") };
                var plainChildItem = new SelectorBarItem() { Child = new TextBlock() { Text = "Not a name source" } };
                var bareItem = new SelectorBarItem();
                var itemContainer = new ItemContainer();

                var panel = new StackPanel();
                foreach (UIElement element in new UIElement[] { namedItem, textItem, stringableChildItem, plainChildItem, bareItem, itemContainer })
                {
                    panel.Children.Add(element);
                }
                Content = panel;
                Content.UpdateLayout();

                AutomationPeer namedPeer = GetPeer(namedItem);
                AutomationPeer textPeer = GetPeer(textItem);
                AutomationPeer stringableChildPeer = GetPeer(stringableChildItem);
                AutomationPeer plainChildPeer = GetPeer(plainChildItem);
                AutomationPeer barePeer = GetPeer(bareItem);

                string defaultName = barePeer.GetName();
                Log.Comment("Default SelectorBarItem name: " + defaultName);
                Verify.IsFalse(string.IsNullOrEmpty(defaultName), "A bare item still has a name (the localized default SelectorBarItem name).");

                Verify.AreEqual("NameValue", namedPeer.GetName(), "AutomationProperties.Name wins over Text.");
                Verify.AreEqual("TextValue", textPeer.GetName(), "Text is used without AutomationProperties.Name.");
                Verify.AreEqual("ChildValue", stringableChildPeer.GetName(), "The Child's string representation is used without Name and Text.");
                Verify.AreEqual(defaultName, plainChildPeer.GetName(), "A Child without a string representation falls back to the default name.");

                foreach (AutomationPeer peer in new AutomationPeer[] { namedPeer, textPeer, stringableChildPeer, plainChildPeer, barePeer })
                {
                    Verify.AreEqual(GetWordForRole(AutomationControlType.ListItem), peer.GetLocalizedControlType(), "Every SelectorBarItem uses the word for its role as localized control type.");
                    Verify.AreEqual("Microsoft.UI.Xaml.Controls.SelectorBarItem", peer.GetClassName(), "The class name is the full runtime class name.");
                }

                string itemContainerControlType = GetPeer(itemContainer).GetLocalizedControlType();
                Log.Comment("ItemContainer localized control type: " + itemContainerControlType);
                Verify.AreEqual(GetWordForRole(AutomationControlType.ListItem), itemContainerControlType, "An ItemContainer uses the word for its role too.");

                Content = null;
            });
            IdleSynchronizer.Wait();
        }

        // Scenario: a SelectorBarItem and a plain ItemContainer, first as they are, then with a role that the app gives them, then
        //   with the app's own AutomationProperties.LocalizedControlType.
        // Expected: the localized control type is the framework's word for ListItem, then the one for the role from the app, and the
        //   app's own text wins over both.
        // A failure means: screen readers say a class name, for example "Recent, SelectorBarItem", instead of the word for the role.
        [TestMethod]
        [TestProperty("Description", "Verifies the localized control type of SelectorBarItem and ItemContainer is the word for their role.")]
        public void VerifyLocalizedControlTypeIsTheWordForTheRole()
        {
            RunOnUIThread.Execute(() =>
            {
                var selectorBarItem = new SelectorBarItem() { Text = "Recent" };
                var itemContainer = new ItemContainer();

                var panel = new StackPanel();
                panel.Children.Add(selectorBarItem);
                panel.Children.Add(itemContainer);
                Content = panel;
                Content.UpdateLayout();

                foreach (UIElement element in new UIElement[] { selectorBarItem, itemContainer })
                {
                    AutomationPeer peer = GetPeer(element);
                    if (peer == null) { continue; } // GetPeer logged the failure.
                    string className = peer.GetClassName();

                    Verify.AreEqual(GetWordForRole(AutomationControlType.ListItem), peer.GetLocalizedControlType(), className + " uses the word for its role.");

                    AutomationProperties.SetAutomationControlType(element, AutomationControlType.Button);
                    Verify.AreEqual(GetWordForRole(AutomationControlType.Button), peer.GetLocalizedControlType(), className + " uses the word for the role from the app.");

                    AutomationProperties.SetLocalizedControlType(element, "view");
                    Verify.AreEqual("view", peer.GetLocalizedControlType(), className + " uses the text from the app.");
                }

                Content = null;
            });
            IdleSynchronizer.Wait();
        }

        // Assigns an item of Items (or null) as SelectedItem; that assignment must not throw. An unexpected exception becomes a
        // test failure here instead of escaping the UI callback.
        private static void AssignValidSelectedItem(SelectorBar selectorBar, SelectorBarItem item)
        {
            try
            {
                selectorBar.SelectedItem = item;
            }
            catch (Exception e)
            {
                Verify.Fail("Assigning " + (item == null ? "null" : "the Items element '" + item.Text + "'") + " as SelectedItem threw " +
                    e.GetType().FullName + " 0x" + e.HResult.ToString("X8") + ": " + e.Message);
            }
        }

        // Detaches the tracker's handlers and clears the test content on the UI thread, then releases the wait handle.
        private void CleanUp(SelectorBarEventTracker tracker)
        {
            RunOnUIThread.Execute(() =>
            {
                tracker?.Detach();
                Content = null;
            });
            IdleSynchronizer.Wait();
            tracker?.Dispose();
        }

        // Counts SelectionChanged events and signals Loaded for one SelectorBar; Detach (UI thread) removes both handlers.
        private sealed class SelectorBarEventTracker : IDisposable
        {
            private readonly SelectorBar _selectorBar;
            private readonly global::Windows.Foundation.TypedEventHandler<SelectorBar, SelectorBarSelectionChangedEventArgs> _selectionChangedHandler;
            private readonly RoutedEventHandler _loadedHandler;
            private bool _isAttached;

            public SelectorBarEventTracker(SelectorBar selectorBar)
            {
                _selectorBar = selectorBar;
                _selectionChangedHandler = (SelectorBar sender, SelectorBarSelectionChangedEventArgs args) => SelectionChangedCount++;
                _loadedHandler = (object sender, RoutedEventArgs args) => LoadedEvent.Set();
                _selectorBar.SelectionChanged += _selectionChangedHandler;
                _selectorBar.Loaded += _loadedHandler;
                _isAttached = true;
            }

            public int SelectionChangedCount { get; private set; }

            public AutoResetEvent LoadedEvent { get; } = new AutoResetEvent(false);

            public void Detach()
            {
                if (_isAttached)
                {
                    _selectorBar.SelectionChanged -= _selectionChangedHandler;
                    _selectorBar.Loaded -= _loadedHandler;
                    _isAttached = false;
                }
            }

            public void Dispose()
            {
                LoadedEvent.Dispose();
            }
        }
        private static SelectorBar CreateSelectorBar(params SelectorBarItem[] items)
        {
            var selectorBar = new SelectorBar();
            foreach (SelectorBarItem item in items)
            {
                selectorBar.Items.Add(item);
            }
            Verify.AreEqual(items.Length, selectorBar.Items.Count);
            return selectorBar;
        }

        // Verifies that each given item is laid out and that together they fill the width of the SelectorBar.
        private static void VerifyShownItems(SelectorBar selectorBar, params SelectorBarItem[] shownItems)
        {
            double shownItemsWidth = 0;
            foreach (SelectorBarItem item in shownItems)
            {
                Verify.IsTrue(item.ActualWidth > 0, "The visible item '" + item.Text + "' is shown, its width: " + item.ActualWidth);
                shownItemsWidth += item.ActualWidth;
            }
            Verify.IsTrue(selectorBar.ActualWidth > 0 && Math.Abs(selectorBar.ActualWidth - shownItemsWidth) <= 1,
                "The SelectorBar is as wide as its visible items, its width: " + selectorBar.ActualWidth + ", items: " + shownItemsWidth);
        }

        private static T GetPart<T>(SelectorBarItem item, string name) where T : FrameworkElement
        {
            var part = item.FindVisualChildByName(name) as T;
            Verify.IsNotNull(part, "The item has the part " + name + ".");
            return part;
        }

        // Returns the name of the system color that a brush stands for, or the color itself. Without a contrast theme all brushes of
        // the system colors have the same placeholder color, so those are told apart by the object.
        private static string GetColorName(ResourceDictionary resources, Brush brush)
        {
            var color = (brush as SolidColorBrush)?.Color;
            foreach (string name in new[] { "SystemColorHighlightColor", "SystemColorHighlightTextColor", "SystemColorGrayTextColor" })
            {
                if (ReferenceEquals(brush, resources[name + "Brush"]) || Equals(color, Application.Current.Resources[name]))
                {
                    return name;
                }
            }
            return color == null ? "no color" : color.ToString();
        }

        private static AutomationPeer GetPeer(UIElement element)
        {
            AutomationPeer peer = FrameworkElementAutomationPeer.CreatePeerForElement(element);
            Verify.IsNotNull(peer);
            if (element is SelectorBarItem)
            {
                Verify.IsTrue(peer is SelectorBarItemAutomationPeer, "A SelectorBarItem creates a SelectorBarItemAutomationPeer.");
            }
            return peer;
        }

        // Returns the framework's word for the role, in the language of the app.
        private static string GetWordForRole(AutomationControlType role)
        {
            var element = new Grid();
            AutomationProperties.SetAutomationControlType(element, role);
            string word = new FrameworkElementAutomationPeer(element).GetLocalizedControlType();
            GC.KeepAlive(element);
            Verify.IsFalse(string.IsNullOrEmpty(word), "The framework has a word for the role " + role + ".");
            return word;
        }

        private static void WaitForEvent(string logComment, EventWaitHandle eventWaitHandle)
        {
            Log.Comment(logComment);
            Verify.IsTrue(eventWaitHandle.WaitOne(TimeSpan.FromMilliseconds(c_MaxWaitDurationInMs)), logComment + " timed out.");
        }

        // A Child element whose string representation (ToString) is a fixed value.
        private sealed partial class StringRepresentableGrid : Grid
        {
            private readonly string _representation;

            public StringRepresentableGrid(string representation)
            {
                _representation = representation;
            }

            public override string ToString()
            {
                return _representation;
            }
        }
    }
}
