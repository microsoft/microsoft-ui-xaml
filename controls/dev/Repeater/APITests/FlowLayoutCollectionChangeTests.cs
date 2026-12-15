// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests.Common;
using MUXControlsTestApp.Utilities;
using System;
using System.Linq;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using System.Threading;
using Common;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

using System.Collections.Generic;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests
{
#if CSWINRT3_0
    using ItemsRepeaterElementIndexChangedHandler = global::System.EventHandler<ItemsRepeater, ItemsRepeaterElementIndexChangedEventArgs>;
    using ItemsRepeaterElementClearingHandler = global::System.EventHandler<ItemsRepeater, ItemsRepeaterElementClearingEventArgs>;
    using ItemsRepeaterElementPreparedHandler = global::System.EventHandler<ItemsRepeater, ItemsRepeaterElementPreparedEventArgs>;
    using ScrollViewerAnchorRequestedHandler = global::System.EventHandler<ScrollViewer, AnchorRequestedEventArgs>;
#else
    using ItemsRepeaterElementIndexChangedHandler = global::Windows.Foundation.TypedEventHandler<ItemsRepeater, ItemsRepeaterElementIndexChangedEventArgs>;
    using ItemsRepeaterElementClearingHandler = global::Windows.Foundation.TypedEventHandler<ItemsRepeater, ItemsRepeaterElementClearingEventArgs>;
    using ItemsRepeaterElementPreparedHandler = global::Windows.Foundation.TypedEventHandler<ItemsRepeater, ItemsRepeaterElementPreparedEventArgs>;
    using ScrollViewerAnchorRequestedHandler = global::Windows.Foundation.TypedEventHandler<ScrollViewer, AnchorRequestedEventArgs>;
#endif

    [TestClass]
    public class FlowLayoutCollectionChangeTests : ApiTestBase
    {
        [TestMethod]
        public void ValidateInserts()
        {
            RunOnUIThread.Execute(() =>
            {
                var dataSource = new CustomItemsSource(Enumerable.Range(0, 10).ToList());
                var repeater = SetupRepeater(dataSource);

                Log.Comment("Insert in realized range: Inserting 3 items at index 4");
                dataSource.Insert(index: 4, count: 3, reset: false);
                repeater.UpdateLayout();

                var realized = VerifyRealizedRange(repeater, dataSource);
                Verify.IsGreaterThan(realized, 0);

                Log.Comment("Insert before realized range: Inserting 3 items at index 0");
                dataSource.Insert(index: 0, count: 3, reset: false);
                repeater.UpdateLayout();

                realized = VerifyRealizedRange(repeater, dataSource);
                Verify.IsGreaterThan(realized, 0);

                Log.Comment("Insert after realized range: Inserting 3 items at index 10");
                dataSource.Insert(index: 10, count: 3, reset: false);
                repeater.UpdateLayout();

                realized = VerifyRealizedRange(repeater, dataSource);
                Verify.IsGreaterThan(realized, 0);
            });
        }

        [TestMethod]
        public void ValidateSentinelsDuringInserts()
        {
            RunOnUIThread.Execute(() =>
            {
                var dataSource = new CustomItemsSource(Enumerable.Range(0, 10).ToList());
                int getElementCallCount = 0;
                int recycleElementCallCount = 0;

                var elementFactory = new RecyclingElementFactoryDerived()
                {
                    Templates = { { "key", SharedHelpers.GetDataTemplate("<TextBlock Text='{Binding}' Height='100' />") } },
                    RecyclePool = new RecyclePool(),
                    GetElementFunc = (int index, UIElement owner, UIElement elementFromBase) =>
                    {
                        getElementCallCount++;
                        return elementFromBase;
                    },
                    ClearElementFunc = (UIElement element, UIElement owner) => recycleElementCallCount++,
                    ValidateElementIndices = false
                };

                var repeater = SetupRepeater(dataSource, elementFactory);

                getElementCallCount = 0;
                recycleElementCallCount = 0;
                Log.Comment("Insert in realized range: Inserting 100 items at index 1");
                dataSource.Insert(index: 1, count: 100, reset: false);
                repeater.UpdateLayout();

                var realized = VerifyRealizedRange(repeater, dataSource);
                Verify.IsGreaterThan(realized, 0);

                Verify.IsLessThan(getElementCallCount, 6);
                Verify.IsLessThan(recycleElementCallCount, 6);
            });
        }

        [TestMethod]
        public void CanRemoveItemsStartingBeforeRealizedRange()
        {
            CustomItemsSource dataSource = null;
            RunOnUIThread.Execute(() => dataSource = new CustomItemsSource(Enumerable.Range(0, 20).ToList()));
            ScrollViewer scrollViewer = null;
            ItemsRepeater repeater = null;
            var viewChangedEvent = new ManualResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                repeater = SetupRepeater(dataSource, ref scrollViewer);
                scrollViewer.ViewChanged += (sender, args) =>
                {
                    if (!args.IsIntermediate)
                    {
                        viewChangedEvent.Set();
                    }
                };

                scrollViewer.ChangeView(null, 600, null, true);
            });

            Verify.IsTrue(viewChangedEvent.WaitOne(DefaultWaitTime), "Waiting for ViewChanged.");
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Log.Comment("Remove before realized range: start:(0)beforeView end:(1)beforeView.");
                dataSource.Remove(index: 0, count: 2, reset: false);
                repeater.UpdateLayout();

                var realized = VerifyRealizedRange(repeater, dataSource);
                Verify.AreEqual(4, realized);

                Log.Comment("Remove before realized range: start:(0)beforeView end:(4)inview.");
                dataSource.Remove(index: 0, count: 5, reset: false);
                repeater.UpdateLayout();

                realized = VerifyRealizedRange(repeater, dataSource);
                Verify.AreEqual(3, realized);

                Log.Comment("Insert before realized range: Inserting 10 items at index 0");
                dataSource.Insert(index: 0, count: 10, reset: false);
                repeater.UpdateLayout();
                VerifyRealizedRange(repeater, dataSource);

                Log.Comment("Insert after realized range: Inserting 10 items at index 19");
                dataSource.Insert(index: 19, count: 10, reset: false);
                repeater.UpdateLayout();
                VerifyRealizedRange(repeater, dataSource);

                Log.Comment("Remove before realized range: start:(5)beforeView end:(25)afterView.");
                dataSource.Remove(index: 5, count: 20, reset: false);
                repeater.UpdateLayout();

                realized = VerifyRealizedRange(repeater, dataSource);
                Verify.IsLessThanOrEqual(2, realized);
            });
        }

        [TestMethod]
        public void CanRemoveItemsStartingInRealizedRange()
        {
            RunOnUIThread.Execute(() =>
            {
                var dataSource = new CustomItemsSource(Enumerable.Range(0, 10).ToList());
                var repeater = SetupRepeater(dataSource);

                var realized = VerifyRealizedRange(repeater, dataSource);
                Verify.AreEqual(3, realized);

                Log.Comment("Remove in realized range: start:(1)InView end:(3)InView.");
                dataSource.Remove(index: 1, count: 3, reset: false);
                repeater.UpdateLayout();

                realized = VerifyRealizedRange(repeater, dataSource);
                Verify.AreEqual(3, realized);

                Log.Comment("Remove in realized range: start:(1)InView end:(6)InView.");
                dataSource.Remove(index: 1, count: 6, reset: false);
                repeater.UpdateLayout();

                realized = VerifyRealizedRange(repeater, dataSource);
                Verify.AreEqual(1, realized);
            });
        }

        [TestMethod]
        [TestProperty("Bug", "19259478")]
        public void CanRemoveAndInsertItemsInRealizedRange()
        {
            RunOnUIThread.Execute(() =>
            {
                var dataSource = new CustomItemsSource(Enumerable.Range(0, 3).ToList());
                var repeater = SetupRepeater(dataSource);

                var realized = VerifyRealizedRange(repeater, dataSource);
                Verify.AreEqual(3, realized);

                Log.Comment("Remove index 1 in realized range");
                dataSource.Remove(index: 1, count: 1, reset: false);
                repeater.UpdateLayout();

                realized = VerifyRealizedRange(repeater, dataSource);
                Verify.AreEqual(2, realized);

                Log.Comment("Add 5 items at index 1");
                dataSource.Insert(index: 1, count: 5, reset: false);
                repeater.UpdateLayout();

                realized = VerifyRealizedRange(repeater, dataSource);
                Verify.AreEqual(3, realized);
            });
        }

        [TestMethod]
        public void CanRemoveItemsAfterRealizedRange()
        {
            RunOnUIThread.Execute(() =>
            {
                var dataSource = new CustomItemsSource(Enumerable.Range(0, 10).ToList());
                var repeater = SetupRepeater(dataSource);

                var realized = VerifyRealizedRange(repeater, dataSource);
                Verify.AreEqual(3, realized);

                Log.Comment("Remove after realized range: start:(8)afterView end:(9)afterView.");
                dataSource.Remove(index: 8, count: 2, reset: false);
                repeater.UpdateLayout();

                realized = VerifyRealizedRange(repeater, dataSource);
                Verify.AreEqual(3, realized);
            });
        }

        [TestMethod]
        public void CanReplaceSingleItem()
        {
            CustomItemsSource dataSource = null;
            RunOnUIThread.Execute(() => dataSource = new CustomItemsSource(Enumerable.Range(0, 10).ToList()));
            ScrollViewer scrollViewer = null;
            ItemsRepeater repeater = null;
            var viewChangedEvent = new ManualResetEvent(false);
            int elementsCleared = 0;
            int elementsPrepared = 0;

            RunOnUIThread.Execute(() =>
            {
                repeater = SetupRepeater(dataSource, ref scrollViewer);
                scrollViewer.ViewChanged += (sender, args) =>
                {
                    if(!args.IsIntermediate)
                    {
                        viewChangedEvent.Set();
                    }
                };

                repeater.ElementPrepared += (sender, args) => { elementsPrepared++; };
                repeater.ElementClearing += (sender, args) => { elementsCleared++; };

                scrollViewer.ChangeView(null, 200, null, true);
            });

            Verify.IsTrue(viewChangedEvent.WaitOne(DefaultWaitTime), "Waiting for ViewChanged.");
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var realized = VerifyRealizedRange(repeater, dataSource);
                Verify.AreEqual(4, realized);

                Log.Comment("Replace before realized range.");
                dataSource.Replace(index: 0, oldCount: 1, newCount: 1, reset: false);
                repeater.UpdateLayout();

                realized = VerifyRealizedRange(repeater, dataSource);
                Verify.AreEqual(4, realized);

                Log.Comment("Replace in realized range.");
                elementsPrepared = 0;
                elementsCleared = 0;
                dataSource.Replace(index: 2, oldCount: 1, newCount: 1, reset: false);
                repeater.UpdateLayout();
                Verify.AreEqual(1, elementsPrepared);
                Verify.AreEqual(1, elementsCleared);

                realized = VerifyRealizedRange(repeater, dataSource);
                Verify.AreEqual(4, realized);

                Log.Comment("Replace after realized range");
                dataSource.Replace(index: 8, oldCount: 1, newCount: 1, reset: false);
                repeater.UpdateLayout();

                realized = VerifyRealizedRange(repeater, dataSource);
                Verify.AreEqual(4, realized);
            });
        }

        [TestMethod]
        public void CanMoveItem()
        {
            CustomItemsSource dataSource = null;
            RunOnUIThread.Execute(() => dataSource = new CustomItemsSource(Enumerable.Range(0, 10).ToList()));
            ScrollViewer scrollViewer = null;
            ItemsRepeater repeater = null;
            var viewChangedEvent = new ManualResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                repeater = SetupRepeater(dataSource, ref scrollViewer);
                scrollViewer.ViewChanged += (sender, args) =>
                {
                    if (!args.IsIntermediate)
                    {
                        viewChangedEvent.Set();
                    }
                };
                scrollViewer.ChangeView(null, 400, null, true);
            });

            Verify.IsTrue(viewChangedEvent.WaitOne(DefaultWaitTime), "Waiting for ViewChanged.");
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var realized = VerifyRealizedRange(repeater, dataSource);
                Verify.AreEqual(4, realized);

                Log.Comment("Move before realized range.");
                dataSource.Move(oldIndex: 0, newIndex: 1, count: 2, reset: false);
                repeater.UpdateLayout();

                realized = VerifyRealizedRange(repeater, dataSource);
                Verify.AreEqual(4, realized);

                Log.Comment("Move in realized range.");
                dataSource.Move(oldIndex: 3, newIndex: 5, count: 2, reset: false);
                repeater.UpdateLayout();

                realized = VerifyRealizedRange(repeater, dataSource);
                Verify.AreEqual(4, realized);

                Log.Comment("Move after realized range");
                dataSource.Move(oldIndex: 7, newIndex: 8, count: 2, reset: false);
                repeater.UpdateLayout();

                realized = VerifyRealizedRange(repeater, dataSource);
                Verify.AreEqual(4, realized);
            });
        }

        [TestMethod]
        public void VerifyElement0OwnershipInUniformGridLayout()
        {
            CustomItemsSource dataSource = null;
            RunOnUIThread.Execute(() => dataSource = new CustomItemsSource(new List<int>()));
            ItemsRepeater repeater = null;
            int elementsCleared = 0;
            int elementsPrepared = 0;

            RunOnUIThread.Execute(() =>
            {
                repeater = SetupRepeater(dataSource, new UniformGridLayout());
                repeater.ElementPrepared += (sender, args) => { elementsPrepared++; };
                repeater.ElementClearing += (sender, args) => { elementsCleared++; };
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Log.Comment("Add two item");
                dataSource.Insert(index: 0, count: 1, reset: false);
                dataSource.Insert(index: 1, count: 1, reset: false);
                repeater.UpdateLayout();
                var realized = VerifyRealizedRange(repeater, dataSource);
                Verify.AreEqual(2, realized);

                Log.Comment("replace the first item");
                dataSource.Replace(index: 0, oldCount: 1, newCount: 1, reset: false);
                repeater.UpdateLayout();
                realized = VerifyRealizedRange(repeater, dataSource);
                Verify.AreEqual(2, realized);

                Log.Comment("Remove two items");
                dataSource.Remove(index: 1, count: 1, reset: false);
                dataSource.Remove(index: 0, count: 1, reset:false);
                repeater.UpdateLayout();
                realized = VerifyRealizedRange(repeater, dataSource);
                Verify.AreEqual(0, realized);

                Verify.AreEqual(elementsPrepared, elementsCleared);
            });
        }

        [TestMethod]
        public void EnsureReplaceOfAnchorDoesNotResetAllContainers()
        {
            CustomItemsSource dataSource = null;
            RunOnUIThread.Execute(() => dataSource = new CustomItemsSource(Enumerable.Range(0, 10).ToList()));
            ScrollViewer scrollViewer = null;
            ItemsRepeater repeater = null;
            var viewChangedEvent = new ManualResetEvent(false);
            int elementsCleared = 0;
            int elementsPrepared = 0;

            RunOnUIThread.Execute(() =>
            {
                repeater = SetupRepeater(dataSource, ref scrollViewer);
                repeater.ElementPrepared += (sender, args) => { elementsPrepared++; };
                repeater.ElementClearing += (sender, args) => { elementsCleared++; };
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var realized = VerifyRealizedRange(repeater, dataSource);
                Verify.AreEqual(3, realized);

                Log.Comment("Replace anchor element 0");
                elementsPrepared = 0;
                elementsCleared = 0;
                dataSource.Replace(index: 0, oldCount: 1, newCount: 1, reset: false);
                repeater.UpdateLayout();
                Verify.AreEqual(1, elementsPrepared);
                Verify.AreEqual(1, elementsCleared);

                realized = VerifyRealizedRange(repeater, dataSource);
                Verify.AreEqual(3, realized);
            });
        }

        // Scenario: raise Replace notifications whose old and new item counts differ, inside and after the realized
        //           range.
        // Expected: later realized elements move to their new indexes (ElementIndexChanged) and keep the right data.
        // A failure means: replacing items could show wrong data in realized elements.
        [TestMethod]
        [TestProperty("Description", "Verifies Replace notifications whose old and new item counts differ shift the indexes of the following realized elements and keep the element-to-data mapping correct.")]
        public void ReplaceMultipleItems()
        {
            RunOnUIThread.Execute(() =>
            {
                var dataSource = new CustomItemsSource(Enumerable.Range(0, 10).ToList());
                var repeater = SetupRepeater(dataSource);
                var indexChanges = new List<Tuple<int, int>>();
                repeater.ElementIndexChanged += (sender, args) => indexChanges.Add(Tuple.Create(args.OldIndex, args.NewIndex));

                var realized = VerifyRealizedRange(repeater, dataSource);
                Verify.AreEqual(3, realized);

                Log.Comment("Replace 1 item with 3 items at index 0, in the realized range: realized items 1 and 2 move to 3 and 4.");
                dataSource.Replace(index: 0, oldCount: 1, newCount: 3, reset: false);
                LogIndexChanges(indexChanges);
                Verify.IsTrue(indexChanges.Contains(Tuple.Create(1, 3)));
                Verify.IsTrue(indexChanges.Contains(Tuple.Create(2, 4)));
                Verify.AreEqual(2, indexChanges.Count);
                repeater.UpdateLayout();
                Verify.AreEqual(12, dataSource.Inner.Count);
                realized = VerifyRealizedRange(repeater, dataSource);
                Verify.AreEqual(3, realized);

                Log.Comment("Replace 2 items with 1 item at index 0, in the realized range: realized item 2 moves to 1.");
                indexChanges.Clear();
                dataSource.Replace(index: 0, oldCount: 2, newCount: 1, reset: false);
                LogIndexChanges(indexChanges);
                Verify.AreEqual(1, indexChanges.Count);
                Verify.AreEqual(Tuple.Create(2, 1), indexChanges[0]);
                repeater.UpdateLayout();
                Verify.AreEqual(11, dataSource.Inner.Count);
                realized = VerifyRealizedRange(repeater, dataSource);
                Verify.AreEqual(3, realized);

                Log.Comment("Replace 1 item with 4 items after the realized range: realized elements keep their indexes.");
                indexChanges.Clear();
                var before = Enumerable.Range(0, 3).Select(i => repeater.TryGetElement(i)).ToList();
                dataSource.Replace(index: 8, oldCount: 1, newCount: 4, reset: false);
                Verify.AreEqual(0, indexChanges.Count);
                repeater.UpdateLayout();
                Verify.AreEqual(14, dataSource.Inner.Count);
                for (int i = 0; i < 3; i++)
                {
                    Verify.AreSame(before[i], repeater.TryGetElement(i));
                }
                realized = VerifyRealizedRange(repeater, dataSource);
                Verify.AreEqual(3, realized);
            });
        }

        // Scenario: remove an item, replace the first one, lay out, then insert between two still-realized elements.
        // Expected: the realized element after the insert moves to its new index and keeps the right data.
        [TestMethod]
        [TestProperty("Description", "Verifies an insert after a remove and a replace moves the following realized elements to their new indexes.")]
        public void InsertAfterRemoveAndReplaceShiftsRealizedElements()
        {
            VerifyInsertAfterRemoveAndReplace(() => new StackLayout());
        }

        [TestMethod]
        [TestProperty("Description", "Same as InsertAfterRemoveAndReplaceShiftsRealizedElements with a UniformGridLayout.")]
        public void InsertAfterRemoveAndReplaceShiftsRealizedElementsInUniformGridLayout()
        {
            VerifyInsertAfterRemoveAndReplace(() => new UniformGridLayout());
        }

        [TestMethod]
        [TestProperty("Description", "Same as InsertAfterRemoveAndReplaceShiftsRealizedElements with a FlowLayout.")]
        public void InsertAfterRemoveAndReplaceShiftsRealizedElementsInFlowLayout()
        {
            VerifyInsertAfterRemoveAndReplace(() => new FlowLayout());
        }

        private void VerifyInsertAfterRemoveAndReplace(Func<VirtualizingLayout> createLayout)
        {
            RunOnUIThread.Execute(() =>
            {
                var dataSource = new CustomItemsSource(Enumerable.Range(0, 3).ToList());
                var repeater = SetupRepeater(dataSource, createLayout());
                Verify.AreEqual("0,1,2", RealizedTexts(repeater, dataSource));

                dataSource.Remove(index: 2, count: 1, reset: false);
                dataSource.Replace(index: 0, oldCount: 1, newCount: 1, reset: false);
                repeater.UpdateLayout();
                Verify.AreEqual("10000,1", RealizedTexts(repeater, dataSource));

                dataSource.Insert(index: 1, count: 1, reset: false);
                repeater.UpdateLayout();
                Verify.AreEqual("10000,1000,1", RealizedTexts(repeater, dataSource));
            });
        }

        // Scenario: replace the first two items with one, lay out, then insert ahead of the last realized element.
        // Expected: the realized element after the insert moves to its new index and keeps the right data.
        [TestMethod]
        [TestProperty("Description", "Verifies an insert after an unequal-count replace moves the following realized elements to their new indexes.")]
        public void InsertAfterShrinkingReplaceShiftsRealizedElements()
        {
            VerifyInsertAfterShrinkingReplace(() => new StackLayout());
        }

        [TestMethod]
        [TestProperty("Description", "Same as InsertAfterShrinkingReplaceShiftsRealizedElements with a UniformGridLayout.")]
        public void InsertAfterShrinkingReplaceShiftsRealizedElementsInUniformGridLayout()
        {
            VerifyInsertAfterShrinkingReplace(() => new UniformGridLayout());
        }

        [TestMethod]
        [TestProperty("Description", "Same as InsertAfterShrinkingReplaceShiftsRealizedElements with a FlowLayout.")]
        public void InsertAfterShrinkingReplaceShiftsRealizedElementsInFlowLayout()
        {
            VerifyInsertAfterShrinkingReplace(() => new FlowLayout());
        }

        private void VerifyInsertAfterShrinkingReplace(Func<VirtualizingLayout> createLayout)
        {
            RunOnUIThread.Execute(() =>
            {
                var dataSource = new CustomItemsSource(Enumerable.Range(0, 5).ToList());
                var elementFactory = new RecyclingElementFactory() { RecyclePool = new RecyclePool() };
                elementFactory.Templates["Item"] = SharedHelpers.GetDataTemplate(@"<TextBlock Text='{Binding}' Height='30' />");
                ScrollViewer scrollViewer = null;
                var repeater = SetupRepeater(dataSource, elementFactory, ref scrollViewer, createLayout());
                Verify.AreEqual("0,1,2,3,4", RealizedTexts(repeater, dataSource));

                dataSource.Replace(index: 0, oldCount: 2, newCount: 1, reset: false);
                repeater.UpdateLayout();
                Verify.AreEqual("10000,2,3,4", RealizedTexts(repeater, dataSource));

                dataSource.Insert(index: 3, count: 1, reset: false);
                repeater.UpdateLayout();
                Verify.AreEqual("10000,2,3,1000,4", RealizedTexts(repeater, dataSource));
                for (int i = 0; i < VisualTreeHelper.GetChildrenCount(repeater); i++)
                {
                    var child = (TextBlock)VisualTreeHelper.GetChild(repeater, i);
                    var index = repeater.GetElementIndex(child);
                    if (index >= 0)
                    {
                        Verify.AreEqual(dataSource.Inner[index].ToString(), child.Text, $"Element at index {index} shows its item.");
                    }
                }
            });
        }

        // Scenario: with unique ids, remove an item, then a stable reset reuses the realized elements; insert ahead of them.
        // Expected: every realized element shows the item at its index.
        [TestMethod]
        [TestProperty("Description", "Verifies an insert after a remove and a stable (IKeyIndexMapping) reset moves the following realized elements to their new indexes.")]
        public void InsertAfterRemoveAndStableResetShiftsRealizedElements()
        {
            RunOnUIThread.Execute(() =>
            {
                var dataSource = new CustomItemsSourceWithUniqueId(Enumerable.Range(0, 3).ToList());
                var repeater = SetupRepeater(dataSource);
                Verify.AreEqual("0,1,2", RealizedTexts(repeater, dataSource));

                dataSource.Remove(index: 2, count: 1, reset: false);
                dataSource.Inner.Reverse();
                dataSource.GetAtCallCount = 0;
                dataSource.Reset();
                repeater.UpdateLayout();
                Verify.AreEqual(0, dataSource.GetAtCallCount, "A stable reset reuses the realized elements.");
                Verify.AreEqual(string.Join(",", dataSource.Inner), RealizedTexts(repeater, dataSource));

                dataSource.Insert(index: 1, count: 1, reset: false);
                repeater.UpdateLayout();
                Verify.AreEqual(string.Join(",", dataSource.Inner), RealizedTexts(repeater, dataSource));
            });
        }

        // The text of the element realized at each index, "-" where none is.
        private static string RealizedTexts(ItemsRepeater repeater, CustomItemsSource dataSource)
            => string.Join(",", Enumerable.Range(0, dataSource.Inner.Count).Select(i => (repeater.TryGetElement(i) as TextBlock)?.Text ?? "-"));

        private static void LogIndexChanges(List<Tuple<int, int>> indexChanges)
        {
            Log.Comment("ElementIndexChanged: " + string.Join(",", indexChanges.Select(c => $"{c.Item1}->{c.Item2}")));
        }

        // Scenario: scroll a 3-column UniformGridLayout down, then insert an item at index 0.
        // Expected: every realized item is still placed in its own grid cell (column = index mod 3).
        // Ignored: reproduces grid items being misplaced after an insert while scrolled (PC-GRID-ANCHOR-INSERT);
        //          currently fails because rows are shifted out of their columns.
        [TestMethod]

        [TestProperty("Ignore", "True")] // Product concern PC-GRID-ANCHOR-INSERT (bug pending): after an insert before a scrolled anchor, UniformGridLayout places items outside their grid cells.
        [TestProperty("Description", "Verifies a scrolled UniformGridLayout keeps every realized item in its grid cell after an insert at index 0 shifts the scroll anchor away from the start of its row.")]
        public void ValidateGridPlacementAfterInsertBeforeScrolledAnchor()
        {
            const int columns = 3;
            const double cellSize = 100.0;
            var dataSource = (CustomItemsSource)null;
            RunOnUIThread.Execute(() => dataSource = new CustomItemsSource(Enumerable.Range(0, 60).ToList()));
            ScrollViewer scrollViewer = null;
            ItemsRepeater repeater = null;
            var viewChangedEvent = new ManualResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                var elementFactory = new RecyclingElementFactory() { RecyclePool = new RecyclePool() };
                elementFactory.Templates["Item"] = SharedHelpers.GetDataTemplate(@"<TextBlock Text='{Binding}' Width='100' Height='100' />");
                repeater = new ItemsRepeater() {
                    ItemsSource = dataSource,
                    ItemTemplate = elementFactory,
                    Layout = new UniformGridLayout() { MinItemWidth = cellSize, MinItemHeight = cellSize, MaximumRowsOrColumns = columns },
                    VerticalCacheLength = 0,
                    HorizontalCacheLength = 0
                };
                scrollViewer = new ScrollViewer() {
                    Content = repeater,
                    Width = columns * cellSize,
                    Height = 300,
                    VerticalAnchorRatio = 0.0
                };
                scrollViewer.ViewChanged += (sender, args) =>
                {
                    if (!args.IsIntermediate)
                    {
                        viewChangedEvent.Set();
                    }
                };
                Content = scrollViewer;
                Content.UpdateLayout();
                scrollViewer.ChangeView(null, 1050, null, disableAnimation: true);
            });

            Verify.IsTrue(viewChangedEvent.WaitOne(DefaultWaitTime), "Waiting for ViewChanged.");
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(repeater.TryGetElement(0), "Item 0 is scrolled out of the realized range.");
                VerifyGridPlacement(repeater, dataSource, columns, cellSize);

                Log.Comment("Insert one item at index 0.");
                dataSource.Insert(index: 0, count: 1, reset: false);
                repeater.UpdateLayout();
            });

            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() => repeater.UpdateLayout());
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Log.Comment($"VerticalOffset after insert: {scrollViewer.VerticalOffset}");
                int realized = VerifyGridPlacement(repeater, dataSource, columns, cellSize);
                Verify.IsGreaterThanOrEqual(realized, columns * 3, "At least the visible rows are realized.");
            });
        }

        // Scenario: scroll a 3-column UniformGridLayout so that the scroll anchor is in the middle of the realized rows, then
        //           insert an item at index 0 (the anchor's row start moves out of the realized range).
        // Expected: every element realized before the insert moves to its item's new index (ElementIndexChanged i -> i+1)
        //           and keeps its data; after layout every realized element shows the item at its index and the realized
        //           range is contiguous. Cell placement after this insert is not asserted here: it is covered by
        //           ValidateGridPlacementAfterInsertBeforeScrolledAnchor (product concern PC-GRID-ANCHOR-INSERT).
        // A failure means: items would show the wrong data after an insert above a scrolled grid.
        [TestMethod]
        [TestProperty("Description", "Verifies a scrolled UniformGridLayout keeps every realized element bound to the item at its index after an insert before the scroll anchor.")]
        public void ValidateGridInsertBeforeScrolledAnchorKeepsItemDataMapping()
        {
            const int columns = 3;
            const double cellSize = 100.0;
            CustomItemsSource dataSource = null;
            RunOnUIThread.Execute(() => dataSource = new CustomItemsSource(Enumerable.Range(0, 60).ToList()));
            ScrollViewer scrollViewer = null;
            ItemsRepeater repeater = null;
            var viewChangedEvent = new ManualResetEvent(false);
            var indexChanges = new List<Tuple<UIElement, int, int>>();
            var realizedBefore = new Dictionary<UIElement, Tuple<int, string>>();
            ItemsRepeaterElementIndexChangedHandler onIndexChanged = (sender, args) => indexChanges.Add(Tuple.Create(args.Element, args.OldIndex, args.NewIndex));
            EventHandler<ScrollViewerViewChangedEventArgs> onViewChanged = (sender, args) =>
            {
                if (!args.IsIntermediate)
                {
                    viewChangedEvent.Set();
                }
            };

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    var elementFactory = new RecyclingElementFactory() { RecyclePool = new RecyclePool() };
                    elementFactory.Templates["Item"] = SharedHelpers.GetDataTemplate(@"<TextBlock Text='{Binding}' Width='100' Height='100' />");
                    repeater = new ItemsRepeater() {
                        ItemsSource = dataSource,
                        ItemTemplate = elementFactory,
                        Layout = new UniformGridLayout() { MinItemWidth = cellSize, MinItemHeight = cellSize, MaximumRowsOrColumns = columns },
                        VerticalCacheLength = 0,
                        HorizontalCacheLength = 0
                    };
                    scrollViewer = new ScrollViewer() {
                        Content = repeater,
                        Width = columns * cellSize,
                        Height = 300,
                        VerticalAnchorRatio = 0.0
                    };
                    scrollViewer.ViewChanged += onViewChanged;
                    Content = scrollViewer;
                    Content.UpdateLayout();
                    scrollViewer.ChangeView(null, 1050, null, disableAnimation: true);
                });

                Verify.IsTrue(viewChangedEvent.WaitOne(DefaultWaitTime), "Waiting for ViewChanged.");
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsNull(repeater.TryGetElement(0), "Item 0 is scrolled out of the realized range.");
                    VerifyGridDataMapping(repeater, dataSource);
                    for (int i = 0; i < dataSource.Inner.Count; i++)
                    {
                        var element = repeater.TryGetElement(i) as TextBlock;
                        if (element != null)
                        {
                            realizedBefore[element] = Tuple.Create(i, element.Text);
                        }
                    }

                    repeater.ElementIndexChanged += onIndexChanged;
                    Log.Comment("Insert one item at index 0.");
                    dataSource.Insert(index: 0, count: 1, reset: false);

                    Log.Comment("Index changes: " + string.Join(",", indexChanges.Select(c => $"{c.Item2}->{c.Item3}")));
                    Verify.AreEqual(realizedBefore.Count, indexChanges.Count, "Every realized element gets a new index.");
                    foreach (var entry in realizedBefore)
                    {
                        var change = indexChanges.Single(c => c.Item1 == entry.Key);
                        Verify.AreEqual(entry.Value.Item1, change.Item2);
                        Verify.AreEqual(entry.Value.Item1 + 1, change.Item3, "The element moves with its item.");
                        Verify.AreEqual(entry.Value.Item1 + 1, repeater.GetElementIndex(entry.Key));
                    }

                    repeater.UpdateLayout();
                });

                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() => repeater.UpdateLayout());
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment($"VerticalOffset after insert: {scrollViewer.VerticalOffset}");
                    int realized = VerifyGridDataMapping(repeater, dataSource);
                    Verify.IsGreaterThanOrEqual(realized, columns, "At least one row is realized.");
                    Verify.AreEqual("1000", dataSource.GetAt(0).ToString(), "The inserted item is at index 0.");
                    foreach (var entry in realizedBefore)
                    {
                        int index = repeater.GetElementIndex(entry.Key);
                        if (index >= 0 && entry.Key == repeater.TryGetElement(index))
                        {
                            Verify.AreEqual(dataSource.GetAt(index).ToString(), ((TextBlock)entry.Key).Text, $"The element at index {index} shows its item.");
                        }
                    }
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    if (repeater != null)
                    {
                        repeater.ElementIndexChanged -= onIndexChanged;
                    }
                    if (scrollViewer != null)
                    {
                        scrollViewer.ViewChanged -= onViewChanged;
                    }
                    Content = null;
                });
            }
        }

        // Scenario: a 3-column FlowLayout (100px items in a 300px wide ScrollViewer) whose GetAnchorForTargetElement
        //           returns the first item of the target's line (the anchor FlowLayout expects). Scroll down so that the
        //           viewport (1050..1350) shows lines 10..13 (items 30..41), make item 30's element the scroll anchor, then
        //           insert two items at index 0: the anchor element moves to index 32, whose line starts at index 30,
        //           and index 30 is not realized any more.
        // Expected: the layout realizes the missing start of the anchor's line and keeps every element that stays in
        //           view: the anchor element and every other element realized before the insert that is realized after
        //           it is still the element of its item's new index, and none of them is cleared or prepared again. Only
        //           elements whose item's new index is outside the realized range are cleared, and only items that had no
        //           element before the insert are prepared (with a new element or one cleared earlier in this layout).
        //           Every realized element shows the item at its index. Placement is not asserted (see
        //           PC-GRID-ANCHOR-INSERT).
        // A failure means: an insert above a scrolled flow layout would throw away and re-create every visible container
        //                  (losing container state such as focus or selection visuals, and causing flicker).
        [TestMethod]
        [TestProperty("Description", "Verifies a scrolled FlowLayout keeps its visible containers after an insert moves the start of the anchor's line out of the realized range.")]
        public void ValidateFlowInsertBeforeLineStartAnchorKeepsVisibleElements()
        {
            const int columns = 3;
            const double cellSize = 100.0;
            const int insertCount = 2;
            const int anchorItem = 30;
            const int firstVisibleItem = 30;
            const int lastVisibleItem = 41;
            CustomItemsSource dataSource = null;
            RunOnUIThread.Execute(() => dataSource = new CustomItemsSource(Enumerable.Range(0, 60).ToList()));
            ScrollViewer scrollViewer = null;
            ItemsRepeater repeater = null;
            UIElement anchorElement = null;
            var viewChangedEvent = new ManualResetEvent(false);
            var anchorTargets = new List<int>();
            var realizedBefore = new Dictionary<UIElement, int>();
            // Clearing and preparing events in the order they were raised: (isPrepared, element, index when prepared).
            var elementEvents = new List<Tuple<bool, UIElement, int>>();
            ItemsRepeaterElementClearingHandler onClearing = (sender, args) => elementEvents.Add(Tuple.Create(false, args.Element, -1));
            ItemsRepeaterElementPreparedHandler onPrepared = (sender, args) => elementEvents.Add(Tuple.Create(true, args.Element, args.Index));
            ScrollViewerAnchorRequestedHandler onAnchorRequested = (sender, args) =>
            {
                if (anchorElement != null)
                {
                    args.Anchor = anchorElement;
                }
            };
            EventHandler<ScrollViewerViewChangedEventArgs> onViewChanged = (sender, args) =>
            {
                if (!args.IsIntermediate)
                {
                    viewChangedEvent.Set();
                }
            };

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    var elementFactory = new RecyclingElementFactory() { RecyclePool = new RecyclePool() };
                    elementFactory.Templates["Item"] = SharedHelpers.GetDataTemplate(@"<TextBlock Text='{Binding}' Width='100' Height='100' />");
                    var layout = new FlowLayoutDerived() {
                        GetAnchorForTargetElementFunc = (targetIndex, availableSize, context, defaultAnchor) =>
                        {
                            anchorTargets.Add(targetIndex);
                            return new FlowLayoutAnchorInfo() { Index = targetIndex - targetIndex % columns, Offset = defaultAnchor.Offset };
                        }
                    };
                    repeater = new ItemsRepeater() {
                        ItemsSource = dataSource,
                        ItemTemplate = elementFactory,
                        Layout = layout,
                        VerticalCacheLength = 0,
                        HorizontalCacheLength = 0
                    };
                    scrollViewer = new ScrollViewer() {
                        Content = repeater,
                        Width = columns * cellSize,
                        Height = 300,
                        HorizontalAnchorRatio = 0.0,
                        VerticalAnchorRatio = 0.0
                    };
                    scrollViewer.ViewChanged += onViewChanged;
                    Content = scrollViewer;
                    Content.UpdateLayout();
                    scrollViewer.ChangeView(null, 1050, null, disableAnimation: true);
                });

                Verify.IsTrue(viewChangedEvent.WaitOne(DefaultWaitTime), "Waiting for ViewChanged.");
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(1050.0, scrollViewer.VerticalOffset);
                    Verify.IsNull(repeater.TryGetElement(0), "Item 0 is scrolled out of the realized range.");

                    anchorElement = repeater.TryGetElement(anchorItem);
                    Verify.IsNotNull(anchorElement, "Item 30 is realized.");
                    scrollViewer.AnchorRequested += onAnchorRequested;
                    // Let the ScrollViewer select its anchor again, now through the AnchorRequested handler.
                    scrollViewer.InvalidateArrange();
                    Content.UpdateLayout();
                    Verify.AreEqual(1050.0, scrollViewer.VerticalOffset);
                    Verify.AreSame(anchorElement, repeater.TryGetElement(anchorItem));
                    Verify.AreSame(anchorElement, scrollViewer.CurrentAnchor, "Item 30's element is the scroll anchor.");

                    VerifyGridDataMapping(repeater, dataSource);
                    for (int i = firstVisibleItem; i <= lastVisibleItem; i++)
                    {
                        Verify.IsNotNull(repeater.TryGetElement(i), $"Visible item {i} is realized before the insert.");
                    }
                    for (int i = 0; i < dataSource.Inner.Count; i++)
                    {
                        var element = repeater.TryGetElement(i);
                        if (element != null)
                        {
                            realizedBefore[element] = i;
                        }
                    }
                    Log.Comment("Realized before the insert: " + string.Join(",", realizedBefore.Values.OrderBy(index => index)));

                    repeater.ElementClearing += onClearing;
                    repeater.ElementPrepared += onPrepared;
                    anchorTargets.Clear();
                    Log.Comment("Insert two items at index 0.");
                    dataSource.Insert(index: 0, count: insertCount, reset: false);
                    Verify.AreEqual(anchorItem + insertCount, repeater.GetElementIndex(anchorElement), "The anchor element moves with its item.");
                    Verify.IsNull(repeater.TryGetElement(anchorItem), "Right after the insert, the start of the anchor's line (index 30) has no element.");
                    Verify.AreEqual(0, elementEvents.Count, "The insert itself clears and prepares no element.");
                    repeater.UpdateLayout();
                });

                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() => repeater.UpdateLayout());
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    var cleared = elementEvents.Where(e => !e.Item1).Select(e => e.Item2).ToList();
                    var prepared = elementEvents.Where(e => e.Item1).ToList();
                    Log.Comment(string.Format(global::System.Globalization.CultureInfo.InvariantCulture, "VerticalOffset after insert: {0}", scrollViewer.VerticalOffset));
                    Log.Comment("Anchor targets: " + string.Join(",", anchorTargets));
                    Log.Comment("Element events (C = cleared, by pre-insert index; P = prepared, by index): " + string.Join(",", elementEvents.Select(e => e.Item1
                        ? "P" + e.Item3.ToString(global::System.Globalization.CultureInfo.InvariantCulture)
                        : "C" + (realizedBefore.TryGetValue(e.Item2, out int old) ? old.ToString(global::System.Globalization.CultureInfo.InvariantCulture) : "new"))));
                    Verify.IsTrue(anchorTargets.Contains(anchorItem + insertCount), "The layout asked for the anchor of the scroll anchor's new index.");

                    Verify.AreEqual(1000, dataSource.Inner[0], "The inserted items are at the start.");
                    Verify.AreEqual(1000 + insertCount - 1, dataSource.Inner[insertCount - 1]);
                    int realized = VerifyGridDataMapping(repeater, dataSource);
                    Verify.IsGreaterThanOrEqual(realized, columns, "At least one line is realized.");
                    int firstRealized = Enumerable.Range(0, dataSource.Inner.Count).First(i => repeater.TryGetElement(i) != null);
                    int lastRealized = Enumerable.Range(0, dataSource.Inner.Count).Last(i => repeater.TryGetElement(i) != null);
                    Log.Comment($"Realized after the insert: [{firstRealized}, {lastRealized}]");

                    Verify.AreSame(anchorElement, repeater.TryGetElement(anchorItem + insertCount), "The anchor element is still the element of its item.");
                    Verify.IsFalse(cleared.Contains(anchorElement), "The anchor element is not cleared.");
                    Verify.IsNotNull(repeater.TryGetElement(anchorItem), "The start of the anchor's line is realized.");
                    Verify.AreEqual(anchorItem - insertCount, dataSource.Inner[anchorItem], "Item 28 is now at index 30.");

                    int kept = 0;
                    foreach (var entry in realizedBefore)
                    {
                        int newIndex = entry.Value + insertCount;
                        if (repeater.TryGetElement(newIndex) == null)
                        {
                            continue;
                        }

                        Verify.AreSame(entry.Key, repeater.TryGetElement(newIndex), $"The element of item {entry.Value} is still the element of its new index {newIndex}.");
                        Verify.IsFalse(cleared.Contains(entry.Key), $"The element of item {entry.Value} was not cleared.");
                        Verify.IsFalse(prepared.Any(p => p.Item2 == entry.Key), $"The element of item {entry.Value} was not prepared again.");
                        kept++;
                    }
                    Verify.IsGreaterThanOrEqual(kept, lastVisibleItem - (firstVisibleItem + insertCount) + 1, "Every element that stays in view is kept.");

                    // Only elements that leave the realized range may be cleared: each cleared element was realized before
                    // the insert and its item's new index is outside the range realized after the layout.
                    foreach (var element in cleared)
                    {
                        Verify.IsTrue(realizedBefore.ContainsKey(element), "A cleared element was realized before the insert.");
                        int newIndex = realizedBefore[element] + insertCount;
                        Verify.IsTrue(newIndex < firstRealized || newIndex > lastRealized, $"The cleared element of item {realizedBefore[element]} (new index {newIndex}) is outside the realized range [{firstRealized}, {lastRealized}].");
                    }

                    // A prepared element is either new to the repeater or was cleared earlier in this layout (recycled), and
                    // only items that had no element before the insert are prepared.
                    for (int position = 0; position < elementEvents.Count; position++)
                    {
                        var entry = elementEvents[position];
                        if (!entry.Item1)
                        {
                            continue;
                        }

                        bool clearedEarlier = elementEvents.Take(position).Any(e => !e.Item1 && e.Item2 == entry.Item2);
                        Verify.IsTrue(!realizedBefore.ContainsKey(entry.Item2) || clearedEarlier, $"Index {entry.Item3} was prepared with an element that is new or was cleared before it was prepared.");
                        Verify.IsFalse(realizedBefore.ContainsValue(entry.Item3 - insertCount), $"Only items without an element before the insert are prepared (index {entry.Item3}).");
                    }
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    if (repeater != null)
                    {
                        repeater.ElementClearing -= onClearing;
                        repeater.ElementPrepared -= onPrepared;
                    }
                    if (scrollViewer != null)
                    {
                        scrollViewer.AnchorRequested -= onAnchorRequested;
                        scrollViewer.ViewChanged -= onViewChanged;
                    }
                    Content = null;
                });
            }
        }

        // Verifies every realized element shows the item at its index and the realized range is contiguous; returns the
        // number of realized elements.
        private int VerifyGridDataMapping(ItemsRepeater repeater, CustomItemsSource dataSource)
        {
            int realized = 0;
            int first = -1;
            int last = -1;
            for (int i = 0; i < dataSource.Inner.Count; i++)
            {
                var element = repeater.TryGetElement(i) as TextBlock;
                if (element == null)
                {
                    continue;
                }

                realized++;
                first = first == -1 ? i : first;
                last = i;
                Verify.AreEqual(dataSource.GetAt(i).ToString(), element.Text, $"Item {i} data");
                Verify.AreEqual(i, repeater.GetElementIndex(element));
            }

            Log.Comment($"Realized range: [{first}, {last}], count {realized}");
            Verify.IsGreaterThan(realized, 0, "Some items are realized.");
            Verify.AreEqual(last - first + 1, realized, "The realized range is contiguous.");
            return realized;
        }

        private int VerifyGridPlacement(ItemsRepeater repeater, CustomItemsSource dataSource, int columns, double cellSize)
        {
            int realized = 0;
            int first = -1;
            int last = -1;
            for (int i = 0; i < dataSource.Inner.Count; i++)
            {
                var element = repeater.TryGetElement(i) as TextBlock;
                if (element == null)
                {
                    continue;
                }

                realized++;
                first = first == -1 ? i : first;
                last = i;
                Verify.AreEqual(dataSource.GetAt(i).ToString(), element.Text, $"Item {i} data");
                var offset = element.TransformToVisual(repeater).TransformPoint(new global::Windows.Foundation.Point(0, 0));
                Log.Comment($"Item {i} '{element.Text}' at ({offset.X}, {offset.Y})");
                Verify.AreEqual((i % columns) * cellSize, offset.X, $"Item {i} X");
                Verify.AreEqual((i / columns) * cellSize, offset.Y, $"Item {i} Y");
            }

            Log.Comment($"Realized range: [{first}, {last}], count {realized}");
            Verify.AreEqual(last - first + 1, realized, "The realized range is contiguous.");
            return realized;
        }

        [TestMethod]
        public void ValidateStableResets()
        {
            RunOnUIThread.Execute(() =>
            {
                var dataSource = new CustomItemsSourceWithUniqueId(Enumerable.Range(0, 3).ToList());
                var repeater = SetupRepeater(dataSource);

                Log.Comment("Reset collection");
                dataSource.GetAtCallCount = 0;
                dataSource.Reset();
                repeater.UpdateLayout();

                // Make sure data was not requested because during a stable reset
                // the elements and associated bound data are reused
                Verify.AreEqual(0, dataSource.GetAtCallCount);
                var realized = VerifyRealizedRange(repeater, dataSource);
                Verify.AreEqual(3, realized);
            });
        }

        [TestMethod]
        public void ValidateRegularResets()
        {
            RunOnUIThread.Execute(() =>
            {
                var dataSource = new CustomItemsSource(Enumerable.Range(0, 3).ToList());
                var repeater = SetupRepeater(dataSource);

                Log.Comment("Reset collection");
                dataSource.GetAtCallCount = 0;
                dataSource.Reset();
                repeater.UpdateLayout();

                // Make sure data was requested because during a normal reset elements (already bound with data) are not reused.
                Verify.AreEqual(4, dataSource.GetAtCallCount);
                var realized = VerifyRealizedRange(repeater, dataSource);
                Verify.AreEqual(3, realized);
            });
        }

        [TestMethod]
        public void ValidateClear()
        {
            RunOnUIThread.Execute(() =>
            {
                var dataSource = new CustomItemsSource(Enumerable.Range(0, 3).ToList());
                var repeater = SetupRepeater(dataSource, new FlowLayout());

                Log.Comment("Clear the collection");
                dataSource.Clear();
                repeater.UpdateLayout();

                var realized = VerifyRealizedRange(repeater, dataSource);
                Verify.AreEqual(0, realized);
            });
        }

        private ItemsRepeater SetupRepeater(CustomItemsSource dataSource)
        {
            ScrollViewer sv = null;
            return SetupRepeater(dataSource, GetElementFactory(), ref sv, new StackLayout());
        }

        private ItemsRepeater SetupRepeater(CustomItemsSource dataSource, VirtualizingLayout layout)
        {
            ScrollViewer sv = null;
            return SetupRepeater(dataSource, GetElementFactory(), ref sv, layout);
        }

        private ItemsRepeater SetupRepeater(CustomItemsSource dataSource, ElementFactory elementFactory = null)
        {
            ScrollViewer sv = null;

            return SetupRepeater(dataSource, elementFactory, ref sv, new StackLayout());
        }

        private ItemsRepeater SetupRepeater(CustomItemsSource dataSource, ref ScrollViewer scrollViewer)
        {
            return SetupRepeater(dataSource, GetElementFactory(), ref scrollViewer, new StackLayout());
        }

        private RecyclingElementFactory GetElementFactory()
        {
            var elementFactory = new RecyclingElementFactory();
            elementFactory.RecyclePool = new RecyclePool();
            elementFactory.Templates["Item"] = SharedHelpers.GetDataTemplate(@"<TextBlock Text='{Binding}' Height='100' />");
            return elementFactory;
        }

        private ItemsRepeater SetupRepeater(CustomItemsSource dataSource, ElementFactory elementFactory, ref ScrollViewer scrollViewer, VirtualizingLayout layout)
        {
            var repeater = new ItemsRepeater()
            {
                ItemsSource = dataSource,
                ItemTemplate = elementFactory,
                Layout = layout,
                VerticalCacheLength = 0,
                HorizontalCacheLength = 0
            };

            scrollViewer = new ScrollViewer
            {
                Content = repeater
            };

            Content = new ItemsRepeaterScrollHost()
            {
                Width = 200,
                Height = 200,
                ScrollViewer = scrollViewer
            };

            Content.UpdateLayout();
            if (dataSource.Count > 0)
            {
                int realized = VerifyRealizedRange(repeater, dataSource);
                Verify.IsGreaterThan(realized, 0);
            }

            return repeater;
        }
        private int VerifyRealizedRange(ItemsRepeater repeater, CustomItemsSource dataSource)
        {
            int numRealized = 0;
            // trace
            Log.Comment("index:ItemsSourceView:Item");
            for (int i = 0; i < dataSource.Inner.Count; i++)
            {
                var element = repeater.TryGetElement(i);
                if (element != null)
                {
                    var data = ((TextBlock)element).Text;
                    Log.Comment("{0} {1}:[{2}]", i, dataSource.GetAt(i), data);
                    numRealized++;
                }
                else
                {
                    Log.Comment(i + ":[null]");
                }
            }

            // verify
            for (int i = 0; i < dataSource.Inner.Count; i++)
            {
                var element = repeater.TryGetElement(i);
                if (element != null)
                {
                    var data = ((TextBlock)element).Text;
                    Verify.AreEqual(dataSource.GetAt(i).ToString(), data);
                }
            }

            return numRealized;
        }

        private int DefaultWaitTime = 2000; 
    }
}
