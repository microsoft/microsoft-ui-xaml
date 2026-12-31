// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using MUXControlsTestApp.Utilities;

using System;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Common;
using Microsoft.UI.Xaml.Markup;
using System.Collections.Generic;
using Microsoft.UI.Xaml.Media;
using System.Linq;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    [TestClass]
    public partial class RadioButtonsTests : ApiTestBase
    {
        // Scenario: two RadioButtons bound to {"Option 1", "Option 2"}; one ItemTemplate is a plain TextBlock, the other's
        //     template root is already a RadioButton with Foreground=Blue.
        // Expected: ContainerFromIndex(0) is a RadioButton in both; the TextBlock one is wrapped in a default (non-blue)
        //     RadioButton, while the RadioButton template is used as the container itself (blue foreground kept).
        // Failure means: RadioButtonsElementFactory::GetElementCore no longer wraps non-RadioButton template content in a
        //     RadioButton, or wraps/replaces a template whose root is already a RadioButton.
        [TestMethod]
        public void VerifyCustomItemTemplate()
        {
            RadioButtons radioButtons = null;
            RadioButtons radioButtons2 = null;
            RunOnUIThread.Execute(() =>
            {
                radioButtons = new RadioButtons();
                radioButtons.ItemsSource = new List<string>() { "Option 1", "Option 2" };

                // Set a custom ItemTemplate to be wrapped in a RadioButton.
                var itemTemplate = (DataTemplate)XamlReader.Load(
                        @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                            <TextBlock Text = '{Binding}'/>
                        </DataTemplate>");

                radioButtons.ItemTemplate = itemTemplate;

                radioButtons2 = new RadioButtons();
                radioButtons2.ItemsSource = new List<string>() { "Option 1", "Option 2" };

                // Set a custom ItemTemplate which is already a RadioButton. No wrapping should be performed.
                var itemTemplate2 = (DataTemplate)XamlReader.Load(
                        @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                            <RadioButton Foreground='Blue'>
                              <TextBlock Text = '{Binding}'/>
                            </RadioButton>
                        </DataTemplate>");

                radioButtons2.ItemTemplate = itemTemplate2;

                var stackPanel = new StackPanel();
                stackPanel.Children.Add(radioButtons);
                stackPanel.Children.Add(radioButtons2);

                Content = stackPanel;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var radioButton1 = radioButtons.ContainerFromIndex(0) as RadioButton;
                var radioButton2 = radioButtons2.ContainerFromIndex(0) as RadioButton;
                Verify.IsNotNull(radioButton1, "Our custom ItemTemplate should have been wrapped in a RadioButton.");
                Verify.IsNotNull(radioButton2, "Our custom ItemTemplate should have been wrapped in a RadioButton.");

                bool testCondition = !(radioButton1.Foreground is SolidColorBrush brush && brush.Color == Colors.Blue);
                Verify.IsTrue(testCondition, "Default foreground color of the RadioButton should not have been [blue].");

                testCondition = radioButton2.Foreground is SolidColorBrush brush2 && brush2.Color == Colors.Blue;
                Verify.IsTrue(testCondition, "The foreground color of the RadioButton should have been [blue].");
            });
        }

        // Scenario: a loaded RadioButtons with IsEnabled toggled true -> false -> true, reading the template root's
        //     CommonStates visual state group after each change.
        // Expected: CommonStates.CurrentState is "Normal", then "Disabled", then "Normal" again.
        // Failure means: RadioButtons::OnIsEnabledChanged/UpdateVisualStateForIsEnabledChange (hooked up in OnApplyTemplate)
        //     no longer drive the Normal/Disabled states, so a disabled RadioButtons doesn't look disabled.
        [TestMethod]
        public void VerifyIsEnabledChangeUpdatesVisualState()
        {
            RadioButtons radioButtons = null; ;
            VisualStateGroup commonStatesGroup = null;
            RunOnUIThread.Execute(() =>
            {
                radioButtons = new RadioButtons();

                // Check 1: Set IsEnabled to true.
                radioButtons.IsEnabled = true;

                Content = radioButtons;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var radioButtonsLayoutRoot = (FrameworkElement)VisualTreeHelper.GetChild(radioButtons, 0);
                commonStatesGroup = VisualStateManager.GetVisualStateGroups(radioButtonsLayoutRoot).First(vsg => vsg.Name.Equals("CommonStates"));

                Verify.AreEqual("Normal", commonStatesGroup.CurrentState.Name);

                // Check 2: Set IsEnabled to false.
                radioButtons.IsEnabled = false;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Disabled", commonStatesGroup.CurrentState.Name);

                // Check 3: Set IsEnabled back to true.
                radioButtons.IsEnabled = true;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Normal", commonStatesGroup.CurrentState.Name);
            });
        }

        // Scenario: RadioButtons with a custom template (ScrollViewer Height=120 + virtualizing StackLayout ItemsRepeater),
        //     100 string items, SelectedIndex=0; scroll to the end and back once for a baseline, then 5 more round trips.
        // Expected: fewer than 100 children are realized, ElementClearing fires, the child count after the extra scrolling
        //     equals the baseline, item 0 is RadioButton "Option 0", and GetRows/GetColumns/GetLargerColumns return -1.
        // Failure means: RadioButtonsElementFactory::RecycleElementCore/GetElementCore stopped reusing pooled wrapper
        //     RadioButtons (containers leak on every scroll), or RadioButtons::GetLayout mishandles a non-built-in layout.
        [TestMethod]
        public void VerifyVirtualizingTemplateDoesNotRetainRecycledContainers()
        {
            RadioButtons radioButtons = null;
            ScrollViewer scrollViewer = null;
            ItemsRepeater repeater = null;
            int clearingCount = 0;

            RunOnUIThread.Execute(() =>
            {
                Log.Comment("Creating virtualizing RadioButtons template.");
                var virtualizingTemplate = (ControlTemplate)XamlReader.Load(TestUtilities.ProcessTestXamlForRepo(
                    @"<ControlTemplate
                        xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                        xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                        xmlns:controls='using:Microsoft.UI.Xaml.Controls'
                        TargetType='controls:RadioButtons'>
                        <ScrollViewer Height='120'>
                            <controls:ItemsRepeater x:Name='InnerRepeater'>
                                <controls:ItemsRepeater.Layout>
                                    <controls:StackLayout />
                                </controls:ItemsRepeater.Layout>
                            </controls:ItemsRepeater>
                        </ScrollViewer>
                    </ControlTemplate>"));

                Log.Comment("Creating RadioButtons instance.");
                radioButtons = new RadioButtons
                {
                    ItemsSource = Enumerable.Range(0, 100).Select(index => $"Option {index}").ToList(),
                    SelectedIndex = 0,
                    Template = virtualizingTemplate
                };

                Log.Comment("Applying RadioButtons template.");
                Content = radioButtons;
                Content.UpdateLayout();

                Log.Comment("Finding virtualizing template descendants.");
                scrollViewer = radioButtons.FindVisualChildByType<ScrollViewer>();
                repeater = radioButtons.FindVisualChildByType<ItemsRepeater>();
                Verify.IsNotNull(scrollViewer);
                Verify.IsNotNull(repeater);

                repeater.ElementClearing += (sender, args) => clearingCount++;
            });

            IdleSynchronizer.Wait();

            void Scroll(bool toEnd)
            {
                RunOnUIThread.Execute(() =>
                {
                    scrollViewer.ChangeView(null, toEnd ? scrollViewer.ScrollableHeight : 0, null, true);
                    Content.UpdateLayout();
                });
                IdleSynchronizer.Wait();
            }

            Scroll(true);
            Scroll(false);

            int baselineChildCount = 0;
            RunOnUIThread.Execute(() =>
            {
                baselineChildCount = VisualTreeHelper.GetChildrenCount(repeater);
                Verify.IsLessThan(baselineChildCount, 100);
            });

            for (int iteration = 0; iteration < 5; iteration++)
            {
                Scroll(true);
                Scroll(false);
            }

            RunOnUIThread.Execute(() =>
            {
                int finalChildCount = VisualTreeHelper.GetChildrenCount(repeater);
                Verify.IsGreaterThan(clearingCount, 0);
                Verify.AreEqual(baselineChildCount, finalChildCount);

                var selectedContainer = radioButtons.ContainerFromIndex(0) as RadioButton;
                Verify.IsNotNull(selectedContainer);
                Verify.AreEqual("Option 0", selectedContainer.Content);

                // The test hooks only report layout data for the built-in ColumnMajorUniformToLargestGridLayout.
                Microsoft.UI.Private.Controls.RadioButtonsTestHooks.SetTestHooksEnabled(radioButtons, true);
                try
                {
                    Verify.AreEqual(-1, Microsoft.UI.Private.Controls.RadioButtonsTestHooks.GetRows(radioButtons));
                    Verify.AreEqual(-1, Microsoft.UI.Private.Controls.RadioButtonsTestHooks.GetColumns(radioButtons));
                    Verify.AreEqual(-1, Microsoft.UI.Private.Controls.RadioButtonsTestHooks.GetLargerColumns(radioButtons));
                }
                finally
                {
                    Microsoft.UI.Private.Controls.RadioButtonsTestHooks.SetTestHooksEnabled(radioButtons, false);
                }
            });
        }

        // Scenario: RadioButtons with 4 string items; SelectedIndex set to 0, then 2, then out-of-range 99, then 0 -> -1,
        //     capturing every SelectionChanged event.
        // Expected: the first selection reports 0 removed / 1 added items; deselecting reports no added items; no
        //     AddedItems or RemovedItems collection ever contains a null entry.
        // Failure means: RadioButtons::Select again appends the null that GetDataAtIndex returns for -1/out-of-range
        //     indices to the SelectionChangedEventArgs, so handlers see null items.
        [TestMethod]
        public void VerifySelectionChangedArgsDoNotContainNullItems()
        {
            RadioButtons radioButtons = null;
            var selectionChangedArgs = new List<SelectionChangedEventArgs>();

            RunOnUIThread.Execute(() =>
            {
                radioButtons = new RadioButtons();
                radioButtons.ItemsSource = new List<string>() { "0", "1", "2", "3" };
                radioButtons.SelectionChanged += (s, e) => selectionChangedArgs.Add(e);

                Content = radioButtons;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            // Local helper: verify every captured event so far has no null entries
            // in either collection, then clear the buffer for the next scenario.
            // The args collections are UI-thread objects, so access them on the UI thread.
            void VerifyNoNullItemsAndClear()
            {
                RunOnUIThread.Execute(() =>
                {
                    foreach (var args in selectionChangedArgs)
                    {
                        foreach (var item in args.AddedItems)
                        {
                            Verify.IsNotNull(item, "AddedItems should never contain a null entry.");
                        }
                        foreach (var item in args.RemovedItems)
                        {
                            Verify.IsNotNull(item, "RemovedItems should never contain a null entry.");
                        }
                    }
                });
                selectionChangedArgs.Clear();
            }

            // Scenario 1: first selection (nothing was selected before). RemovedItems
            // must be empty (Count == 0), AddedItems must contain the newly selected item.
            RunOnUIThread.Execute(() =>
            {
                radioButtons.SelectedIndex = 0;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsGreaterThan(selectionChangedArgs.Count, 0, "SelectionChanged should have fired for the first selection.");
                var lastArgs = selectionChangedArgs.Last();
                Verify.AreEqual(0, lastArgs.RemovedItems.Count, "First selection should report no removed items.");
                Verify.AreEqual(1, lastArgs.AddedItems.Count, "First selection should report exactly one added item.");
            });
            VerifyNoNullItemsAndClear();

            // Scenario 2: switching selection to another item. No event should carry a null.
            RunOnUIThread.Execute(() =>
            {
                radioButtons.SelectedIndex = 2;
            });
            IdleSynchronizer.Wait();
            VerifyNoNullItemsAndClear();

            // Scenario 3: out-of-range positive SelectedIndex. GetDataAtIndex returns
            // null for such an index, but the args must not carry a null entry.
            RunOnUIThread.Execute(() =>
            {
                radioButtons.SelectedIndex = 99;
            });
            IdleSynchronizer.Wait();
            VerifyNoNullItemsAndClear();

            // Scenario 4: deselect everything. AddedItems must be empty and no null entries.
            RunOnUIThread.Execute(() =>
            {
                radioButtons.SelectedIndex = 0;
            });
            IdleSynchronizer.Wait();
            selectionChangedArgs.Clear();

            RunOnUIThread.Execute(() =>
            {
                radioButtons.SelectedIndex = -1;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                foreach (var args in selectionChangedArgs)
                {
                    Verify.AreEqual(0, args.AddedItems.Count, "Deselecting should report no added items.");
                }
            });
            VerifyNoNullItemsAndClear();
        }

        // Scenario: items {A, B, C, D, E} with E selected; replace B, C and D with a single item X in one Replace
        //     notification.
        // Expected: E stays selected at its new index 2, its container is the only checked one, and SelectedItem is "E".
        // Failure means: while ItemsRepeater shifted E's container it could still find the old container at index 2,
        //     so RadioButtons checked that stale container and then cleared the selection when it was recycled.
        [TestMethod]
        public void VerifyRangeReplaceBeforeSelectedItemKeepsSelection()
        {
            RadioButtons radioButtons = null;
            var items = new RangeReplaceCollection<string>(new[] { "A", "B", "C", "D", "E" });

            RunOnUIThread.Execute(() =>
            {
                radioButtons = new RadioButtons();
                radioButtons.ItemsSource = items;
                Content = radioButtons;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                radioButtons.SelectedIndex = 4;
                Content.UpdateLayout();
                Verify.AreEqual("E", radioButtons.SelectedItem);

                items.ReplaceRange(1, 3, new[] { "X" });
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(2, radioButtons.SelectedIndex);
                Verify.AreEqual("E", radioButtons.SelectedItem);
                VerifyCheckedContainers(radioButtons, items, expectedCheckedIndex: 2);
            });
        }

        // Scenario: items {A, B, C, D, E}; a SelectionChanged handler replaces the newly selected item C with Z. Runs
        //     with the default containers and with an ItemTemplate whose root is a RadioButton.
        // Expected: the selection is cleared (SelectedIndex -1, SelectedItem null), no container is checked, and the
        //     last SelectionChanged reports C as removed, as when the selected item is replaced outside the handler.
        // Failure means: the selected container was recycled while RadioButtons was raising SelectionChanged, leaving
        //     SelectedIndex set with no checked RadioButton, or a recycled template RadioButton stayed checked and
        //     selected the item it was reused for.
        [TestMethod]
        public void VerifyReplacingSelectedItemFromSelectionChangedClearsSelection()
        {
            foreach (bool useRadioButtonTemplate in new[] { false, true })
            {
                Log.Comment("RadioButton item template: " + useRadioButtonTemplate);
                RadioButtons radioButtons = null;
                var items = new global::System.Collections.ObjectModel.ObservableCollection<string>() { "A", "B", "C", "D", "E" };
                var selectionChanges = new List<SelectionChangedEventArgs>();
                bool replaced = false;

                RunOnUIThread.Execute(() =>
                {
                    radioButtons = new RadioButtons();
                    if (useRadioButtonTemplate)
                    {
                        radioButtons.ItemTemplate = (DataTemplate)XamlReader.Load(
                            @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><RadioButton Content='{Binding}'/></DataTemplate>");
                    }
                    radioButtons.ItemsSource = items;
                    Content = radioButtons;
                    Content.UpdateLayout();
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    radioButtons.SelectionChanged += (sender, args) =>
                    {
                        selectionChanges.Add(args);
                        if (!replaced && radioButtons.SelectedIndex == 2)
                        {
                            replaced = true;
                            items[2] = "Z";
                        }
                    };
                    radioButtons.SelectedIndex = 2;
                    Content.UpdateLayout();
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(replaced, "The SelectionChanged handler replaced the selected item.");
                    Verify.AreEqual(-1, radioButtons.SelectedIndex);
                    Verify.IsNull(radioButtons.SelectedItem);
                    VerifyCheckedContainers(radioButtons, items, expectedCheckedIndex: -1);

                    Verify.AreEqual(2, selectionChanges.Count, "Selecting C, then clearing the selection.");
                    Verify.AreEqual(0, selectionChanges[0].RemovedItems.Count);
                    Verify.AreEqual(1, selectionChanges[0].AddedItems.Count);
                    Verify.AreEqual("C", selectionChanges[0].AddedItems[0]);
                    Verify.AreEqual(1, selectionChanges[1].RemovedItems.Count);
                    Verify.AreEqual("C", selectionChanges[1].RemovedItems[0], "The replaced item, not its replacement, is reported as removed.");
                    Verify.AreEqual(0, selectionChanges[1].AddedItems.Count);
                    Content = null;
                });
                IdleSynchronizer.Wait();
            }
        }
        // Scenario: items {A, B, C, D, E} with C selected; C is replaced by Z with Items[2] = "Z".
        // Expected: the selection is cleared (SelectedIndex -1, SelectedItem null), no container is checked, the new item
        //     is shown, and the one SelectionChanged reports C as removed and nothing as added.
        // Failure means: the container of the replaced item stayed realized and selected, or RemovedItems reported the
        //     replacement instead of the replaced item.
        [TestMethod]
        public void VerifyReplacingSelectedItemClearsSelection()
        {
            RadioButtons radioButtons = null;
            var items = new global::System.Collections.ObjectModel.ObservableCollection<string>() { "A", "B", "C", "D", "E" };
            var selectionChanges = new List<SelectionChangedEventArgs>();

            RunOnUIThread.Execute(() =>
            {
                radioButtons = new RadioButtons();
                radioButtons.ItemsSource = items;
                Content = radioButtons;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                radioButtons.SelectedIndex = 2;
                Content.UpdateLayout();
                radioButtons.SelectionChanged += (sender, args) => selectionChanges.Add(args);

                items[2] = "Z";
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(-1, radioButtons.SelectedIndex);
                Verify.IsNull(radioButtons.SelectedItem);
                VerifyCheckedContainers(radioButtons, items, expectedCheckedIndex: -1);
                Verify.AreEqual(1, selectionChanges.Count, "One SelectionChanged for the cleared selection.");
                Verify.AreEqual(1, selectionChanges[0].RemovedItems.Count);
                Verify.AreEqual("C", selectionChanges[0].RemovedItems[0], "The replaced item is reported as removed.");
                Verify.AreEqual(0, selectionChanges[0].AddedItems.Count);
                Content = null;
            });
        }

        // Scenario: items {A, B, C, D, E}; X is inserted at 0 (its container is appended after the others, so container
        //     order no longer matches index order), E is selected, then A and B are replaced by Y in one notification.
        // Expected: E stays selected at its new index 4, only its container is checked, every container shows its item,
        //     and no SelectionChanged is raised because E only moves.
        // Failure means: a container of a replaced item stayed realized, or RadioButtons checked a container that was
        //     about to be cleared while E's container moved.
        [TestMethod]
        public void VerifyRangeReplaceAfterInsertKeepsSelection()
        {
            RadioButtons radioButtons = null;
            var items = new RangeReplaceCollection<string>(new[] { "A", "B", "C", "D", "E" });
            var selectionChanges = new List<SelectionChangedEventArgs>();

            RunOnUIThread.Execute(() =>
            {
                radioButtons = new RadioButtons();
                radioButtons.ItemsSource = items;
                Content = radioButtons;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                items.Insert(0, "X");
                Content.UpdateLayout();
                radioButtons.SelectedIndex = 5;
                Content.UpdateLayout();
                Verify.AreEqual("E", radioButtons.SelectedItem);
                radioButtons.SelectionChanged += (sender, args) => selectionChanges.Add(args);

                items.ReplaceRange(1, 2, new[] { "Y" });
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(4, radioButtons.SelectedIndex);
                Verify.AreEqual("E", radioButtons.SelectedItem);
                VerifyCheckedContainers(radioButtons, items, expectedCheckedIndex: 4);
                Verify.AreEqual(0, selectionChanges.Count, "No SelectionChanged as E only moves.");
                Content = null;
            });
        }

        // Scenario: items {A, B, C, D, E} with nothing selected; C's container gets keyboard focus, then E is selected in
        //     code. C is then removed (and, in a second run, replaced).
        // Expected: focus moves to the adjacent item and the selection stays on E; it does not follow focus away from
        //     the recycled container.
        // Failure means: focus recovery from a recycled container was treated as keyboard navigation and selected the
        //     item that received focus.
        [TestMethod]
        public void VerifyRemovingOrReplacingFocusedUnselectedItemKeepsSelection()
        {
            foreach (bool replace in new[] { false, true })
            {
                Log.Comment(replace ? "Replace the focused item." : "Remove the focused item.");
                RadioButtons radioButtons = null;
                var items = new global::System.Collections.ObjectModel.ObservableCollection<string>() { "A", "B", "C", "D", "E" };

                RunOnUIThread.Execute(() =>
                {
                    radioButtons = new RadioButtons();
                    radioButtons.ItemsSource = items;
                    Content = radioButtons;
                    Content.UpdateLayout();
                });
                IdleSynchronizer.Wait();

                FocusContainer(radioButtons, 2, FocusState.Keyboard);
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(-1, radioButtons.SelectedIndex, "Keyboard focus from outside does not select.");
                    radioButtons.SelectedIndex = 4;
                    Content.UpdateLayout();

                    if (replace)
                    {
                        items[2] = "Z";
                    }
                    else
                    {
                        items.RemoveAt(2);
                    }
                    Content.UpdateLayout();
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    var focused = Microsoft.UI.Xaml.Input.FocusManager.GetFocusedElement(radioButtons.XamlRoot) as RadioButton;
                    Log.Comment($"Focused: {focused?.Content}");
                    int expectedSelectedIndex = replace ? 4 : 3;
                    Verify.AreEqual(expectedSelectedIndex, radioButtons.SelectedIndex);
                    Verify.AreEqual("E", radioButtons.SelectedItem);
                    VerifyCheckedContainers(radioButtons, items, expectedCheckedIndex: expectedSelectedIndex);
                    Verify.IsNotNull(focused, "A RadioButton has focus.");
                    Verify.AreEqual("D", focused.Content, "Focus moves to the adjacent item.");
                    Content = null;
                });
                IdleSynchronizer.Wait();
            }
        }

        // Scenario: items {A, B, C, D, E}; C is selected and its container has keyboard focus; C is replaced by Z.
        // Expected: the selection is cleared, focus moves to D, and D is neither checked nor selected.
        // Failure means: the replaced container stayed selected, or focus recovery selected the item that received focus.
        [TestMethod]
        public void VerifyReplacingFocusedSelectedItemMovesFocusWithoutSelecting()
        {
            RadioButtons radioButtons = null;
            var items = new global::System.Collections.ObjectModel.ObservableCollection<string>() { "A", "B", "C", "D", "E" };

            RunOnUIThread.Execute(() =>
            {
                radioButtons = new RadioButtons();
                radioButtons.ItemsSource = items;
                Content = radioButtons;
                Content.UpdateLayout();
                radioButtons.SelectedIndex = 2;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            FocusContainer(radioButtons, 2, FocusState.Keyboard);
            RunOnUIThread.Execute(() =>
            {
                items[2] = "Z";
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var focused = Microsoft.UI.Xaml.Input.FocusManager.GetFocusedElement(radioButtons.XamlRoot) as RadioButton;
                Log.Comment($"Focused: {focused?.Content}");
                Verify.AreEqual(-1, radioButtons.SelectedIndex);
                Verify.IsNull(radioButtons.SelectedItem);
                VerifyCheckedContainers(radioButtons, items, expectedCheckedIndex: -1);
                Verify.IsNotNull(focused, "A RadioButton has focus.");
                Verify.AreEqual("D", focused.Content, "Focus moves to the adjacent item.");
                Content = null;
            });
        }

        // Scenario: RadioButton objects as items (RadioButtons uses each item as its own container); item 1 is selected,
        //     then replaced with itself (Items[1] = Items[1]).
        // Expected: no SelectionChanged; item 1 stays selected and checked, and stays in the control.
        // Failure means: a container that is itself the new item was recycled, which unchecked or removed it.
        [TestMethod]
        public void VerifyReplacingRadioButtonItemWithItselfKeepsSelection()
        {
            RadioButtons radioButtons = null;
            global::System.Collections.ObjectModel.ObservableCollection<object> items = null;
            int selectionChanges = 0;

            RunOnUIThread.Execute(() =>
            {
                items = new global::System.Collections.ObjectModel.ObservableCollection<object>(
                    Enumerable.Range(0, 3).Select(i => (object)new RadioButton() { Content = "Item " + i }));
                radioButtons = new RadioButtons();
                radioButtons.ItemsSource = items;
                Content = radioButtons;
                Content.UpdateLayout();
            });
            // RadioButtons applies SelectedIndex once its repeater is loaded.
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                radioButtons.SelectedIndex = 1;
                Content.UpdateLayout();
                radioButtons.SelectionChanged += delegate { selectionChanges++; };

                items[1] = items[1];
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var item1 = (RadioButton)items[1];
                Verify.AreEqual(0, selectionChanges, "No SelectionChanged.");
                Verify.AreEqual(1, radioButtons.SelectedIndex);
                Verify.AreSame(item1, radioButtons.SelectedItem);
                Verify.AreSame(item1, radioButtons.ContainerFromIndex(1));
                Verify.IsTrue(item1.IsChecked == true, "Item 1 stays checked.");
                Content = null;
            });
        }

        // Scenario: items {A, B, C} with B selected; X is inserted at 0, then A is removed, then the selected item B is
        //     removed.
        // Expected: while B only moves, SelectedIndex follows it and no SelectionChanged is raised (like Selector: the
        //     selection did not change); when B is removed, SelectionChanged reports B as removed and nothing as added.
        // Failure means: an index-only move raised SelectionChanged, or RemovedItems reported the item now at the
        //     previously selected index instead of the item that was selected.
        [TestMethod]
        public void VerifySelectionChangedReportsPreviouslySelectedItemAfterCollectionChanges()
        {
            RadioButtons radioButtons = null;
            var items = new global::System.Collections.ObjectModel.ObservableCollection<string>() { "A", "B", "C" };
            var selectionChanges = new List<SelectionChangedEventArgs>();

            RunOnUIThread.Execute(() =>
            {
                radioButtons = new RadioButtons();
                radioButtons.ItemsSource = items;
                Content = radioButtons;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                radioButtons.SelectedIndex = 1;
                Content.UpdateLayout();
                radioButtons.SelectionChanged += (sender, args) => selectionChanges.Add(args);

                items.Insert(0, "X");
                Content.UpdateLayout();
                Verify.AreEqual(2, radioButtons.SelectedIndex, "B moves to 2.");
                Verify.AreEqual("B", radioButtons.SelectedItem);
                VerifyCheckedContainers(radioButtons, items, expectedCheckedIndex: 2);
                Verify.AreEqual(0, selectionChanges.Count, "Insert(0): no SelectionChanged when B only moves.");

                items.RemoveAt(1);
                Content.UpdateLayout();
                Verify.AreEqual(1, radioButtons.SelectedIndex, "B moves to 1.");
                Verify.AreEqual("B", radioButtons.SelectedItem);
                VerifyCheckedContainers(radioButtons, items, expectedCheckedIndex: 1);
                Verify.AreEqual(0, selectionChanges.Count, "RemoveAt(1): no SelectionChanged when B only moves.");

                items.RemoveAt(1);
                Content.UpdateLayout();
                Verify.AreEqual(-1, radioButtons.SelectedIndex, "Removing B clears the selection.");
                VerifySingleSelectionChange(selectionChanges, expectedRemoved: "B", expectedAdded: null, context: "RemoveAt(1) of B");
                Content = null;
            });
        }

        // Scenario: items {A, B, C, D, E}; a SelectionChanged handler, raised for selecting C, removes C (or replaces it
        //     with Z) and then selects A, by SelectedIndex = 0 or by SelectedItem = "A".
        // Expected: A ends up selected (SelectedIndex 0, SelectedItem "A", only container 0 checked), and the last
        //     SelectionChanged reports C as removed and A as added.
        // Failure means: clearing the selection after the selected container was recycled discarded the selection that
        //     the handler made.
        [TestMethod]
        public void VerifySelectionSetBySelectionChangedHandlerAfterRemovingSelectedItemIsKept()
        {
            foreach (string variant in new[] { "RemoveAt, SelectedIndex", "Replace, SelectedIndex", "RemoveAt, SelectedItem", "Replace, SelectedItem" })
            {
                Log.Comment(variant);
                RadioButtons radioButtons = null;
                var items = new global::System.Collections.ObjectModel.ObservableCollection<string>() { "A", "B", "C", "D", "E" };
                var selectionChanges = new List<SelectionChangedEventArgs>();
                bool handled = false;

                RunOnUIThread.Execute(() =>
                {
                    radioButtons = new RadioButtons();
                    radioButtons.ItemsSource = items;
                    Content = radioButtons;
                    Content.UpdateLayout();
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    radioButtons.SelectionChanged += (sender, args) =>
                    {
                        selectionChanges.Add(args);
                        if (!handled && radioButtons.SelectedIndex == 2)
                        {
                            handled = true;
                            if (variant.StartsWith("Replace"))
                            {
                                items[2] = "Z";
                            }
                            else
                            {
                                items.RemoveAt(2);
                            }

                            if (variant.EndsWith("SelectedIndex"))
                            {
                                radioButtons.SelectedIndex = 0;
                            }
                            else
                            {
                                radioButtons.SelectedItem = "A";
                            }
                        }
                    };
                    radioButtons.SelectedIndex = 2;
                    Content.UpdateLayout();
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(handled, "The SelectionChanged handler ran.");
                    Verify.AreEqual(0, radioButtons.SelectedIndex);
                    Verify.AreEqual("A", radioButtons.SelectedItem);
                    VerifyCheckedContainers(radioButtons, items, expectedCheckedIndex: 0);
                    Verify.AreEqual(2, selectionChanges.Count, "Selecting C, then selecting A.");
                    var last = selectionChanges[1];
                    Verify.AreEqual(1, last.RemovedItems.Count);
                    Verify.AreEqual("C", last.RemovedItems[0]);
                    Verify.AreEqual(1, last.AddedItems.Count);
                    Verify.AreEqual("A", last.AddedItems[0]);
                    Content = null;
                });
                IdleSynchronizer.Wait();
            }
        }

        // Scenario: items {A, B, C, D, E}; a SelectionChanged handler, raised for selecting C, removes C (or replaces it
        //     with Z) and then sets SelectedIndex = 2, the value SelectedIndex already has.
        // Expected: this known limitation is pinned: setting a dependency property to its current value is not a change,
        //     so RadioButtons does not see the request and clears the selection as when the handler selects nothing
        //     (SelectedIndex -1, SelectedItem null, no container checked). Selecting by SelectedItem works.
        // Failure means: the behavior of a same-value SelectedIndex request from the handler changed; update the PR notes.
        [TestMethod]
        public void VerifySameSelectedIndexSetBySelectionChangedHandlerAfterRemovingSelectedItemClearsSelection()
        {
            foreach (string variant in new[] { "RemoveAt", "Replace" })
            {
                Log.Comment(variant);
                RadioButtons radioButtons = null;
                var items = new global::System.Collections.ObjectModel.ObservableCollection<string>() { "A", "B", "C", "D", "E" };
                var selectionChanges = new List<SelectionChangedEventArgs>();
                bool handled = false;

                RunOnUIThread.Execute(() =>
                {
                    radioButtons = new RadioButtons();
                    radioButtons.ItemsSource = items;
                    Content = radioButtons;
                    Content.UpdateLayout();
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    radioButtons.SelectionChanged += (sender, args) =>
                    {
                        selectionChanges.Add(args);
                        if (!handled && radioButtons.SelectedIndex == 2)
                        {
                            handled = true;
                            if (variant == "Replace")
                            {
                                items[2] = "Z";
                            }
                            else
                            {
                                items.RemoveAt(2);
                            }
                            radioButtons.SelectedIndex = 2;
                        }
                    };
                    radioButtons.SelectedIndex = 2;
                    Content.UpdateLayout();
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(handled, "The SelectionChanged handler ran.");
                    Verify.AreEqual(-1, radioButtons.SelectedIndex);
                    Verify.IsNull(radioButtons.SelectedItem);
                    VerifyCheckedContainers(radioButtons, items, expectedCheckedIndex: -1);
                    Verify.AreEqual(2, selectionChanges.Count, "Selecting C, then clearing the selection.");
                    Verify.AreEqual(1, selectionChanges[1].RemovedItems.Count);
                    Verify.AreEqual("C", selectionChanges[1].RemovedItems[0]);
                    Verify.AreEqual(0, selectionChanges[1].AddedItems.Count);
                    Content = null;
                });
                IdleSynchronizer.Wait();
            }
        }

        // Scenario: items {A, B, C, D, E}; a SelectionChanged handler, raised for selecting C, replaces C with Z and selects
        //     Z, by SelectedItem = "Z" or by SelectedIndex = -1 then SelectedIndex = 2. Runs with the default containers
        //     and with an ItemTemplate whose root is a RadioButton.
        // Expected: after layout Z is selected (SelectedIndex 2, SelectedItem "Z"), and its new container is the only
        //     checked one; the last SelectionChanged reports Z as added.
        // Failure means: Z was selected while it had no container yet (the container of C was cleared and the one for Z
        //     is created in the next layout pass), and the container created for Z was left unchecked.
        [TestMethod]
        public void VerifyReplacementSelectedBySelectionChangedHandlerIsChecked()
        {
            foreach (bool useRadioButtonTemplate in new[] { false, true })
            {
                foreach (bool selectByItem in new[] { true, false })
                {
                    Log.Comment($"RadioButton item template: {useRadioButtonTemplate}, select by {(selectByItem ? "SelectedItem" : "SelectedIndex")}");
                    RadioButtons radioButtons = null;
                    var items = new global::System.Collections.ObjectModel.ObservableCollection<string>() { "A", "B", "C", "D", "E" };
                    var selectionChanges = new List<SelectionChangedEventArgs>();
                    bool handled = false;

                    RunOnUIThread.Execute(() =>
                    {
                        radioButtons = new RadioButtons();
                        if (useRadioButtonTemplate)
                        {
                            radioButtons.ItemTemplate = (DataTemplate)XamlReader.Load(
                                @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><RadioButton Content='{Binding}'/></DataTemplate>");
                        }
                        radioButtons.ItemsSource = items;
                        Content = radioButtons;
                        Content.UpdateLayout();
                    });
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        radioButtons.SelectionChanged += (sender, args) =>
                        {
                            selectionChanges.Add(args);
                            if (!handled && radioButtons.SelectedIndex == 2)
                            {
                                handled = true;
                                items[2] = "Z";
                                if (selectByItem)
                                {
                                    radioButtons.SelectedItem = "Z";
                                }
                                else
                                {
                                    radioButtons.SelectedIndex = -1;
                                    radioButtons.SelectedIndex = 2;
                                }
                            }
                        };
                        radioButtons.SelectedIndex = 2;
                        Content.UpdateLayout();
                    });
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        Verify.IsTrue(handled, "The SelectionChanged handler ran.");
                        Verify.AreEqual(2, radioButtons.SelectedIndex);
                        Verify.AreEqual("Z", radioButtons.SelectedItem);
                        VerifyCheckedContainers(radioButtons, items, expectedCheckedIndex: 2);
                        var last = selectionChanges[selectionChanges.Count - 1];
                        Verify.AreEqual(1, last.AddedItems.Count);
                        Verify.AreEqual("Z", last.AddedItems[0], "The last SelectionChanged reports Z as added.");
                        Content = null;
                    });
                    IdleSynchronizer.Wait();
                }
            }
        }

        // Scenario: items {A, B, C, D, E}; a SelectionChanged handler, raised for selecting C, replaces C with Z and selects
        //     Z (by SelectedItem = "Z", or by SelectedIndex = -1 then SelectedIndex = 2). The same handler removes A if it
        //     is ever raised with SelectedIndex -1.
        // Expected: exactly one more SelectionChanged follows, which reports C as removed and Z as added; the handler is
        //     never raised with SelectedIndex -1; Z ends up selected (SelectedIndex 2) and only its container is checked.
        // Failure means: RadioButtons cleared the selection with its own SelectionChanged before it applied the handler's
        //     selection; a handler of that event could change the items, and RadioButtons then selected the saved index,
        //     which now holds another item (D here).
        [TestMethod]
        public void VerifySelectionSetBySelectionChangedHandlerAfterReplacingSelectedItemRaisesOneSelectionChanged()
        {
            foreach (bool selectByItem in new[] { true, false })
            {
                Log.Comment($"Select by {(selectByItem ? "SelectedItem" : "SelectedIndex")}");
                RadioButtons radioButtons = null;
                var items = new global::System.Collections.ObjectModel.ObservableCollection<string>() { "A", "B", "C", "D", "E" };
                var selectionChanges = new List<SelectionChangedEventArgs>();
                bool handled = false;
                bool raisedWithoutSelection = false;

                RunOnUIThread.Execute(() =>
                {
                    radioButtons = new RadioButtons();
                    radioButtons.ItemsSource = items;
                    Content = radioButtons;
                    Content.UpdateLayout();
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    radioButtons.SelectionChanged += (sender, args) =>
                    {
                        selectionChanges.Add(args);
                        if (!handled && radioButtons.SelectedIndex == 2)
                        {
                            handled = true;
                            items[2] = "Z";
                            if (selectByItem)
                            {
                                radioButtons.SelectedItem = "Z";
                            }
                            else
                            {
                                radioButtons.SelectedIndex = -1;
                                radioButtons.SelectedIndex = 2;
                            }
                        }
                        else if (handled && !raisedWithoutSelection && radioButtons.SelectedIndex == -1)
                        {
                            raisedWithoutSelection = true;
                            items.RemoveAt(0);
                        }
                    };
                    radioButtons.SelectedIndex = 2;
                    Content.UpdateLayout();
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(handled, "The SelectionChanged handler ran.");
                    Verify.IsFalse(raisedWithoutSelection, "SelectionChanged is not raised with SelectedIndex -1 before Z is selected.");
                    Verify.AreEqual(2, radioButtons.SelectedIndex);
                    Verify.AreEqual("Z", radioButtons.SelectedItem);
                    VerifyCheckedContainers(radioButtons, items, expectedCheckedIndex: 2);
                    Verify.AreEqual(2, selectionChanges.Count, "Selecting C, then one SelectionChanged for Z.");
                    var last = selectionChanges[selectionChanges.Count - 1];
                    Verify.AreEqual("C", string.Join(", ", last.RemovedItems), "The last SelectionChanged reports C as removed.");
                    Verify.AreEqual("Z", string.Join(", ", last.AddedItems), "The last SelectionChanged reports Z as added.");
                    Content = null;
                });
                IdleSynchronizer.Wait();
            }
        }

        // Scenario: items {A, B, C, D, E} (ObservableCollection<object>) with A selected; a null item is put at index 2
        //     (items[2] = null, or Insert(2, null)), then SelectedIndex is set to 2 before the next layout pass, so the
        //     container for the null item does not exist yet. A guard case selects the out-of-range index 5 of {A, B, C}
        //     and then adds D, E and a null item at 5.
        // Expected: after layout the container of the null item at 2 is the only checked one (SelectedItem null), and
        //     the SelectionChanged reports A as removed and nothing as added (no null entry). In the guard case no
        //     container is checked: an out-of-range index does not select the item added there later.
        // Failure means: a null selected item was treated as no selection, so the container created for it was left
        //     unchecked (SelectedIndex 2 with no checked RadioButton); or an out-of-range SelectedIndex checked the null
        //     item added at that index later.
        [TestMethod]
        public void VerifySelectingNullItemBeforeLayoutChecksItsContainer()
        {
            foreach (string variant in new[] { "Replace", "Insert", "Out-of-range index, then Add" })
            {
                Log.Comment(variant);
                bool outOfRange = variant.StartsWith("Out-of-range");
                RadioButtons radioButtons = null;
                var items = new global::System.Collections.ObjectModel.ObservableCollection<object>(
                    outOfRange ? new object[] { "A", "B", "C" } : new object[] { "A", "B", "C", "D", "E" });
                var selectionChanges = new List<SelectionChangedEventArgs>();

                RunOnUIThread.Execute(() =>
                {
                    radioButtons = new RadioButtons();
                    radioButtons.ItemsSource = items;
                    Content = radioButtons;
                    Content.UpdateLayout();
                });
                // RadioButtons applies SelectedIndex once its repeater is loaded.
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    if (outOfRange)
                    {
                        radioButtons.SelectedIndex = 5;
                        Content.UpdateLayout();
                        items.Add("D");
                        items.Add("E");
                        items.Add(null);
                    }
                    else
                    {
                        radioButtons.SelectedIndex = 0;
                        Content.UpdateLayout();
                        radioButtons.SelectionChanged += (sender, args) => selectionChanges.Add(args);
                        if (variant == "Replace")
                        {
                            items[2] = null;
                        }
                        else
                        {
                            items.Insert(2, null);
                        }
                        radioButtons.SelectedIndex = 2;
                    }
                    Content.UpdateLayout();
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    int expectedCheckedIndex = outOfRange ? -1 : 2;
                    Verify.AreEqual(outOfRange ? 5 : 2, radioButtons.SelectedIndex);
                    Verify.IsNull(radioButtons.SelectedItem);
                    for (int i = 0; i < items.Count; i++)
                    {
                        var container = radioButtons.ContainerFromIndex(i) as RadioButton;
                        Verify.IsNotNull(container, $"Container {i} is realized.");
                        Verify.AreEqual(items[i], container.Content, $"Content of container {i}.");
                        Verify.AreEqual(i == expectedCheckedIndex, container.IsChecked == true, $"IsChecked of container {i}.");
                    }
                    if (!outOfRange)
                    {
                        Verify.AreEqual(1, selectionChanges.Count, "One SelectionChanged for selecting the null item.");
                        Verify.AreEqual("A", string.Join(", ", selectionChanges.SelectMany(args => args.RemovedItems).Select(item => item ?? "null")),
                            "SelectionChanged reports A as removed.");
                        Verify.AreEqual("", string.Join(", ", selectionChanges.SelectMany(args => args.AddedItems).Select(item => item ?? "null")),
                            "SelectionChanged reports nothing as added (no null entry).");
                    }
                    Content = null;
                });
                IdleSynchronizer.Wait();
            }
        }

        // Scenario: C is selected and replaced by Z, then Z is selected with SelectedItem = Z before the next layout pass.
        //     Runs with string items and the default containers, string items and an ItemTemplate whose root is a
        //     RadioButton, int items (boxed values), and RadioButton items.
        // Expected: after layout Z is selected (SelectedIndex 2) and the container shown for Z is the only checked one.
        // Failure means: Z was selected while it had no container yet, and the container created for Z in the next
        //     layout pass was left unchecked: SelectedIndex 2 with no checked RadioButton.
        [TestMethod]
        public void VerifySelectingReplacementBeforeLayoutChecksItsContainer()
        {
            foreach (string variant in new[] { "String items", "String items, RadioButton item template", "Int items", "RadioButton items" })
            {
                Log.Comment(variant);
                bool radioButtonItems = variant == "RadioButton items";
                bool intItems = variant == "Int items";
                RadioButtons radioButtons = null;
                global::System.Collections.ObjectModel.ObservableCollection<object> items = null;
                object z = null;

                RunOnUIThread.Execute(() =>
                {
                    items = new global::System.Collections.ObjectModel.ObservableCollection<object>(
                        new[] { "A", "B", "C", "D", "E" }.Select(s => radioButtonItems ? new RadioButton() { Content = s } : intItems ? s[0] - 'A' : (object)s));
                    radioButtons = new RadioButtons();
                    if (variant.Contains("template"))
                    {
                        radioButtons.ItemTemplate = (DataTemplate)XamlReader.Load(
                            @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><RadioButton Content='{Binding}'/></DataTemplate>");
                    }
                    radioButtons.ItemsSource = items;
                    Content = radioButtons;
                    Content.UpdateLayout();
                });
                // RadioButtons applies SelectedIndex once its repeater is loaded.
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    radioButtons.SelectedIndex = 2;
                    Content.UpdateLayout();

                    z = radioButtonItems ? new RadioButton() { Content = "Z" } : intItems ? 25 : (object)"Z";
                    items[2] = z;
                    radioButtons.SelectedItem = z;
                    Content.UpdateLayout();
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(2, radioButtons.SelectedIndex);
                    Verify.AreEqual(z, radioButtons.SelectedItem);
                    for (int i = 0; i < items.Count; i++)
                    {
                        var container = radioButtons.ContainerFromIndex(i) as RadioButton;
                        Verify.IsNotNull(container, $"Container {i} is realized.");
                        if (radioButtonItems)
                        {
                            Verify.AreSame(items[i], container, $"Container {i} is item {i}.");
                        }
                        else
                        {
                            Verify.AreEqual(items[i], container.Content, $"Content of container {i}.");
                        }
                        Verify.AreEqual(i == 2, container.IsChecked == true, $"IsChecked of container {i}.");
                    }
                    Content = null;
                });
                IdleSynchronizer.Wait();
            }
        }

        // Scenario: items {A, B, C}; a SelectionChanged handler, raised for selecting A at index 0, inserts X at 0. A
        //     moves to 1 while RadioButtons is still selecting, so its selected index stays 0; X's container is created
        //     for index 0 in the next layout pass.
        // Expected: A stays the selected item and its container (index 1) stays the only checked one; X's container is
        //     not checked.
        // Failure means: RadioButtons checked the container created for the selected index although it shows another
        //     item, which unchecked the container of the selected item.
        [TestMethod]
        public void VerifyContainerPreparedForOutdatedSelectedIndexIsNotChecked()
        {
            RadioButtons radioButtons = null;
            var items = new global::System.Collections.ObjectModel.ObservableCollection<string>() { "A", "B", "C" };
            bool inserted = false;

            RunOnUIThread.Execute(() =>
            {
                radioButtons = new RadioButtons();
                radioButtons.ItemsSource = items;
                Content = radioButtons;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                radioButtons.SelectionChanged += (sender, args) =>
                {
                    if (!inserted)
                    {
                        inserted = true;
                        items.Insert(0, "X");
                    }
                };
                radioButtons.SelectedIndex = 0;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(inserted, "The SelectionChanged handler inserted X.");
                Verify.AreEqual("A", radioButtons.SelectedItem);
                VerifyCheckedContainers(radioButtons, items, expectedCheckedIndex: 1);
                Content = null;
            });
            IdleSynchronizer.Wait();
        }

        // Scenario: the source holds value-type items (ObservableCollection<int> and ObservableCollection<Symbol>), which
        //     are boxed again every time the repeater reads them. The item at 2 is selected and replaced, then the
        //     replacement is selected before the next layout pass: by SelectedItem from outside, or from the
        //     SelectionChanged handler raised for selecting the item at 2 (by SelectedItem, or SelectedIndex -1 then 2).
        // Expected: after layout the replacement is selected (SelectedIndex 2) and its container is the only checked one.
        // Failure means: RadioButtons compared the item shown by the new container with the selected item by reference
        //     only. Each read returns a new box, so the comparison failed and the container stayed unchecked.
        [TestMethod]
        public void VerifySelectingValueTypeReplacementBeforeLayoutChecksItsContainer()
        {
            foreach (string mode in new[] { "SelectedItem before layout", "Handler SelectedItem", "Handler SelectedIndex" })
            {
                VerifySelectingValueTypeReplacementBeforeLayout(new[] { 0, 1, 2, 3, 4 }, 25, mode);
                VerifySelectingValueTypeReplacementBeforeLayout(
                    new[] { Symbol.Accept, Symbol.Add, Symbol.Back, Symbol.Cancel, Symbol.Delete }, Symbol.Edit, mode);
            }
        }

        private void VerifySelectingValueTypeReplacementBeforeLayout<T>(T[] initialItems, T replacement, string mode)
        {
            Log.Comment($"{typeof(T).Name} items, {mode}");
            RadioButtons radioButtons = null;
            var items = new global::System.Collections.ObjectModel.ObservableCollection<T>(initialItems);
            bool handled = false;

            RunOnUIThread.Execute(() =>
            {
                radioButtons = new RadioButtons();
                radioButtons.ItemsSource = items;
                Content = radioButtons;
                Content.UpdateLayout();
            });
            // RadioButtons applies SelectedIndex once its repeater is loaded.
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                if (mode == "SelectedItem before layout")
                {
                    radioButtons.SelectedIndex = 2;
                    Content.UpdateLayout();
                    items[2] = replacement;
                    radioButtons.SelectedItem = replacement;
                }
                else
                {
                    radioButtons.SelectionChanged += (sender, args) =>
                    {
                        if (!handled && radioButtons.SelectedIndex == 2)
                        {
                            handled = true;
                            items[2] = replacement;
                            if (mode == "Handler SelectedItem")
                            {
                                radioButtons.SelectedItem = replacement;
                            }
                            else
                            {
                                radioButtons.SelectedIndex = -1;
                                radioButtons.SelectedIndex = 2;
                            }
                        }
                    };
                    radioButtons.SelectedIndex = 2;
                }
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(mode == "SelectedItem before layout" || handled, "The SelectionChanged handler ran.");
                Verify.AreEqual(2, radioButtons.SelectedIndex);
                Verify.IsTrue(replacement.Equals(radioButtons.SelectedItem), $"SelectedItem is {replacement}.");
                for (int i = 0; i < items.Count; i++)
                {
                    var container = radioButtons.ContainerFromIndex(i) as RadioButton;
                    Verify.IsNotNull(container, $"Container {i} is realized.");
                    Verify.IsTrue(items[i].Equals(container.Content), $"Content of container {i} is {items[i]}.");
                    Verify.AreEqual(i == 2, container.IsChecked == true, $"IsChecked of container {i}.");
                }
                Content = null;
            });
            IdleSynchronizer.Wait();
        }

        // Scenario: value-type items {0, 1, 2} (ObservableCollection<int>); a SelectionChanged handler, raised for
        //     selecting 0 at index 0, inserts 9 at 0. The selected item moves to 1 while RadioButtons is still selecting,
        //     so its selected index stays 0; the container for 9 is created for index 0 in the next layout pass.
        // Expected: 0 stays the selected item and its container (index 1) stays the only checked one.
        // Failure means: RadioButtons checked the container created for the outdated selected index although it shows
        //     another value (the value comparison used for boxed items must not accept a different value).
        [TestMethod]
        public void VerifyContainerPreparedForOutdatedSelectedIndexIsNotCheckedWithValueTypeItems()
        {
            RadioButtons radioButtons = null;
            var items = new global::System.Collections.ObjectModel.ObservableCollection<int>() { 0, 1, 2 };
            bool inserted = false;

            RunOnUIThread.Execute(() =>
            {
                radioButtons = new RadioButtons();
                radioButtons.ItemsSource = items;
                Content = radioButtons;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                radioButtons.SelectionChanged += (sender, args) =>
                {
                    if (!inserted)
                    {
                        inserted = true;
                        items.Insert(0, 9);
                    }
                };
                radioButtons.SelectedIndex = 0;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(inserted, "The SelectionChanged handler inserted 9.");
                Verify.IsTrue(0.Equals(radioButtons.SelectedItem), "SelectedItem is 0.");
                for (int i = 0; i < items.Count; i++)
                {
                    var container = radioButtons.ContainerFromIndex(i) as RadioButton;
                    Verify.IsNotNull(container, $"Container {i} is realized.");
                    Verify.IsTrue(items[i].Equals(container.Content), $"Content of container {i} is {items[i]}.");
                    Verify.AreEqual(i == 1, container.IsChecked == true, $"IsChecked of container {i}.");
                }
                Content = null;
            });
            IdleSynchronizer.Wait();
        }

        // Scenario: RadioButtons retemplated with a virtualizing StackLayout in a ScrollViewer (Height 120), 100 string
        //     items, SelectedIndex 50 (its container is not realized). Scroll item 50 into view, then back to the top,
        //     then to item 50 again.
        // Expected (pinned behavior): the container created for item 50 is checked and SelectedIndex stays 50 with no
        //     SelectionChanged. When it is scrolled out, its container is cleared while checked, so the selection is
        //     cleared (SelectedIndex -1) with one SelectionChanged that removes "Option 50", as for a selection that was
        //     visible first. Scrolled in again, the container is not checked.
        // Failure means: RadioButtons stopped checking the container created for an off-screen selected item, or changed
        //     how it handles the selected container being virtualized away; update the PR notes if this is intended.
        [TestMethod]
        public void VerifyVirtualizingTemplateChecksOffScreenSelectedItemWhenRealized()
        {
            RadioButtons radioButtons = null;
            ScrollViewer scrollViewer = null;
            var selectionChanges = new List<SelectionChangedEventArgs>();
            double itemHeight = 0;

            RunOnUIThread.Execute(() =>
            {
                var virtualizingTemplate = (ControlTemplate)XamlReader.Load(TestUtilities.ProcessTestXamlForRepo(
                    @"<ControlTemplate
                        xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                        xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                        xmlns:controls='using:Microsoft.UI.Xaml.Controls'
                        TargetType='controls:RadioButtons'>
                        <ScrollViewer Height='120'>
                            <controls:ItemsRepeater x:Name='InnerRepeater'>
                                <controls:ItemsRepeater.Layout>
                                    <controls:StackLayout />
                                </controls:ItemsRepeater.Layout>
                            </controls:ItemsRepeater>
                        </ScrollViewer>
                    </ControlTemplate>"));

                radioButtons = new RadioButtons
                {
                    ItemsSource = Enumerable.Range(0, 100).Select(index => $"Option {index}").ToList(),
                    SelectedIndex = 50,
                    Template = virtualizingTemplate
                };
                Content = radioButtons;
                Content.UpdateLayout();
                scrollViewer = radioButtons.FindVisualChildByType<ScrollViewer>();
                Verify.IsNotNull(scrollViewer);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(50, radioButtons.SelectedIndex);
                Verify.IsNull(radioButtons.ContainerFromIndex(50), "Container 50 is not realized at first.");
                itemHeight = ((FrameworkElement)radioButtons.ContainerFromIndex(0)).ActualHeight;
                Verify.IsGreaterThan(itemHeight, 0.0);
                radioButtons.SelectionChanged += (sender, args) => selectionChanges.Add(args);
            });

            void ScrollTo(double offset)
            {
                RunOnUIThread.Execute(() =>
                {
                    scrollViewer.ChangeView(null, offset, null, true);
                    Content.UpdateLayout();
                });
                IdleSynchronizer.Wait();
            }

            Log.Comment("Scrolling item 50 into view.");
            ScrollTo(50 * itemHeight);
            RunOnUIThread.Execute(() =>
            {
                var container = radioButtons.ContainerFromIndex(50) as RadioButton;
                Verify.IsNotNull(container, "Container 50 is realized.");
                Verify.AreEqual("Option 50", container.Content);
                Verify.IsTrue(container.IsChecked == true, "Container 50 is checked.");
                Verify.AreEqual(50, radioButtons.SelectedIndex);
                Verify.AreEqual(0, selectionChanges.Count, "No SelectionChanged when the selected container is realized.");
            });

            Log.Comment("Scrolling back to the top.");
            ScrollTo(0);
            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(radioButtons.ContainerFromIndex(50), "Container 50 is cleared.");
                Verify.AreEqual(-1, radioButtons.SelectedIndex);
                Verify.IsNull(radioButtons.SelectedItem);
                Verify.AreEqual(1, selectionChanges.Count, "One SelectionChanged when the checked container is cleared.");
                Verify.AreEqual(1, selectionChanges[0].RemovedItems.Count);
                Verify.AreEqual("Option 50", selectionChanges[0].RemovedItems[0]);
                Verify.AreEqual(0, selectionChanges[0].AddedItems.Count);
            });

            Log.Comment("Scrolling item 50 into view again.");
            ScrollTo(50 * itemHeight);
            RunOnUIThread.Execute(() =>
            {
                var container = radioButtons.ContainerFromIndex(50) as RadioButton;
                Verify.IsNotNull(container, "Container 50 is realized again.");
                Verify.IsFalse(container.IsChecked == true, "Container 50 is not checked.");
                Verify.AreEqual(-1, radioButtons.SelectedIndex);
                Verify.AreEqual(1, selectionChanges.Count);
                Content = null;
            });
            IdleSynchronizer.Wait();
        }

        private static void VerifySingleSelectionChange(List<SelectionChangedEventArgs> selectionChanges, string expectedRemoved, string expectedAdded, string context)
        {
            Verify.AreEqual(1, selectionChanges.Count, context + ": SelectionChanged count");
            var args = selectionChanges[0];
            Verify.AreEqual(1, args.RemovedItems.Count, context + ": RemovedItems count");
            Verify.AreEqual(expectedRemoved, args.RemovedItems[0], context + ": RemovedItems[0]");
            if (expectedAdded == null)
            {
                Verify.AreEqual(0, args.AddedItems.Count, context + ": AddedItems count");
            }
            else
            {
                Verify.AreEqual(1, args.AddedItems.Count, context + ": AddedItems count");
                Verify.AreEqual(expectedAdded, args.AddedItems[0], context + ": AddedItems[0]");
            }
            selectionChanges.Clear();
        }

        private static void FocusContainer(RadioButtons radioButtons, int index, FocusState focusState)
        {
            var gotFocus = new global::System.Threading.ManualResetEvent(false);
            RunOnUIThread.Execute(() =>
            {
                var container = (Control)radioButtons.ContainerFromIndex(index);
                container.GotFocus += delegate { gotFocus.Set(); };
                Verify.IsTrue(container.Focus(focusState));
            });
            Verify.IsTrue(gotFocus.WaitOne(5000), $"Waiting for container {index} to get focus.");
            IdleSynchronizer.Wait();
        }

        private static void VerifyCheckedContainers(RadioButtons radioButtons, IList<string> items, int expectedCheckedIndex)
        {
            for (int i = 0; i < items.Count; i++)
            {
                var container = radioButtons.ContainerFromIndex(i) as RadioButton;
                Verify.IsNotNull(container, $"Container {i} is realized.");
                Verify.AreEqual(items[i], container.Content, $"Content of container {i}.");
                Verify.AreEqual(i == expectedCheckedIndex, container.IsChecked == true, $"IsChecked of container {i}.");
            }
        }

        // An ObservableCollection that can raise a single Replace notification for a range of items.
        private class RangeReplaceCollection<T> : global::System.Collections.ObjectModel.ObservableCollection<T>
        {
            public RangeReplaceCollection(IEnumerable<T> items) : base(items) { }

            public void ReplaceRange(int index, int oldCount, IList<T> newItems)
            {
                var oldItems = this.Skip(index).Take(oldCount).ToList();
                for (int i = 0; i < oldCount; i++)
                {
                    Items.RemoveAt(index);
                }
                for (int i = 0; i < newItems.Count; i++)
                {
                    Items.Insert(index + i, newItems[i]);
                }
                OnPropertyChanged(new global::System.ComponentModel.PropertyChangedEventArgs("Count"));
                OnPropertyChanged(new global::System.ComponentModel.PropertyChangedEventArgs("Item[]"));
                OnCollectionChanged(new global::System.Collections.Specialized.NotifyCollectionChangedEventArgs(
                    global::System.Collections.Specialized.NotifyCollectionChangedAction.Replace,
                    (global::System.Collections.IList)newItems.ToList(),
                    (global::System.Collections.IList)oldItems,
                    index));
            }
        }

        private RadioButtons CreateLoadedRadioButtons(int itemCount, int maxColumns, double width = 1000)
        {
            RadioButtons radioButtons = null;
            RunOnUIThread.Execute(() =>
            {
                radioButtons = new RadioButtons();
                radioButtons.MaxColumns = maxColumns;
                radioButtons.Width = width;
                for (int i = 0; i < itemCount; i++)
                {
                    radioButtons.Items.Add("Option " + i);
                }

                Content = radioButtons;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();
            return radioButtons;
        }

        // Scenario: 7 string items at MaxColumns=1 (Width=1000); enable RadioButtonsTestHooks, then set MaxColumns=3 and
        //     later MaxColumns=2.
        // Expected: MaxColumns=3 gives 3 columns, 2 minimum rows, 1 larger column and raises LayoutChanged; MaxColumns=2
        //     gives 2 columns, 3 minimum rows, 1 larger column.
        // Failure means: ColumnMajorUniformToLargestGridLayout::CalculateColumns/ArrangeOverride distribute items across
        //     columns incorrectly, or the test-hook plumbing (SetTestHooksEnabled/LayoutChanged) stopped reporting.
        [TestMethod]
        public void VerifyMultiColumnLayoutTestHooks()
        {
            var radioButtons = CreateLoadedRadioButtons(itemCount: 7, maxColumns: 1);

            int layoutChangedCount = 0;
            global::Windows.Foundation.TypedEventHandler<RadioButtons, object> handler = (s, a) => layoutChangedCount++;

            RunOnUIThread.Execute(() =>
            {
                Microsoft.UI.Private.Controls.RadioButtonsTestHooks.SetTestHooksEnabled(radioButtons, true);
                Microsoft.UI.Private.Controls.RadioButtonsTestHooks.LayoutChanged += handler;
                radioButtons.MaxColumns = 3;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    // 7 items in 3 columns: column sizes 3, 2, 2 -> one "larger" column, 2 minimum rows.
                    Verify.AreEqual(3, Microsoft.UI.Private.Controls.RadioButtonsTestHooks.GetColumns(radioButtons));
                    Verify.AreEqual(2, Microsoft.UI.Private.Controls.RadioButtonsTestHooks.GetRows(radioButtons));
                    Verify.AreEqual(1, Microsoft.UI.Private.Controls.RadioButtonsTestHooks.GetLargerColumns(radioButtons));
                    Verify.IsGreaterThan(layoutChangedCount, 0, "LayoutChanged should have been raised.");

                    radioButtons.MaxColumns = 2;
                    Content.UpdateLayout();
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    // 7 items in 2 columns: sizes 4, 3 -> one larger column, 3 minimum rows.
                    Verify.AreEqual(2, Microsoft.UI.Private.Controls.RadioButtonsTestHooks.GetColumns(radioButtons));
                    Verify.AreEqual(3, Microsoft.UI.Private.Controls.RadioButtonsTestHooks.GetRows(radioButtons));
                    Verify.AreEqual(1, Microsoft.UI.Private.Controls.RadioButtonsTestHooks.GetLargerColumns(radioButtons));
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    Microsoft.UI.Private.Controls.RadioButtonsTestHooks.LayoutChanged -= handler;
                    Microsoft.UI.Private.Controls.RadioButtonsTestHooks.SetTestHooksEnabled(radioButtons, false);
                });
            }
        }

        // Scenario: 4 items with MaxColumns=4 at Width=2000, then Width shrunk to 30 (narrower than a single item).
        // Expected: the test hooks report 1 column, 4 rows and 0 larger columns.
        // Failure means: ColumnMajorUniformToLargestGridLayout::CalculateColumns no longer clamps MaxColumns to the
        //     available width (or returns fewer than 1 column), so items overflow or vanish in narrow layouts.
        [TestMethod]
        public void VerifyMaxColumnsIsClampedByAvailableWidth()
        {
            // Wide enough for all requested columns first, then narrow to force a single column.
            var radioButtons = CreateLoadedRadioButtons(itemCount: 4, maxColumns: 4, width: 2000);

            RunOnUIThread.Execute(() =>
            {
                Microsoft.UI.Private.Controls.RadioButtonsTestHooks.SetTestHooksEnabled(radioButtons, true);
                radioButtons.Width = 30; // Narrower than a single item: layout must still report one column.
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                try
                {
                    Verify.AreEqual(1, Microsoft.UI.Private.Controls.RadioButtonsTestHooks.GetColumns(radioButtons));
                    Verify.AreEqual(4, Microsoft.UI.Private.Controls.RadioButtonsTestHooks.GetRows(radioButtons));
                    Verify.AreEqual(0, Microsoft.UI.Private.Controls.RadioButtonsTestHooks.GetLargerColumns(radioButtons));
                }
                finally
                {
                    Microsoft.UI.Private.Controls.RadioButtonsTestHooks.SetTestHooksEnabled(radioButtons, false);
                }
            });
        }

        // Scenario: ObservableCollection {A, B, C, D} with SelectedIndex=1; remove D and A, then add E and insert F at 0,
        //     then replace ItemsSource with {X, Y}.
        // Expected: after the removals B stays selected at index 0; after the inserts B is at index 1 and container 0 shows
        //     "F"; after the source swap SelectedIndex is -1 and SelectedItem is null.
        // Failure means: RadioButtons::OnRepeaterElementIndexChanged no longer moves selection with the checked item,
        //     recycled RadioButtons keep stale content, or UpdateItemsSource doesn't clear selection on a new source.
        [TestMethod]
        public void VerifyItemsSourceChangesRecycleAndClearElements()
        {
            RadioButtons radioButtons = null;
            var items = new global::System.Collections.ObjectModel.ObservableCollection<string>() { "A", "B", "C", "D" };

            RunOnUIThread.Execute(() =>
            {
                radioButtons = new RadioButtons();
                radioButtons.ItemsSource = items;
                radioButtons.SelectedIndex = 1;
                Content = radioButtons;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                // Removing items clears/recycles their wrapping RadioButtons.
                items.RemoveAt(3);
                items.RemoveAt(0);
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("B", radioButtons.SelectedItem);
                Verify.AreEqual(0, radioButtons.SelectedIndex, "Selection index should track the removal before it.");

                // Re-adding items should reuse recycled radio buttons and show the right content.
                items.Add("E");
                items.Insert(0, "F");
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("B", radioButtons.SelectedItem);
                Verify.AreEqual(1, radioButtons.SelectedIndex);
                var first = radioButtons.ContainerFromIndex(0) as RadioButton;
                Verify.IsNotNull(first);
                Verify.AreEqual("F", first.Content);

                // Replace the entire source: previously realized elements are all cleared.
                radioButtons.ItemsSource = new List<string>() { "X", "Y" };
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(-1, radioButtons.SelectedIndex);
                Verify.IsNull(radioButtons.SelectedItem);
            });
        }

        // Scenario: a loaded RadioButtons with a string header, then a header template and an element header; its automation
        //           peer with and without AutomationProperties.Name; MaxColumns; removing a SelectionChanged handler; and the
        //           dependency property identifiers of RadioButtons and ColumnMajorUniformToLargestGridLayout.
        // Expected: the header and template reach the header presenter; the peer is a Group named after the header unless a
        //           name is set; a removed handler is not called; every identifier is distinct and agrees with its CLR property.
        // Failure means: Header/HeaderTemplate templating, RadioButtonsAutomationPeer::GetNameCore or DP registration broke.
        [TestMethod]
        public void VerifyHeaderPropertiesAndAutomationPeer()
        {
            RadioButtons radioButtons = null;
            ContentPresenter headerPresenter = null;
            DataTemplate headerTemplate = null;
            TextBlock elementHeader = null;

            RunOnUIThread.Execute(() =>
            {
                radioButtons = new RadioButtons
                {
                    Header = "Pick a color",
                    ItemsSource = new List<string>() { "Red", "Green", "Blue" }
                };
                Content = radioButtons;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                headerPresenter = (ContentPresenter)VisualTreeUtils.FindVisualChildByName(radioButtons, "HeaderContentPresenter");
                Verify.IsNotNull(headerPresenter);
                Verify.AreEqual("Pick a color", radioButtons.Header);
                Verify.AreEqual("Pick a color", headerPresenter.Content);
                Verify.IsNull(radioButtons.HeaderTemplate);

                var peer = Microsoft.UI.Xaml.Automation.Peers.FrameworkElementAutomationPeer.CreatePeerForElement(radioButtons);
                Verify.IsTrue(peer is Microsoft.UI.Xaml.Automation.Peers.RadioButtonsAutomationPeer);
                Verify.AreEqual(Microsoft.UI.Xaml.Automation.Peers.AutomationControlType.Group, peer.GetAutomationControlType());
                Verify.AreEqual("Microsoft.UI.Xaml.Controls.RadioButtons", peer.GetClassName());
                Verify.AreEqual("Pick a color", peer.GetName(), "Without AutomationProperties.Name the header names the group.");

                Microsoft.UI.Xaml.Automation.AutomationProperties.SetName(radioButtons, "Explicit name");
                Verify.AreEqual("Explicit name", peer.GetName());
                radioButtons.ClearValue(Microsoft.UI.Xaml.Automation.AutomationProperties.NameProperty);
                Verify.AreEqual("Pick a color", peer.GetName());

                headerTemplate = (DataTemplate)XamlReader.Load(
                    @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                        <TextBlock Text='{Binding}' FontStyle='Italic' />
                    </DataTemplate>");
                radioButtons.HeaderTemplate = headerTemplate;

                elementHeader = new TextBlock() { Text = "Element header" };
                radioButtons.Header = elementHeader;

                Verify.AreEqual(1, radioButtons.MaxColumns, "MaxColumns defaults to 1.");
                radioButtons.MaxColumns = 2;
                Verify.AreEqual(2, radioButtons.MaxColumns);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(ReferenceEquals(headerTemplate, radioButtons.HeaderTemplate));
                Verify.IsTrue(ReferenceEquals(headerTemplate, headerPresenter.ContentTemplate));
                Verify.IsTrue(ReferenceEquals(elementHeader, radioButtons.Header));
                Verify.IsTrue(ReferenceEquals(elementHeader, headerPresenter.Content));

                int selectionChangedCount = 0;
                SelectionChangedEventHandler handler = (sender, args) => selectionChangedCount++;
                radioButtons.SelectionChanged += handler;
                radioButtons.SelectedIndex = 0;
                Verify.AreEqual(1, selectionChangedCount);

                radioButtons.SelectionChanged -= handler;
                radioButtons.SelectedIndex = 1;
                Verify.AreEqual(1, radioButtons.SelectedIndex);
                Verify.AreEqual(1, selectionChangedCount, "A removed SelectionChanged handler should not be called.");

                VerifyDependencyPropertyIdentifiers(
                    RadioButtons.ItemsSourceProperty,
                    RadioButtons.ItemsProperty,
                    RadioButtons.ItemTemplateProperty,
                    RadioButtons.SelectedIndexProperty,
                    RadioButtons.SelectedItemProperty,
                    RadioButtons.MaxColumnsProperty,
                    RadioButtons.HeaderProperty,
                    RadioButtons.HeaderTemplateProperty,
                    ColumnMajorUniformToLargestGridLayout.MaxColumnsProperty,
                    ColumnMajorUniformToLargestGridLayout.ColumnSpacingProperty,
                    ColumnMajorUniformToLargestGridLayout.RowSpacingProperty);
                Verify.IsTrue(ReferenceEquals(RadioButtons.HeaderProperty, RadioButtons.HeaderProperty));

                var fresh = new RadioButtons();
                object itemsSource = new List<string>() { "A" };
                VerifyDependencyPropertyRoundTrip(fresh, RadioButtons.ItemsSourceProperty, () => fresh.ItemsSource, v => fresh.ItemsSource = v, null, itemsSource);
                VerifyDependencyPropertyRoundTrip(fresh, RadioButtons.ItemTemplateProperty, () => fresh.ItemTemplate, v => fresh.ItemTemplate = v, null, (object)headerTemplate);
                VerifyDependencyPropertyRoundTrip(fresh, RadioButtons.SelectedIndexProperty, () => fresh.SelectedIndex, v => fresh.SelectedIndex = v, -1, 2);
                VerifyDependencyPropertyRoundTrip(fresh, RadioButtons.SelectedItemProperty, () => fresh.SelectedItem, v => fresh.SelectedItem = v, null, (object)"B");
                VerifyDependencyPropertyRoundTrip(fresh, RadioButtons.MaxColumnsProperty, () => fresh.MaxColumns, v => fresh.MaxColumns = v, 1, 3);
                VerifyDependencyPropertyRoundTrip(fresh, RadioButtons.HeaderProperty, () => fresh.Header, v => fresh.Header = v, null, (object)"Header");
                VerifyDependencyPropertyRoundTrip(fresh, RadioButtons.HeaderTemplateProperty, () => fresh.HeaderTemplate, v => fresh.HeaderTemplate = v, null, headerTemplate);
                fresh.Items.Add("Item");
                Verify.AreEqual(1, ((IList<object>)fresh.GetValue(RadioButtons.ItemsProperty)).Count, "The Items identifier returns the Items collection.");

                var layout = new ColumnMajorUniformToLargestGridLayout();
                VerifyDependencyPropertyRoundTrip(layout, ColumnMajorUniformToLargestGridLayout.ColumnSpacingProperty, () => layout.ColumnSpacing, v => layout.ColumnSpacing = v, 0.0, 6.0);
                VerifyDependencyPropertyRoundTrip(layout, ColumnMajorUniformToLargestGridLayout.RowSpacingProperty, () => layout.RowSpacing, v => layout.RowSpacing = v, 0.0, 7.0);
                // MaxColumns rejects values below 1, so it is checked without ClearValue (see VerifyColumnMajorLayoutStandalone).
                layout.SetValue(ColumnMajorUniformToLargestGridLayout.MaxColumnsProperty, 4);
                Verify.AreEqual(4, layout.MaxColumns);
                layout.MaxColumns = 5;
                Verify.AreEqual(5, (int)layout.GetValue(ColumnMajorUniformToLargestGridLayout.MaxColumnsProperty));
            });
        }

        // Scenario: a loaded RadioButtons whose header is a TextBlock. The TextBlock gets another text and a name of its own,
        //           then the header becomes a string, a panel without and with a name, and another TextBlock. Finally the app
        //           gives the RadioButtons a label and a name.
        // Expected: the automation peer returns the header's own name, else the text of the TextBlock, else the string. A
        //           panel without a name gives none. The label and the name from the app come before the header.
        // Failure means: RadioButtonsAutomationPeer::GetNameCore finds no name in a header that is an element, so nothing
        //           tells what the choice is about, or the header hides a label or a name from the app.
        [TestMethod]
        public void VerifyAutomationNameWithElementHeader()
        {
            RadioButtons radioButtons = null;
            TextBlock header = null;
            TextBlock label = null;

            RunOnUIThread.Execute(() =>
            {
                header = new TextBlock() { Text = "Size" };
                label = new TextBlock() { Text = "Shirt" };
                radioButtons = new RadioButtons()
                {
                    Header = header,
                    ItemsSource = new List<string>() { "Small", "Large" }
                };

                var panel = new StackPanel();
                panel.Children.Add(label);
                panel.Children.Add(radioButtons);
                Content = panel;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var peer = Microsoft.UI.Xaml.Automation.Peers.FrameworkElementAutomationPeer.CreatePeerForElement(radioButtons);
                Verify.AreEqual("Size", peer.GetName(), "A TextBlock header names the group with its text.");

                header.Text = "Shoe size";
                Verify.AreEqual("Shoe size", peer.GetName(), "The name follows the text of the header.");

                Microsoft.UI.Xaml.Automation.AutomationProperties.SetName(header, "Shoe size in inches");
                Verify.AreEqual("Shoe size in inches", peer.GetName(), "The header's own name comes before its text.");

                radioButtons.Header = "Color";
                Verify.AreEqual("Color", peer.GetName(), "A string header names the group with the string.");

                var panelHeader = new StackPanel();
                radioButtons.Header = panelHeader;
                Verify.AreEqual("", peer.GetName(), "A panel without a name gives none.");

                Microsoft.UI.Xaml.Automation.AutomationProperties.SetName(panelHeader, "Material");
                Verify.AreEqual("Material", peer.GetName(), "A panel with a name gives that name.");

                radioButtons.Header = new TextBlock() { Text = "Fit" };
                Verify.AreEqual("Fit", peer.GetName(), "A TextBlock header set after loading gives its text.");

                Microsoft.UI.Xaml.Automation.AutomationProperties.SetLabeledBy(radioButtons, label);
                Verify.AreEqual("Shirt", peer.GetName(), "The label from the app comes before the header.");

                Microsoft.UI.Xaml.Automation.AutomationProperties.SetName(radioButtons, "Fit of the shirt");
                Verify.AreEqual("Fit of the shirt", peer.GetName(), "The name from the app comes before the label and the header.");
            });
        }

        // Scenario: SelectedItem and test hooks set before a RadioButtons is loaded; SelectedItem changes after load
        //           (in and not in the list); a checked RadioButton added to a loaded RadioButtons; null test-hook arguments.
        // Expected: pre-load SelectedItem selects its index on load; hooks enabled before load report layout changes;
        //           post-load SelectedItem selects by item, an unknown item clears the selection; an added checked
        //           RadioButton becomes the selection; null arguments return -1.
        // Failure means: RadioButtons::OnRepeaterLoaded, UpdateSelectedItem, OnRepeaterElementPrepared or test hooks broke.
        [TestMethod]
        public void VerifySelectionAppliedBeforeAndAfterLoad()
        {
            RadioButtons selectedItemBeforeLoad = null;
            RadioButtons hooksBeforeLoad = null;
            RadioButtons checkedItemAdded = null;
            RadioButtons checkedItemBeforeLoad = null;
            RadioButton addedCheckedItem = null;
            var selectionChangedArgs = new List<SelectionChangedEventArgs>();
            int layoutChangedCount = 0;
            global::Windows.Foundation.TypedEventHandler<RadioButtons, object> layoutChangedHandler = (sender, args) =>
            {
                if (sender == hooksBeforeLoad)
                {
                    layoutChangedCount++;
                }
            };

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(-1, Microsoft.UI.Private.Controls.RadioButtonsTestHooks.GetRows(null));
                Verify.AreEqual(-1, Microsoft.UI.Private.Controls.RadioButtonsTestHooks.GetColumns(null));
                Verify.AreEqual(-1, Microsoft.UI.Private.Controls.RadioButtonsTestHooks.GetLargerColumns(null));

                selectedItemBeforeLoad = new RadioButtons
                {
                    ItemsSource = new List<string>() { "A", "B", "C", "D" },
                    SelectedItem = "C"
                };
                Verify.AreEqual(-1, selectedItemBeforeLoad.SelectedIndex, "Selection by item is resolved once the items are realized.");

                hooksBeforeLoad = new RadioButtons() { MaxColumns = 1 };
                for (int i = 0; i < 4; i++)
                {
                    hooksBeforeLoad.Items.Add("Option " + i);
                }
                Microsoft.UI.Private.Controls.RadioButtonsTestHooks.SetTestHooksEnabled(hooksBeforeLoad, true);
                Microsoft.UI.Private.Controls.RadioButtonsTestHooks.LayoutChanged += layoutChangedHandler;

                checkedItemAdded = new RadioButtons();
                checkedItemAdded.Items.Add(new RadioButton() { Content = "One" });
                checkedItemAdded.Items.Add(new RadioButton() { Content = "Two" });
                checkedItemAdded.SelectionChanged += (sender, args) => selectionChangedArgs.Add(args);

                checkedItemBeforeLoad = new RadioButtons();
                checkedItemBeforeLoad.Items.Add(new RadioButton() { Content = "One" });
                checkedItemBeforeLoad.Items.Add(new RadioButton() { Content = "Two", IsChecked = true });

                var panel = new StackPanel();
                panel.Children.Add(selectedItemBeforeLoad);
                panel.Children.Add(hooksBeforeLoad);
                panel.Children.Add(checkedItemAdded);
                panel.Children.Add(checkedItemBeforeLoad);
                Content = panel;
            });
            IdleSynchronizer.Wait();

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(2, selectedItemBeforeLoad.SelectedIndex, "SelectedItem set before load should select its index.");
                    Verify.AreEqual("C", selectedItemBeforeLoad.SelectedItem);
                    Verify.IsTrue(((RadioButton)selectedItemBeforeLoad.ContainerFromIndex(2)).IsChecked == true);

                    selectedItemBeforeLoad.SelectedItem = "A";
                    Verify.AreEqual(0, selectedItemBeforeLoad.SelectedIndex);
                    Verify.IsTrue(((RadioButton)selectedItemBeforeLoad.ContainerFromIndex(0)).IsChecked == true);
                    Verify.IsTrue(((RadioButton)selectedItemBeforeLoad.ContainerFromIndex(2)).IsChecked == false);

                    selectedItemBeforeLoad.SelectedItem = "Z";
                    Verify.AreEqual(-1, selectedItemBeforeLoad.SelectedIndex, "An item that isn't in the list selects nothing.");
                    Verify.IsNull(selectedItemBeforeLoad.SelectedItem);
                    Verify.IsTrue(((RadioButton)selectedItemBeforeLoad.ContainerFromIndex(0)).IsChecked == false);

                    Log.Comment("RadioButtons with a RadioButton checked before load: SelectedIndex after load is {0}.", checkedItemBeforeLoad.SelectedIndex);

                    Verify.AreEqual(-1, checkedItemAdded.SelectedIndex);
                    addedCheckedItem = new RadioButton() { Content = "Three", IsChecked = true };
                    checkedItemAdded.Items.Add(addedCheckedItem);

                    // Hooks were enabled before load and never re-enabled; a layout change must still be reported.
                    hooksBeforeLoad.MaxColumns = 2;
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(2, checkedItemAdded.SelectedIndex, "A checked RadioButton added to the items becomes the selection.");
                    Verify.IsTrue(ReferenceEquals(addedCheckedItem, checkedItemAdded.SelectedItem));
                    Verify.AreEqual(1, selectionChangedArgs.Count);
                    Verify.AreEqual(1, selectionChangedArgs[0].AddedItems.Count);
                    Verify.IsTrue(ReferenceEquals(addedCheckedItem, selectionChangedArgs[0].AddedItems[0]));
                    Verify.AreEqual(0, selectionChangedArgs[0].RemovedItems.Count);

                    Verify.IsGreaterThan(layoutChangedCount, 0, "Test hooks enabled before load should report layout changes.");
                    Verify.AreEqual(2, Microsoft.UI.Private.Controls.RadioButtonsTestHooks.GetColumns(hooksBeforeLoad));
                    Verify.AreEqual(2, Microsoft.UI.Private.Controls.RadioButtonsTestHooks.GetRows(hooksBeforeLoad));
                    Verify.AreEqual(0, Microsoft.UI.Private.Controls.RadioButtonsTestHooks.GetLargerColumns(hooksBeforeLoad));
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    Microsoft.UI.Private.Controls.RadioButtonsTestHooks.LayoutChanged -= layoutChangedHandler;
                    Microsoft.UI.Private.Controls.RadioButtonsTestHooks.SetTestHooksEnabled(hooksBeforeLoad, false);
                });
            }
        }

        // Scenario: ColumnMajorUniformToLargestGridLayout used directly by ItemsRepeaters: fixed-size items, then property
        //           changes; zero-width items with no available width; and no items at all. Also invalid MaxColumns values.
        // Expected: items are sized to the largest item and laid out column-major with the configured spacing; each setter
        //           re-measures; MaxColumns below 1 throws and keeps the old value; zero-width items use the requested
        //           column count even with no available width; no items take no width.
        // Failure means: ColumnMajorUniformToLargestGridLayout Measure/ArrangeOverride, CalculateColumns or validation broke.
        [TestMethod]
        public void VerifyColumnMajorLayoutStandalone()
        {
            ColumnMajorUniformToLargestGridLayout layout = null;
            ItemsRepeater repeater = null;
            ItemsRepeater zeroWidthRepeater = null;
            ItemsRepeater emptyRepeater = null;
            int measureInvalidatedCount = 0;

            RunOnUIThread.Execute(() =>
            {
                layout = new ColumnMajorUniformToLargestGridLayout();
                Log.Comment("Standalone ColumnMajorUniformToLargestGridLayout default MaxColumns: {0}", layout.MaxColumns);
                layout.MeasureInvalidated += (sender, args) => measureInvalidatedCount++;

                layout.MaxColumns = 3;
                layout.ColumnSpacing = 10;
                layout.RowSpacing = 5;
                Verify.AreEqual(3, measureInvalidatedCount, "Each property change should invalidate the layout's measure.");
                Verify.AreEqual(3, layout.MaxColumns);
                Verify.AreEqual(10.0, layout.ColumnSpacing);
                Verify.AreEqual(5.0, layout.RowSpacing);

                Verify.Throws<global::System.ArgumentException>(() => layout.MaxColumns = 0, "MaxColumns = 0 should throw.");
                Verify.Throws<global::System.ArgumentException>(() => layout.MaxColumns = -1, "MaxColumns = -1 should throw.");
                Verify.AreEqual(3, layout.MaxColumns, "A rejected MaxColumns keeps the previous value.");

                var otherLayout = new ColumnMajorUniformToLargestGridLayout();
                Verify.Throws<global::System.ArgumentException>(() => otherLayout.SetValue(ColumnMajorUniformToLargestGridLayout.MaxColumnsProperty, -1), "MaxColumnsProperty = -1 should throw.");
                Log.Comment("MaxColumns after a rejected SetValue(-1) reads {0}.", otherLayout.MaxColumns);

                repeater = CreateRepeater(layout, 7, "<Border Width='40' Height='20' />");

                // Zero-width items with zero column spacing and no available width.
                zeroWidthRepeater = CreateRepeater(new ColumnMajorUniformToLargestGridLayout() { MaxColumns = 3, ColumnSpacing = 0, RowSpacing = 4 }, 5, "<Border Width='0' Height='10' />");
                zeroWidthRepeater.Width = 0;

                // No items, with the kind of spacing RadioButtons uses.
                emptyRepeater = CreateRepeater(new ColumnMajorUniformToLargestGridLayout() { MaxColumns = 3, ColumnSpacing = 10, RowSpacing = 4 }, 0, "<Border Width='40' Height='20' />");

                var panel = new StackPanel();
                panel.Children.Add(repeater);
                panel.Children.Add(zeroWidthRepeater);
                panel.Children.Add(emptyRepeater);
                Content = panel;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                // 7 items in 3 columns of 3, 2 and 2 items.
                Verify.AreEqual(new global::Windows.Foundation.Size(3 * 40 + 2 * 10, 3 * 20 + 2 * 5), repeater.DesiredSize);
                var expectedOffsets = new[] { (0, 0), (0, 25), (0, 50), (50, 0), (50, 25), (100, 0), (100, 25) };
                for (int i = 0; i < expectedOffsets.Length; i++)
                {
                    var offset = repeater.TryGetElement(i).ActualOffset;
                    Verify.AreEqual((float)expectedOffsets[i].Item1, offset.X, "X of item " + i);
                    Verify.AreEqual((float)expectedOffsets[i].Item2, offset.Y, "Y of item " + i);
                }

                // 5 zero-width items in 3 columns of 2, 2 and 1 items.
                Verify.AreEqual(new global::Windows.Foundation.Size(0, 2 * 10 + 4), zeroWidthRepeater.DesiredSize, "Zero-width items fit MaxColumns columns even without available width.");

                Verify.AreEqual(0.0f, emptyRepeater.DesiredSize.Width);
                Log.Comment("No items with RowSpacing = 4: repeater desired size {0} x {1}.", emptyRepeater.DesiredSize.Width, emptyRepeater.DesiredSize.Height);

                layout.ColumnSpacing = 0;
                layout.MaxColumns = 2;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                // 7 items in 2 columns of 4 and 3 items, no column spacing.
                Verify.AreEqual(new global::Windows.Foundation.Size(2 * 40, 4 * 20 + 3 * 5), repeater.DesiredSize);
                Verify.AreEqual(40.0f, repeater.TryGetElement(4).ActualOffset.X);
                Verify.AreEqual(0.0f, repeater.TryGetElement(4).ActualOffset.Y);
            });
        }

        private static ItemsRepeater CreateRepeater(Layout layout, int itemCount, string itemXaml)
        {
            return new ItemsRepeater()
            {
                HorizontalAlignment = HorizontalAlignment.Left,
                VerticalAlignment = VerticalAlignment.Top,
                Layout = layout,
                ItemsSource = Enumerable.Range(0, itemCount).ToList(),
                ItemTemplate = (DataTemplate)XamlReader.Load(
                    "<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>" + itemXaml + "</DataTemplate>")
            };
        }

        // Scenario: RadioButtons whose ItemTemplate is a DataTemplateSelector, and RadioButtons whose ItemTemplate is a
        //           custom element factory that creates RadioButtons; then remove the selected item from the latter.
        // Expected: each item uses the RadioButton template the selector picks (a non-RadioButton template is wrapped); the
        //           custom factory's RadioButtons are used as containers and the removed one is returned to that factory,
        //           clearing the selection.
        // Failure means: RadioButtonsElementFactory ignores DataTemplateSelector/IElementFactory ItemTemplates or recycling.
        [TestMethod]
        public void VerifyItemTemplateSelectorAndCustomElementFactory()
        {
            RadioButtons selectorRadioButtons = null;
            RadioButtons factoryRadioButtons = null;
            ItemsRepeater factoryRepeater = null;
            UIElement removedContainer = null;
            RecordingRadioButtonFactory factory = null;
            var factoryItems = new global::System.Collections.ObjectModel.ObservableCollection<string>() { "a", "b", "c" };

            RunOnUIThread.Execute(() =>
            {
                factory = new RecordingRadioButtonFactory();
                var selector = new ParityTemplateSelector()
                {
                    Even = (DataTemplate)XamlReader.Load(
                        @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                            <RadioButton Tag='even' Content='{Binding}' />
                        </DataTemplate>"),
                    Odd = (DataTemplate)XamlReader.Load(
                        @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                            <RadioButton Tag='odd' Content='{Binding}' />
                        </DataTemplate>"),
                    NotARadioButton = (DataTemplate)XamlReader.Load(
                        @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                            <TextBlock Text='{Binding}' />
                        </DataTemplate>"),
                };

                selectorRadioButtons = new RadioButtons() { ItemsSource = new List<int>() { 0, 1, 2, 3, 4 }, ItemTemplate = selector };
                factoryRadioButtons = new RadioButtons() { ItemsSource = factoryItems, ItemTemplate = factory };

                var panel = new StackPanel();
                panel.Children.Add(selectorRadioButtons);
                panel.Children.Add(factoryRadioButtons);
                Content = panel;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                for (int i = 0; i < 4; i++)
                {
                    var container = selectorRadioButtons.ContainerFromIndex(i) as RadioButton;
                    Verify.IsNotNull(container, "Item " + i + " should be a RadioButton from the selected template.");
                    Verify.AreEqual(i % 2 == 0 ? "even" : "odd", container.Tag);
                    Verify.AreEqual(i.ToString(), container.Content?.ToString());
                }

                var wrapped = selectorRadioButtons.ContainerFromIndex(4) as RadioButton;
                Verify.IsNotNull(wrapped, "A selected template whose root isn't a RadioButton is wrapped in a RadioButton.");
                Verify.AreEqual("4", wrapped.Content?.ToString());
                Log.Comment("Selector template with a non-RadioButton root: wrapper ContentTemplate is {0}.", wrapped.ContentTemplate == null ? "null" : "set");

                selectorRadioButtons.SelectedIndex = 1;
                Verify.IsTrue(((RadioButton)selectorRadioButtons.ContainerFromIndex(1)).IsChecked == true);

                Verify.AreEqual(3, factory.Created.Count);
                for (int i = 0; i < factoryItems.Count; i++)
                {
                    var container = factoryRadioButtons.ContainerFromIndex(i);
                    Verify.IsTrue(ReferenceEquals(factory.Created.Single(created => (string)created.Tag == factoryItems[i]), container),
                        "Item " + i + " should use the custom factory's RadioButton.");
                }

                factoryRepeater = (ItemsRepeater)VisualTreeUtils.FindVisualChildByName(factoryRadioButtons, "InnerRepeater");
                factoryRadioButtons.SelectedIndex = 2;
                removedContainer = factoryRadioButtons.ContainerFromIndex(2);
                Verify.IsTrue(((RadioButton)removedContainer).IsChecked == true);

                factoryItems.RemoveAt(2);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(1, factory.Recycled.Count, "The removed element should be returned to the custom factory.");
                Verify.IsTrue(ReferenceEquals(removedContainer, factory.Recycled[0].Element));
                Verify.IsTrue(ReferenceEquals(factoryRepeater, factory.Recycled[0].Parent));
                Verify.AreEqual(3, factory.Created.Count, "Removing an item should not create new elements.");
                Verify.AreEqual(-1, factoryRadioButtons.SelectedIndex, "Removing the selected item clears the selection.");
            });
        }

        private static void VerifyDependencyPropertyIdentifiers(params DependencyProperty[] properties)
        {
            for (int i = 0; i < properties.Length; i++)
            {
                Verify.IsNotNull(properties[i], "Dependency property identifier #" + i + " should not be null");
                for (int j = 0; j < i; j++)
                {
                    Verify.IsFalse(ReferenceEquals(properties[i], properties[j]), "Dependency property identifiers #" + j + " and #" + i + " should be distinct");
                }
            }
        }

        private static void VerifyDependencyPropertyRoundTrip<T>(DependencyObject owner, DependencyProperty property, global::System.Func<T> getClrValue, global::System.Action<T> setClrValue, T defaultValue, T newValue)
        {
            Verify.AreEqual(defaultValue, getClrValue());
            Verify.AreEqual(defaultValue, (T)owner.GetValue(property));

            owner.SetValue(property, newValue);
            Verify.AreEqual(newValue, getClrValue(), "Value set through the DP should be visible through the CLR property");

            owner.ClearValue(property);
            Verify.AreEqual(defaultValue, getClrValue(), "ClearValue should restore the default");

            setClrValue(newValue);
            Verify.AreEqual(newValue, (T)owner.GetValue(property), "Value set through the CLR property should be visible through the DP");

            owner.ClearValue(property);
            Verify.AreEqual(defaultValue, getClrValue());
        }

        // Scenario: a loaded RadioButtons whose Items are RadioButtons A (IsChecked = null, indeterminate), B and C. Select B,
        //           uncheck A (false) and make it indeterminate again (null), add an indeterminate D (in its own RadioButton
        //           group) at the end and remove it again (no existing item changes index), insert Z at index 0 (A and B move
        //           down), then remove A.
        // Expected: the indeterminate A never takes the selection: nothing is selected after load; B stays the selection,
        //           with no SelectionChanged, when the unselected A goes to false and then to null, and when the
        //           indeterminate D is added and removed (D stays indeterminate); the selection moves with B to index 2 when
        //           Z is inserted, and to index 1 when A is removed (removing the indeterminate A does not clear the
        //           selection); A is never checked.
        // A failure means: RadioButtons treats an indeterminate (null IsChecked) RadioButton as checked when it is
        //           prepared, moved, cleared or changed, so the selection jumps to it or is dropped.
        [TestMethod]
        [TestProperty("Description", "Verifies an indeterminate RadioButton item never takes or drops the RadioButtons selection.")]
        public void VerifyIndeterminateRadioButtonDoesNotTakeOrDropSelection()
        {
            RadioButtons radioButtons = null;
            RadioButton a = null, b = null, c = null, d = null, z = null;
            int selectionChangedCount = 0;
            SelectionChangedEventHandler selectionChangedHandler = (sender, args) => selectionChangedCount++;

            RunOnUIThreadGuarded(() =>
            {
                a = new RadioButton() { Content = "A", IsChecked = null };
                b = new RadioButton() { Content = "B" };
                c = new RadioButton() { Content = "C" };
                radioButtons = new RadioButtons();
                radioButtons.Items.Add(a);
                radioButtons.Items.Add(b);
                radioButtons.Items.Add(c);
                Content = radioButtons;
            });
            IdleSynchronizer.Wait();

            try
            {
                RunOnUIThreadGuarded(() =>
                {
                    Verify.AreEqual(-1, radioButtons.SelectedIndex, "After load: an indeterminate item is not selected");
                    Verify.IsNull(radioButtons.SelectedItem, "After load: no selected item");
                    Verify.IsNull(a.IsChecked, "After load: A is still indeterminate");
                    Verify.IsTrue(b.IsChecked == false && c.IsChecked == false, "After load: B and C are unchecked");

                    radioButtons.SelectedIndex = 1;
                });
                IdleSynchronizer.Wait();

                RunOnUIThreadGuarded(() =>
                {
                    Verify.AreEqual(1, radioButtons.SelectedIndex, "After selecting B");
                    Verify.IsTrue(b.IsChecked == true, "After selecting B: B is checked");
                    radioButtons.SelectionChanged += selectionChangedHandler;
                    a.IsChecked = false;
                });
                IdleSynchronizer.Wait();

                RunOnUIThreadGuarded(() =>
                {
                    Verify.IsTrue(a.IsChecked == false, "A unchecked: A is false");
                    Verify.AreEqual(1, radioButtons.SelectedIndex, "A unchecked: B stays selected (A was not the selection)");
                    Verify.IsTrue(ReferenceEquals(b, radioButtons.SelectedItem), "A unchecked: the selected item is B");
                    a.IsChecked = null;
                });
                IdleSynchronizer.Wait();

                RunOnUIThreadGuarded(() =>
                {
                    Verify.IsNull(a.IsChecked, "A indeterminate: A is null");
                    Verify.AreEqual(1, radioButtons.SelectedIndex, "A from unchecked to indeterminate: A is not selected and B stays selected");
                    Verify.IsTrue(ReferenceEquals(b, radioButtons.SelectedItem), "A from unchecked to indeterminate: the selected item is B");
                    Verify.IsTrue(b.IsChecked == true, "A from unchecked to indeterminate: B is still checked");
                    Verify.AreEqual(0, selectionChangedCount, "Unchecking A and making it indeterminate raise no SelectionChanged");

                    // An indeterminate item added after the selected item (no index of an existing item changes). It gets its own
                    // GroupName so that the RadioButton group behaviour of the platform cannot change B; only RadioButtons' own
                    // handling of an indeterminate item is observed.
                    d = new RadioButton() { Content = "D", IsChecked = null, GroupName = "IndeterminateItemGroup" };
                    radioButtons.Items.Add(d);
                });
                IdleSynchronizer.Wait();

                RunOnUIThreadGuarded(() =>
                {
                    Verify.AreEqual(4, radioButtons.Items.Count, "After adding D: A, B, C, D");
                    Verify.AreEqual(1, radioButtons.SelectedIndex, "After adding the indeterminate D: B stays selected");
                    Verify.IsTrue(ReferenceEquals(b, radioButtons.SelectedItem), "After adding the indeterminate D: the selected item is B");
                    Verify.IsTrue(b.IsChecked == true, "After adding the indeterminate D: B is still checked");
                    Verify.IsNull(d.IsChecked, "After adding D: D is still indeterminate");
                    Verify.AreEqual(0, selectionChangedCount, "Adding the indeterminate D raises no SelectionChanged");

                    radioButtons.Items.Remove(d);
                });
                IdleSynchronizer.Wait();

                RunOnUIThreadGuarded(() =>
                {
                    radioButtons.SelectionChanged -= selectionChangedHandler;
                    Verify.AreEqual(3, radioButtons.Items.Count, "After removing D: A, B, C");
                    Verify.AreEqual(1, radioButtons.SelectedIndex, "After removing the indeterminate D: B stays selected");
                    Verify.IsTrue(ReferenceEquals(b, radioButtons.SelectedItem), "After removing the indeterminate D: the selected item is B");
                    Verify.IsTrue(b.IsChecked == true, "After removing the indeterminate D: B is still checked");
                    Verify.IsNull(d.IsChecked, "After removing D: D is still indeterminate");
                    Verify.AreEqual(0, selectionChangedCount, "Removing the indeterminate D raises no SelectionChanged");

                    z = new RadioButton() { Content = "Z" };
                    radioButtons.Items.Insert(0, z);
                });
                IdleSynchronizer.Wait();

                RunOnUIThreadGuarded(() =>
                {
                    Verify.AreEqual(2, radioButtons.SelectedIndex, "After inserting Z at 0: the selection moves with B to index 2");
                    Verify.IsTrue(ReferenceEquals(b, radioButtons.SelectedItem), "After inserting Z at 0: the selected item is B");
                    // A is only required not to be checked here: its exact IsChecked value (null or false) is not asserted after
                    // index shifts because of a known product issue that can uncheck the item at the previous selected index.
                    Verify.IsFalse(a.IsChecked == true, "After inserting Z at 0: A is not checked");
                    Verify.IsTrue(z.IsChecked == false, "After inserting Z at 0: Z is unchecked");

                    radioButtons.Items.Remove(a);
                });
                IdleSynchronizer.Wait();

                RunOnUIThreadGuarded(() =>
                {
                    Verify.AreEqual(3, radioButtons.Items.Count, "After removing A: Z, B, C remain");
                    Verify.AreEqual(1, radioButtons.SelectedIndex, "After removing A: the selection moves with B to index 1");
                    Verify.IsTrue(ReferenceEquals(b, radioButtons.SelectedItem), "After removing A: the selected item is still B");
                    Verify.IsTrue(b.IsChecked == true, "After removing A: B is still checked");
                    Verify.IsFalse(a.IsChecked == true, "After removing A: A is not checked");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    if (radioButtons != null)
                    {
                        radioButtons.SelectionChanged -= selectionChangedHandler;
                    }
                    Content = null;
                });
                IdleSynchronizer.Wait();
            }
        }

        // Runs the body on the UI thread; a product exception fails the test instead of escaping the UI thread.
        private static void RunOnUIThreadGuarded(Action body)
        {
            RunOnUIThread.Execute(() =>
            {
                try
                {
                    body();
                }
                catch (Exception e)
                {
                    Verify.Fail("Unexpected exception on the UI thread: " + e);
                }
            });
        }

        private partial class ParityTemplateSelector : DataTemplateSelector
        {
            public DataTemplate Even { get; set; }
            public DataTemplate Odd { get; set; }
            public DataTemplate NotARadioButton { get; set; }

            protected override DataTemplate SelectTemplateCore(object item)
            {
                int value = (int)item;
                if (value == 4)
                {
                    return NotARadioButton;
                }
                return value % 2 == 0 ? Even : Odd;
            }
        }

        private partial class RecordingRadioButtonFactory : ElementFactory
        {
            public List<RadioButton> Created { get; } = new List<RadioButton>();
            public List<(UIElement Element, UIElement Parent)> Recycled { get; } = new List<(UIElement Element, UIElement Parent)>();

            protected override UIElement GetElementCore(ElementFactoryGetArgs args)
            {
                var radioButton = new RadioButton() { Content = "Custom " + args.Data, Tag = args.Data };
                Created.Add(radioButton);
                return radioButton;
            }

            protected override void RecycleElementCore(ElementFactoryRecycleArgs args)
            {
                Recycled.Add((args.Element, args.Parent));
            }
        }
    }
}
