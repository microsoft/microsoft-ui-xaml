// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using System;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.Linq;
using System.Threading;
using Microsoft.UI.Private.Controls;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using MUXControlsTestApp;
using MUXControlsTestApp.Utilities;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Provider;
using Microsoft.UI.Xaml.Automation.Peers;
using Windows.Foundation;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    [TestClass]
    public class ItemsViewTests : ApiTestBase
    {
        // Only a limit for a hang. On the CI machines a log write of PrivateLoggingHelper can block the UI thread for more than
        // 5 seconds in the middle of a layout, and the event that the test waits for is raised after that.
        private const int c_MaxWaitDuration = 30000;

        private const double c_defaultUIItemsViewWidth = 200.0;
        private const double c_defaultUIItemsViewHeight = 400.0;

        public IEnumerable<int> Digits
        {
            get
            {
                return Enumerable.Range(0, 10);
            }
        }

        private enum LinedFlowLayoutItemsInfoRequestedEventArgsExceptionTrigger
        {
            ItemsRangeStartIndexNegative,
            ItemsRangeStartIndexIncreased,
            ItemsRangeStartIndexTooSmall,
            ArrayLengthSmallerThanItemsRangeRequestedLength,
            ArrayLengthTooSmallForDecreasedItemsRangeStartIndex,
            ArrayLengthInconsistent
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the ItemsView default property values.")]
        public void VerifyDefaultPropertyValues()
        {
            RunOnUIThread.Execute(() =>
            {
                ItemsView itemsView = new ItemsView();
                Verify.IsNotNull(itemsView);

                Log.Comment("Logging ItemsView default property values");
                LogItemsViewProperties(itemsView);

                Log.Comment("Verifying ItemsView default property values");
                Verify.IsNull(itemsView.ItemTemplate);
                Verify.IsNull(itemsView.ItemsSource);
                Verify.IsNull(itemsView.SelectedItem);
                Verify.IsNull(itemsView.Layout);
                Verify.IsTrue(itemsView.IsEnabled);
                Verify.IsTrue(itemsView.IsTabStop);
                Verify.AreEqual(XYFocusKeyboardNavigationMode.Auto, itemsView.XYFocusKeyboardNavigation);
                Verify.AreEqual(KeyboardNavigationMode.Local, itemsView.TabNavigation);
                Verify.AreEqual(ItemsViewSelectionMode.Single, itemsView.SelectionMode);
                Verify.AreEqual(0, itemsView.SelectedItems.Count());
                Verify.AreEqual(-1, itemsView.CurrentItemIndex);
            });
        }

        [TestMethod]
        [TestProperty("Description", "Loads an ItemsView, verifies properties and unloads.")]
        public void VerifyPropertyValuesAfterTemplateApplication()
        {
            using (PrivateLoggingHelper privateIVLoggingHelper = new PrivateLoggingHelper("ItemsView", "ScrollView"))
            {
                ItemsView itemsView = null;
                Random rnd = new Random();
                List<string> itemsSource = new List<string>(Enumerable.Range(0, 50).Select(k => k + " - " + rnd.Next(100)));
                AutoResetEvent itemsViewLoadedEvent = new AutoResetEvent(false);
                AutoResetEvent itemsViewUnloadedEvent = new AutoResetEvent(false);

                RunOnUIThread.Execute(() =>
                {
                    itemsView = new ItemsView() { ItemsSource = itemsSource };

                    SetupDefaultUI(itemsView, itemsViewLoadedEvent, itemsViewUnloadedEvent);
                });

                WaitForEvent("Waiting for Loaded event", itemsViewLoadedEvent);

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Logging ItemsView property values after Loaded event");
                    LogItemsViewProperties(itemsView);

                    Log.Comment("Verifying ItemsView property values after Loaded event");
                    Verify.IsNotNull(itemsView.ItemTemplate);
                    Verify.IsNotNull(itemsView.ItemsSource);
                    Verify.IsNull(itemsView.SelectedItem);
                    Verify.IsNotNull(itemsView.Layout);
                    Verify.IsTrue(itemsView.Layout is StackLayout);
                    Verify.IsTrue(itemsView.IsEnabled);
                    Verify.IsFalse(itemsView.IsTabStop);
                    Verify.AreEqual(XYFocusKeyboardNavigationMode.Disabled, itemsView.XYFocusKeyboardNavigation);
                    Verify.AreEqual(KeyboardNavigationMode.Once, itemsView.TabNavigation);
                    Verify.AreEqual(ItemsViewSelectionMode.Single, itemsView.SelectionMode);
                    Verify.AreEqual(0, itemsView.SelectedItems.Count());
                    Verify.AreEqual(-1, itemsView.CurrentItemIndex);

                    Verify.AreEqual(c_defaultUIItemsViewWidth, itemsView.ActualWidth);
                    Verify.AreEqual(c_defaultUIItemsViewHeight, itemsView.ActualHeight);

                    Log.Comment("Verifying ScrollView property values after Loaded event");
                    ScrollView scrollView = ItemsViewTestHooks.GetScrollViewPart(itemsView);

                    Verify.IsNotNull(scrollView);
                    Verify.AreEqual(c_defaultUIItemsViewWidth, scrollView.ViewportWidth);
                    Verify.AreEqual(c_defaultUIItemsViewHeight, scrollView.ViewportHeight);

                    Log.Comment("Resetting window content and ItemsView");
                    Content = null;
                    itemsView = null;
                });

                WaitForEvent("Waiting for Unloaded event", itemsViewUnloadedEvent);

                IdleSynchronizer.Wait();
                Log.Comment("Garbage collecting...");
                GC.Collect();
                GC.WaitForPendingFinalizers();
                GC.Collect();
                Log.Comment("Done");
            }
        }

        [TestMethod]
        [TestProperty("Description", "Loads an ItemsView, sets properties and unloads.")]
        public void VerifyPropertySetters()
        {
            using (PrivateLoggingHelper privateIVLoggingHelper = new PrivateLoggingHelper("ItemsView", "ScrollView"))
            {
                ItemsView itemsView = null;
                AutoResetEvent itemsViewLoadedEvent = new AutoResetEvent(false);
                AutoResetEvent itemsViewUnloadedEvent = new AutoResetEvent(false);

                RunOnUIThread.Execute(() =>
                {
                    itemsView = new ItemsView();

                    SetupDefaultUI(itemsView, itemsViewLoadedEvent, itemsViewUnloadedEvent);
                });

                WaitForEvent("Waiting for Loaded event", itemsViewLoadedEvent);

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Setting ItemsSource");
                    Random rnd = new Random();
                    List<string> itemsSource = new List<string>(Enumerable.Range(0, 50).Select(k => k + " - " + rnd.Next(100)));
                    Verify.IsNull(itemsView.ItemTemplate);
                    Verify.IsNull(itemsView.ItemsSource);
                    itemsView.ItemsSource = itemsSource;
                    Verify.IsNotNull(itemsView.ItemTemplate);
                    Verify.AreEqual(itemsSource, itemsView.ItemsSource);
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Setting ItemTemplate");
                    DataTemplate itemTemplate = XamlReader.Load(
                        @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                            <ItemContainer>
                              <TextBlock Text='{Binding}' Foreground='Red'/>
                            </ItemContainer>
                          </DataTemplate>") as DataTemplate;
                    Verify.IsNotNull(itemTemplate);
                    itemsView.ItemTemplate = itemTemplate;
                    Verify.AreEqual(itemTemplate, itemsView.ItemTemplate);
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Setting Layout");
                    UniformGridLayout uniformGridLayout = new UniformGridLayout()
                    {
                        MaximumRowsOrColumns = 4,
                        MinColumnSpacing = 10,
                        MinRowSpacing = 10,
                        MinItemWidth = 100,
                        MinItemHeight = 100
                    };
                    Verify.IsNotNull(itemsView.Layout);
                    Verify.IsTrue(itemsView.Layout is StackLayout);
                    itemsView.Layout = uniformGridLayout;
                    Verify.IsTrue(itemsView.Layout is UniformGridLayout);
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Setting SelectionMode");
                    Verify.AreEqual(ItemsViewSelectionMode.Single, itemsView.SelectionMode);
                    itemsView.SelectionMode = ItemsViewSelectionMode.None;
                    Verify.AreEqual(ItemsViewSelectionMode.None, itemsView.SelectionMode);
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Changing ItemTemplate");
                    DataTemplate itemTemplate = XamlReader.Load(
                        @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                            <ItemContainer>
                              <TextBlock Text='{Binding}' Foreground='Green'/>
                            </ItemContainer>
                          </DataTemplate>") as DataTemplate;
                    Verify.IsNotNull(itemsView.ItemTemplate);
                    itemsView.ItemTemplate = itemTemplate;
                    Verify.IsNotNull(itemsView.ItemTemplate);
                    Verify.AreEqual(itemTemplate, itemsView.ItemTemplate);
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Changing ItemsSource");
                    Random rnd = new Random();
                    List<string> itemsSource = new List<string>(Enumerable.Range(0, 50).Select(k => k + " - " + rnd.Next(100)));
                    Verify.IsNotNull(itemsView.ItemsSource);
                    itemsView.ItemsSource = itemsSource;
                    Verify.IsNotNull(itemsView.ItemsSource);
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Resetting Layout");
                    Verify.IsNotNull(itemsView.Layout);
                    itemsView.Layout = null;
                    Verify.IsNull(itemsView.Layout);
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Resetting ItemsSource");
                    Verify.IsNotNull(itemsView.ItemsSource);
                    itemsView.ItemsSource = null;
                    Verify.IsNull(itemsView.ItemsSource);
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Resetting window content and ItemsView");
                    Content = null;
                    itemsView = null;
                });

                WaitForEvent("Waiting for Unloaded event", itemsViewUnloadedEvent);

                IdleSynchronizer.Wait();
                Log.Comment("Garbage collecting...");
                GC.Collect();
                GC.WaitForPendingFinalizers();
                GC.Collect();
                Log.Comment("Done");
            }
        }

        [TestMethod]
        [TestProperty("Description", "Loads and populates an ItemsView with an ItemsSource made of ItemContainers.")]
        public void CanUseItemsSourceWithItemContainers()
        {
            using (PrivateLoggingHelper privateIVLoggingHelper = new PrivateLoggingHelper("ItemsView"))
            {
                ItemsView itemsView = null;
                List<ItemContainer> itemsSource = new List<ItemContainer>();
                AutoResetEvent itemsViewLoadedEvent = new AutoResetEvent(false);

                RunOnUIThread.Execute(() =>
                {
                    for (int i = 0; i < 3; i++)
                    {
                        ItemContainer itemContainer = new ItemContainer()
                        {
                            Name = "itemContainer" + i.ToString(),
                            Child = new TextBlock()
                            {
                                Text = i.ToString()
                            }
                        };
                        itemsSource.Add(itemContainer);
                    }

                    itemsView = new ItemsView() { ItemsSource = itemsSource };
                    SetupDefaultUI(itemsView, itemsViewLoadedEvent);
                });

                WaitForEvent("Waiting for Loaded event", itemsViewLoadedEvent);
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Logging ItemsView property values after Loaded event");
                    LogItemsViewProperties(itemsView);

                    Log.Comment("Accessing inner ItemsRepeater");
                    ItemsRepeater itemsRepeater = ItemsViewTestHooks.GetItemsRepeaterPart(itemsView);
                    Verify.IsNotNull(itemsRepeater);

                    Log.Comment("Verifying ItemsRepeater children count");
                    int childrenCount = VisualTreeHelper.GetChildrenCount(itemsRepeater);
                    Verify.AreEqual(3, childrenCount);

                    Log.Comment($"Extracting first ItemContainer, children count: {childrenCount}");
                    ItemContainer itemContainer = itemsRepeater.FindVisualChildByType<ItemContainer>();
                    Verify.IsNotNull(itemContainer);

                    Log.Comment("Verifying ItemsContainer name");
                    Verify.AreEqual("itemContainer0", itemContainer.Name);
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "Loads and populates an ItemsView, changes SelectionMode property to all enum values.")]
        public void CanChangeSelectionModeProperty()
        {
            List<string> types = new List<string>(3);
            types.Add("ItemsView");
            types.Add("ItemsRepeater");
            types.Add("ItemContainer");

            using (PrivateLoggingHelper privateIVLoggingHelper = new PrivateLoggingHelper(types, isLoggingInfoLevel: true, isLoggingVerboseLevel: true))
            {
                ItemsView itemsView = null;
                ItemContainer itemContainer = null;
                Random rnd = new Random();
                List<string> itemsSource = new List<string>(Enumerable.Range(0, 10).Select(k => k + " - " + rnd.Next(100)));
                AutoResetEvent itemsViewLoadedEvent = new AutoResetEvent(false);
                AutoResetEvent itemsViewUnloadedEvent = new AutoResetEvent(false);

                RunOnUIThread.Execute(() =>
                {
                    itemsView = new ItemsView();

                    SetupDefaultUI(itemsView, itemsViewLoadedEvent, itemsViewUnloadedEvent);
                });

                WaitForEvent("Waiting for Loaded event", itemsViewLoadedEvent);

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(itemsView.Layout is StackLayout);
                    Verify.AreEqual(ItemsViewSelectionMode.Single, itemsView.SelectionMode);
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Setting ItemTemplate with ItemContainer");
                    DataTemplate itemTemplate = XamlReader.Load(
                        @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                            <ItemContainer>
                              <TextBlock Text='{Binding}' Foreground='Blue'/>
                            </ItemContainer>
                          </DataTemplate>") as DataTemplate;
                    Verify.IsNotNull(itemTemplate);
                    itemsView.ItemTemplate = itemTemplate;
                    Verify.AreEqual(itemTemplate, itemsView.ItemTemplate);
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Setting ItemsSource");
                    itemsView.ItemsSource = itemsSource;
                    Verify.AreEqual(itemsSource, itemsView.ItemsSource);
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Extracting ItemsRepeater");
                    ScrollView scrollView = itemsView.GetValue(ItemsView.ScrollViewProperty) as ScrollView;
                    Verify.IsNotNull(scrollView);
                    ItemsRepeater itemsRepeater = scrollView.Content as ItemsRepeater;
                    Verify.IsNotNull(itemsRepeater);

                    int childrenCount = VisualTreeHelper.GetChildrenCount(itemsRepeater);
                    Log.Comment($"Extracting first ItemContainer, children count: {childrenCount}");
                    itemContainer = itemsRepeater.FindVisualChildByType<ItemContainer>();
                    Verify.IsNotNull(itemContainer);
                    Verify.IsFalse(itemContainer.IsSelected);
#if MUX_PRERELEASE
                    Verify.AreEqual(ItemContainerUserSelectMode.Auto | ItemContainerUserSelectMode.UserCanSelect, itemContainer.CanUserSelect);
                    Verify.AreEqual(ItemContainerMultiSelectMode.Auto | ItemContainerMultiSelectMode.Single, itemContainer.MultiSelectMode);
#endif

                    Log.Comment("Selecting first ItemContainer");
                    itemContainer.IsSelected = true;
                    Verify.IsTrue(itemContainer.IsSelected);
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Selecting Extended SelectionMode");
                    itemsView.SelectionMode = ItemsViewSelectionMode.Extended;
                    Verify.AreEqual(ItemsViewSelectionMode.Extended, itemsView.SelectionMode);
                    Verify.IsTrue(itemContainer.IsSelected);
#if MUX_PRERELEASE
                    Verify.AreEqual(ItemContainerUserSelectMode.Auto | ItemContainerUserSelectMode.UserCanSelect, itemContainer.CanUserSelect);
                    Verify.AreEqual(ItemContainerMultiSelectMode.Auto | ItemContainerMultiSelectMode.Extended, itemContainer.MultiSelectMode);
#endif
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Selecting Extended SelectionMode");
                    itemsView.SelectionMode = ItemsViewSelectionMode.Multiple;
                    Verify.AreEqual(ItemsViewSelectionMode.Multiple, itemsView.SelectionMode);
                    Verify.IsTrue(itemContainer.IsSelected);
#if MUX_PRERELEASE
                    Verify.AreEqual(ItemContainerUserSelectMode.Auto | ItemContainerUserSelectMode.UserCanSelect, itemContainer.CanUserSelect);
                    Verify.AreEqual(ItemContainerMultiSelectMode.Auto | ItemContainerMultiSelectMode.Multiple, itemContainer.MultiSelectMode);
#endif
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Selecting None SelectionMode");
                    itemsView.SelectionMode = ItemsViewSelectionMode.None;
                    Verify.AreEqual(ItemsViewSelectionMode.None, itemsView.SelectionMode);
                    Verify.IsFalse(itemContainer.IsSelected);
#if MUX_PRERELEASE
                    Verify.AreEqual(ItemContainerUserSelectMode.Auto | ItemContainerUserSelectMode.UserCannotSelect, itemContainer.CanUserSelect);
                    Verify.AreEqual(ItemContainerMultiSelectMode.Auto | ItemContainerMultiSelectMode.Single, itemContainer.MultiSelectMode);
#endif
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Selecting Single SelectionMode");
                    itemsView.SelectionMode = ItemsViewSelectionMode.Single;
                    Verify.AreEqual(ItemsViewSelectionMode.Single, itemsView.SelectionMode);
                    Verify.IsFalse(itemContainer.IsSelected);
#if MUX_PRERELEASE
                    Verify.AreEqual(ItemContainerUserSelectMode.Auto | ItemContainerUserSelectMode.UserCanSelect, itemContainer.CanUserSelect);
                    Verify.AreEqual(ItemContainerMultiSelectMode.Auto | ItemContainerMultiSelectMode.Single, itemContainer.MultiSelectMode);
#endif
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "Select an item, call InvertSelection")]
        public void VerifyCanInvertSelection()
        {
            using (PrivateLoggingHelper privateIVLoggingHelper = new PrivateLoggingHelper("ItemsView"))
            {
                ItemsView itemsView = null;
                List<int> itemsSource = new List<int>(Enumerable.Range(0, 5000));
                AutoResetEvent itemsViewLoadedEvent = new AutoResetEvent(false);

                RunOnUIThread.Execute(() =>
                {
                    itemsView = new ItemsView() { ItemsSource = itemsSource };
                    SetupDefaultUI(itemsView, itemsViewLoadedEvent);
                });
                 
                WaitForEvent("Waiting for Loaded event", itemsViewLoadedEvent);

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Logging ItemsView property values after Loaded event");
                    LogItemsViewProperties(itemsView);

                    itemsView.Select(0);
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(itemsView.IsSelected(0), "Selected item is 0");

                    itemsView.InvertSelection();
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    var totalItemCount = itemsSource.Count;
                    var numSelectedItems = itemsView.SelectedItems.Count;

                    Verify.IsFalse(itemsView.IsSelected(0), "Item 0 is not selected");
                    Verify.AreEqual(numSelectedItems, totalItemCount - 1 , "Verify expected number of items are selected");
                });

                IdleSynchronizer.Wait();
                Log.Comment("Done");
            }
        }

        [TestMethod]
        [TestProperty("Description", "Select an item, scroll to recycle selected item, scroll back to ensure selection persisted across recycling")]
        public void VerifySelectionPersistsAfterRecycling()
        {
            using (PrivateLoggingHelper privateIVLoggingHelper = new PrivateLoggingHelper("ItemsView", "ScrollView"))
            {
                ItemsView itemsView = null;
                ScrollView scrollView = null;
                List<int> itemsSource = new List<int>(Enumerable.Range(0, 5000));
                AutoResetEvent itemsViewLoadedEvent = new AutoResetEvent(false);
                AutoResetEvent itemsViewUnloadedEvent = new AutoResetEvent(false);
                AutoResetEvent scrollViewBringingIntoViewEvent = new AutoResetEvent(false);
                AutoResetEvent scrollViewScrollCompletedEvent = new AutoResetEvent(false);

                RunOnUIThread.Execute(() =>
                {
                    itemsView = new ItemsView() { ItemsSource = itemsSource };
                    SetupDefaultUI(itemsView, itemsViewLoadedEvent, itemsViewUnloadedEvent);
                });
                 
                WaitForEvent("Waiting for Loaded event", itemsViewLoadedEvent);

                RunOnUIThread.Execute(() =>
                {
                    scrollView = itemsView.GetValue(ItemsView.ScrollViewProperty) as ScrollView;

                    scrollView.BringingIntoView += (sender, args) =>
                    {
                        Log.Comment("ScrollView.BringingIntoView raised - CorrelationId=" + args.CorrelationId + ", TargetVerticalOffset=" + args.TargetVerticalOffset);

                        scrollViewBringingIntoViewEvent.Set();
                    };

                    scrollView.ScrollCompleted += (sender, args) =>
                    {
                        Log.Comment("ScrollView.ScrollCompleted raised - CorrelationId=" + args.CorrelationId + ", VerticalOffset=" + scrollView.VerticalOffset);

                        scrollViewScrollCompletedEvent.Set();
                    };
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Logging ItemsView property values after Loaded event");
                    LogItemsViewProperties(itemsView);

                    itemsView.Select(0);
                });

                IdleSynchronizer.Wait();

                // Scroll to the end
                BringItemIntoView(itemsSource.Count-1, itemsView, scrollViewBringingIntoViewEvent, scrollViewScrollCompletedEvent);

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(itemsView.IsSelected(0), "Selected item is still 0");
                });

                // Scroll back to 0
                BringItemIntoView(0, itemsView, scrollViewBringingIntoViewEvent, scrollViewScrollCompletedEvent);

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(itemsView.IsSelected(0), "Selected item is still 0");
                });

                IdleSynchronizer.Wait();
                Log.Comment("Done");
            }
        }

        [TestMethod]
        [TestProperty("Description", "Loads and populates an ItemsView, sets ItemContainer.IsSelected even though ItemContainer.UserCanSelect==ItemContainerUserSelectMode.UserCannotSelect.")]
        public void CanSetItemContainerIsSelectedProperty()
        {
            List<string> types = new List<string>(3);
            types.Add("ItemsView");
            types.Add("ItemsRepeater");
            types.Add("ItemContainer");

            using (PrivateLoggingHelper privateIVLoggingHelper = new PrivateLoggingHelper(types, isLoggingInfoLevel: true, isLoggingVerboseLevel: true))
            {
                ItemsView itemsView = null;
                ItemContainer itemContainer = null;
                Random rnd = new Random();
                List<string> itemsSource = new List<string>(Enumerable.Range(0, 10).Select(k => k + " - " + rnd.Next(100)));
                AutoResetEvent itemsViewLoadedEvent = new AutoResetEvent(false);
                AutoResetEvent itemsViewUnloadedEvent = new AutoResetEvent(false);

                RunOnUIThread.Execute(() =>
                {
                    itemsView = new ItemsView();

                    SetupDefaultUI(itemsView, itemsViewLoadedEvent, itemsViewUnloadedEvent);
                });

                WaitForEvent("Waiting for Loaded event", itemsViewLoadedEvent);

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(itemsView.Layout is StackLayout);
                    Verify.AreEqual(ItemsViewSelectionMode.Single, itemsView.SelectionMode);
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Setting ItemTemplate with ItemContainer");
                    DataTemplate itemTemplate = XamlReader.Load(
                        @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                            <ItemContainer>
                              <TextBlock Text='{Binding}' Foreground='Blue'/>
                            </ItemContainer>
                          </DataTemplate>") as DataTemplate;
                    Verify.IsNotNull(itemTemplate);
                    itemsView.ItemTemplate = itemTemplate;
                    Verify.AreEqual(itemTemplate, itemsView.ItemTemplate);
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Setting ItemsSource");
                    itemsView.ItemsSource = itemsSource;
                    Verify.AreEqual(itemsSource, itemsView.ItemsSource);
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Extracting ItemsRepeater");
                    ScrollView scrollView = itemsView.GetValue(ItemsView.ScrollViewProperty) as ScrollView;
                    Verify.IsNotNull(scrollView);
                    ItemsRepeater itemsRepeater = scrollView.Content as ItemsRepeater;
                    Verify.IsNotNull(itemsRepeater);

                    int childrenCount = VisualTreeHelper.GetChildrenCount(itemsRepeater);
                    Log.Comment($"Extracting first ItemContainer, children count: {childrenCount}");
                    itemContainer = itemsRepeater.FindVisualChildByType<ItemContainer>();
                    Verify.IsNotNull(itemContainer);
                    Verify.IsFalse(itemContainer.IsSelected);
#if MUX_PRERELEASE
                    Verify.AreEqual(ItemContainerUserSelectMode.Auto | ItemContainerUserSelectMode.UserCanSelect, itemContainer.CanUserSelect);
                    Verify.AreEqual(ItemContainerMultiSelectMode.Auto | ItemContainerMultiSelectMode.Single, itemContainer.MultiSelectMode);

                    Log.Comment("Preventing interactive selection");
                    itemContainer.CanUserSelect = ItemContainerUserSelectMode.UserCannotSelect;
                    Verify.AreEqual(ItemContainerUserSelectMode.UserCannotSelect, itemContainer.CanUserSelect);
#endif

                    Log.Comment("Selecting first ItemContainer programmatically");
                    itemContainer.IsSelected = true;
                    Verify.IsTrue(itemContainer.IsSelected);
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "Loads an ItemsView, changes its ItemsSource, selects items and removes them one by one.")]
        public void CanChangeItemsSourceAndRemoveSelectedItems()
        {
            using (PrivateLoggingHelper privateIVLoggingHelper = new PrivateLoggingHelper("ItemsView", "ItemsRepeater"))
            {
                ItemsView itemsView = null;
                ItemsRepeater itemsRepeater = null;
                ObservableCollection<int> itemsSource = null;
                AutoResetEvent itemsViewLoadedEvent = new AutoResetEvent(false);
                AutoResetEvent itemsViewUnloadedEvent = new AutoResetEvent(false);

                RunOnUIThread.Execute(() =>
                {
                    itemsView = new ItemsView()
                    {
                        Width = 100,
                        Height = 200,
                        SelectionMode = ItemsViewSelectionMode.Single
                    };

                    SetupDefaultUI(itemsView, itemsViewLoadedEvent, itemsViewUnloadedEvent);
                });

                WaitForEvent("Waiting for Loaded event", itemsViewLoadedEvent);

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Setting ItemsSource");
                    itemsSource = new ObservableCollection<int>(Enumerable.Range(0, 3));
                    itemsView.ItemsSource = itemsSource;
                    Verify.AreEqual(itemsSource, itemsView.ItemsSource);
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Extracting ScrollView");
                    ScrollView scrollView = itemsView.ScrollView;
                    Verify.IsNotNull(scrollView);

                    Log.Comment("Extracting ItemsRepeater");
                    itemsRepeater = scrollView.Content as ItemsRepeater;
                    Verify.IsNotNull(itemsRepeater);

                    int childrenCount = VisualTreeHelper.GetChildrenCount(itemsRepeater);
                    Log.Comment($"Extracting first ItemContainer, children count: {childrenCount}");
                    Verify.AreEqual(3, childrenCount);
                    ItemContainer itemContainer = itemsRepeater.TryGetElement(0) as ItemContainer;
                    Verify.IsNotNull(itemContainer);
                    Verify.IsFalse(itemContainer.IsSelected);

                    Log.Comment("Selecting first ItemContainer");
                    itemContainer.IsSelected = true;
                    Verify.IsTrue(itemContainer.IsSelected);
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Replacing ItemsSource");
                    itemsSource = new ObservableCollection<int>(Enumerable.Range(0, 3));
                    itemsView.ItemsSource = itemsSource;
                    Verify.AreEqual(3, itemsSource.Count);
                });

                // Let the layout system fully process the ItemsSource replacement
                // before modifying the collection.
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Removing first item");
                    itemsSource.RemoveAt(0);
                    Verify.AreEqual(2, itemsSource.Count);
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Re-extracting ItemsRepeater after ItemsSource change");
                    itemsRepeater = itemsView.ScrollView.Content as ItemsRepeater;
                    Verify.IsNotNull(itemsRepeater);

                    itemsRepeater.UpdateLayout();
                    int childrenCount = VisualTreeHelper.GetChildrenCount(itemsRepeater);
                    Log.Comment($"Extracting last ItemContainer, children count: {childrenCount}");
                    ItemContainer itemContainer = itemsRepeater.TryGetElement(1) as ItemContainer;
                    Verify.IsNotNull(itemContainer);
                    Verify.IsFalse(itemContainer.IsSelected);
                    Log.Comment("Selecting last ItemContainer");
                    itemContainer.IsSelected = true;
                    Verify.IsTrue(itemContainer.IsSelected);
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Removing last item");
                    itemsSource.RemoveAt(1);
                    Verify.AreEqual(1, itemsSource.Count);
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    itemsRepeater.UpdateLayout();
                    int childrenCount = VisualTreeHelper.GetChildrenCount(itemsRepeater);
                    Log.Comment($"Extracting remaining ItemContainer, children count: {childrenCount}");
                    ItemContainer itemContainer = itemsRepeater.TryGetElement(0) as ItemContainer;
                    Verify.IsNotNull(itemContainer);
                    Verify.IsFalse(itemContainer.IsSelected);
                    Log.Comment("Selecting remaining ItemContainer");
                    itemContainer.IsSelected = true;
                    Verify.IsTrue(itemContainer.IsSelected);
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Removing remaining item");
                    itemsSource.RemoveAt(0);
                    Verify.AreEqual(0, itemsSource.Count);
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Resetting window content and ItemsView");
                    Content = null;
                    itemsView = null;
                });

                WaitForEvent("Waiting for Unloaded event", itemsViewUnloadedEvent);
                IdleSynchronizer.Wait();
                Log.Comment("Done");
            }
        }

        [TestMethod]
        [TestProperty("Description", "Sets the ItemsSource of a loaded ItemsView, selects all items and removes them synchronously, without a layout pass in between.")]
        public void CanChangeItemsSourceAndRemoveSelectedItemsSynchronously()
        {
            ChangeItemsSourceAndEditSelectedItems(
                bindBeforeLoad: false,
                createItemsSource: collection => collection,
                editItemsSource: collection =>
                {
                    collection.RemoveAt(2);
                    collection.RemoveAt(1);
                    collection.RemoveAt(0);
                },
                expectedSelectedItems: new int[] { });
        }

        [TestMethod]
        [TestProperty("Description", "Replaces the ItemsSource of a loaded ItemsView, selects all items and removes two of them synchronously.")]
        public void CanReplaceItemsSourceAndRemoveSelectedItemsSynchronously()
        {
            ChangeItemsSourceAndEditSelectedItems(
                bindBeforeLoad: true,
                createItemsSource: collection => collection,
                editItemsSource: collection =>
                {
                    collection.RemoveAt(0);
                    collection.RemoveAt(0);
                },
                expectedSelectedItems: new int[] { 2 });
        }

        [TestMethod]
        [TestProperty("Description", "Replaces the ItemsSource of a loaded ItemsView with an ItemsSourceView, selects all items and removes two of them synchronously.")]
        public void CanReplaceItemsSourceWithItemsSourceViewAndRemoveSelectedItemsSynchronously()
        {
            ChangeItemsSourceAndEditSelectedItems(
                bindBeforeLoad: true,
                createItemsSource: collection => new ItemsSourceView(collection),
                editItemsSource: collection =>
                {
                    collection.RemoveAt(0);
                    collection.RemoveAt(0);
                },
                expectedSelectedItems: new int[] { 2 });
        }

        [TestMethod]
        [TestProperty("Description", "Replaces the ItemsSource of a loaded ItemsView, selects all items, then removes and replaces selected items synchronously.")]
        public void CanReplaceItemsSourceAndReplaceSelectedItemSynchronously()
        {
            ChangeItemsSourceAndEditSelectedItems(
                bindBeforeLoad: true,
                createItemsSource: collection => collection,
                editItemsSource: collection =>
                {
                    // The removal leaves a selection change pending, and the count-preserving replacement follows it.
                    collection.RemoveAt(0);
                    collection[0] = 10;
                },
                expectedSelectedItems: new int[] { 2 });
        }

        // Sets the ItemsSource of a loaded ItemsView, which makes its inner ItemsRepeater receive collection changes before the
        // ItemsView's SelectionModel, selects all items and edits the collection synchronously, without a layout pass in between.
        // SelectionChanged handlers read SelectedItems.
        private void ChangeItemsSourceAndEditSelectedItems(
            bool bindBeforeLoad,
            Func<ObservableCollection<int>, object> createItemsSource,
            Action<ObservableCollection<int>> editItemsSource,
            int[] expectedSelectedItems)
        {
            using (PrivateLoggingHelper privateIVLoggingHelper = new PrivateLoggingHelper("ItemsView", "ItemsRepeater"))
            {
                ItemsView itemsView = null;
                ObservableCollection<int> itemsSource = null;
                List<string> failures = new List<string>();
                AutoResetEvent editsAppliedEvent = new AutoResetEvent(false);
                AutoResetEvent itemsViewLoadedEvent = new AutoResetEvent(false);
                AutoResetEvent itemsViewUnloadedEvent = new AutoResetEvent(false);

                RunOnUIThread.Execute(() =>
                {
                    itemsView = new ItemsView()
                    {
                        SelectionMode = ItemsViewSelectionMode.Multiple
                    };

                    if (bindBeforeLoad)
                    {
                        Log.Comment("Setting ItemsSource before loading ItemsView");
                        itemsView.ItemsSource = new ObservableCollection<int>(Enumerable.Range(100, 3));
                    }

                    SetupDefaultUI(itemsView, itemsViewLoadedEvent, itemsViewUnloadedEvent);
                });

                WaitForEvent("Waiting for Loaded event", itemsViewLoadedEvent);

                RunOnUIThread.Execute(() =>
                {
                    if (bindBeforeLoad)
                    {
                        itemsView.UpdateLayout();
                        itemsView.SelectAll();
                        Verify.AreEqual(3, itemsView.SelectedItems.Count);
                    }

                    Log.Comment("Setting ItemsSource on loaded ItemsView");
                    itemsSource = new ObservableCollection<int>(Enumerable.Range(0, 3));
                    itemsView.ItemsSource = createItemsSource(itemsSource);
                    itemsView.UpdateLayout();

                    Log.Comment("Selecting all items");
                    itemsView.SelectAll();
                    Verify.AreEqual(3, itemsView.SelectedItems.Count);
                    List<int> initiallySelectedItems = itemsView.SelectedItems.Cast<int>().ToList();

                    itemsView.SelectionChanged += (ItemsView sender, ItemsViewSelectionChangedEventArgs args) =>
                    {
                        try
                        {
                            int count = sender.SelectedItems.Count;
                            List<int> selectedItems = sender.SelectedItems.Cast<int>().ToList();
                            _ = sender.SelectedItem;
                            Log.Comment($"SelectionChanged: SelectedItems.Count={count}, SelectedItems=[{string.Join(", ", selectedItems)}], ItemsSource.Count={itemsSource.Count}");

                            // The edits can only deselect items. Any other item reported as selected comes from a stale selection.
                            foreach (int selectedItem in selectedItems.Where(item => !initiallySelectedItems.Contains(item)))
                            {
                                failures.Add($"SelectionChanged reported item {selectedItem} as selected with ItemsSource.Count={itemsSource.Count}");
                            }
                        }
                        catch (Exception ex)
                        {
                            failures.Add($"Reading the selection in SelectionChanged threw {ex.GetType().Name} with ItemsSource.Count={itemsSource.Count}: {ex.Message}");
                        }
                    };

                    Log.Comment("Editing the ItemsSource synchronously");
                    try
                    {
                        editItemsSource(itemsSource);
                    }
                    catch (Exception ex)
                    {
                        failures.Add($"Editing the ItemsSource threw {ex.GetType().Name} with ItemsSource.Count={itemsSource.Count}: {ex.Message}");
                    }

                    // ItemsView may apply the selection change caused by the edits asynchronously at Normal priority.
                    // Queuing this callback at Low priority ensures it runs after that update.
                    Verify.IsTrue(itemsView.DispatcherQueue.TryEnqueue(
                        Microsoft.UI.Dispatching.DispatcherQueuePriority.Low,
                        () => editsAppliedEvent.Set()));
                });

                WaitForEvent("Waiting for the selection changes to be applied", editsAppliedEvent);
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    foreach (string failure in failures)
                    {
                        Log.Error(failure);
                    }

                    Verify.AreEqual(0, failures.Count);

                    List<int> selectedItems = itemsView.SelectedItems.Cast<int>().ToList();
                    Log.Comment($"Final SelectedItems: [{string.Join(", ", selectedItems)}]");
                    Verify.AreEqual(string.Join(", ", expectedSelectedItems), string.Join(", ", selectedItems));

                    if (expectedSelectedItems.Length == 0)
                    {
                        Verify.IsNull(itemsView.SelectedItem);
                    }
                    else
                    {
                        Verify.AreEqual(expectedSelectedItems[0], (int)itemsView.SelectedItem);
                    }

                    Log.Comment("Resetting window content and ItemsView");
                    Content = null;
                    itemsView = null;
                });

                WaitForEvent("Waiting for Unloaded event", itemsViewUnloadedEvent);
                IdleSynchronizer.Wait();
                Log.Comment("Done");
            }
        }

        [TestMethod]
        [TestProperty("Description", "Loads an ItemsView, changes Layout property to various types.")]
        public void CanChangeLayoutProperty()
        {
            List<string> types = new List<string>
            {
                "ItemsView",
                "ScrollView",
                "ItemsRepeater",
                "LinedFlowLayout"
            };

            using (PrivateLoggingHelper privateIVLoggingHelper = new PrivateLoggingHelper(types, isLoggingInfoLevel: true, isLoggingVerboseLevel: true))
            {
                ItemsView itemsView = null;
                Random rnd = new Random();
                List<string> itemsSource = new List<string>(Enumerable.Range(0, 50).Select(k => k + " - " + rnd.Next(100)));
                AutoResetEvent itemsViewLoadedEvent = new AutoResetEvent(false);
                AutoResetEvent itemsViewUnloadedEvent = new AutoResetEvent(false);

                RunOnUIThread.Execute(() =>
                {
                    itemsView = new ItemsView() { ItemsSource = itemsSource };

                    SetupDefaultUI(itemsView, itemsViewLoadedEvent, itemsViewUnloadedEvent);
                });

                WaitForEvent("Waiting for Loaded event", itemsViewLoadedEvent);

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(itemsView.Layout is StackLayout);

                    itemsView.Layout = new UniformGridLayout();
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(itemsView.Layout is UniformGridLayout);

                    itemsView.Layout = new LinedFlowLayout();
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(itemsView.Layout is LinedFlowLayout);

                    Log.Comment("Resetting window content and ItemsView");
                    Content = null;
                    itemsView = null;
                });

                WaitForEvent("Waiting for Unloaded event", itemsViewUnloadedEvent);
                Log.Comment("Done");
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies ability to set the ItemTemplate property after the ItemsSource.")]
        public void CanSetItemTemplateAfterItemsSourceProperty()
        {
            using (PrivateLoggingHelper privateIVLoggingHelper = new PrivateLoggingHelper("ItemsView", "ItemsRepeater"))
            {
                DataTemplate itemTemplate = null;
                ItemsView itemsView = null;
                List<string> itemsSource = null;
                AutoResetEvent itemsViewLoadedEvent = new AutoResetEvent(false);
                AutoResetEvent itemsViewUnloadedEvent = new AutoResetEvent(false);

                RunOnUIThread.Execute(() =>
                {
                    itemsSource = new List<string>(Enumerable.Range(0, 10).Select(k => k.ToString()));
                    itemsView = new ItemsView();

                    SetupDefaultUI(itemsView, itemsViewLoadedEvent, itemsViewUnloadedEvent);
                });

                WaitForEvent("Waiting for Loaded event", itemsViewLoadedEvent);
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Setting ItemsSource");
                    itemsView.ItemsSource = itemsSource;
                    Verify.AreEqual(itemsSource, itemsView.ItemsSource);
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Setting ItemTemplate with ItemContainer");
                    itemTemplate = XamlReader.Load(
                        @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                            <ItemContainer>
                              <TextBlock Text='{Binding}' Foreground='Blue'/>
                            </ItemContainer>
                          </DataTemplate>") as DataTemplate;
                    Verify.IsNotNull(itemTemplate);
                    itemsView.ItemTemplate = itemTemplate;
                    Verify.AreEqual(itemTemplate, itemsView.ItemTemplate);
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Extracting ScrollView");
                    ScrollView scrollView = itemsView.GetValue(ItemsView.ScrollViewProperty) as ScrollView;
                    Verify.IsNotNull(scrollView);

                    Log.Comment("Extracting ItemsRepeater");
                    ItemsRepeater itemsRepeater = scrollView.Content as ItemsRepeater;
                    Verify.IsNotNull(itemsRepeater);

                    Log.Comment("Expecting ItemTemplate of ItemsView and ItemRepeater to be identical");
                    Verify.AreEqual(itemsRepeater.ItemTemplate, itemsView.ItemTemplate);
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Resetting ItemTemplate");
                    itemsView.ItemTemplate = null;

                    Log.Comment("Expecting non-null ItemTemplate");
                    Verify.IsNotNull(itemsView.ItemTemplate);

                    Log.Comment("Expecting modified ItemTemplate");
                    Verify.AreNotEqual(itemsView.ItemTemplate, itemTemplate);
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Resetting window content and ItemsView");
                    Content = null;
                    itemsView = null;
                });

                WaitForEvent("Waiting for Unloaded event", itemsViewUnloadedEvent);
                Log.Comment("Done");
            }
        }

        [TestMethod]
        [TestProperty("Description", "Invokes the ItemsView.StartBringItemIntoView methods.")]
        public void CanBringItemIntoView()
        {
            CanBringItemIntoView(useLinedFlowLayout: false, useUniformGridLayout: false);
            CanBringItemIntoView(useLinedFlowLayout: true, useUniformGridLayout: false);
            CanBringItemIntoView(useLinedFlowLayout: false, useUniformGridLayout: true);
        }

        [TestMethod]
        [TestProperty("Timeout", "0:0:30")]
        [TestProperty("Description", "A target recycled during synchronous bring-into-view layout must not cause an endless ancestor search.")]
        public void CanRecoverBringItemIntoViewTargetRecycledDuringLayout()
        {
            ItemsView itemsView = null;
            ItemsRepeater repeater = null;
            bool recycleTarget = false;
            int recycledTargets = 0;
            using (var loaded = new AutoResetEvent(false))
            {
                RunOnUIThread.Execute(() =>
                {
                    var layout = new RepeaterTests.Common.Mocks.MockVirtualizingLayout()
                    {
                        MeasureLayoutFunc = (availableSize, context) =>
                        {
                            if (recycleTarget)
                            {
                                var target = repeater.TryGetElement(0);
                                Verify.IsNotNull(target);
                                recycleTarget = false;
                                context.RecycleElement(target);
                                recycledTargets++;
                                Verify.AreEqual(-1, repeater.GetElementIndex(target));
                            }
                            return new Size(200, 400);
                        }
                    };
                    itemsView = new ItemsView()
                    {
                        Layout = layout,
                        ItemsSource = new[] { "Target" },
                        ItemTemplate = XamlReader.Load(
                            @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                                <ItemContainer><TextBlock Text='{Binding}'/></ItemContainer>
                              </DataTemplate>") as DataTemplate
                    };
                    SetupDefaultUI(itemsView, loaded);
                });

                WaitForEvent("Waiting for Loaded event", loaded);
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    repeater = ItemsViewTestHooks.GetItemsRepeaterPart(itemsView);
                    recycleTarget = true;
                    itemsView.StartBringItemIntoView(0, new BringIntoViewOptions() { AnimationDesired = false });
                    Verify.AreEqual(1, recycledTargets, "The cached target must have been recycled during UpdateLayout.");
                    Verify.IsNotNull(repeater.TryGetElement(0), "The bring request must reacquire its target.");
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "Collapses the target of a pending ItemsView.StartBringItemIntoView operation and verifies that the ensuing layout pass does not throw.")]
        public void CanCollapsePendingBringItemIntoViewTarget()
        {
            InvalidatePendingBringItemIntoViewTarget(detachTarget: false);
        }

        [TestMethod]
        [TestProperty("Description", "Detaches the target of a pending ItemsView.StartBringItemIntoView operation and verifies that the ensuing layout pass does not throw.")]
        public void CanDetachPendingBringItemIntoViewTarget()
        {
            InvalidatePendingBringItemIntoViewTarget(detachTarget: true);
        }

        // Regression coverage for https://github.com/microsoft/microsoft-ui-xaml/issues/11865.
        // ItemsView retains the StartBringItemIntoView target in m_bringIntoViewElement and hands it back to
        // ScrollView as the scroll anchor from ItemsView::OnScrollViewAnchorRequested. When that retained element
        // stops being a valid anchor before the next layout pass - because it got collapsed, or because it got
        // recycled and detached from the ItemsRepeater content - ScrollingAnchorRequestedEventArgs.AnchorElement
        // used to reject it with E_INVALIDARG, surfacing as an ArgumentException during layout.
        private void InvalidatePendingBringItemIntoViewTarget(bool detachTarget)
        {
            using (PrivateLoggingHelper privateIVLoggingHelper = new PrivateLoggingHelper(
                new List<string>() { "ItemsView", "ItemsRepeater", "ScrollView" },
                isLoggingInfoLevel: true,
                isLoggingVerboseLevel: true))
            {
                ItemsView itemsView = null;
                ItemContainer targetItemContainer = null;
                AutoResetEvent itemsViewLoadedEvent = new AutoResetEvent(false);

                RunOnUIThread.Execute(() =>
                {
                    itemsView = new ItemsView();

                    SetupDefaultUI(itemsView, itemsViewLoadedEvent);
                });

                WaitForEvent("Waiting for Loaded event", itemsViewLoadedEvent);

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Setting ItemsSource with a tall first item so that the second item is off-screen.");

                    targetItemContainer = new ItemContainer()
                    {
                        Height = 100,
                        Child = new TextBlock() { Text = "Target" }
                    };

                    itemsView.ItemsSource = new object[]
                    {
                        new ItemContainer()
                        {
                            Height = 2000,
                            Child = new TextBlock() { Text = "First item" }
                        },
                        targetItemContainer
                    };
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Invoking ItemsView.StartBringItemIntoView(1).");

                    itemsView.StartBringItemIntoView(1, new BringIntoViewOptions() { AnimationDesired = false });

                    if (detachTarget)
                    {
                        Log.Comment("Detaching the pending bring-into-view target by replacing the ItemsSource.");

                        itemsView.ItemsSource = new object[]
                        {
                            new ItemContainer()
                            {
                                Height = 2000,
                                Child = new TextBlock() { Text = "Replacement item" }
                            }
                        };
                    }
                    else
                    {
                        Log.Comment("Invalidating the pending bring-into-view target by collapsing it.");

                        targetItemContainer.Visibility = Visibility.Collapsed;
                    }

                    Log.Comment("Invoking ItemsView.UpdateLayout() to force the anchor request synchronously.");

                    try
                    {
                        itemsView.UpdateLayout();
                    }
                    catch (Exception exception)
                    {
                        Verify.Fail($"ItemsView.UpdateLayout() threw {exception.GetType().Name}: {exception.Message}");
                    }
                });

                IdleSynchronizer.Wait();

                Log.Comment("Done");
            }
        }

        [TestMethod]
        [TestProperty("Description", "Brings the last child of a non-virtualizing ScrollView content into view right after the content was reset, before the new content was laid out, and verifies the ScrollView reaches the bottom.")]
        public void CanBringLastElementIntoViewAfterContentReset()
        {
            // Regression coverage for ScrollPresenter bringing the view to the wrong place - and still reporting
            // the scroll as completed - when the InteractionTracker position boundaries still reflect the previous
            // content size. Reproduced here without ItemsView so that only ScrollPresenter is in the picture.
            // The animated counterpart of this scenario is not covered on purpose: it goes through
            // InteractionTracker.TryUpdatePositionWithAnimation, which re-evaluates the position boundaries over
            // several frames and is therefore unaffected by momentarily stale ones. It is also unreachable through
            // ItemsView, since ItemsRepeater forces AnimationDesired=false whenever the bring-into-view anchor is
            // outside the realized range (ViewportManager::OnBringIntoViewRequested).
            int[] childCounts = new int[] { 240, 180, 220 };

            ScrollView scrollView = null;
            StackPanel stackPanel = null;
            AutoResetEvent scrollViewLoadedEvent = new AutoResetEvent(false);
            AutoResetEvent scrollViewScrollCompletedEvent = new AutoResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                stackPanel = new StackPanel() { Spacing = 4.0 };
                scrollView = new ScrollView()
                {
                    Name = "scrollView",
                    Width = c_defaultUIItemsViewWidth,
                    Height = c_defaultUIItemsViewHeight,
                    Content = stackPanel
                };

                scrollView.Loaded += (object sender, RoutedEventArgs e) =>
                {
                    Log.Comment("ScrollView.Loaded event handler");
                    scrollViewLoadedEvent.Set();
                };

                Content = scrollView;
                Content.UpdateLayout();
            });

            WaitForEvent("Waiting for Loaded event", scrollViewLoadedEvent);

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                scrollView.BringingIntoView += (sender, args) =>
                {
                    Log.Comment("ScrollView.BringingIntoView - TargetVerticalOffset=" + args.TargetVerticalOffset);
                };

                scrollView.ScrollCompleted += (sender, args) =>
                {
                    Log.Comment("ScrollView.ScrollCompleted raised - CorrelationId=" + args.CorrelationId + ", VerticalOffset=" + scrollView.VerticalOffset);

                    scrollViewScrollCompletedEvent.Set();
                };
            });

            for (int iteration = 1; iteration <= childCounts.Length; iteration++)
            {
                int childCount = childCounts[iteration - 1];

                RunOnUIThread.Execute(() =>
                {
                    stackPanel.Children.Clear();
                    stackPanel.Children.Add(new Border() { Height = 167.0 });
                });

                WaitForIdle("Iteration " + iteration + ": waiting for the UI thread to settle after the placeholder child.");

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Iteration " + iteration + ": resetting the content with " + childCount + " children without waiting for a layout pass.");

                    stackPanel.Children.Clear();

                    for (int index = 0; index < childCount; index++)
                    {
                        stackPanel.Children.Add(new Border() { Height = 167.0 });
                    }

                    Verify.IsTrue(scrollView.DispatcherQueue.TryEnqueue(
                        Microsoft.UI.Dispatching.DispatcherQueuePriority.Normal,
                        () =>
                        {
                            Log.Comment("Iteration " + iteration + ": invoking StartBringIntoView on the last child.");

                            // ItemsView realizes and synchronously lays out the target before calling
                            // StartBringIntoView. Mirror that here, so that the ScrollPresenter's extent is
                            // up to date and only the InteractionTracker's boundaries can be stale.
                            stackPanel.UpdateLayout();

                            stackPanel.Children[childCount - 1].StartBringIntoView(new BringIntoViewOptions()
                            {
                                AnimationDesired = false,
                                VerticalAlignmentRatio = 1.0
                            });
                        }));
                });

                WaitForEvent("Waiting for ScrollView.ScrollCompleted event", scrollViewScrollCompletedEvent);

                WaitForIdle("Iteration " + iteration + ": waiting for the UI thread to settle after the scroll.");

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Iteration " + iteration + ": ScrollView.ExtentHeight=" + scrollView.ExtentHeight + ", ViewportHeight=" + scrollView.ViewportHeight + ", ScrollableHeight=" + scrollView.ScrollableHeight + ", VerticalOffset=" + scrollView.VerticalOffset);

                    Verify.IsGreaterThan(scrollView.ScrollableHeight, 0.0, "The content must be taller than the viewport.");

                    Verify.IsLessThanOrEqual(
                        Math.Abs(scrollView.VerticalOffset - scrollView.ScrollableHeight),
                        1.0,
                        "Iteration " + iteration + ": ScrollView.VerticalOffset must have reached ScrollView.ScrollableHeight.");
                });
            }

            Log.Comment("Done");
        }

        [TestMethod]
        [TestProperty("Timeout", "0:1:0")]
        [TestProperty("Description", "Collapses the target of a pending ItemsView.StartBringItemIntoView operation and verifies that a subsequent StartBringItemIntoView still reaches its item.")]
        public void CanBringItemIntoViewAfterCollapsingPendingTarget()
        {
            // Companion coverage for https://github.com/microsoft/microsoft-ui-xaml/issues/11865. The existing
            // tests only prove that invalidating the retained target stops throwing; this one proves the ItemsView
            // is still usable afterwards. Collapsing is the invalidation that discriminates, because the resulting
            // zero-height container corrupts StackLayout's average element size and therefore the estimated extent.
            using (PrivateLoggingHelper privateIVLoggingHelper = new PrivateLoggingHelper(
                new List<string>() { "ItemsView", "ItemsRepeater", "ScrollView" },
                isLoggingInfoLevel: true,
                isLoggingVerboseLevel: true))
            {
                ItemsView itemsView = null;
                ScrollView scrollView = null;
                ObservableCollection<string> itemsSource = null;
                AutoResetEvent itemsViewLoadedEvent = new AutoResetEvent(false);
                AutoResetEvent scrollViewBringingIntoViewEvent = new AutoResetEvent(false);
                AutoResetEvent scrollViewScrollCompletedEvent = new AutoResetEvent(false);

                RunOnUIThread.Execute(() =>
                {
                    itemsView = new ItemsView();

                    SetupDefaultUI(itemsView, itemsViewLoadedEvent);
                });

                WaitForEvent("Waiting for Loaded event", itemsViewLoadedEvent);

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    scrollView = itemsView.GetValue(ItemsView.ScrollViewProperty) as ScrollView;

                    scrollView.BringingIntoView += (sender, args) =>
                    {
                        Log.Comment("ScrollView.BringingIntoView raised - CorrelationId=" + args.CorrelationId + ", TargetVerticalOffset=" + args.TargetVerticalOffset);

                        scrollViewBringingIntoViewEvent.Set();
                    };

                    scrollView.ScrollCompleted += (sender, args) =>
                    {
                        Log.Comment("ScrollView.ScrollCompleted raised - CorrelationId=" + args.CorrelationId + ", VerticalOffset=" + scrollView.VerticalOffset);

                        scrollViewScrollCompletedEvent.Set();
                    };

                    Log.Comment("Setting ItemsSource with 200 items.");

                    itemsSource = new ObservableCollection<string>(Enumerable.Range(0, 200).Select(k => "Item " + k));

                    itemsView.ItemsSource = itemsSource;

                    // A template rather than ItemContainer instances in the ItemsSource, so that the
                    // ItemsRepeater owns and recycles the containers the way an app would.
                    itemsView.ItemTemplate = XamlReader.Load(
                        @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                            <ItemContainer Height='100'>
                              <TextBlock Text='{Binding}'/>
                            </ItemContainer>
                          </DataTemplate>") as DataTemplate;
                });

                IdleSynchronizer.Wait();

                // Scroll the future target into view first, so that its container is realized. The invalidation
                // below has to act on the very element ItemsView retains.
                BringItemIntoView(150, itemsView, scrollViewBringingIntoViewEvent, scrollViewScrollCompletedEvent);

                IdleSynchronizer.Wait();

                // Start a fresh bring-into-view and invalidate its target in the same tick. The retained element
                // is only released a few rendering frames after the operation completes, so yielding here would
                // let it expire and the invalidation would never reach OnScrollViewAnchorRequested.
                RunOnUIThread.Execute(() =>
                {
                    ItemsRepeater itemsRepeater = ItemsViewTestHooks.GetItemsRepeaterPart(itemsView);
                    ItemContainer pendingTarget = itemsRepeater.TryGetElement(150) as ItemContainer;

                    Verify.IsNotNull(pendingTarget, "Expecting the bring-into-view target to be realized.");

                    Log.Comment("Invoking ItemsView.StartBringItemIntoView(150) and collapsing its target.");

                    itemsView.StartBringItemIntoView(150, new BringIntoViewOptions() { AnimationDesired = false });

                    pendingTarget.Visibility = Visibility.Collapsed;
                });

                // Polled rather than IdleSynchronizer.Wait(): on a regression the layout never goes idle, and this
                // reports the resulting offset as a failed assertion instead of hanging until the test times out.
                WaitForScrollOffsetToSettle(scrollView);

                VerifyBringItemIntoViewReachesItem(160, itemsView, scrollView, scrollViewBringingIntoViewEvent, scrollViewScrollCompletedEvent);

                Log.Comment("Done");
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verify binding to the ItemsView's SelectedItem using XAML markup.")]
        public void CanBindSelectedItem()
        {
            using (PrivateLoggingHelper privateIVLoggingHelper = new PrivateLoggingHelper("ItemsView", "ItemsRepeater"))
            {
                Panel rootPanel = null;
                TextBlock textBlock = null;
                AutoResetEvent rootPanelLoadedEvent = new AutoResetEvent(false);

                RunOnUIThread.Execute(() =>
                {
                    string panelXaml =
                        @"<StackPanel 
                              xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                              xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>
                              <ItemsView x:Name='itemsView' ItemsSource='{Binding Digits, Mode=OneWay}'>
                                  <ItemsView.ItemTemplate>
                                      <DataTemplate>
                                          <ItemContainer>
                                              <TextBlock Text='{Binding}'/>
                                          </ItemContainer>
                                      </DataTemplate>
                                  </ItemsView.ItemTemplate>
                              </ItemsView>
                              <TextBlock Text='{Binding ElementName=itemsView, Path=SelectedItem, Mode=OneWay}'/>
                          </StackPanel>";

                    Log.Comment("Loading XAML markup.");
                    rootPanel = XamlReader.Load(panelXaml) as Panel;
                    Verify.IsNotNull(rootPanel);

                    rootPanel.Loaded += (object sender, RoutedEventArgs e) =>
                    {
                        Log.Comment("Panel.Loaded event handler");
                        rootPanelLoadedEvent.Set();
                    };

                    rootPanel.DataContext = this;

                    Log.Comment("Setting window Content.");
                    Content = rootPanel;
                });

                WaitForEvent("Waiting for Panel.Loaded event", rootPanelLoadedEvent);

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Accessing ItemsView.");
                    ItemsView itemsView = rootPanel.Children[0] as ItemsView;
                    Verify.IsNotNull(itemsView);

                    Log.Comment("Accessing databound TextBlock.");
                    textBlock = rootPanel.Children[1] as TextBlock;
                    Verify.IsNotNull(textBlock);

                    Log.Comment($"TextBlock.Text={textBlock.Text}");
                    Verify.AreEqual(string.Empty, textBlock.Text);

                    Log.Comment("Selecting item @ index 5.");
                    itemsView.Select(5);
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment($"TextBlock.Text={textBlock.Text}");
                    Verify.AreEqual("5", textBlock.Text);
                });
            }
        }

        [TestMethod]
        public void VerifyItemsViewUIABehavior()
        {
            using (PrivateLoggingHelper privateIVLoggingHelper = new PrivateLoggingHelper("ItemsView", "ScrollView"))
            {
                ItemsView itemsView = null;
                AutoResetEvent itemsViewLoadedEvent = new AutoResetEvent(false);
                AutoResetEvent itemsViewUnloadedEvent = new AutoResetEvent(false);

                RunOnUIThread.Execute(() =>
                {
                    itemsView = new ItemsView();

                    SetupDefaultUI(itemsView, itemsViewLoadedEvent, itemsViewUnloadedEvent);
                });

                WaitForEvent("Waiting for Loaded event", itemsViewLoadedEvent);

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Setting ItemsSource");
                    Random rnd = new Random();
                    List<string> itemsSource = new List<string>(Enumerable.Range(0, 25).Select(k => k + " - " + rnd.Next(100)));
                    Verify.IsNull(itemsView.ItemsSource);
                    itemsView.ItemsSource = itemsSource;
                    
                    Verify.IsNotNull(itemsView.ItemsSource);
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    for (int i = 0; i < 25; i++)
                    {
                        ItemsRepeater itemsRepeater = ItemsViewTestHooks.GetItemsRepeaterPart(itemsView);
                        Verify.IsNotNull(itemsRepeater);

                        var element = itemsRepeater.TryGetElement(i);
                        Verify.IsNotNull(element);

                        Verify.AreEqual(i + 1, element.GetValue(AutomationProperties.PositionInSetProperty));
                        Verify.AreEqual(25, element.GetValue(AutomationProperties.SizeOfSetProperty));
                    }
                });
            }
        }

        [TestMethod]
        public void VerifyItemsViewUIASelectionProviderBehavior()
        {
            using (PrivateLoggingHelper privateIVLoggingHelper = new PrivateLoggingHelper("ItemsView", "ScrollView"))
            {
                ItemsView itemsView = null;
                ItemContainer itemContainer = null;
                ItemsRepeater itemsRepeater = null;
                ScrollView scrollView = null;
                AutoResetEvent itemsViewLoadedEvent = new AutoResetEvent(false);
                AutoResetEvent itemsViewUnloadedEvent = new AutoResetEvent(false);
                AutoResetEvent scrollViewScrollCompletedEvent = new AutoResetEvent(false);
                AutoResetEvent scrollViewBringingIntoViewEvent = new AutoResetEvent(false);
                ISelectionProvider selectionProvider = null;
                ISelectionItemProvider selectionItemProvider = null;
               
                RunOnUIThread.Execute(() =>
                {
                    itemsView = new ItemsView();

                    SetupDefaultUI(itemsView, itemsViewLoadedEvent, itemsViewUnloadedEvent);
                });

                WaitForEvent("Waiting for Loaded event", itemsViewLoadedEvent);

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Setting ItemTemplate with ItemContainer");
                    DataTemplate itemTemplate = XamlReader.Load(
                        @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                            <ItemContainer>
                              <TextBlock Text='{Binding}' Foreground='Blue'/>
                            </ItemContainer>
                          </DataTemplate>") as DataTemplate;
                    Verify.IsNotNull(itemTemplate);
                    itemsView.ItemTemplate = itemTemplate;
                    Verify.AreEqual(itemTemplate, itemsView.ItemTemplate);
                });

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Extracting ScrollView");
                    scrollView = itemsView.GetValue(ItemsView.ScrollViewProperty) as ScrollView;
                    Verify.IsNotNull(scrollView);

                    scrollView.BringingIntoView += (sender, args) =>
                    {
                        Log.Comment("ScrollView.BringingIntoView raised - CorrelationId=" + args.CorrelationId + ", TargetVerticalOffset=" + args.TargetVerticalOffset);

                        scrollViewBringingIntoViewEvent.Set();
                    };

                    scrollView.ScrollCompleted += (sender, args) =>
                    {
                        Log.Comment("ScrollView.ScrollCompleted raised - CorrelationId=" + args.CorrelationId + ", VerticalOffset=" + scrollView.VerticalOffset);

                        scrollViewScrollCompletedEvent.Set();
                    };

                    Log.Comment("Setting ItemsSource");
                    Random rnd = new Random();
                    List<string> itemsSource = new List<string>(Enumerable.Range(0, 50).Select(k => k + " - " + rnd.Next(100)));
                    Verify.IsNull(itemsView.ItemsSource);
                    itemsView.ItemsSource = itemsSource;

                    Verify.IsNotNull(itemsView.ItemsSource);
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    var itemsViewPeer = FrameworkElementAutomationPeer.CreatePeerForElement(itemsView);
                    Verify.IsNotNull(itemsViewPeer);
                    var itemsViewSelectionPattern = itemsViewPeer.GetPattern(PatternInterface.Selection);
                    Verify.IsNotNull(itemsViewSelectionPattern);
                    selectionProvider = itemsViewSelectionPattern as ISelectionProvider;

                    // ItemsView CanSelectMultiple is false by default.
                    Verify.IsFalse(selectionProvider.CanSelectMultiple, "CanSelectMultiple returns false when ItemsViewSelectionMode is single");

                    itemsView.SelectionMode = ItemsViewSelectionMode.Multiple;
                    Verify.IsTrue(selectionProvider.CanSelectMultiple, "CanSelectMultiple returns true when ItemsViewSelectionMode is multiple");

                    itemsView.SelectionMode = ItemsViewSelectionMode.Extended;
                    Verify.IsTrue(selectionProvider.CanSelectMultiple, "CanSelectMultiple returns true when ItemsViewSelectionMode is extended");

                    Verify.IsNull(selectionProvider.GetSelection());
                    Log.Comment("GetSelection returns null as no items are selected.");
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Extracting ItemsRepeater");
                    ScrollView scrollView = itemsView.GetValue(ItemsView.ScrollViewProperty) as ScrollView;
                    Verify.IsNotNull(scrollView);
                    itemsRepeater = scrollView.Content as ItemsRepeater;
                    Verify.IsNotNull(itemsRepeater);

                    int childrenCount = VisualTreeHelper.GetChildrenCount(itemsRepeater);
                    Log.Comment($"Extracting first ItemContainer, children count: {childrenCount}");
                    itemContainer = itemsRepeater.TryGetElement(0) as ItemContainer;
                    Verify.IsNotNull(itemContainer);
                    Verify.IsFalse(itemContainer.IsSelected);

                    Log.Comment("Selecting first ItemContainer");
                    itemContainer.IsSelected = true;
                    Verify.IsTrue(itemContainer.IsSelected);

                    Verify.IsNotNull(selectionProvider.GetSelection());
                    Log.Comment("GetSelection returns peer of selected ItemContainer.");

                    Log.Comment("Extracting second ItemContainer.");
                    itemContainer = itemsRepeater.TryGetElement(1) as ItemContainer;
                    Verify.IsNotNull(itemContainer);
                    Verify.IsFalse(itemContainer.IsSelected);

                    Log.Comment("Selecting second ItemContainer");
                    itemContainer.IsSelected = true;
                    Verify.IsTrue(itemContainer.IsSelected);

                    Verify.IsNotNull(selectionProvider.GetSelection());
                    Verify.AreEqual(selectionProvider.GetSelection().Count(), 2);
                    Log.Comment("GetSelection returns list of 2 ItemContainer peers.");

                    Log.Comment("Extracting last ItemContainer.");
                    itemContainer = itemsRepeater.TryGetElement(49) as ItemContainer;
                    Verify.IsNull(itemContainer);
                    Log.Comment("ItemContainer is null as it is out of view and not realized.");
                });

                IdleSynchronizer.Wait();

                Log.Comment("Scroll to last item.");
                BringItemIntoView(49, itemsView, scrollViewBringingIntoViewEvent, scrollViewScrollCompletedEvent);

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Extracting last ItemContainer.");
                    itemContainer = itemsRepeater.TryGetElement(49) as ItemContainer;
                    Verify.IsNotNull(itemContainer);
                    Log.Comment("ItemContainer is non-null as it is in view and realized.");

                    Log.Comment("Selecting last ItemContainer");
                    itemContainer.IsSelected = true;
                    Verify.IsTrue(itemContainer.IsSelected);

                    Verify.IsNotNull(selectionProvider.GetSelection());
                    Verify.AreEqual(selectionProvider.GetSelection().Count(), 1);
                    Log.Comment("GetSelection returns 1 ItemContainer peer that is in view and realized.");

                    var itemContainerPeer = FrameworkElementAutomationPeer.CreatePeerForElement(itemContainer);
                    Verify.IsNotNull(itemContainerPeer);
                    var itemContainerSelectionPattern = itemContainerPeer.GetPattern(PatternInterface.SelectionItem);
                    Verify.IsNotNull(itemContainerSelectionPattern);
                    selectionItemProvider = itemContainerSelectionPattern as ISelectionItemProvider;

                    Verify.IsNotNull(selectionItemProvider.SelectionContainer);
                    Log.Comment("ItemContainer SelectionContainer returns parent ItemsView.");
                });

                Log.Comment("Scroll back to first item.");
                BringItemIntoView(0, itemsView, scrollViewBringingIntoViewEvent, scrollViewScrollCompletedEvent);

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsNotNull(selectionProvider.GetSelection());
                    Verify.AreEqual(selectionProvider.GetSelection().Count(), 2);
                    Log.Comment("GetSelection returns list of 2 ItemContainer peers that are in view and realized.");

                    var itemContainerPeer = FrameworkElementAutomationPeer.CreatePeerForElement(itemContainer);
                    Verify.IsNotNull(itemContainerPeer);
                    var itemContainerSelectionPattern = itemContainerPeer.GetPattern(PatternInterface.SelectionItem);
                    Verify.IsNotNull(itemContainerSelectionPattern);
                    selectionItemProvider = itemContainerSelectionPattern as ISelectionItemProvider;

                    Verify.IsNotNull(selectionItemProvider.SelectionContainer);
                    Log.Comment("ItemContainer SelectionContainer returns parent ItemsView.");
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "Handles the LinedFlowLayout.ItemsInfoRequested event and provides the minimum information requested.")]
        public void HandleItemsInfoRequested()
        {
            HandleItemsInfoRequested(useSizeArrays: false, useExtraInfo: false, useTemporaryAspectRatio: false);
        }

        [TestMethod]
        [TestProperty("Description", "Handles the LinedFlowLayout.ItemsInfoRequested event and provides the minimum information requested, with min/max size arrays.")]
        public void HandleItemsInfoRequestedWithSizeArrays()
        {
            HandleItemsInfoRequested(useSizeArrays: true, useExtraInfo: false, useTemporaryAspectRatio: false);
        }

        [TestMethod]
        [TestProperty("Description", "Handles the LinedFlowLayout.ItemsInfoRequested event and provides information beyond the minimum requested.")]
        public void HandleItemsInfoRequestedWithExtraInfo()
        {
            HandleItemsInfoRequested(useSizeArrays: false, useExtraInfo: true, useTemporaryAspectRatio: false);
        }

        [TestMethod]
        [TestProperty("Description", "Handles the LinedFlowLayout.ItemsInfoRequested event and provides information beyond the minimum requested, with min/max size arrays.")]
        [TestProperty("TestPass:MaxOSVer", WindowsOSVersion._22H2)]    // This test is currently failing on 23h2.
        public void HandleItemsInfoRequestedWithSizeArraysAndExtraInfo()
        {
            HandleItemsInfoRequested(useSizeArrays: true, useExtraInfo: true, useTemporaryAspectRatio: false);
        }

        [TestMethod]
        [TestProperty("Description", "Handles the LinedFlowLayout.ItemsInfoRequested event and provides partial temporary aspect ratios.")]
        public void HandleItemsInfoRequestedWithTemporaryInfo()
        {
            HandleItemsInfoRequested(useSizeArrays: false, useExtraInfo: false, useTemporaryAspectRatio: true);
        }

        [TestMethod]
        [TestProperty("Description", "Handles the LinedFlowLayout.ItemsInfoRequested event and provides information beyond the minimum requested, with partial temporary aspect ratios.")]
        public void HandleItemsInfoRequestedWithTemporaryAndExtraInfo()
        {
            HandleItemsInfoRequested(useSizeArrays: false, useExtraInfo: true, useTemporaryAspectRatio: true);
        }

        [TestMethod]
        [TestProperty("Description", "Handles the LinedFlowLayout.ItemsInfoRequested event and triggers various exceptions exercising LinedFlowLayoutItemsInfoRequestedEventArgs APIs.")]
        [TestProperty("TestPass:MinOSVer", WindowsOSVersion._19H1)] // Unstable on RS5. See bug 49647616.
        public void TriggerLinedFlowLayoutItemsInfoRequestedEventArgsExceptions()
        {
            // Use a single visual tree for all triggers to avoid the DComp E_POINTER crash
            // that occurs when rapidly creating and tearing down composition trees. The crash
            // is caused by DComp callbacks arriving for released visuals during teardown.
            ItemsView itemsView = null;
            LinedFlowLayout linedFlowLayout = null;
            List<string> itemsSource = new List<string>(Enumerable.Range(0, 300).Select(k => k + " - " + (new Random()).Next(100)));
            AutoResetEvent itemsViewLoadedEvent = new AutoResetEvent(false);
            AutoResetEvent itemsViewUnloadedEvent = new AutoResetEvent(false);
            AutoResetEvent scrollViewBringingIntoViewEvent = new AutoResetEvent(false);
            AutoResetEvent scrollViewScrollCompletedEvent = new AutoResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                linedFlowLayout = new LinedFlowLayout()
                {
                    LineHeight = 50.0
                };

                itemsView = new ItemsView()
                {
                    Layout = linedFlowLayout,
                    ItemsSource = itemsSource
                };

                SetupDefaultUI(itemsView, itemsViewLoadedEvent, itemsViewUnloadedEvent);
            });

            WaitForEvent("Waiting for Loaded event", itemsViewLoadedEvent);
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                itemsView.ScrollView.BringingIntoView += (sender, args) =>
                {
                    scrollViewBringingIntoViewEvent.Set();
                };

                itemsView.ScrollView.ScrollCompleted += (sender, args) =>
                {
                    scrollViewScrollCompletedEvent.Set();
                };
            });

            BringItemIntoView(150, itemsView, scrollViewBringingIntoViewEvent, scrollViewScrollCompletedEvent);

            // Run all trigger variants against the same visual tree instance.
            TriggerLinedFlowLayoutItemsInfoRequestedEventArgsException(linedFlowLayout, itemsView, LinedFlowLayoutItemsInfoRequestedEventArgsExceptionTrigger.ItemsRangeStartIndexNegative);
            TriggerLinedFlowLayoutItemsInfoRequestedEventArgsException(linedFlowLayout, itemsView, LinedFlowLayoutItemsInfoRequestedEventArgsExceptionTrigger.ItemsRangeStartIndexIncreased);
            TriggerLinedFlowLayoutItemsInfoRequestedEventArgsException(linedFlowLayout, itemsView, LinedFlowLayoutItemsInfoRequestedEventArgsExceptionTrigger.ItemsRangeStartIndexTooSmall);
            TriggerLinedFlowLayoutItemsInfoRequestedEventArgsException(linedFlowLayout, itemsView, LinedFlowLayoutItemsInfoRequestedEventArgsExceptionTrigger.ArrayLengthSmallerThanItemsRangeRequestedLength);
            TriggerLinedFlowLayoutItemsInfoRequestedEventArgsException(linedFlowLayout, itemsView, LinedFlowLayoutItemsInfoRequestedEventArgsExceptionTrigger.ArrayLengthTooSmallForDecreasedItemsRangeStartIndex);
            TriggerLinedFlowLayoutItemsInfoRequestedEventArgsException(linedFlowLayout, itemsView, LinedFlowLayoutItemsInfoRequestedEventArgsExceptionTrigger.ArrayLengthInconsistent);

            // Single teardown after all triggers have run.
            RunOnUIThread.Execute(() =>
            {
                Log.Comment("Resetting window content and ItemsView");
                Content = null;
                itemsView = null;
            });

            WaitForEvent("Waiting for Unloaded event", itemsViewUnloadedEvent);
            IdleSynchronizer.Wait();
        }

        [TestMethod]
        [TestProperty("Description", "Handles the LinedFlowLayout.ItemsInfoRequested event and alternatively triggers the fast and regular paths. LinedFlowLayoutItemsInfoRequestedEventArgs.SetMinWidths & LinedFlowLayoutItemsInfoRequestedEventArgs.SetMaxWidths are used.")]
        public void AlternateLayoutPathsWithSizeArrays()
        {
            AlternateLayoutPaths(useSizeArrays: true);
        }

        [TestMethod]
        [TestProperty("Description", "Handles the LinedFlowLayout.ItemsInfoRequested event and alternatively triggers the fast and regular paths. LinedFlowLayoutItemsInfoRequestedEventArgs.MinWidth & LinedFlowLayoutItemsInfoRequestedEventArgs.MaxWidth are used.")]
        public void AlternateLayoutPathsWithUniformSizes()
        {
            AlternateLayoutPaths(useSizeArrays: false);
        }

        [TestMethod]
        [TestProperty("Description", "Alternatively hooks and unhooks the LinedFlowLayout.ItemsInfoRequested event to use the fast and regular paths.")]
        public void AlternateLayoutPathsByUnhookingItemsInfoRequested()
        {
            using (PrivateLoggingHelper privateIVLoggingHelper = new PrivateLoggingHelper("ItemsView", "LinedFlowLayout"))
            {
                ItemsView itemsView = null;
                LinedFlowLayout linedFlowLayout = null;
                Random rnd = new Random();
                ObservableCollection<string> itemsSource = new ObservableCollection<string>(Enumerable.Range(0, 75).Select(k => k + "-" + rnd.Next(20)));
                AutoResetEvent itemsViewLoadedEvent = new AutoResetEvent(false);
                AutoResetEvent itemsViewUnloadedEvent = new AutoResetEvent(false);

                RunOnUIThread.Execute(() =>
                {
                    linedFlowLayout = new LinedFlowLayout()
                    {
                        LineHeight = 50.0
                    };

                    itemsView = new ItemsView()
                    {
                        Layout = linedFlowLayout,
                        ItemsSource = itemsSource
                    };

                    SetupDefaultUI(itemsView, itemsViewLoadedEvent, itemsViewUnloadedEvent);
                });

                WaitForEvent("Waiting for Loaded event", itemsViewLoadedEvent);

                IdleSynchronizer.Wait();

                for (int resizeCount = 0; resizeCount < 6; resizeCount++)
                {
                    RunOnUIThread.Execute(() =>
                    {
                        if (resizeCount % 2 == 0)
                        {
                            Log.Comment($"Hooking LinedFlowLayout.ItemsInfoRequested");
                            linedFlowLayout.ItemsInfoRequested += LinedFlowLayout_ItemsInfoRequested;
                        }
                        else
                        {
                            Log.Comment($"Unhooking LinedFlowLayout.ItemsInfoRequested");
                            linedFlowLayout.ItemsInfoRequested -= LinedFlowLayout_ItemsInfoRequested;
                        }

                        Log.Comment($"ItemsView resized to {itemsView.ActualWidth + 1}");
                        itemsView.Width = itemsView.ActualWidth + 1;
                    });

                    IdleSynchronizer.Wait();
                }

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Resetting window content and ItemsView");
                    Content = null;
                    itemsView = null;
                });

                WaitForEvent("Waiting for Unloaded event", itemsViewUnloadedEvent);
                Log.Comment("Done");
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the stability of the LinedFlowLayout's average-items-per-line by progressively lowering it through new collection items.")]
        public void VerifyLinedFlowLayoutAverageItemsPerLineStability()
        {
            ItemsView itemsView = null;
            LinedFlowLayout linedFlowLayout = null;
            ObservableCollection<string> itemsSource = new ObservableCollection<string>();
            AutoResetEvent itemsViewLoadedEvent = new AutoResetEvent(false);
            AutoResetEvent itemsViewUnloadedEvent = new AutoResetEvent(false);
            double previousRawAverageItemsPerLine = 0.0;
            double previousSnappedAverageItemsPerLine = 0.0;

            RunOnUIThread.Execute(() =>
            {
                linedFlowLayout = new LinedFlowLayout()
                {
                    LineHeight = 50.0
                };

                itemsView = new ItemsView()
                {
                    Layout = linedFlowLayout,
                    ItemsSource = itemsSource
                };

                SetupDefaultUI(itemsView, itemsViewLoadedEvent, itemsViewUnloadedEvent);

                itemsView.Height = 700.0;
            });

            WaitForEvent("Waiting for Loaded event", itemsViewLoadedEvent);

            IdleSynchronizer.Wait();

            for (int newItemCount = 0; newItemCount < 10; newItemCount++)
            {
                for (int duplicate = 0; duplicate < 16; duplicate++)
                {
                    RunOnUIThread.Execute(() =>
                    {
                        string newItem = Math.Pow(2, newItemCount).ToString();

                        Log.Comment($"Adding item: {newItem}");

                        itemsSource.Add(newItem);
                    });

                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        double averageItemAspectRatio = LayoutsTestHooks.GetLinedFlowLayoutAverageItemAspectRatio(linedFlowLayout);
                        double snappedAverageItemsPerLine = LayoutsTestHooks.GetLinedFlowLayoutSnappedAverageItemsPerLine(linedFlowLayout);
                        double rawAverageItemsPerLine1 = LayoutsTestHooks.GetLinedFlowLayoutRawAverageItemsPerLine(linedFlowLayout);
                        double rawAverageItemsPerLine2 = c_defaultUIItemsViewWidth / (averageItemAspectRatio * linedFlowLayout.ActualLineHeight);

                        Log.Comment($"LinedFlowLayout averageItemAspectRatio: {averageItemAspectRatio.ToString()}, snappedAverageItemsPerLine: {snappedAverageItemsPerLine.ToString()}");
                        Log.Comment($"LinedFlowLayout rawAverageItemsPerLine1: {rawAverageItemsPerLine1.ToString()}, rawAverageItemsPerLine2: {rawAverageItemsPerLine2.ToString()}");

                        double previousRawAverageItemsPerLineSnappedToPower = SnapToPower(previousRawAverageItemsPerLine);
                        double rawAverageItemsPerLineSnappedToPower = SnapToPower(rawAverageItemsPerLine2);

                        if (previousRawAverageItemsPerLineSnappedToPower != rawAverageItemsPerLineSnappedToPower &&
                            previousSnappedAverageItemsPerLine != snappedAverageItemsPerLine)
                        {
                            Log.Comment($"previousRawAverageItemsPerLine: {previousRawAverageItemsPerLine}");
                            Log.Comment($"previousSnappedAverageItemsPerLine: {previousSnappedAverageItemsPerLine}");

                            Log.Comment($"previousRawAverageItemsPerLineSnappedToPower: {previousRawAverageItemsPerLineSnappedToPower}");
                            Log.Comment($"rawAverageItemsPerLineSnappedToPower: {rawAverageItemsPerLineSnappedToPower}");

                            // When the previous and new snapped average-items-per-line differ, it must be a raw variation of more than 0.1.
                            Verify.IsGreaterThan(Math.Abs(rawAverageItemsPerLine2 - previousRawAverageItemsPerLine), 0.1);
                        }

                        previousRawAverageItemsPerLine = rawAverageItemsPerLine2;
                        previousSnappedAverageItemsPerLine = snappedAverageItemsPerLine;
                    });
                }
            }

            RunOnUIThread.Execute(() =>
            {
                Log.Comment("Resetting window content and ItemsView");
                Content = null;
                itemsView = null;
            });

            WaitForEvent("Waiting for Unloaded event", itemsViewUnloadedEvent);
            Log.Comment("Done");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that removing selected items back-to-back after replacing ItemsSource does not dereference stale SelectionModel indices.")]
        public void CanRemoveSelectedItemsBackToBackAfterReplacingItemsSource()
        {
            ItemsView itemsView = null;
            ObservableCollection<int> itemsSource = null;
            AutoResetEvent itemsViewLoadedEvent = new AutoResetEvent(false);
            AutoResetEvent itemsViewUnloadedEvent = new AutoResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                itemsView = new ItemsView()
                {
                    SelectionMode = ItemsViewSelectionMode.Multiple
                };

                SetupDefaultUI(itemsView, itemsViewLoadedEvent, itemsViewUnloadedEvent);
            });

            WaitForEvent("Waiting for Loaded event", itemsViewLoadedEvent);

            RunOnUIThread.Execute(() =>
            {
                itemsSource = new ObservableCollection<int>(Enumerable.Range(0, 3));
                itemsView.ItemsSource = itemsSource;
            });

            IdleSynchronizer.Wait();

            // Replace ItemsSource after Loaded so ItemsView.OnSourceListChanged subscribes before SelectionModel.
            RunOnUIThread.Execute(() =>
            {
                itemsSource = new ObservableCollection<int>(Enumerable.Range(0, 2));
                itemsView.ItemsSource = itemsSource;
            });

            IdleSynchronizer.Wait();

            // Case 1: Multiple selection mode with synchronous back-to-back removals of selected items.
            RunOnUIThread.Execute(() =>
            {
                itemsView.Select(0);
                itemsView.Select(1);
                Verify.AreEqual(2, itemsView.SelectedItems.Count);

                itemsSource.RemoveAt(1);
                itemsSource.RemoveAt(0);
                Verify.AreEqual(0, itemsSource.Count);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(itemsView.SelectedItem);
                Verify.AreEqual(0, itemsView.SelectedItems.Count);

                // Case 2: Single selection mode where a new selection and removal occur in the same UI turn
                // before any deferred selection callback runs.
                itemsView.SelectionMode = ItemsViewSelectionMode.Single;
                itemsSource = new ObservableCollection<int>(Enumerable.Range(0, 2));
                itemsView.ItemsSource = itemsSource;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                itemsView.Select(1);
                itemsSource.RemoveAt(1);
                itemsView.Select(0);
                itemsSource.RemoveAt(0);
                Verify.AreEqual(0, itemsSource.Count);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(itemsView.SelectedItem);
                Verify.AreEqual(0, itemsView.SelectedItems.Count);
                Content = null;
                itemsView = null;
            });

            WaitForEvent("Waiting for Unloaded event", itemsViewUnloadedEvent);
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that selecting a newly inserted item from a CollectionChanged handler registered after ItemsSource is set but before templating clears IsSelected on the shifted old container.")]
        public void VerifySelectionInCollectionChangedBeforeTemplatingClearsOldContainerAfterShift()
        {
            ItemsView itemsView = null;
            ObservableCollection<string> itemsSource = null;
            ItemContainer oldContainer = null;
            bool selectNewItemOnInsert = false;
            AutoResetEvent itemsViewLoadedEvent = new AutoResetEvent(false);
            AutoResetEvent itemsViewUnloadedEvent = new AutoResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                itemsSource = new ObservableCollection<string> { "A", "B" };

                // Set ItemsSource before templating so SelectionModel subscribes first.
                itemsView = new ItemsView()
                {
                    SelectionMode = ItemsViewSelectionMode.Single,
                    ItemsSource = itemsSource
                };

                // Register app CollectionChanged handler after ItemsSource is set, before templating,
                // so it runs after SelectionModel and before ItemsRepeater/ItemsView.OnSourceListChanged.
                itemsSource.CollectionChanged += (sender, args) =>
                {
                    if (selectNewItemOnInsert)
                    {
                        selectNewItemOnInsert = false;
                        itemsView.Select(0);
                    }
                };

                SetupDefaultUI(itemsView, itemsViewLoadedEvent, itemsViewUnloadedEvent);
            });

            WaitForEvent("Waiting for Loaded event", itemsViewLoadedEvent);
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                itemsView.Select(0);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                ItemsRepeater itemsRepeater = ItemsViewTestHooks.GetItemsRepeaterPart(itemsView);
                oldContainer = itemsRepeater.TryGetElement(0) as ItemContainer;
                Verify.IsNotNull(oldContainer, "Expected realized ItemContainer at index 0 before insert.");
                Verify.IsTrue(oldContainer.IsSelected, "Expected index 0 container to be selected before insert.");

                selectNewItemOnInsert = true;
                itemsSource.Insert(0, "New");
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("New", itemsView.SelectedItem);
                Verify.AreEqual(1, itemsView.SelectedItems.Count);

                ItemsRepeater itemsRepeater = ItemsViewTestHooks.GetItemsRepeaterPart(itemsView);
                var newContainer = itemsRepeater.TryGetElement(0) as ItemContainer;
                var shiftedOldContainer = itemsRepeater.TryGetElement(1) as ItemContainer;
                Verify.IsNotNull(newContainer, "Expected realized ItemContainer for newly inserted item at index 0.");
                Verify.IsNotNull(shiftedOldContainer, "Expected realized ItemContainer for shifted old item at index 1.");
                Verify.IsTrue(newContainer.IsSelected, "Expected newly inserted index 0 container to be selected.");
                Verify.IsFalse(shiftedOldContainer.IsSelected, "Expected shifted old container at index 1 to be deselected.");
                Verify.IsFalse(oldContainer.IsSelected, "Expected original container reference to be deselected after index shift.");

                Content = null;
                itemsView = null;
            });

            WaitForEvent("Waiting for Unloaded event", itemsViewUnloadedEvent);
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that GC finalization of LinedFlowLayout (fast path and regular timer path), UniformGridLayout, and C#-derived VirtualizingLayout instances marshals cleanup to the UI thread without leaking TrackerPtrs or outer CCWs.")]
        public void VerifyLayoutFinalizationMarshalsCleanupToUIThread()
        {
            // Keep each managed RCW alive past ItemsView unload so the CLR finalizer thread
            // releases the final reference to the layout.
            var linedFlowFastPathRef = CreateDetachAndReturnWeakLayout(() =>
            {
                var linedFlowLayout = new LinedFlowLayout() { LineHeight = 50.0 };
                linedFlowLayout.ItemsInfoRequested += (sender, args) =>
                {
                    double[] aspectRatios = new double[20];
                    for (int i = 0; i < aspectRatios.Length; i++)
                    {
                        aspectRatios[i] = 1.0;
                    }
                    args.ItemsRangeStartIndex = 0;
                    args.SetDesiredAspectRatios(aspectRatios);
                };
                return linedFlowLayout;
            });

            // Regular path (no ItemsInfoRequested handler) starts LinedFlowLayout's m_invalidateMeasureTimer.
            var linedFlowRegularPathRef = CreateDetachAndReturnWeakLayout(() => new LinedFlowLayout() { LineHeight = 50.0 });
            var uniformGridLayoutRef = CreateDetachAndReturnWeakLayout(() => new UniformGridLayout());
            var customDerivedLayoutRef = CreateDetachAndReturnWeakLayout(() => new FinalizationDerivedVirtualizingLayout());

            for (int gcPass = 0; gcPass < 4; gcPass++)
            {
                GC.Collect();
                GC.WaitForPendingFinalizers();
                GC.Collect();

                // Pump the UI thread so queued final releases and PerFrameCallback tracker validation execute.
                RunOnUIThread.Execute(() => { });
                IdleSynchronizer.Wait();
            }

            Verify.IsFalse(linedFlowFastPathRef.IsAlive, "Expected fast-path LinedFlowLayout instance to be collected.");
            Verify.IsFalse(linedFlowRegularPathRef.IsAlive, "Expected regular-path LinedFlowLayout instance to be collected.");
            Verify.IsFalse(uniformGridLayoutRef.IsAlive, "Expected UniformGridLayout instance to be collected.");
            Verify.IsFalse(customDerivedLayoutRef.IsAlive, "Expected C#-derived VirtualizingLayout instance to be collected.");
        }

        [global::System.Runtime.CompilerServices.MethodImpl(global::System.Runtime.CompilerServices.MethodImplOptions.NoInlining)]
        private WeakReference CreateDetachAndReturnWeakLayout(Func<Layout> createLayout)
        {
            Layout layout = null;
            AutoResetEvent itemsViewLoadedEvent = new AutoResetEvent(false);
            AutoResetEvent itemsViewUnloadedEvent = new AutoResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                layout = createLayout();

                var itemsView = new ItemsView()
                {
                    Layout = layout,
                    ItemsSource = new ObservableCollection<string>(Enumerable.Range(0, 20).Select(k => "Item " + k))
                };

                SetupDefaultUI(itemsView, itemsViewLoadedEvent, itemsViewUnloadedEvent);
            });

            WaitForEvent("Waiting for Loaded event", itemsViewLoadedEvent);
            IdleSynchronizer.Wait();

            // Detach layout while managed code still holds 'layout' so ItemsView/ItemsRepeater release
            // their references first, leaving the managed RCW as the last strong reference.
            RunOnUIThread.Execute(() =>
            {
                if (Content is ItemsView iv)
                {
                    iv.Layout = null;
                }
                Content = null;
            });

            WaitForEvent("Waiting for Unloaded event", itemsViewUnloadedEvent);
            IdleSynchronizer.Wait();

            // Force ItemsView/ItemsRepeater collection while 'layout' is still rooted on this stack frame.
            GC.Collect();
            GC.WaitForPendingFinalizers();
            GC.Collect();
            RunOnUIThread.Execute(() => { });
            IdleSynchronizer.Wait();

            var weakRef = new WeakReference(layout);
            GC.KeepAlive(layout);
            return weakRef;
        }

        // Snaps the provided value to a power of valuePower.
        // Example: value=3.75 snaps to 1.1^14 = 3.7975, valuePower being 1.1.
        private double SnapToPower(double value)
        {
            double valuePower = 1.1;
            double dividerLog = Math.Log(valuePower);
            double valueLog = Math.Log(value);
            double valueExp = Math.Ceiling(valueLog / dividerLog);
            double valueRndCeil = Math.Pow(valuePower, valueExp);
            double valueRndFloor = valueRndCeil / valuePower;

            // Return valuePower^valueExp or valuePower^(valueExp - 1), whichever is closest to value.
            if (Math.Abs(valueRndCeil - value) <= Math.Abs(valueRndFloor - value))
            {
                return valueRndCeil;
            }
            else
            {
                return valueRndFloor;
            }
        }

        private void LinedFlowLayout_ItemsInfoRequested(LinedFlowLayout sender, LinedFlowLayoutItemsInfoRequestedEventArgs args)
        {
            Log.Comment("LinedFlowLayout.ItemsInfoRequested raised - ItemsRangeStartIndex=" + args.ItemsRangeStartIndex + ", ItemsRangeRequestedLength=" + args.ItemsRangeRequestedLength);

            double[] desiredAspectRatios = new double[100];

            for (int desiredAspectRatioIndex = 0; desiredAspectRatioIndex < 100; desiredAspectRatioIndex++)
            {
                desiredAspectRatios[desiredAspectRatioIndex] = 1.0;
            }

            args.ItemsRangeStartIndex = 0;
            args.SetDesiredAspectRatios(desiredAspectRatios);
        }

        private void AlternateLayoutPaths(bool useSizeArrays)
        {
            List<string> types = new List<string>
            {
                "ItemsView",
                "ScrollView",
                "ItemsRepeater",
                "LinedFlowLayout"
            };

            using (PrivateLoggingHelper privateIVLoggingHelper = new PrivateLoggingHelper(types, isLoggingInfoLevel: true, isLoggingVerboseLevel: true))
            {
                ItemsView itemsView = null;
                ScrollView scrollView = null;
                LinedFlowLayout linedFlowLayout = null;
                int itemsInfoRequestedCount = 0;
                bool provideItemsInfo = false;
                bool provideExtraItemsInfo = false;
                Random rnd = new Random();
                ObservableCollection<string> itemsSource = new ObservableCollection<string>(Enumerable.Range(0, 1000).Select(k => k + "-" + rnd.Next(20)));
                AutoResetEvent itemsViewLoadedEvent = new AutoResetEvent(false);
                AutoResetEvent itemsViewUnloadedEvent = new AutoResetEvent(false);
                AutoResetEvent scrollViewScrollCompletedEvent = new AutoResetEvent(false);
                AutoResetEvent linedFlowLayoutItemsInfoRequestedEvent = new AutoResetEvent(false);

                RunOnUIThread.Execute(() =>
                {
                    linedFlowLayout = new LinedFlowLayout()
                    {
                        LineHeight = 50.0
                    };

                    linedFlowLayout.ItemsInfoRequested += (sender, args) =>
                    {
                        Log.Comment("LinedFlowLayout.ItemsInfoRequested raised - ItemsRangeStartIndex=" + args.ItemsRangeStartIndex + ", ItemsRangeRequestedLength=" + args.ItemsRangeRequestedLength);

                        Verify.IsGreaterThanOrEqual(args.ItemsRangeStartIndex, 0);
                        Verify.IsGreaterThan(args.ItemsRangeRequestedLength, 0);

                        if (!provideItemsInfo)
                        {
                            // For the next ItemsInfoRequested handling: provide requested items info only.
                            provideItemsInfo = true;

                            // Trigger the regular path without ItemsInfo at all.
                            return;
                        }

                        int arrayStart = provideExtraItemsInfo ? 0 : args.ItemsRangeStartIndex;
                        int arrayLength = provideExtraItemsInfo ? itemsSource.Count : args.ItemsRangeRequestedLength;

                        args.ItemsRangeStartIndex = arrayStart;

                        double[] desiredAspectRatios = new double[arrayLength];

                        for (int index = 0; index < arrayLength; index++)
                        {
                            desiredAspectRatios[index] = 0.8 + (index + arrayStart) / 600.0;
                        }

                        args.SetDesiredAspectRatios(desiredAspectRatios);

                        if (useSizeArrays)
                        {
                            args.MinWidth = -1.0;
                            args.MaxWidth = -1.0;

                            double[] minWidths = new double[arrayLength];

                            for (int index = 0; index < arrayLength; index++)
                            {
                                minWidths[index] = (index + arrayStart) / 25.0;
                            }

                            args.SetMinWidths(minWidths);

                            double[] maxWidths = new double[arrayLength];

                            for (int index = 0; index < arrayLength; index++)
                            {
                                maxWidths[index] = (index + arrayStart) / 5.0 + 125.0;
                            }

                            args.SetMaxWidths(maxWidths);
                        }
                        else
                        {
                            args.MinWidth = 40.0;
                            args.MaxWidth = 140.0;
                        }

                        itemsInfoRequestedCount++;

                        if (provideExtraItemsInfo)
                        {
                            // For the next ItemsInfoRequested handling: do not provide any items info at all.

                            provideItemsInfo = false;
                            provideExtraItemsInfo = false;
                        }
                        else
                        {
                            // For the next ItemsInfoRequested handling: provide items info for the entire collection.

                            provideExtraItemsInfo = true;
                        }

                        linedFlowLayoutItemsInfoRequestedEvent.Set();
                    };

                    itemsView = new ItemsView()
                    {
                        Layout = linedFlowLayout,
                        ItemsSource = itemsSource
                    };

                    SetupDefaultUI(itemsView, itemsViewLoadedEvent, itemsViewUnloadedEvent);
                });

                WaitForEvent("Waiting for Loaded event", itemsViewLoadedEvent);
                WaitForEvent("Waiting for ItemsInfoRequested event", linedFlowLayoutItemsInfoRequestedEvent);

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Extracting ScrollView");
                    scrollView = itemsView.GetValue(ItemsView.ScrollViewProperty) as ScrollView;
                    Verify.IsNotNull(scrollView);

                    scrollView.ScrollCompleted += (sender, args) =>
                    {
                        Log.Comment("ScrollView.ScrollCompleted raised - CorrelationId=" + args.CorrelationId + ", VerticalOffset=" + scrollView.VerticalOffset);

                        scrollViewScrollCompletedEvent.Set();
                    };
                });

                for (int scrollCount = 0; scrollCount < 5; scrollCount++)
                {
                    RunOnUIThread.Execute(() =>
                    {
                        scrollViewScrollCompletedEvent.Reset();

                        Log.Comment("Invoking ScrollView.ScrollTo");
                        scrollView.ScrollTo(0.0, scrollView.ScrollableHeight / 6 * (scrollCount + 1), new ScrollingScrollOptions(ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Ignore));
                    });

                    WaitForEvent("Waiting for ScrollCompleted event", scrollViewScrollCompletedEvent);

                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        linedFlowLayoutItemsInfoRequestedEvent.Reset();

                        Log.Comment("Adding datasource item");
                        itemsSource.Add((1000 + scrollCount).ToString() + "-" + rnd.Next(20));
                    });

                    WaitForEvent("Waiting for ItemsInfoRequested event", linedFlowLayoutItemsInfoRequestedEvent);

                    IdleSynchronizer.Wait();

                    Log.Comment($"ItemsInfoRequested event count={itemsInfoRequestedCount}");
                }

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Resetting window content and ItemsView");
                    Content = null;
                    itemsView = null;
                });

                WaitForEvent("Waiting for Unloaded event", itemsViewUnloadedEvent);
                Log.Comment("Done");
            }
        }

        private void HandleItemsInfoRequested(bool useSizeArrays, bool useExtraInfo, bool useTemporaryAspectRatio)
        {
            List<string> types = new List<string>
            {
                "ItemsView",
                "ScrollView",
                "ItemsRepeater"
            };

            using (PrivateLoggingHelper privateIVLoggingHelper = new PrivateLoggingHelper(types, isLoggingInfoLevel: true, isLoggingVerboseLevel: true))
            {
                ItemsView itemsView = null;
                ScrollView scrollView = null;
                LinedFlowLayout linedFlowLayout = null;
                int itemsInfoRequestedCount = 0;
                bool provideNilAspectRatios = useTemporaryAspectRatio;
                Random rnd = new Random();
                List<string> itemsSource = new List<string>(Enumerable.Range(0, 200).Select(k => k + " - " + rnd.Next(100)));
                AutoResetEvent itemsViewLoadedEvent = new AutoResetEvent(false);
                AutoResetEvent itemsViewUnloadedEvent = new AutoResetEvent(false);
                AutoResetEvent scrollViewScrollCompletedEvent = new AutoResetEvent(false);
                AutoResetEvent linedFlowLayoutItemsInfoRequestedEvent = new AutoResetEvent(false);

                RunOnUIThread.Execute(() =>
                {
                    linedFlowLayout = new LinedFlowLayout()
                    {
                        LineHeight = 50.0
                    };

                    linedFlowLayout.ItemsInfoRequested += (sender, args) =>
                    {
                        Log.Comment("LinedFlowLayout.ItemsInfoRequested raised - ItemsRangeStartIndex=" + args.ItemsRangeStartIndex + ", ItemsRangeRequestedLength=" + args.ItemsRangeRequestedLength);

                        Verify.IsGreaterThanOrEqual(args.ItemsRangeStartIndex, 0);
                        Verify.IsGreaterThan(args.ItemsRangeRequestedLength, 0);

                        int arrayStart = useExtraInfo ? 0 : args.ItemsRangeStartIndex;
                        int arrayLength = useExtraInfo ? itemsSource.Count : args.ItemsRangeRequestedLength;

                        args.ItemsRangeStartIndex = arrayStart;

                        double[] desiredAspectRatios = new double[arrayLength];

                        for (int index = 0; index < arrayLength; index++)
                        {
                            if (provideNilAspectRatios && index % 10 == 0)
                            {
                                // An aspect ratio <= 0 indicates that the actual number is still unknown.
                                desiredAspectRatios[index] = 0.0;
                            }
                            else
                            {
                                desiredAspectRatios[index] = 5.0 / (index + arrayStart + 1.0);
                            }
                        }

                        args.SetDesiredAspectRatios(desiredAspectRatios);

                        if (useSizeArrays)
                        {
                            double[] minWidths = new double[arrayLength];

                            for (int index = 0; index < arrayLength; index++)
                            {
                                minWidths[index] = index + arrayStart;
                            }

                            args.SetMinWidths(minWidths);

                            double[] maxWidths = new double[arrayLength];

                            for (int index = 0; index < arrayLength; index++)
                            {
                                maxWidths[index] = index + arrayStart + 100.0;
                            }

                            args.SetMaxWidths(maxWidths);
                        }
                        else
                        {
                            args.MinWidth = 40.0;
                            args.MaxWidth = 140.0;
                        }

                        itemsInfoRequestedCount++;

                        linedFlowLayoutItemsInfoRequestedEvent.Set();
                    };

                    itemsView = new ItemsView()
                    {
                        Layout = linedFlowLayout,
                        ItemsSource = itemsSource
                    };

                    SetupDefaultUI(itemsView, itemsViewLoadedEvent, itemsViewUnloadedEvent);
                });

                WaitForEvent("Waiting for Loaded event", itemsViewLoadedEvent);
                WaitForEvent("Waiting for ItemsInfoRequested event", linedFlowLayoutItemsInfoRequestedEvent);

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Extracting ScrollView");
                    scrollView = itemsView.GetValue(ItemsView.ScrollViewProperty) as ScrollView;
                    Verify.IsNotNull(scrollView);

                    scrollView.ScrollCompleted += (sender, args) =>
                    {
                        Log.Comment("ScrollView.ScrollCompleted raised - CorrelationId=" + args.CorrelationId + ", VerticalOffset=" + scrollView.VerticalOffset);

                        scrollViewScrollCompletedEvent.Set();
                    };

                    linedFlowLayoutItemsInfoRequestedEvent.Reset();

                    Log.Comment("Invoking ScrollView.ScrollTo");
                    scrollView.ScrollTo(0.0, 2000.0, new ScrollingScrollOptions(ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Ignore));
                });

                WaitForEvent("Waiting for ScrollCompleted event", scrollViewScrollCompletedEvent);

                IdleSynchronizer.Wait();

                Log.Comment($"ItemsInfoRequested event count={itemsInfoRequestedCount}");

                if (useExtraInfo)
                {
                    Verify.AreEqual(itemsInfoRequestedCount, 1);
                }
                else
                {
                    WaitForEvent("Waiting for ItemsInfoRequested event", linedFlowLayoutItemsInfoRequestedEvent);

                    Verify.IsGreaterThan(itemsInfoRequestedCount, 1);
                }

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Extracting ItemsRepeater");
                    ItemsRepeater itemsRepeater = scrollView.Content as ItemsRepeater;
                    Verify.IsNotNull(itemsRepeater);

                    int itemsRepeaterChildrenCount = VisualTreeHelper.GetChildrenCount(itemsRepeater);
                    Log.Comment($"ItemsRepeater children count: {itemsRepeaterChildrenCount}");

                    if (useTemporaryAspectRatio)
                    {
                        provideNilAspectRatios = false;
                        linedFlowLayoutItemsInfoRequestedEvent.Reset();

                        Log.Comment("Invoking LinedFlowLayout.InvalidateItemsInfo to trigger a new ItemsInfoRequested event");
                        linedFlowLayout.InvalidateItemsInfo();
                    }
                });

                IdleSynchronizer.Wait();

                if (useTemporaryAspectRatio)
                {
                    // Not on the UI thread, because that is the thread that raises the event.
                    WaitForEvent("Waiting for ItemsInfoRequested event", linedFlowLayoutItemsInfoRequestedEvent);
                }

                RunOnUIThread.Execute(() =>
                {
                    if (useTemporaryAspectRatio)
                    {
                        Log.Comment($"ItemsInfoRequested event count={itemsInfoRequestedCount}");
                        if (useExtraInfo)
                        {
                            Verify.AreEqual(itemsInfoRequestedCount, 2);
                        }
                        else
                        {
                            Verify.IsGreaterThan(itemsInfoRequestedCount, 2);
                        }
                    }

                    Log.Comment("Resetting window content and ItemsView");
                    Content = null;
                    itemsView = null;
                });

                WaitForEvent("Waiting for Unloaded event", itemsViewUnloadedEvent);
                Log.Comment("Done");
            }
        }

        private void TriggerLinedFlowLayoutItemsInfoRequestedEventArgsException(
            LinedFlowLayout linedFlowLayout,
            ItemsView itemsView,
            LinedFlowLayoutItemsInfoRequestedEventArgsExceptionTrigger trigger)
        {
            Log.Comment($"TriggerLinedFlowLayoutItemsInfoRequestedEventArgsException - trigger={trigger}");

            AutoResetEvent linedFlowLayoutItemsInfoRequestedEvent = new AutoResetEvent(false);
            bool linedFlowLayoutItemsInfoRequestedEventArgsExceptionThrown = false;

            TypedEventHandler<LinedFlowLayout, LinedFlowLayoutItemsInfoRequestedEventArgs> itemsInfoRequestedHandler = (sender, args) =>
            {
                Log.Comment($"LinedFlowLayout.ItemsInfoRequested raised - ItemsRangeStartIndex={args.ItemsRangeStartIndex}, ItemsRangeRequestedLength={args.ItemsRangeRequestedLength}");

                Verify.IsGreaterThanOrEqual(args.ItemsRangeStartIndex, 0);
                Verify.IsGreaterThan(args.ItemsRangeRequestedLength, 0);

                try
                {
                    switch (trigger)
                    {
                        case LinedFlowLayoutItemsInfoRequestedEventArgsExceptionTrigger.ItemsRangeStartIndexNegative:
                        {
                            args.ItemsRangeStartIndex = -1;
                            break;
                        }
                        case LinedFlowLayoutItemsInfoRequestedEventArgsExceptionTrigger.ItemsRangeStartIndexIncreased:
                        {
                            args.ItemsRangeStartIndex++;
                            break;
                        }
                        case LinedFlowLayoutItemsInfoRequestedEventArgsExceptionTrigger.ItemsRangeStartIndexTooSmall:
                        {
                            args.SetMinWidths(new double[args.ItemsRangeRequestedLength]);
                            args.ItemsRangeStartIndex--;
                            break;
                        }
                        case LinedFlowLayoutItemsInfoRequestedEventArgsExceptionTrigger.ArrayLengthSmallerThanItemsRangeRequestedLength:
                        {
                            args.SetMinWidths(new double[args.ItemsRangeRequestedLength - 1]);
                            break;
                        }
                        case LinedFlowLayoutItemsInfoRequestedEventArgsExceptionTrigger.ArrayLengthTooSmallForDecreasedItemsRangeStartIndex:
                        {
                            args.ItemsRangeStartIndex--;
                            args.SetMinWidths(new double[args.ItemsRangeRequestedLength]);
                            break;
                        }
                        case LinedFlowLayoutItemsInfoRequestedEventArgsExceptionTrigger.ArrayLengthInconsistent:
                        {
                            args.SetMinWidths(new double[args.ItemsRangeRequestedLength]);
                            args.SetMaxWidths(new double[args.ItemsRangeRequestedLength + 1]);
                            break;
                        }
                    }
                }
                catch (Exception exception)
                {
                    Log.Comment($"Exception={exception.ToString()}");
                    linedFlowLayoutItemsInfoRequestedEventArgsExceptionThrown = true;

                    // Discard any partial sizing data that the failed API call may have
                    // committed to LinedFlowLayout (e.g. SetMinWidths succeeded but
                    // SetMaxWidths threw). Without this, the corrupted sizing info gets
                    // committed to DComp, causing an E_POINTER fail-fast in dcompi.dll.
                    linedFlowLayout.InvalidateItemsInfo();
                }

                linedFlowLayoutItemsInfoRequestedEvent.Set();
            };

            RunOnUIThread.Execute(() =>
            {
                linedFlowLayout.ItemsInfoRequested += itemsInfoRequestedHandler;

                Log.Comment("Triggering the ItemsInfoRequested event");
                itemsView.ScrollView.ScrollBy(0.0, 1.0, new ScrollingScrollOptions(ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Ignore));
            });

            WaitForEvent("Waiting for ItemsInfoRequested event", linedFlowLayoutItemsInfoRequestedEvent);

            // Unhook the exception-throwing handler immediately after the event fires to
            // prevent further corrupted layout passes during idle processing.
            RunOnUIThread.Execute(() =>
            {
                linedFlowLayout.ItemsInfoRequested -= itemsInfoRequestedHandler;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Log.Comment($"linedFlowLayoutItemsInfoRequestedEventArgsExceptionThrown={linedFlowLayoutItemsInfoRequestedEventArgsExceptionThrown}");
                Verify.IsTrue(linedFlowLayoutItemsInfoRequestedEventArgsExceptionThrown);
            });

            Log.Comment("Done");
        }

        private void CanBringItemIntoView(bool useLinedFlowLayout, bool useUniformGridLayout)
        {
            List<string> types = null;

            if (useLinedFlowLayout)
            {
                types = new List<string>(4);
                types.Add("LinedFlowLayout");
            }
            else
            {
                types = new List<string>(3);
            }

            types.Add("ItemsRepeater");
            types.Add("ScrollView");
            types.Add("ItemsView");

            using (PrivateLoggingHelper privateIVLoggingHelper = new PrivateLoggingHelper(types, isLoggingInfoLevel: true, isLoggingVerboseLevel: true))
            {
                ItemsView itemsView = null;
                ScrollView scrollView = null;
                AutoResetEvent itemsViewLoadedEvent = new AutoResetEvent(false);
                AutoResetEvent scrollViewBringingIntoViewEvent = new AutoResetEvent(false);
                AutoResetEvent scrollViewScrollCompletedEvent = new AutoResetEvent(false);

                RunOnUIThread.Execute(() =>
                {
                    itemsView = new ItemsView();

                    SetupDefaultUI(itemsView, itemsViewLoadedEvent);
                });

                WaitForEvent("Waiting for Loaded event", itemsViewLoadedEvent);

                RunOnUIThread.Execute(() =>
                {
                    scrollView = itemsView.GetValue(ItemsView.ScrollViewProperty) as ScrollView;

                    scrollView.BringingIntoView += (sender, args) =>
                    {
                        Log.Comment("ScrollView.BringingIntoView raised - CorrelationId=" + args.CorrelationId + ", TargetVerticalOffset=" + args.TargetVerticalOffset);

                        scrollViewBringingIntoViewEvent.Set();
                    };

                    scrollView.ScrollCompleted += (sender, args) =>
                    {
                        Log.Comment("ScrollView.ScrollCompleted raised - CorrelationId=" + args.CorrelationId + ", VerticalOffset=" + scrollView.VerticalOffset);

                        scrollViewScrollCompletedEvent.Set();
                    };

                    Log.Comment("Setting ItemsSource");
                    Random rnd = new Random();
                    List<string> itemsSource = new List<string>(Enumerable.Range(0, 500).Select(k => k + " - " + rnd.Next(500)));
                    Verify.IsNull(itemsView.ItemsSource);
                    itemsView.ItemsSource = itemsSource;
                    Verify.IsNotNull(itemsView.ItemsSource);
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Setting ItemTemplate");
                    DataTemplate itemTemplate = XamlReader.Load(
                        @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                            <ItemContainer>
                              <TextBlock Text='{Binding}' Foreground='Red'/>
                            </ItemContainer>
                          </DataTemplate>") as DataTemplate;
                    Verify.IsNotNull(itemsView.ItemTemplate);
                    itemsView.ItemTemplate = itemTemplate;
                    Verify.AreEqual(itemTemplate, itemsView.ItemTemplate);
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Setting Layout");

                    Verify.IsNotNull(itemsView.Layout);
                    Verify.IsTrue(itemsView.Layout is StackLayout);

                    if (useLinedFlowLayout)
                    {
                        LinedFlowLayout linedFlowLayout = new LinedFlowLayout() 
                        {
                            LineHeight = 96,
                            LineSpacing = 4,
                            MinItemSpacing = 4
                        };

                        itemsView.Layout = linedFlowLayout;
                        Verify.IsTrue(itemsView.Layout is LinedFlowLayout);
                    }
                    else if (useUniformGridLayout)
                    { 
                        UniformGridLayout uniformGridLayout = new UniformGridLayout()
                        {
                            MaximumRowsOrColumns = 4,
                            MinColumnSpacing = 10,
                            MinRowSpacing = 10,
                            MinItemWidth = 100,
                            MinItemHeight = 100
                        };

                        itemsView.Layout = uniformGridLayout;
                        Verify.IsTrue(itemsView.Layout is UniformGridLayout);
                    }
                });

                IdleSynchronizer.Wait();

                BringItemIntoView(350, itemsView, scrollViewBringingIntoViewEvent, scrollViewScrollCompletedEvent);
                BringItemIntoView(340, itemsView, scrollViewBringingIntoViewEvent, scrollViewScrollCompletedEvent);
                BringItemIntoView(150, itemsView, scrollViewBringingIntoViewEvent, scrollViewScrollCompletedEvent);
                BringItemIntoView(160, itemsView, scrollViewBringingIntoViewEvent, scrollViewScrollCompletedEvent);
            }
        }

        // Bounded alternative to IdleSynchronizer.Wait(): waits for the vertical offset to stop changing rather
        // than for the UI thread to report idle, which it never does while a layout regression keeps it busy.
        private void WaitForScrollOffsetToSettle(ScrollView scrollView)
        {
            double previousOffset = double.NaN;
            double currentOffset = double.NaN;
            int stableSamples = 0;

            for (int attempt = 0; attempt < 60 && stableSamples < 3; attempt++)
            {
                Thread.Sleep(50);

                RunOnUIThread.Execute(() =>
                {
                    currentOffset = scrollView.VerticalOffset;
                });

                stableSamples = currentOffset == previousOffset ? stableSamples + 1 : 0;
                previousOffset = currentOffset;
            }

            Log.Comment("Vertical offset settled at " + currentOffset + ".");
        }

        // Equivalent of BringItemIntoView, but settles by polling rather than by waiting for idle.
        private void VerifyBringItemIntoViewReachesItem(
            int index,
            ItemsView itemsView,
            ScrollView scrollView,
            AutoResetEvent scrollViewBringingIntoViewEvent,
            AutoResetEvent scrollViewScrollCompletedEvent)
        {
            RunOnUIThread.Execute(() =>
            {
                scrollViewBringingIntoViewEvent.Reset();
                scrollViewScrollCompletedEvent.Reset();

                Log.Comment("Invoking ItemsView.StartBringItemIntoView(" + index + ")");

                itemsView.StartBringItemIntoView(index, new BringIntoViewOptions() { AnimationDesired = false });
            });

            WaitForEvent("Waiting for BringingIntoView event", scrollViewBringingIntoViewEvent);

            WaitForEvent("Waiting for ScrollCompleted event", scrollViewScrollCompletedEvent);

            WaitForScrollOffsetToSettle(scrollView);

            RunOnUIThread.Execute(() =>
            {
                int topLeftElementIndex;
                int bottomRightElementIndex;

                itemsView.TryGetItemIndex(horizontalViewportRatio: 0.0, verticalViewportRatio: 0.0, out topLeftElementIndex);
                itemsView.TryGetItemIndex(horizontalViewportRatio: 1.0, verticalViewportRatio: 1.0, out bottomRightElementIndex);

                Log.Comment("Top left element index=" + topLeftElementIndex);
                Log.Comment("Bottom right element index=" + bottomRightElementIndex);

                Verify.IsGreaterThanOrEqual(index, topLeftElementIndex, "Expecting item " + index + " at or after the top of the viewport.");
                Verify.IsLessThanOrEqual(index, bottomRightElementIndex, "Expecting item " + index + " at or before the bottom of the viewport.");
            });
        }

        private void BringItemIntoView(
            int index,
            ItemsView itemsView,
            AutoResetEvent scrollViewBringingIntoViewEvent,
            AutoResetEvent scrollViewScrollCompletedEvent)
        {
            RunOnUIThread.Execute(() =>
            {
                scrollViewBringingIntoViewEvent.Reset();
                scrollViewScrollCompletedEvent.Reset();

                Log.Comment("Invoking ItemsView.StartBringItemIntoView(" + index + ")");

                BringIntoViewOptions bringIntoViewOptions = new BringIntoViewOptions()
                {
                    AnimationDesired = false
                };

                itemsView.StartBringItemIntoView(index, bringIntoViewOptions);
            });

            WaitForEvent("Waiting for BringingIntoView event", scrollViewBringingIntoViewEvent);

            WaitForEvent("Waiting for ScrollCompleted event", scrollViewScrollCompletedEvent);

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                int topLeftElementIndex;
                int bottomRightElementIndex;

                itemsView.TryGetItemIndex(horizontalViewportRatio: 0.0, verticalViewportRatio: 0.0, out topLeftElementIndex);
                itemsView.TryGetItemIndex(horizontalViewportRatio: 1.0, verticalViewportRatio: 1.0, out bottomRightElementIndex);

                Log.Comment("Top left element index=" + topLeftElementIndex);
                Log.Comment("Bottom right element index=" + bottomRightElementIndex);

                Verify.IsGreaterThanOrEqual(index, topLeftElementIndex);
                Verify.IsLessThanOrEqual(index, bottomRightElementIndex);
            });
        }

        private void SetupDefaultUI(
            ItemsView itemsView,
            AutoResetEvent itemsViewLoadedEvent = null,
            AutoResetEvent itemsViewUnloadedEvent = null,
            bool setAsContentRoot = true,
            bool useParentGrid = false)
        {
            Log.Comment("Setting up default UI with ItemsView");

            Verify.IsNotNull(itemsView);
            itemsView.Name = "itemsView";
            itemsView.Width = c_defaultUIItemsViewWidth;
            itemsView.Height = c_defaultUIItemsViewHeight;

            if (itemsViewLoadedEvent != null)
            {
                itemsView.Loaded += (object sender, RoutedEventArgs e) =>
                {
                    Log.Comment("ItemsView.Loaded event handler");
                    itemsViewLoadedEvent.Set();
                };
            }

            if (itemsViewUnloadedEvent != null)
            {
                itemsView.Unloaded += (object sender, RoutedEventArgs e) =>
                {
                    Log.Comment("ItemsView.Unloaded event handler");
                    itemsViewUnloadedEvent.Set();
                };
            }

            Grid parentGrid = null;

            if (useParentGrid)
            {
                parentGrid = new Grid();
                parentGrid.Width = c_defaultUIItemsViewWidth * 2;
                parentGrid.Height = c_defaultUIItemsViewHeight * 2;

                itemsView.HorizontalAlignment = HorizontalAlignment.Left;
                itemsView.VerticalAlignment = VerticalAlignment.Top;

                parentGrid.Children.Add(itemsView);
            }

            if (setAsContentRoot)
            {
                Log.Comment("Setting window content");
                if (useParentGrid)
                {
                    Content = parentGrid;
                }
                else
                {
                    Content = itemsView;
                }
            }
        }

        private void LogItemsViewProperties(ItemsView itemsView)
        {
            Log.Comment(" - itemsView.ItemTemplate: " + (itemsView.ItemTemplate == null ? "null" : "non-null"));
            Log.Comment(" - itemsView.ItemsSource: " + (itemsView.ItemsSource == null ? "null" : "non-null"));
            Log.Comment(" - itemsView.SelectedItem: " + (itemsView.SelectedItem == null ? "null" : "non-null"));
            Log.Comment(" - itemsView.CurrentItemIndex: " + itemsView.CurrentItemIndex);
            Log.Comment(" - itemsView.Layout: " + (itemsView.Layout == null ? "null" : "non-null"));
            Log.Comment(" - itemsView.Layout as StackLayout: " + ((itemsView.Layout as StackLayout) == null ? "null" : "non-null"));
            Log.Comment(" - itemsView.IsEnabled: " + itemsView.IsEnabled);
            Log.Comment(" - itemsView.IsTabStop: " + itemsView.IsTabStop);
            Log.Comment(" - itemsView.XYFocusKeyboardNavigation: " + itemsView.XYFocusKeyboardNavigation);
            Log.Comment(" - itemsView.TabNavigation: " + itemsView.TabNavigation);
            Log.Comment(" - itemsView.SelectionMode: " + itemsView.SelectionMode);
        }

        private void WaitForEvent(string logComment, EventWaitHandle eventWaitHandle)
        {
            Log.Comment(logComment);
            if (!eventWaitHandle.WaitOne(TimeSpan.FromMilliseconds(c_MaxWaitDuration)))
            {
                throw new Exception("Timeout expiration in WaitForEvent.");
            }
        }

        private void WaitForIdle(string logComment)
        {
            Log.Comment(logComment);

            IdleSynchronizer.Wait();
        }
    }

    internal partial class FinalizationDerivedVirtualizingLayout : VirtualizingLayout
    {
        protected override global::Windows.Foundation.Size MeasureOverride(VirtualizingLayoutContext context, global::Windows.Foundation.Size availableSize)
        {
            if (context.ItemCount > 0)
            {
                var element = context.GetOrCreateElementAt(0);
                element.Measure(availableSize);
            }
            return new global::Windows.Foundation.Size(100, 100);
        }

        protected override global::Windows.Foundation.Size ArrangeOverride(VirtualizingLayoutContext context, global::Windows.Foundation.Size finalSize)
        {
            if (context.ItemCount > 0)
            {
                var element = context.GetOrCreateElementAt(0);
                element.Arrange(new global::Windows.Foundation.Rect(0, 0, finalSize.Width, 50));
            }
            return finalSize;
        }
    }
}
