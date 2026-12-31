// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests.Common;
using Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests.Common.Mocks;
using MUXControlsTestApp.Utilities;
using System;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.Linq;
using System.Threading;
using Windows.Foundation;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using Common;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;
using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests.Common.HResults;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests
{
    [TestClass]
    public partial class ViewManagerTests : ApiTestBase
    {
        [TestMethod]
        public void CanQueryElementFactory()
        {
            RunOnUIThread.Execute(() =>
            {
                var data = new ObservableCollection<string>();
                var dataSource = MockItemsSource.CreateDataSource(data, supportsUniqueIds: false);
                var elementFactory = MockElementFactory.CreateElementFactory(new List<UIElement> { new ContentControl() });
                var repeater = CreateRepeater(dataSource, elementFactory);

                Content = repeater;
                repeater.UpdateLayout();

                // Our layout will query the size though once for every layout pass.
                // The first layout pass is a bit special because we don't have a viewport and
                // we will invalidate measure when we get one after the first arrange pass.
                dataSource.ValidateGetSizeCalls(1); // GetSize calls are cached by ItemsSourceView.
                elementFactory.ValidateRecycleElementCalls();

                data.Add("Item #1");
                repeater.UpdateLayout();

                var item1 = (UIElement)VisualTreeHelper.GetChild(repeater, 0);

                // One GetSize invocation from the layout, another one from the view manager.
                dataSource.ValidateGetSizeCalls(2); // GetSize calls are cached by ItemsSourceView
                dataSource.ValidateGetAtCalls(new MockItemsSource.GetAtCallInfo(0));
                elementFactory.ValidateGetElementCalls(new MockElementFactory.GetElementCallInfo(0, repeater));
                elementFactory.ValidateRecycleElementCalls();
                Verify.AreEqual(item1, repeater.TryGetElement(0));

                data.RemoveAt(0);
                repeater.UpdateLayout();

                dataSource.ValidateGetAtCalls();
                dataSource.ValidateGetSizeCalls(1); // GetSize calls are cached by ItemsSourceView
                // Whenever we get an element from the view generator, we call HasKeyIndexMapping to see if we should
                // store its unique id or not.
                dataSource.ValidateGetItemIdCalls();
                elementFactory.ValidateGetElementCalls();
                elementFactory.ValidateRecycleElementCalls(new MockElementFactory.RecycleElementCallInfo(item1, repeater));
            });
        }

        [TestMethod] //Issue #1018
        [TestProperty("Ignore", "True")]
        public void CanPinFocusedElements()
        {
            // Setup a grouped repeater scenario with two groups each containing two items.
            var data = new ObservableCollection<ObservableCollection<string>>(Enumerable
                .Range(0, 2)
                .Select(i => new ObservableCollection<string>(Enumerable
                    .Range(0, 2)
                    .Select(j => string.Format("Item #{0}.{1}", i, j)))));
            List<ContentControl>[] itemElements = null;
            ItemsRepeater[] innerRepeaters = null;
            List<StackPanel> groupElements = null;
            ItemsRepeater rootRepeater = null;
            var gotFocus = new ManualResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                itemElements = new[] {
                    Enumerable.Range(0, 2).Select(i => new ContentControl()).ToList(),
                    Enumerable.Range(0, 2).Select(i => new ContentControl()).ToList()
                };

                itemElements[0][0].GotFocus += delegate { gotFocus.Set(); };

                innerRepeaters = Enumerable.Range(0, 2).Select(i => CreateRepeater(
                    MockItemsSource.CreateDataSource(data[i], supportsUniqueIds: false),
                    MockElementFactory.CreateElementFactory(itemElements[i]))).ToArray();

                groupElements = Enumerable.Range(0, 2).Select(i =>
                {
                    var panel = new StackPanel();
                    panel.Children.Add(new ContentControl());
                    panel.Children.Add(innerRepeaters[i]);
                    return panel;
                }).ToList();

                rootRepeater = CreateRepeater(
                   MockItemsSource.CreateDataSource(data, supportsUniqueIds: false),
                   MockElementFactory.CreateElementFactory(groupElements));
                Content = rootRepeater;
                rootRepeater.UpdateLayout();

                itemElements[0][0].Focus(FocusState.Keyboard);
            });

            Verify.IsTrue(gotFocus.WaitOne(DefaultWaitTimeInMS), "Waiting for focus event on the first element of the first group.");
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Log.Comment("Recycle focused element 0.0 and validate it's still realized because it is pinned.");
                {
                    var ctx = (VirtualizingLayoutContext)innerRepeaters[0].Tag;
                    ctx.RecycleElement(itemElements[0][0]);
                    Verify.AreEqual(0, innerRepeaters[0].GetElementIndex(itemElements[0][0]));
                }

                Log.Comment("Recycle element 0.1 and validate it's no longer realized because it is not pinned.");
                {
                    var ctx = (VirtualizingLayoutContext)innerRepeaters[0].Tag;
                    ctx.RecycleElement(itemElements[0][1]);
                    Verify.AreEqual(-1, innerRepeaters[0].GetElementIndex(itemElements[0][1]));
                }

                Log.Comment("Recycle group 0 and validate it's still realized because one of its items is pinned.");
                {
                    var ctx = (VirtualizingLayoutContext)rootRepeater.Tag;
                    ctx.RecycleElement(groupElements[0]);
                    Verify.AreEqual(0, rootRepeater.GetElementIndex(groupElements[0]));
                }

                itemElements[1][1].GotFocus += delegate { gotFocus.Set(); };
                itemElements[1][1].Focus(FocusState.Keyboard);
            });

            Verify.IsTrue(gotFocus.WaitOne(DefaultWaitTimeInMS), "Waiting for focus event on the second element of the second group.");
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Log.Comment(@"Move focus to item 1.1 and validate item 0.0 and group 0 are recycled because 
                 the only thing keeping them around is the fact that item 0.0 was focus pinned");
                {
                    ((VirtualizingLayoutContext)rootRepeater.Tag).RecycleElement(groupElements[0]);
                    ((VirtualizingLayoutContext)innerRepeaters[0].Tag).RecycleElement(itemElements[0][0]);

                    Verify.AreEqual(-1, rootRepeater.GetElementIndex(groupElements[0]));
                    Verify.AreEqual(-1, innerRepeaters[0].GetElementIndex(itemElements[0][0]));
                    Verify.AreEqual(1, innerRepeaters[0].GetElementIndex(itemElements[1][1]));
                }

                Log.Comment(@"Delete item 1.1 from the data. This will force the element to get recycled even if it's pinned.");
                {
                    data[1].RemoveAt(1);
                    rootRepeater.UpdateLayout();

                    Verify.AreEqual(-1, innerRepeaters[1].GetElementIndex(itemElements[1][1]));
                }
            });
        }

        [TestMethod] //Issue 1018
        [TestProperty("Ignore", "True")]
        public void CanReuseElementsDuringUniqueIdReset()
        {
            var data = new WinRTCollection(Enumerable.Range(0, 2).Select(i => string.Format("Item #{0}", i)));
            List<UIElement> mapping = null;
            ItemsRepeater repeater = null;
            MockElementFactory elementFactory = null;
            ContentControl focusedElement = null;

            RunOnUIThread.Execute(() =>
            {
                mapping = new List<UIElement> { new ContentControl(), new ContentControl() };
                repeater = CreateRepeater(
                    MockItemsSource.CreateDataSource(data, supportsUniqueIds: true),
                    MockElementFactory.CreateElementFactory(mapping));
                elementFactory = (MockElementFactory)repeater.ItemTemplate;

                Content = repeater;
                repeater.UpdateLayout();

                focusedElement = (ContentControl)repeater.TryGetElement(1);
                focusedElement.Focus(FocusState.Keyboard);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                elementFactory.ValidateGetElementCalls(
                new MockElementFactory.GetElementCallInfo(0, repeater),
                new MockElementFactory.GetElementCallInfo(1, repeater));
                elementFactory.ValidateRecycleElementCalls();

                data.ResetWith(new[] { data[0], "New item" });

                Verify.AreEqual(0, repeater.GetElementIndex(mapping[0]));
                Verify.AreEqual(1, repeater.GetElementIndex(mapping[1]));
                Verify.IsNull(repeater.TryGetElement(0));
                Verify.IsNull(repeater.TryGetElement(1));

                elementFactory.ValidateGetElementCalls(/* GetElement should not be called */);
                elementFactory.ValidateRecycleElementCalls(/* RecycleElement should not be called */);

                mapping[1] = new ContentControl(); // For "New Item" 

                repeater.UpdateLayout();

                Verify.AreEqual(0, repeater.GetElementIndex(mapping[0]));
                Verify.AreEqual(1, repeater.GetElementIndex(mapping[1]));
                Verify.AreEqual(mapping[0], repeater.TryGetElement(0));
                Verify.AreEqual(mapping[1], repeater.TryGetElement(1));

                elementFactory.ValidateGetElementCalls(
                    new MockElementFactory.GetElementCallInfo(1, repeater));
                elementFactory.ValidateRecycleElementCalls(
                    new MockElementFactory.RecycleElementCallInfo(focusedElement, repeater));

                // If the focused element survived the reset, we will keep focus on it. If not, we 
                // try to find one based on the index. In this case, the focused element (index 1) 
                // got recycled, and we still have index 1 after the stable reset, so the new index 1 
                // will get focused. Note that recycling the elements to view generator in the case of
                // stable reset happens during the arrange, so by that time we will have pulled elements
                // from the stable reset pool and maybe created some new elements as well.
                int index = repeater.GetElementIndex(focusedElement);
                Log.Comment("focused index " + index);
                Verify.AreEqual(mapping[1], FocusManager.GetFocusedElement(repeater.XamlRoot));
            });
        }

        [TestMethod]
        public void CanChangeFocusAfterUniqueIdReset()
        {
            var data = new WinRTCollection(Enumerable.Range(0, 2).Select(i => string.Format("Item #{0}", i)));
            object dataSource = null;
            RunOnUIThread.Execute(() => dataSource = MockItemsSource.CreateDataSource(data, supportsUniqueIds: true));
            ItemsRepeater repeater = SetupRepeater(dataSource);
            Control focusedElement = null;

            RunOnUIThread.Execute(() =>
            {
                focusedElement = (Control)repeater.TryGetElement(0);
                focusedElement.Focus(FocusState.Keyboard);
            });

            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                data.Reset();
            });

            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                // Still focused.
                Verify.AreEqual(focusedElement, FocusManager.GetFocusedElement(repeater.XamlRoot));

                // Change focused element.
                focusedElement = (Control)repeater.TryGetElement(1);
                focusedElement.Focus(FocusState.Keyboard);
            });

            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                // Focus is on the new element.
                Verify.AreEqual(focusedElement, FocusManager.GetFocusedElement(repeater.XamlRoot));
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the correct items are generated when invoking StartBringIntoView for a disconnected item.")]
        public void ValidateBringIntoViewOperations()
        {
            ValidateBringIntoViewOperations(0.0 /*cacheLengths*/);
            ValidateBringIntoViewOperations(2.0 /*cacheLengths*/);
        }

        private void ValidateBringIntoViewOperations(double cacheLengths)
        {
            Log.Comment("\r\nValidateBringIntoViewOperations cacheLengths: " + cacheLengths);

            string strRealizedItemsIndices = null;
            List<int> realizedItemsIndices = null;
            CustomItemsSource dataSource = null;
            RunOnUIThread.Execute(() => dataSource = new CustomItemsSource(Enumerable.Range(0, 200).ToList()));

            StackLayout layout = null;
            RunOnUIThread.Execute(() => layout = new StackLayout());
            ItemsRepeater itemsRepeater = SetupRepeater(null, layout, @"<TextBlock Text='{Binding}' Height='24'/>", out ScrollViewer scrollViewer);

            RunOnUIThread.Execute(() =>
            {
                realizedItemsIndices = new List<int>();

                itemsRepeater.ElementPrepared += (sender, args) =>
                {
                    realizedItemsIndices.Add(args.Index);
                };

                itemsRepeater.ElementClearing += (sender, args) =>
                {
                    int index = sender.GetElementIndex(args.Element);
                    realizedItemsIndices.Remove(index);
                };

                itemsRepeater.HorizontalCacheLength = cacheLengths;
                itemsRepeater.VerticalCacheLength = cacheLengths;
                itemsRepeater.ItemsSource = dataSource;
            });

            // The viewport size being 200px and realization window increase being 40px per measure pass,
            // make sure there are 2.5 x cacheLengths passes to land on the final realized items.
            // cacheLengths: number of viewports constituting the pre-fetch buffer, once completely built. 
            //               Half of it is before the current viewport, and half after.
            // viewport: 200px
            // cacheIncrement: 40px (buffer increment per measure pass on each side)
            // Measure passes needed to fill the pre-fetch buffer: viewport / cacheIncrement / 2 x cacheLengths = 2.5 x cacheLengths

            IdleSynchronizer.Wait();
            strRealizedItemsIndices = LogRealizedIndices(realizedItemsIndices, (int)(2.5 * cacheLengths + 1));
            Verify.AreEqual(
                cacheLengths == 0 ? " 0 1 2 3 4 5 6 7 8 9" : " 0 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17",
                strRealizedItemsIndices);

            StartBringIndexIntoView(itemsRepeater, scrollViewer, index: 99);
            strRealizedItemsIndices = LogRealizedIndices(realizedItemsIndices, (int)(2.5 * cacheLengths + 1));
            Verify.AreEqual(
                cacheLengths == 0 ? " 90 91 92 93 94 95 96 97 98 99 100" : " 82 83 84 85 86 87 88 89 90 91 92 93 94 95 96 97 98 99 100 101 102 103 104 105 106 107 108 109",
                strRealizedItemsIndices);

            StartBringIndexIntoView(itemsRepeater, scrollViewer, index: 199);
            strRealizedItemsIndices = LogRealizedIndices(realizedItemsIndices, (int)(2.5 * cacheLengths + 1));
            Verify.AreEqual(
                cacheLengths == 0 ? " 190 191 192 193 194 195 196 197 198 199" : " 182 183 184 185 186 187 188 189 190 191 192 193 194 195 196 197 198 199",
                strRealizedItemsIndices);

            StartBringIndexIntoView(itemsRepeater, scrollViewer, index: 49);
            strRealizedItemsIndices = LogRealizedIndices(realizedItemsIndices, (int)(2.5 * cacheLengths + 1));
            Verify.AreEqual(
                cacheLengths == 0 ? " 48 49 50 51 52 53 54 55 56 57 58" : " 39 40 41 42 43 44 45 46 47 48 49 50 51 52 53 54 55 56 57 58 59 60 61 62 63 64 65 66",
                strRealizedItemsIndices);

            StartBringIndexIntoView(itemsRepeater, scrollViewer, index: 0);
            strRealizedItemsIndices = LogRealizedIndices(realizedItemsIndices, (int)(2.5 * cacheLengths + 1));
            Verify.AreEqual(
                cacheLengths == 0 ? " 0 1 2 3 4 5 6 7 8 9" : " 0 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17",
                strRealizedItemsIndices);
        }

        // Brings the item into view, and waits until the ScrollViewer has moved there. It moves asynchronously, which can take
        // longer than it takes the app to become idle.
        private void StartBringIndexIntoView(ItemsRepeater itemsRepeater, ScrollViewer scrollViewer, int index)
        {
            var viewChanged = new AutoResetEvent(false);
            EventHandler<ScrollViewerViewChangedEventArgs> onViewChanged = (sender, args) =>
            {
                if (!args.IsIntermediate)
                {
                    viewChanged.Set();
                }
            };

            RunOnUIThread.Execute(() =>
            {
                scrollViewer.ViewChanged += onViewChanged;

                Log.Comment("\r\nItemsRepeater.GetOrCreateElement(" + index + ")");
                var item = itemsRepeater.GetOrCreateElement(index);

                // Make sure the newly created item is measured so that its size is 
                // identified and can be used to bring it entirely into view.
                Log.Comment("UIElement.UpdateLayout()");
                item.UpdateLayout();

                Log.Comment("UIElement.StartBringIntoView()");
                item.StartBringIntoView();
            });

            bool hasViewChanged = viewChanged.WaitOne(DefaultWaitTimeInMS);
            RunOnUIThread.Execute(() => scrollViewer.ViewChanged -= onViewChanged);
            viewChanged.Dispose();
            Verify.IsTrue(hasViewChanged, "The ScrollViewer must scroll to the item.");

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var item = (FrameworkElement)itemsRepeater.TryGetElement(index);
                Verify.IsNotNull(item, "The item must be realized.");
                double top = item.TransformToVisual(scrollViewer).TransformPoint(new Point(0, 0)).Y;
                Verify.IsTrue(top >= -0.5 && top + item.ActualHeight <= scrollViewer.ViewportHeight + 0.5, "The item must be entirely in view.");
            });
        }

        private string LogRealizedIndices(List<int> realizedItemsIndices, int ticks)
        {
            string strRealizedItemsIndices = null;

            do
            {
                RunOnUIThread.Execute(() =>
                {
                    strRealizedItemsIndices = string.Empty;

                    // In index order. The order they are realized in depends on whether the ScrollViewer changes its view before
                    // or after the next frame, when the repeater stops using the requested item as its anchor.
                    foreach (int i in realizedItemsIndices.OrderBy(i => i))
                    {
                        strRealizedItemsIndices += " " + i;
                    }

                    Log.Comment("Realized indices:" + strRealizedItemsIndices);
                });

                ticks--;
                CompositionPropertySpy.SynchronouslyTickUIThread(1);
            }
            while (ticks >= 0);

            return strRealizedItemsIndices;
        }

        [TestMethod]
        public void ValidateElementEvents()
        {
            CustomItemsSource dataSource = null;
            RunOnUIThread.Execute(() => dataSource = new CustomItemsSource(Enumerable.Range(0, 10).ToList()));

            var repeater = SetupRepeater(dataSource);

            RunOnUIThread.Execute(() =>
            {
                List<int> preparedIndices = new List<int>();
                List<int> clearedIndices = new List<int>();
                List<KeyValuePair<int, int>> changedIndices = new List<KeyValuePair<int, int>>();

                repeater.ElementPrepared += (sender, args) =>
                {
                    preparedIndices.Add(args.Index);
                };

                repeater.ElementClearing += (sender, args) =>
                {
                    clearedIndices.Add(sender.GetElementIndex(args.Element));
                };

                repeater.ElementIndexChanged += (sender, args) =>
                {
                    changedIndices.Add(new KeyValuePair<int, int>(args.OldIndex, args.NewIndex));
                };

                Log.Comment("Insert in realized range: Inserting 1 item at index 1");
                dataSource.Insert(index: 1, count: 1, reset: false);
                repeater.UpdateLayout();

                Verify.AreEqual(1, preparedIndices.Count);
                Verify.AreEqual(1, preparedIndices[0]);
                Verify.AreEqual(2, changedIndices.Count);
                Verify.IsTrue(changedIndices.Contains(new KeyValuePair<int, int>(1, 2)));
                Verify.IsTrue(changedIndices.Contains(new KeyValuePair<int, int>(2, 3)));
                Verify.AreEqual(1, clearedIndices.Count);
                Verify.AreEqual(3, clearedIndices[0]);

                preparedIndices.Clear();
                clearedIndices.Clear();
                changedIndices.Clear();

                Log.Comment("Remove in realized range: Removing 1 item at index 0");
                dataSource.Remove(index: 0, count: 1, reset: false);
                repeater.UpdateLayout();
                Verify.AreEqual(1, clearedIndices.Count);
                Verify.AreEqual(0, clearedIndices[0]);
                Verify.AreEqual(1, preparedIndices.Count);
                Verify.AreEqual(2, preparedIndices[0]);
                Verify.AreEqual(2, changedIndices.Count);
                Verify.IsTrue(changedIndices.Contains(new KeyValuePair<int, int>(1, 0)));
                Verify.IsTrue(changedIndices.Contains(new KeyValuePair<int, int>(2, 1)));
            });
        }

        // Validate new items get generated when existing ones are removed from the top.
        [TestMethod]
        public void ValidateElementCreationUponRemovals()
        {
            CustomItemsSource dataSource = null;
            List<int> preparedIndices = null;

            RunOnUIThread.Execute(() => dataSource = new CustomItemsSource(Enumerable.Range(0, 20).ToList()));

            var itemsRepeater = SetupRepeater(dataSource, @"<TextBlock Text='{Binding}' Height='24'/>");

            RunOnUIThread.Execute(() =>
            {
                itemsRepeater.VerticalCacheLength = 2.0;
            });

            // The viewport size being 200px and realization window increase being 40px per measure pass,
            // make sure there are 2.5 x cacheLengths passes to land on the final realized items.
            // cacheLengths: number of viewports constituting the pre-fetch buffer, once completely built. 
            //               Half of it is before the current viewport, and half after.
            // viewport: 200px
            // cacheIncrement: 40px (buffer increment per measure pass on each side)
            // Measure passes needed to fill the pre-fetch buffer: viewport / cacheIncrement / 2 x cacheLengths = 2.5 x cacheLengths
            Log.Comment("Letting the item cache grow to the VerticalCacheLength value.");
            CompositionPropertySpy.SynchronouslyTickUIThread(6);

            RunOnUIThread.Execute(() =>
            {
                preparedIndices = new List<int>();

                itemsRepeater.ElementPrepared += (sender, args) =>
                {
                    Log.Comment("ElementPrepared - Index={0}.", args.Index);
                    preparedIndices.Add(args.Index);
                };
            });

            for (int iteration = 1; iteration <= 16; iteration++)
            {
                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Removing top item at index 0.");
                    dataSource.Remove(index: 0, count: 1, reset: false);
                });

                IdleSynchronizer.Wait();
            }

            RunOnUIThread.Execute(() =>
            {
                // Removal of top items is expected to cause new item generation.
                Log.Comment("Final preparedIndices.Count={0}.", preparedIndices.Count);
                Verify.IsGreaterThan(preparedIndices.Count, 0);
            });
        }

        [TestMethod]
        public void ValidateElementIndexChangedEventOnStableReset()
        {
            CustomItemsSource dataSource = null;
            RunOnUIThread.Execute(() => dataSource = new CustomItemsSourceWithUniqueId(Enumerable.Range(0, 10).ToList()));

            var repeater = SetupRepeater(dataSource);

            RunOnUIThread.Execute(() =>
            {
                List<int> preparedIndices = new List<int>();
                List<int> clearedIndices = new List<int>();
                List<KeyValuePair<int, int>> changedIndices = new List<KeyValuePair<int, int>>();

                repeater.ElementPrepared += (sender, args) =>
                {
                    preparedIndices.Add(args.Index);
                };

                repeater.ElementClearing += (sender, args) =>
                {
                    clearedIndices.Add(sender.GetElementIndex(args.Element));
                };

                repeater.ElementIndexChanged += (sender, args) =>
                {
                    changedIndices.Add(new KeyValuePair<int, int>(args.OldIndex, args.NewIndex));
                };

                Log.Comment("(UniqueId Reset) Insert in realized range: Inserting 1 item at index 1");
                dataSource.Insert(index: 1, count: 1, reset: true, valueStart: 2000);
                repeater.UpdateLayout();

                Verify.AreEqual(1, preparedIndices.Count);
                Verify.AreEqual(1, preparedIndices[0]);
                Verify.AreEqual(1, changedIndices.Count);
                Verify.IsTrue(changedIndices.Contains(new KeyValuePair<int, int>(1, 2)));
                foreach (var ch in changedIndices)
                {
                    Log.Comment("Changed " + ch.Key + " " + ch.Value);
                }
                Verify.AreEqual(1, clearedIndices.Count);
                Verify.AreEqual(2, clearedIndices[0]);

                preparedIndices.Clear();
                clearedIndices.Clear();
                changedIndices.Clear();

                Log.Comment("(UniqueId Reset) Remove in realized range: Removing 1 item at index 0");
                dataSource.Remove(index: 0, count: 1, reset: true);
                repeater.UpdateLayout();
                Verify.AreEqual(1, clearedIndices.Count);
                Verify.AreEqual(0, clearedIndices[0]);
                foreach (var ch in changedIndices)
                {
                    Log.Comment("Changed " + ch.Key + " " + ch.Value);
                }
                Verify.AreEqual(1, preparedIndices.Count);
                Verify.AreEqual(2, preparedIndices[0]);
                Verify.AreEqual(2, changedIndices.Count);
                Verify.IsTrue(changedIndices.Contains(new KeyValuePair<int, int>(1, 0)));
                Verify.IsTrue(changedIndices.Contains(new KeyValuePair<int, int>(2, 1)));
            });
        }

        [TestMethod]
        public void ValidateGetElementAtCachingForLayout()
        {
            List<int> data = Enumerable.Range(0, 15).ToList();
            ItemsSourceView dataSource = null;
            RunOnUIThread.Execute(() => dataSource = new ItemsSourceView(data));
            ScrollViewer scrollViewer = null;
            var repeater = SetupRepeater(dataSource, null /*layout*/, out scrollViewer);
            bool layoutRan = false;

            RunOnUIThread.Execute(() =>
            {
                var layout = new MockVirtualizingLayout();
                layout.MeasureLayoutFunc = (availableSize, context) =>
                {
                    Verify.AreEqual(15, context.ItemCount);
                    var element0 = context.GetOrCreateElementAt(0);
                    Verify.IsNotNull(element0);
                    var element1 = context.GetOrCreateElementAt(1);
                    Verify.IsNotNull(element1);
                    Verify.AreNotSame(element0, element1);

                    var element1again = context.GetOrCreateElementAt(1);
                    Verify.AreSame(element1, element1again);

                    var element10 = context.GetOrCreateElementAt(10);
                    Verify.IsNotNull(element10);
                    Verify.AreNotSame(element0, element10);
                    Verify.AreNotSame(element1, element10);

                    context.RecycleElement(element1);

                    var element0New = context.GetOrCreateElementAt(0);
                    Verify.AreSame(element0, element0New);

                    context.RecycleElement(element10);
                    context.RecycleElement(element0);

                    layoutRan = true;
                    return new Size(10, 10);
                };

                repeater.Layout = layout;
                repeater.UpdateLayout();
                Verify.IsTrue(layoutRan);
            });

            IdleSynchronizer.Wait();
        }

        // Validate that when we clear containers during panning in flow layouts, we always do it 
        // from the end of the range inwards. This allows us to better track first/last realized indices in 
        // ViewManager. Breaking this can cause a performance regression.
        [TestMethod]
        public void ValidateElementClearingOrderFromFlowLayout()
        {
            ItemsSourceView dataSource = null;
            RunOnUIThread.Execute(() => dataSource = new ItemsSourceView(Enumerable.Range(0, 15).ToList()));
            ScrollViewer scrollViewer = null;
            var repeater = SetupRepeater(dataSource, null /*layout*/, out scrollViewer);
            List<int> clearedIndices = new List<int>();
            var viewChangedEvent = new ManualResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                scrollViewer.ViewChanged += (sender, args) =>
                {
                    if (!args.IsIntermediate)
                    {
                        viewChangedEvent.Set();
                    }
                };

                repeater.Layout = new StackLayout();
                repeater.ElementPrepared += (sender, args) =>
                {
                    ((FrameworkElement)args.Element).Height = 20;
                };
                repeater.UpdateLayout();

                repeater.ElementClearing += (sender, args) =>
                {
                    int index = repeater.GetElementIndex(args.Element);
                    Log.Comment("Clearing.." + index);
                    clearedIndices.Add(index);
                };

                scrollViewer.ChangeView(null, 100.0, null, disableAnimation: true);
            });

            Verify.IsTrue(viewChangedEvent.WaitOne(DefaultWaitTime), "Waiting for ViewChanged.");
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                // Validate order is 0, 1, 2, 3
                for (int i = 0; i < 4; i++)
                {
                    Verify.AreEqual(i, clearedIndices[i]);
                }

                clearedIndices.Clear();
                viewChangedEvent.Reset();
                scrollViewer.ChangeView(null, 0.0, null, disableAnimation: true);
            });

            Verify.IsTrue(viewChangedEvent.WaitOne(DefaultWaitTime), "Waiting for ViewChanged.");
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                // Validate order is backwards 14, 13, 12, 11
                for (int i = 0; i < 4; i++)
                {
                    Verify.AreEqual(14 - i, clearedIndices[i]);
                }
            });
        }

        [TestMethod]
        public void ValidateDataContextDoesNotGetOverwritten()
        {
            const string c_element1DataContext = "Element1_DataContext";

            RunOnUIThread.Execute(() =>
            {
                var data = new List<Button>()
                {
                    new Button()
                    {
                            Content = "Element1_Content",
                            DataContext = c_element1DataContext
                    }
                };

                var elementFactory = new DataAsElementElementFactory();

                var repeater = new ItemsRepeater() {
                    ItemsSource = data,
                    ItemTemplate = elementFactory
                };

                Content = repeater;

                Content.UpdateLayout();

                // Verify that DataContext is still the same
                var firstElement = repeater.TryGetElement(0) as Button;
                var retrievedDataContextItem1 = firstElement.DataContext as string;
                Verify.IsTrue(retrievedDataContextItem1 == c_element1DataContext);

            });
        }

        [TestMethod]
        public void ValidateDataContextGetsPropagated()
        {
            const string c_element1DataContext = "Element1_DataContext";

            RunOnUIThread.Execute(() =>
            {
                var data = new List<Button>()
                {
                    new Button()
                    {
                            Content = "Element1_Content",
                            DataContext = c_element1DataContext
                    }
                };

                var elementFactory = new ElementFromElementElementFactory();

                var repeater = new ItemsRepeater() 
                {
                    ItemsSource = data,
                    ItemTemplate = elementFactory
                };

                Content = repeater;

                Content.UpdateLayout();

                // Verify that DataContext of data has propagated to the container
                var firstElement = repeater.TryGetElement(0) as Button;
                var retrievedDataContextItem1 = firstElement.DataContext as string;
                Verify.IsTrue(data[0] == firstElement.Content);
                Verify.IsTrue(retrievedDataContextItem1 == c_element1DataContext);

            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that focus moves to the adjacent item when focused items are removed with StackLayout (Issue 1018).")]
        public void ValidateFocusMoveOnElementCleared()
        {
            ItemsRepeater repeater = null;
            CustomItemsSource dataSource = null;
            RunOnUIThread.Execute(() =>
            {
                dataSource = new CustomItemsSource(Enumerable.Range(0, 5).ToList());
            });

            repeater = SetupRepeater(dataSource, "<Button Content='{Binding}' Height='10'/>");

            // Each step waits until the item has focus before it removes items, so that the result does not depend on
            // where an earlier test left focus.
            // dataSource: 0 1 2 3 4 
            // Index 0 deleted, focus should be on the new element which has index 0
            FocusItem(repeater, 0);
            RunOnUIThread.Execute(() => { dataSource.Remove(0 /* index */, 1 /* count */, false /* reset*/); });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() => { ValidateCurrentFocus(repeater, 0 /*expectedIndex */, "1" /* expectedContent */); });

            // dataSource: 1 2 3 4 
            // Last element deleted, focus should move to the previous element
            int lastIndex = dataSource.Inner.Count - 1;
            FocusItem(repeater, lastIndex);
            RunOnUIThread.Execute(() => { dataSource.Remove(lastIndex /* index */, 1 /* count */, false /* reset*/); });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() => { ValidateCurrentFocus(repeater, 2 /*expectedIndex */, "3" /* expectedContent */); });

            // dataSource: 1 2 3 
            // Remove multiple elements
            FocusItem(repeater, 0);
            RunOnUIThread.Execute(() => { dataSource.Remove(0 /* index */, 2 /* count */, false /* reset*/); });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() => { ValidateCurrentFocus(repeater, 0 /*expectedIndex */, "3" /* expectedContent */); });
        }

        [TestMethod] //Issue 1018
        // Still ignored: with unique ids, Remove raises Reset, and the elements go to the unique-id reset pool
        // (ViewManager::ClearElementToUniqueIdResetPool), whose focus handling the cleared-index fix does not change.
        [TestProperty("Ignore", "True")]
        public void ValidateFocusMoveOnElementClearedWithUniqueIds()
        {
            ItemsRepeater repeater = null;
            CustomItemsSource dataSource = null;
            RunOnUIThread.Execute(() =>
            {
                dataSource = new CustomItemsSourceWithUniqueId(Enumerable.Range(0, 5).ToList());
            });

            repeater = SetupRepeater(dataSource, "<Button Content='{Binding}' Height='10'/>");

            // dataSource: 0 1 2 3 4 
            // Index 0 deleted, focus should be on the new element which has index 0
            SharedHelpers.RunActionsWithWait(
                new Action[]
                {
                    () => { MoveFocusToIndex(repeater, 0); },
                    () => { dataSource.Remove(0 /* index */, 1 /* count */, true /* reset*/); },
                    () => { ValidateCurrentFocus(repeater, 0 /*expectedIndex */, "1" /* expectedContent */); }
                });

            // dataSource: 1 2 3 4 
            // Last element deleted, focus should move to the previous element
            int lastIndex = dataSource.Inner.Count - 1;
            SharedHelpers.RunActionsWithWait(
                new Action[]
                {
                    () => { MoveFocusToIndex(repeater, lastIndex); },
                    () => { dataSource.Remove(lastIndex /* index */, 1 /* count */, true /* reset*/); },
                    () => { ValidateCurrentFocus(repeater, 2 /*expectedIndex */, "3" /* expectedContent */); }
                });

            // dataSource: 1 2 3 
            // Reset should keep the focused element as long as the unique id matches.
            SharedHelpers.RunActionsWithWait(
                new Action[]
                {
                    () => { MoveFocusToIndex(repeater, 0); },
                    () => { dataSource.Reset(); },
                    () =>
                    {
                        int newIndex = dataSource.Inner.IndexOf(1);
                        ValidateCurrentFocus(repeater, newIndex /*expectedIndex */, "1" /* expectedContent */);
                    }
                });

            // dataSource: 1 2 3 
            // Remove multiple elements
            SharedHelpers.RunActionsWithWait(
                new Action[]
                {
                    () => { MoveFocusToIndex(repeater, 0); },
                    () => { dataSource.Remove(0 /* index */, 2 /* count */, true /* reset*/); },
                    () => { ValidateCurrentFocus(repeater, 0 /*expectedIndex */, "3" /* expectedContent */); }
                });
        }

        [TestMethod]
        // Why does this test work?
        // When the elements get created from the RecyclingElementFactory, we get already "existing" data templates.
        // However, the reason for the crash in #2384 is that those "empty" data templates actually still had their data context
        // If that data context is not null, that means it did not get cleared when the element was recycled, which is the wrong behavior.
        // To check if the clearing is working correctly, we are checking this inside the ElementFactory's RecycleElement function.
        public void ValidateElementClearingClearsDataContext()
        {
            ItemsRepeater repeater = null;
            MockElementFactory elementFactory = null;
            int elementClearingRaisedCount = 0;
            Log.Comment("Initialize ItemsRepeater");
            RunOnUIThread.Execute(() =>
            {
                elementFactory = new MockElementFactory() {
                    GetElementFunc = delegate (int index, UIElement owner) {
                        return new Button() { Content = index };
                           },

                    ClearElementFunc = delegate (UIElement element, UIElement owner) {
                        elementClearingRaisedCount++;
                        Verify.IsNull((element as FrameworkElement).DataContext);
                    }
                };

                repeater = CreateRepeater(Enumerable.Range(0, 100),
                    elementFactory);

                repeater.Layout = new StackLayout();

                Content = repeater;
                repeater.UpdateLayout();

                repeater.ItemsSource = null;

                Log.Comment("Verify ItemsRepeater cleared data contexts correctly");
                Verify.IsTrue(elementClearingRaisedCount > 0, "ItemsRepeater should have cleared some elements");
            });
        }


        private void MoveFocusToIndex(ItemsRepeater repeater, int index)
        {
            var element = repeater.TryGetElement(index) as Control;
            element.Focus(FocusState.Programmatic);
        }

        private void ValidateCurrentFocus(ItemsRepeater repeater, int expectedIndex, string expectedContent)
        {
            var focusedElement = FocusManager.GetFocusedElement(repeater.XamlRoot);
            var currentFocus = focusedElement as ContentControl;
            Log.Comment("Focused element: " + (focusedElement?.GetType().Name ?? "null"));
            Verify.IsNotNull(currentFocus, "A ContentControl has focus.");
            var currentFocusedIndex = repeater.GetElementIndex(currentFocus);
            Log.Comment("expectedIndex: " + expectedIndex + " actual : " + currentFocusedIndex);
            Verify.AreEqual(expectedIndex, currentFocusedIndex);
            Log.Comment("expectedContent: " + expectedContent + " actual : " + currentFocus.Content.ToString());
            Verify.AreEqual(expectedContent, currentFocus.Content.ToString());
        }

        private ItemsRepeater CreateRepeater(object dataSource, object elementFactory)
        {
            var repeater = new ItemsRepeater
            {
                ItemsSource = dataSource,
                ItemTemplate = elementFactory
            };
            repeater.Layout = CreateLayout(repeater);
            return repeater;
        }

        private VirtualizingLayout CreateLayout(ItemsRepeater repeater)
        {
            var layout = new MockVirtualizingLayout();
            var children = new List<UIElement>();

            layout.MeasureLayoutFunc = (availableSize, context) =>
            {
                repeater.Tag = repeater.Tag ?? context;
                children.Clear();
                var itemCount = context.ItemCount;

                for (int i = 0; i < itemCount; ++i)
                {
                    var element = context.GetOrCreateElementAt(i);
                    element.Measure(availableSize);
                    children.Add(element);
                }

                return new Size(10, 10);
            };

            return layout;
        }

        private ItemsRepeater SetupRepeater(object dataSource=null, string itemContent= @"<Button Content='{Binding}' Height='100'/>")
        {
            VirtualizingLayout layout = null;
            RunOnUIThread.Execute(() => layout = new StackLayout());
            ScrollViewer scrollViewer = null;
            return SetupRepeater(dataSource, layout, itemContent, out scrollViewer);
        }

        private ItemsRepeater SetupRepeater(object dataSource, VirtualizingLayout layout, out ScrollViewer scrollViewer)
        {
            return SetupRepeater( dataSource, layout, @"<Button Content='{Binding}' Height='100'/>", out scrollViewer);
        }

        private ItemsRepeater SetupRepeater(object dataSource, VirtualizingLayout layout, string itemContent, out ScrollViewer scrollViewer)
        {
            ItemsRepeater itemsRepeater = null;
            ScrollViewer sv = null;
            RunOnUIThread.Execute(() =>
            {
                var elementFactory = new RecyclingElementFactory();
                elementFactory.RecyclePool = new RecyclePool();
                elementFactory.Templates["Item"] = XamlReader.Load(@"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>" + itemContent + @"</DataTemplate>") as DataTemplate;

                itemsRepeater = new ItemsRepeater()
                {
                    ItemsSource = dataSource,
                    ItemTemplate = elementFactory,
                    Layout = layout,
                    HorizontalCacheLength = 0.0,
                    VerticalCacheLength = 0.0
                };

                sv = new ScrollViewer
                {
                    Content = itemsRepeater
                };

                Content = new ItemsRepeaterScrollHost()
                {
                    Width = 200,
                    Height = 200,
                    ScrollViewer = sv
                };
            });

            IdleSynchronizer.Wait();
            scrollViewer = sv;
            return itemsRepeater;
        }

        // Scenario: focus the first item, scroll far away so it leaves the realized range, then scroll back.
        // Expected: the focused element keeps its index and focus while out of view and the same instance is reused
        //           when it returns.
        // A failure means: keyboard focus could be lost or the focused item re-created when the user scrolls away and
        //                  back.
        [TestMethod]
        [TestProperty("Description", "Verifies that a focused element that scrolls out of the realized range stays pinned (keeps its index and focus) and is reused, not re-prepared, when scrolled back into view.")]
        public void VerifyFocusedElementIsReusedFromPinnedPool()
        {
            var data = new ObservableCollection<string>(Enumerable.Range(0, 100).Select(i => "Item #" + i));
            ScrollViewer scrollViewer = null;
            ItemsRepeater repeater = null;
            Button element0 = null;
            var preparedIndexes = new List<int>();
            var gotFocus = new ManualResetEvent(false);

            StackLayout layout = null;
            RunOnUIThread.Execute(() => layout = new StackLayout());
            repeater = SetupRepeater(data, layout, out scrollViewer);
            RunOnUIThread.Execute(() =>
            {
                element0 = (Button)repeater.TryGetElement(0);
                Verify.IsNotNull(element0);
                element0.GotFocus += delegate { gotFocus.Set(); };
                Verify.IsTrue(element0.Focus(FocusState.Programmatic));
            });
            Verify.IsTrue(gotFocus.WaitOne(DefaultWaitTimeInMS), "Waiting for element 0 to get focus.");
            IdleSynchronizer.Wait();

            ScrollTo(scrollViewer, 5000);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNotNull(repeater.TryGetElement(50), "Item 50 is realized after scrolling.");
                Verify.AreEqual(0, repeater.GetElementIndex(element0), "The focused element is pinned and keeps its index.");
                Verify.AreSame(element0, repeater.TryGetElement(0), "The pinned element is still considered realized.");
                Verify.AreSame(element0, FocusManager.GetFocusedElement(repeater.XamlRoot), "Focus stays on the pinned element.");
                repeater.ElementPrepared += (sender, args) => preparedIndexes.Add(args.Index);
            });

            ScrollTo(scrollViewer, 0);

            RunOnUIThread.Execute(() =>
            {
                Log.Comment("Prepared indexes after scrolling back: " + string.Join(",", preparedIndexes));
                Verify.AreSame(element0, repeater.TryGetElement(0), "The pinned element is reused for index 0.");
                Verify.AreEqual("Item #0", element0.Content);
                Verify.IsFalse(preparedIndexes.Contains(0), "Index 0 is served from the pinned pool, not re-prepared by the element factory.");
                Verify.AreSame(element0, FocusManager.GetFocusedElement(repeater.XamlRoot));
            });
        }

        // Scenario: focus item 90, scroll back to the top, then insert an item before 90 but after the realized items.
        // Expected: only the focused element's index changes (90 to 91, with ElementIndexChanged) and it keeps content
        //           and focus.
        // A failure means: a focused item outside the visible range could end up bound to the wrong data after an
        //                  insert.
        [TestMethod]
        [TestProperty("Description", "Verifies that inserting items after the realized range updates the index of a focused element held in the pinned pool and raises ElementIndexChanged for it.")]
        public void VerifyPinnedElementIndexUpdatesOnInsertOutsideRealizedRange()
        {
            var data = new ObservableCollection<string>(Enumerable.Range(0, 100).Select(i => "Item #" + i));
            ScrollViewer scrollViewer = null;
            ItemsRepeater repeater = null;
            Button element90 = null;
            var indexChanges = new List<Tuple<UIElement, int, int>>();
            var gotFocus = new ManualResetEvent(false);

            StackLayout layout = null;
            RunOnUIThread.Execute(() => layout = new StackLayout());
            repeater = SetupRepeater(data, layout, out scrollViewer);
            ScrollTo(scrollViewer, 9000);

            RunOnUIThread.Execute(() =>
            {
                element90 = (Button)repeater.TryGetElement(90);
                Verify.IsNotNull(element90);
                element90.GotFocus += delegate { gotFocus.Set(); };
                Verify.IsTrue(element90.Focus(FocusState.Programmatic));
            });
            Verify.IsTrue(gotFocus.WaitOne(DefaultWaitTimeInMS), "Waiting for element 90 to get focus.");
            IdleSynchronizer.Wait();

            ScrollTo(scrollViewer, 0);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNotNull(repeater.TryGetElement(0));
                Verify.AreEqual(90, repeater.GetElementIndex(element90), "The focused element is pinned outside the realized range.");

                repeater.ElementIndexChanged += (sender, args) => indexChanges.Add(Tuple.Create(args.Element, args.OldIndex, args.NewIndex));
                data.Insert(50, "Inserted");

                Log.Comment("Index changes: " + string.Join(",", indexChanges.Select(c => $"{c.Item2}->{c.Item3}")));
                Verify.AreEqual(1, indexChanges.Count, "Only the pinned element is affected by an insert after the realized range.");
                Verify.AreSame(element90, indexChanges[0].Item1);
                Verify.AreEqual(90, indexChanges[0].Item2);
                Verify.AreEqual(91, indexChanges[0].Item3);
                Verify.AreEqual(91, repeater.GetElementIndex(element90));
            });

            ScrollTo(scrollViewer, 9100);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreSame(element90, repeater.TryGetElement(91), "The pinned element is reused at its updated index.");
                Verify.AreEqual("Item #90", element90.Content);
                Verify.AreSame(element90, FocusManager.GetFocusedElement(repeater.XamlRoot));
            });
        }

        // Scenario: focus a realized element, remove an item, replace the first one, lay out, then insert ahead of it.
        // Expected: every realized element, the focused one included, shows the item at its index, and focus stays.
        [TestMethod]
        [TestProperty("Description", "Verifies a focused element and the other realized elements move with their items on an insert after a remove and a replace.")]
        public void VerifyFocusedElementKeepsItsItemAcrossRemoveReplaceAndInsert()
        {
            // Few enough items that all are realized, so laying out the replacement creates no other element.
            var data = new ObservableCollection<string>(Enumerable.Range(0, 5).Select(i => "Item #" + i));
            ItemsRepeater repeater = null;
            Button focused = null;
            var gotFocus = new ManualResetEvent(false);

            StackLayout layout = null;
            RunOnUIThread.Execute(() => layout = new StackLayout());
            repeater = SetupRepeater(data, layout, @"<Button Content='{Binding}' Height='30'/>", out _);
            RunOnUIThread.Execute(() =>
            {
                focused = (Button)repeater.TryGetElement(2);
                Verify.IsNotNull(focused);
                focused.GotFocus += delegate { gotFocus.Set(); };
                Verify.IsTrue(focused.Focus(FocusState.Programmatic));
            });
            Verify.IsTrue(gotFocus.WaitOne(DefaultWaitTimeInMS), "Waiting for element 2 to get focus.");
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                data.RemoveAt(4);
                data[0] = "Replaced";
                repeater.UpdateLayout();
                data.Insert(1, "Inserted");
                repeater.UpdateLayout();

                var realized = 0;
                for (var i = 0; i < data.Count; i++)
                {
                    if (repeater.TryGetElement(i) is Button element)
                    {
                        realized++;
                        Verify.AreEqual(data[i], element.Content, $"Element {i} shows item {i}.");
                    }
                }
                Verify.AreEqual(data.Count, realized, "Every item is realized.");
                Verify.AreSame(focused, repeater.TryGetElement(3), "The focused element moved with its item.");
                Verify.AreEqual("Item #2", focused.Content);
                Verify.AreSame(focused, FocusManager.GetFocusedElement(repeater.XamlRoot));
            });
        }

        // Scenario: focus a Button item and remove it from the source (also for the first and last items).
        // Expected: focus moves to the next realized item, or to the previous one when the last item was removed.
        // A failure means: focus recovery used the wrong index for the removed element and jumped to another item.
        [TestMethod]
        [TestProperty("Description", "Verifies that removing the focused item moves focus to the next realized item, or to the previous one when the last item is removed.")]
        public void VerifyFocusMovesToAdjacentItemWhenFocusedItemRemoved()
        {
            VerifyFocusMoveOnRemoval(itemTemplate: "<Button Content='{Binding}' Height='30'/>");
        }

        // Scenario: same as the previous test with non-Control item containers whose child Button has focus.
        // Expected: focus moves to the Button inside the adjacent item.
        // A failure means: focus recovery did not look for a focusable descendant of the adjacent item.
        [TestMethod]
        [TestProperty("Description", "Same as VerifyFocusMovesToAdjacentItemWhenFocusedItemRemoved when item containers are not Controls: focus moves to a focusable descendant of the adjacent item.")]
        public void VerifyFocusMovesToAdjacentItemDescendantWhenFocusedItemRemoved()
        {
            VerifyFocusMoveOnRemoval(itemTemplate: "<StackPanel Height='30'><Button Content='{Binding}'/></StackPanel>");
        }

        private void VerifyFocusMoveOnRemoval(string itemTemplate)
        {
            var data = new ObservableCollection<string>(Enumerable.Range(0, 5).Select(i => "Item #" + i));
            ItemsRepeater repeater = null;

            RunOnUIThread.Execute(() =>
            {
                repeater = new ItemsRepeater() {
                    ItemsSource = data,
                    ItemTemplate = XamlReader.Load(@"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>" + itemTemplate + @"</DataTemplate>"),
                    VerticalAlignment = VerticalAlignment.Top
                };
                Content = repeater;
                Content.UpdateLayout();
            });

            // Remove a middle item: the item that follows it takes its index and receives focus.
            FocusItem(repeater, 2);
            RemoveAndLogFocus(repeater, data, 2);
            IdleSynchronizer.Wait();
            VerifyFocusedItem(repeater, expectedIndex: 2, expectedContent: "Item #3");

            // Remove the first item: the next item receives focus.
            FocusItem(repeater, 0);
            RemoveAndLogFocus(repeater, data, 0);
            IdleSynchronizer.Wait();
            VerifyFocusedItem(repeater, expectedIndex: 0, expectedContent: "Item #1");

            // data: 1 3 4. Remove the last item: there is no next item, so the previous item receives focus.
            FocusItem(repeater, 2);
            RemoveAndLogFocus(repeater, data, 2);
            IdleSynchronizer.Wait();
            VerifyFocusedItem(repeater, expectedIndex: 1, expectedContent: "Item #3");
        }

        // Removes an item and logs the focused element synchronously after the removal and after the UI thread idles,
        // to distinguish the ItemsRepeater focus move from later framework focus changes.
        private void RemoveAndLogFocus(ItemsRepeater repeater, ObservableCollection<string> data, int index)
        {
            RunOnUIThread.Execute(() =>
            {
                data.RemoveAt(index);
                var focused = FocusManager.GetFocusedElement(repeater.XamlRoot);
                Log.Comment($"Focused synchronously after RemoveAt({index}): {focused?.GetType().Name} '{(focused as ContentControl)?.Content}' FocusState={(focused as Control)?.FocusState}");
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                var focused = FocusManager.GetFocusedElement(repeater.XamlRoot);
                Log.Comment($"Focused after idle: {focused?.GetType().Name} '{(focused as ContentControl)?.Content}' FocusState={(focused as Control)?.FocusState}");
            });
        }

        private void FocusItem(ItemsRepeater repeater, int index)
        {
            var gotFocus = new ManualResetEvent(false);
            RunOnUIThread.Execute(() =>
            {
                var target = GetFocusableControl(repeater.TryGetElement(index));
                if (FocusManager.GetFocusedElement(repeater.XamlRoot) == target)
                {
                    gotFocus.Set();
                }
                else
                {
                    target.GotFocus += delegate { gotFocus.Set(); };
                    Verify.IsTrue(target.Focus(FocusState.Programmatic));
                }
            });
            Verify.IsTrue(gotFocus.WaitOne(DefaultWaitTimeInMS), $"Waiting for item {index} to get focus.");
            IdleSynchronizer.Wait();
        }

        private void VerifyFocusedItem(ItemsRepeater repeater, int expectedIndex, string expectedContent)
        {
            RunOnUIThread.Execute(() =>
            {
                var focused = FocusManager.GetFocusedElement(repeater.XamlRoot) as DependencyObject;
                Log.Comment($"Focused element: {focused?.GetType().Name} '{(focused as ContentControl)?.Content}'");
                Verify.IsTrue(focused is Button, "A Button inside the repeater is expected to be focused.");

                // Walk up to the repeater's direct child to find the item index.
                UIElement container = focused as UIElement;
                while (container != null && VisualTreeHelper.GetParent(container) != repeater)
                {
                    container = VisualTreeHelper.GetParent(container) as UIElement;
                }

                Verify.IsNotNull(container, "The focused element is inside the repeater.");
                Verify.AreEqual(expectedIndex, repeater.GetElementIndex(container));
                Verify.AreEqual(expectedContent, ((Button)focused).Content);
            });
        }

        private static Control GetFocusableControl(UIElement element)
        {
            if (element is Control control)
            {
                return control;
            }
            return (Control)FocusManager.FindFirstFocusableElement(element);
        }

        private void ScrollTo(ScrollViewer scrollViewer, double verticalOffset)
        {
            var viewChanged = new ManualResetEvent(false);
            RunOnUIThread.Execute(() =>
            {
                if (scrollViewer.VerticalOffset == verticalOffset)
                {
                    viewChanged.Set();
                    return;
                }

                scrollViewer.ViewChanged += OnViewChanged;
                Verify.IsTrue(scrollViewer.ChangeView(null, verticalOffset, null, disableAnimation: true));

                void OnViewChanged(object sender, ScrollViewerViewChangedEventArgs args)
                {
                    if (!args.IsIntermediate)
                    {
                        scrollViewer.ViewChanged -= OnViewChanged;
                        viewChanged.Set();
                    }
                }
            });
            Verify.IsTrue(viewChanged.WaitOne(DefaultWaitTimeInMS), $"Waiting for ViewChanged to offset {verticalOffset}.");
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() => Verify.AreEqual(verticalOffset, scrollViewer.VerticalOffset));
        }

        // Scenario: raise Replace notifications with an empty old-items or new-items list from a custom data source.
        // Expected: each notification is rejected with E_FAIL and the realized elements are left untouched.
        // A failure means: malformed data source notifications could corrupt the repeater's element bookkeeping.
        [TestMethod]
        [TestProperty("Description", "Verifies that Replace notifications with an empty old or new item list are rejected with E_FAIL and leave realized elements untouched.")]
        public void VerifyInvalidReplaceNotificationsThrow()
        {
            RunOnUIThread.Execute(() =>
            {
                var dataSource = new RawNotificationItemsSource(Enumerable.Range(0, 10).ToList());
                var repeater = new ItemsRepeater() {
                    ItemsSource = dataSource,
                    ItemTemplate = XamlReader.Load(@"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><TextBlock Text='{Binding}' Height='20'/></DataTemplate>"),
                    VerticalAlignment = VerticalAlignment.Top
                };
                Content = repeater;
                Content.UpdateLayout();

                var elements = Enumerable.Range(0, 10).Select(i => repeater.TryGetElement(i)).ToList();
                int notifications = 0;
                repeater.ElementIndexChanged += delegate { notifications++; };
                repeater.ElementClearing += delegate { notifications++; };

                Log.Comment("Replace with OldItems.Count == 0.");
                Verify.AreEqual(E_FAIL, CaptureHResult(() => dataSource.RaiseReplace(index: 2, oldCount: 0, newCount: 1)));

                Log.Comment("Replace with NewItems.Count == 0.");
                Verify.AreEqual(E_FAIL, CaptureHResult(() => dataSource.RaiseReplace(index: 2, oldCount: 1, newCount: 0)));

                Verify.AreEqual(0, notifications, "Rejected notifications do not touch realized elements.");
                for (int i = 0; i < 10; i++)
                {
                    Verify.AreSame(elements[i], repeater.TryGetElement(i));
                    Verify.AreEqual(i, repeater.GetElementIndex(elements[i]));
                }

                Content = null;
            });
        }

        // Scenario: with StackLayout and UniformGridLayout, replace item 1, then insert an item at 5, twice.
        // Expected: after each change every realized element has a unique index and shows the item at that index.
        // A failure means: an equal-count Replace on a virtualizing layout dropped the realized index range, so the
        //                  next realization narrowed it and a later insert skipped renumbering held elements.
        [TestMethod]
        [TestProperty("Description", "Verifies that an equal-count Replace followed by an Add keeps element indices correct with StackLayout and UniformGridLayout.")]
        public void VerifyReplaceFollowedByInsertKeepsElementIndices()
        {
            foreach (string layoutName in new[] { "StackLayout", "UniformGridLayout" })
            {
                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Layout: " + layoutName);
                    var data = new ObservableCollection<string>(Enumerable.Range(0, 10).Select(i => "Item #" + i));
                    var repeater = CreateTextRepeater(data, CreateSequenceLayout(layoutName));
                    Content = repeater;
                    Content.UpdateLayout();
                    VerifyElementMapping(repeater, data, "initial");

                    data[1] = "Replaced";
                    Content.UpdateLayout();
                    VerifyElementMapping(repeater, data, "after replacing item 1");

                    data.Insert(5, "Inserted");
                    Content.UpdateLayout();
                    VerifyElementMapping(repeater, data, "after inserting at 5");

                    data[1] = "Replaced again";
                    Content.UpdateLayout();
                    VerifyElementMapping(repeater, data, "after replacing item 1 again");

                    data.Insert(5, "Inserted again");
                    Content.UpdateLayout();
                    VerifyElementMapping(repeater, data, "after inserting at 5 again");

                    Content = null;
                });
            }
        }

        // Scenario: seeded random sequences of single replaces, range replaces, inserts and (with the non-virtualizing
        //           layout) removes, with built-in virtualizing layouts and a non-virtualizing layout.
        // Expected: after every change each realized element has a unique index and shows the item at that index, and,
        //           with the non-virtualizing layout, whose elements ItemsRepeater clears itself, ElementIndexChanged
        //           handlers can look the element up by its new index.
        // A failure means: a collection change sequence leaves stale or duplicated element indices.
        [TestMethod]
        [TestProperty("Description", "Verifies element indices and contents stay correct across random collection change sequences for several layouts.")]
        public void VerifyCollectionChangeSequencesKeepElementMapping()
        {
            foreach (string layoutName in new[] { "StackLayout", "UniformGridLayout", "NonVirtualStackLayout" })
            {
                foreach (int seed in new[] { 1, 2, 3 })
                {
                    RunOnUIThread.Execute(() =>
                    {
                        Log.Comment($"Layout: {layoutName}, seed: {seed}");
                        var random = new Random(seed);
                        int nextValue = 0;
                        var data = new RangeReplaceCollection<string>(Enumerable.Range(0, 8).Select(i => "v" + nextValue++));
                        var repeater = CreateTextRepeater(data, CreateSequenceLayout(layoutName));
                        bool checkIndexChangedLookups = layoutName == "NonVirtualStackLayout";
                        // Remove followed by forced realizations and an insert is a known, separate virtualizing
                        // layout issue (GH #12496), so virtualizing layouts only get replaces and inserts here.
                        bool allowRemove = layoutName == "NonVirtualStackLayout";
                        var lookupFailures = new List<string>();
                        repeater.ElementIndexChanged += (sender, args) =>
                        {
                            if (checkIndexChangedLookups && repeater.TryGetElement(args.NewIndex) != args.Element)
                            {
                                lookupFailures.Add($"TryGetElement({args.NewIndex}) did not return the element moved from {args.OldIndex}");
                            }
                        };
                        Content = repeater;
                        Content.UpdateLayout();

                        for (int step = 0; step < 40; step++)
                        {
                            string operation;
                            int op = random.Next(4);
                            if (op == 0)
                            {
                                int index = random.Next(data.Count);
                                operation = $"data[{index}] = v{nextValue}";
                                data[index] = "v" + nextValue++;
                            }
                            else if (op == 1)
                            {
                                int index = random.Next(data.Count);
                                int oldCount = random.Next(1, Math.Min(3, data.Count - index) + 1);
                                int newCount = random.Next(1, 4);
                                if (data.Count - oldCount + newCount > 14)
                                {
                                    newCount = 1;
                                }
                                if (!allowRemove)
                                {
                                    // A count-changing Replace with a virtualizing layout, followed by inserts, breaks
                                    // the element mapping on main as well (StackLayout and UniformGridLayout seed 3), the
                                    // same Remove-like class as GH #12496; this fix does not change that path.
                                    newCount = oldCount;
                                }
                                var newItems = Enumerable.Range(0, newCount).Select(i => "v" + nextValue++).ToList();
                                operation = $"ReplaceRange({index}, {oldCount}, {newCount})";
                                data.ReplaceRange(index, oldCount, newItems);
                            }
                            else if (op == 2 && data.Count < 14)
                            {
                                int index = random.Next(data.Count + 1);
                                operation = $"Insert({index})";
                                data.Insert(index, "v" + nextValue++);
                            }
                            else if (allowRemove && data.Count > 1)
                            {
                                int index = random.Next(data.Count);
                                operation = $"RemoveAt({index})";
                                data.RemoveAt(index);
                            }
                            else
                            {
                                operation = "no-op";
                            }

                            Content.UpdateLayout();
                            string context = $"{layoutName} seed {seed} step {step} {operation} [{string.Join(",", data)}]";
                            Verify.AreEqual(0, lookupFailures.Count, context + ": " + string.Join("; ", lookupFailures));
                            VerifyElementMapping(repeater, data, context);
                        }

                        Content = null;
                    });
                }
            }
        }

        // Scenario: a non-virtualizing layout stops realizing the focused item 2, which keeps its element in the pinned
        //           pool; item 2 is then replaced while a transition provider animates removals.
        // Expected: the Replace handling leaves the pinned element to the pinned pool: it is not cleared or sent to the
        //           remove animator, and the other items keep their elements.
        // A failure means: a pinned-pool element was cleared like a layout-held one (ownership assert, double recycle).
        [TestMethod]
        [TestProperty("Description", "Verifies that replacing the item of an element held in the pinned pool does not clear it through the remove animator.")]
        public void VerifyReplacingItemOfPinnedElementWithRemoveTransition()
        {
            var data = new ObservableCollection<string>(Enumerable.Range(0, 5).Select(i => "Item #" + i));
            ItemsRepeater repeater = null;
            MockNonVirtualizingLayout layout = null;
            int skippedIndex = -1;
            Button element2 = null;
            int element2Clearings = 0;
            var gotFocus = new ManualResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                layout = new MockNonVirtualizingLayout() {
                    MeasureLayoutFunc = (availableSize, context) =>
                    {
                        double height = 0;
                        for (int i = 0; i < context.Children.Count; i++)
                        {
                            if (i != skippedIndex)
                            {
                                var element = context.Children[i];
                                element.Measure(availableSize);
                                height += element.DesiredSize.Height;
                            }
                        }
                        return new Size(100, height);
                    },
                    ArrangeLayoutFunc = (finalSize, context) =>
                    {
                        double y = 0;
                        for (int i = 0; i < context.Children.Count; i++)
                        {
                            if (i != skippedIndex)
                            {
                                var element = context.Children[i];
                                element.Arrange(new Rect(0, y, element.DesiredSize.Width, element.DesiredSize.Height));
                                y += element.DesiredSize.Height;
                            }
                        }
                        return finalSize;
                    }
                };
                repeater = new ItemsRepeater() {
                    ItemsSource = data,
                    Layout = layout,
                    ItemTemplate = XamlReader.Load(@"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><Button Content='{Binding}' Height='20'/></DataTemplate>"),
                    ItemTransitionProvider = CreateRemoveAnimatingTransitionProvider(),
                    VerticalAlignment = VerticalAlignment.Top
                };
                repeater.ElementClearing += (sender, args) =>
                {
                    if (args.Element == element2)
                    {
                        element2Clearings++;
                    }
                };
                Content = repeater;
                Content.UpdateLayout();

                element2 = (Button)repeater.TryGetElement(2);
                element2.GotFocus += delegate { gotFocus.Set(); };
                Verify.IsTrue(element2.Focus(FocusState.Programmatic));
            });
            Verify.IsTrue(gotFocus.WaitOne(DefaultWaitTimeInMS), "Waiting for item 2 to get focus.");
            IdleSynchronizer.Wait();
            WaitForRenderingFrames(3);

            RunOnUIThread.Execute(() =>
            {
                skippedIndex = 2;
                layout.InvalidateMeasure();
                Content.UpdateLayout();
                Verify.AreEqual(2, repeater.GetElementIndex(element2), "The focused element is kept in the pinned pool.");

                data[2] = "Replaced";
                Content.UpdateLayout();
                // The Replace handling does not clear pinned elements. Known limitation (as for Remove): the pinned
                // element is not retired either; it keeps index 2 and the old item until it is unpinned, so its index
                // is not checked here.
                Verify.AreEqual(0, element2Clearings, "The pinned element is not cleared by the Replace handling.");
            });

            WaitForRenderingFrames(3);
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(0, element2Clearings, "The pinned element is not cleared when transitions complete.");
                for (int i = 0; i < data.Count; i++)
                {
                    if (i != skippedIndex)
                    {
                        Verify.AreEqual(data[i], ((Button)repeater.TryGetElement(i)).Content, $"Element at index {i}");
                    }
                }
                Content = null;
            });
        }
        // Scenario: a UIElement items source without an ItemTemplate and a transition provider that animates removals;
        //           an item is replaced with itself, with an ObservableCollection (data[3] = data[3]) and with a source
        //           whose Replace notifications only carry placeholder items (like IObservableVector sources).
        // Expected: the element stays in the repeater at index 3 and is not cleared.
        // A failure means: the element is queued for a remove transition while it is re-realized, hitting the ownership
        //                  assert or being removed from the repeater when the transition completes.
        [TestMethod]
        [TestProperty("Description", "Verifies that replacing a UIElement item with itself keeps the element realized when removals are animated.")]
        public void VerifyReplacingUIElementItemWithItselfWithRemoveTransition()
        {
            foreach (bool usePlaceholderNotifications in new[] { false, true })
            {
                Log.Comment("Placeholder notifications: " + usePlaceholderNotifications);
                IList<UIElement> data = null;
                Action replaceItem3WithItself = null;
                ItemsRepeater repeater = null;
                UIElement item3 = null;
                int item3Clearings = 0;

                RunOnUIThread.Execute(() =>
                {
                    var elements = Enumerable.Range(0, 5).Select(i => (UIElement)new TextBlock() { Text = "Item #" + i, Height = 20 });
                    object itemsSource;
                    if (usePlaceholderNotifications)
                    {
                        var source = new UIElementPlaceholderItemsSource(elements);
                        data = source.Inner;
                        itemsSource = source;
                        replaceItem3WithItself = () => source.RaiseReplace(3);
                    }
                    else
                    {
                        var collection = new ObservableCollection<UIElement>(elements);
                        data = collection;
                        itemsSource = collection;
                        replaceItem3WithItself = () => collection[3] = collection[3];
                    }

                    repeater = new ItemsRepeater() {
                        ItemsSource = itemsSource,
                        Layout = new NonVirtualStackLayout(),
                        ItemTransitionProvider = CreateRemoveAnimatingTransitionProvider(),
                        VerticalAlignment = VerticalAlignment.Top
                    };
                    Content = repeater;
                    Content.UpdateLayout();
                });
                WaitForRenderingFrames(3);
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    item3 = data[3];
                    repeater.ElementClearing += (sender, args) =>
                    {
                        if (args.Element == item3)
                        {
                            item3Clearings++;
                        }
                    };

                    replaceItem3WithItself();
                    Content.UpdateLayout();
                });

                WaitForRenderingFrames(3);
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Content.UpdateLayout();
                    Verify.AreEqual(0, item3Clearings, "The reused element is not cleared.");
                    Verify.AreSame(repeater, VisualTreeHelper.GetParent(item3), "The reused element stays in the repeater.");
                    Verify.AreEqual(3, repeater.GetElementIndex(item3));
                    for (int i = 0; i < data.Count; i++)
                    {
                        Verify.AreSame(data[i], repeater.TryGetElement(i), $"Element at index {i}");
                    }
                    Content = null;
                });
                IdleSynchronizer.Wait();
            }
        }

        // A UIElement items source whose Replace notifications carry placeholder (null) items, as
        // ItemsSourceView reports for IObservableVector sources.
        private class UIElementPlaceholderItemsSource : CustomItemsSourceView
        {
            public UIElementPlaceholderItemsSource(IEnumerable<UIElement> items)
            {
                Inner = items.ToList();
            }

            public List<UIElement> Inner { get; }

            public void RaiseReplace(int index)
            {
                OnItemsSourceChanged(CollectionChangeEventArgsConverters.CreateNotifyArgs(
                    global::System.Collections.Specialized.NotifyCollectionChangedAction.Replace,
                    oldStartingIndex: index,
                    oldItemsCount: 1,
                    newStartingIndex: index,
                    newItemsCount: 1));
            }

            protected override int GetSizeCore()
            {
                return Inner.Count;
            }

            protected override object GetAtCore(int index)
            {
                return Inner[index];
            }
        }
        // Scenario: focus the Button of item 2 and replace item 2, then focus the last item and replace it, with the
        //           default StackLayout and with a non-virtualizing layout.
        // Expected: focus moves to the adjacent item (index 3), not to the first item; for the last item it moves to
        //           the previous item.
        // A failure means: focus recovery received index -1 for the cleared element and jumped to the first item.
        [TestMethod]
        [TestProperty("Description", "Verifies that replacing the focused item moves focus to the adjacent item.")]
        public void VerifyFocusMovesToAdjacentItemWhenFocusedItemReplaced()
        {
            foreach (bool useNonVirtualLayout in new[] { false, true })
            {
                Log.Comment("Non-virtualizing layout: " + useNonVirtualLayout);
                var data = new ObservableCollection<string>(Enumerable.Range(0, 5).Select(i => "Item #" + i));
                ItemsRepeater repeater = null;

                RunOnUIThread.Execute(() =>
                {
                    repeater = new ItemsRepeater() {
                        ItemsSource = data,
                        ItemTemplate = XamlReader.Load(@"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><Button Content='{Binding}' Height='30'/></DataTemplate>"),
                        VerticalAlignment = VerticalAlignment.Top
                    };
                    if (useNonVirtualLayout)
                    {
                        repeater.Layout = new NonVirtualStackLayout();
                    }
                    Content = repeater;
                    Content.UpdateLayout();
                });

                FocusItem(repeater, 2);
                RunOnUIThread.Execute(() =>
                {
                    data[2] = "Replaced";
                    Content.UpdateLayout();
                });
                IdleSynchronizer.Wait();
                VerifyFocusedItem(repeater, expectedIndex: 3, expectedContent: "Item #3");

                // Replacing the last item: there is no next item, so the previous item receives focus.
                FocusItem(repeater, 4);
                RunOnUIThread.Execute(() =>
                {
                    data[4] = "Replaced last";
                    Content.UpdateLayout();
                });
                IdleSynchronizer.Wait();
                VerifyFocusedItem(repeater, expectedIndex: 3, expectedContent: "Item #3");
                RunOnUIThread.Execute(() => { Content = null; });
                IdleSynchronizer.Wait();
            }
        }

        // Scenario: a non-virtualizing layout with a Button template and a transition provider that animates removals;
        //           item 2 is replaced with a different item.
        // Expected: the old element is animated out and cleared exactly once when its transition completes; index 2
        //           shows the new item and the other items keep their elements.
        // A failure means: the replaced element was not retired (it keeps showing the old item) or was cleared twice.
        [TestMethod]
        [TestProperty("Description", "Verifies that replacing an item with a non-virtualizing layout and a remove transition clears the old element once.")]
        public void VerifyNonVirtualReplaceWithRemoveTransitionClearsOldElementOnce()
        {
            var data = new ObservableCollection<string>(Enumerable.Range(0, 5).Select(i => "Item #" + i));
            ItemsRepeater repeater = null;
            UIElement oldElement = null;
            List<UIElement> otherElements = null;
            int oldElementClearings = 0;

            RunOnUIThread.Execute(() =>
            {
                repeater = new ItemsRepeater() {
                    ItemsSource = data,
                    Layout = new NonVirtualStackLayout(),
                    ItemTemplate = XamlReader.Load(@"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><Button Content='{Binding}' Height='20'/></DataTemplate>"),
                    ItemTransitionProvider = CreateRemoveAnimatingTransitionProvider(),
                    VerticalAlignment = VerticalAlignment.Top
                };
                Content = repeater;
                Content.UpdateLayout();
            });
            WaitForRenderingFrames(3);
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                oldElement = repeater.TryGetElement(2);
                otherElements = Enumerable.Range(0, 5).Select(i => repeater.TryGetElement(i)).ToList();
                repeater.ElementClearing += (sender, args) =>
                {
                    if (args.Element == oldElement)
                    {
                        oldElementClearings++;
                    }
                };

                data[2] = "Replaced";
                Content.UpdateLayout();
            });
            WaitForRenderingFrames(3);
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Content.UpdateLayout();
                Verify.AreEqual(1, oldElementClearings, "The replaced element is cleared once.");
                Verify.AreEqual(-1, repeater.GetElementIndex(oldElement), "The replaced element is no longer realized.");
                for (int i = 0; i < data.Count; i++)
                {
                    var element = (Button)repeater.TryGetElement(i);
                    Verify.IsNotNull(element, $"Element at index {i}");
                    Verify.AreEqual(data[i], element.Content, $"Content at index {i}");
                    if (i != 2)
                    {
                        Verify.AreSame(otherElements[i], element, $"Element at index {i} is kept.");
                    }
                }
                Content = null;
            });
            IdleSynchronizer.Wait();
        }

        // Scenario: a UIElement items source {A, B, C} without an ItemTemplate, a non-virtualizing layout and a remove
        //           transition provider; items 0 and 1 are swapped by one Replace notification ({B, A}).
        // Expected: no element is cleared; A moves 0 -> 1 and B moves 1 -> 0 (ElementIndexChanged), and TryGetElement
        //           returns B for 0 and A for 1 right after the notification and after layout.
        // A failure means: a replaced element that is itself one of the new items was recycled (ownership assert, or
        //                  removed when its transition completes) or kept its old index.
        [TestMethod]
        [TestProperty("Description", "Verifies that a Replace that permutes UIElement items reuses and re-indexes their elements.")]
        public void VerifyReplacePermutingUIElementItemsReindexesElements()
        {
            ItemsRepeater repeater = null;
            RangeReplaceCollection<UIElement> data = null;
            UIElement a = null, b = null, c = null;
            int clearings = 0;
            var indexChanges = new List<string>();

            RunOnUIThread.Execute(() =>
            {
                a = new TextBlock() { Text = "A", Height = 20 };
                b = new TextBlock() { Text = "B", Height = 20 };
                c = new TextBlock() { Text = "C", Height = 20 };
                data = new RangeReplaceCollection<UIElement>(new[] { a, b, c });
                repeater = new ItemsRepeater() {
                    ItemsSource = data,
                    Layout = new NonVirtualStackLayout(),
                    ItemTransitionProvider = CreateRemoveAnimatingTransitionProvider(),
                    VerticalAlignment = VerticalAlignment.Top
                };
                Content = repeater;
                Content.UpdateLayout();
            });
            WaitForRenderingFrames(3);
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                repeater.ElementClearing += delegate { clearings++; };
                repeater.ElementIndexChanged += (sender, args) =>
                {
                    indexChanges.Add($"{((TextBlock)args.Element).Text}:{args.OldIndex}->{args.NewIndex}");
                };

                data.ReplaceRange(0, 2, new[] { b, a });
                Verify.AreSame(b, repeater.TryGetElement(0), "Right after the Replace, item 0 is B.");
                Verify.AreSame(a, repeater.TryGetElement(1), "Right after the Replace, item 1 is A.");
                Content.UpdateLayout();
            });
            WaitForRenderingFrames(3);
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Content.UpdateLayout();
                Log.Comment("Index changes: " + string.Join(", ", indexChanges));
                Verify.AreEqual(0, clearings, "No element is cleared.");
                Verify.IsTrue(indexChanges.Contains("A:0->1"), "A moves from 0 to 1.");
                Verify.IsTrue(indexChanges.Contains("B:1->0"), "B moves from 1 to 0.");
                for (int i = 0; i < data.Count; i++)
                {
                    Verify.AreSame(data[i], repeater.TryGetElement(i), $"Element at index {i}");
                    Verify.AreEqual(i, repeater.GetElementIndex(data[i]), $"Index of item {i}");
                    Verify.AreSame(repeater, VisualTreeHelper.GetParent(data[i]), $"Item {i} stays in the repeater.");
                }
                Content = null;
            });
            IdleSynchronizer.Wait();
        }

        // Scenario: a UIElement items source e0..e5 without an ItemTemplate and a non-virtualizing layout; items 3 and 4
        //           are replaced by {X, e4, Y} in one notification (the count grows by one and e4 is reused).
        // Expected: e3 is cleared and removed, e4 keeps index 4 without being cleared, e5 moves to 6, and every
        //           ElementIndexChanged handler finds the moved element at its new index.
        // A failure means: the replaced element stayed realized, a reused element was recycled, or an index-changed
        //                  handler could find a different element at the new index.
        [TestMethod]
        [TestProperty("Description", "Verifies a growing Replace of UIElement items that reuses one of the replaced elements.")]
        public void VerifyGrowingReplaceReusesUIElementItem()
        {
            RunOnUIThread.Execute(() =>
            {
                var elements = Enumerable.Range(0, 6).Select(i => (UIElement)new TextBlock() { Text = "e" + i, Height = 20 }).ToList();
                var data = new RangeReplaceCollection<UIElement>(elements);
                var repeater = new ItemsRepeater() {
                    ItemsSource = data,
                    Layout = new NonVirtualStackLayout(),
                    VerticalAlignment = VerticalAlignment.Top
                };
                Content = repeater;
                Content.UpdateLayout();

                var cleared = new List<UIElement>();
                var lookupFailures = new List<string>();
                var indexChanges = new List<string>();
                repeater.ElementClearing += (sender, args) => cleared.Add(args.Element);
                repeater.ElementIndexChanged += (sender, args) =>
                {
                    indexChanges.Add($"{((TextBlock)args.Element).Text}:{args.OldIndex}->{args.NewIndex}");
                    if (repeater.TryGetElement(args.NewIndex) != args.Element)
                    {
                        lookupFailures.Add($"TryGetElement({args.NewIndex}) did not return {((TextBlock)args.Element).Text}");
                    }
                };

                var x = new TextBlock() { Text = "X", Height = 20 };
                var y = new TextBlock() { Text = "Y", Height = 20 };
                data.ReplaceRange(3, 2, new UIElement[] { x, elements[4], y });
                Content.UpdateLayout();

                Log.Comment("Index changes: " + string.Join(", ", indexChanges));
                Verify.AreEqual(0, lookupFailures.Count, string.Join("; ", lookupFailures));
                Verify.AreEqual(1, cleared.Count, "Only e3 is cleared.");
                Verify.AreSame(elements[3], cleared[0]);
                Verify.IsNull(VisualTreeHelper.GetParent(elements[3]), "e3 is removed from the repeater.");
                Verify.IsFalse(indexChanges.Any(change => change.StartsWith("e4:")), "e4 keeps its index.");
                Verify.IsTrue(indexChanges.Contains("e5:5->6"), "e5 moves to 6.");
                for (int i = 0; i < data.Count; i++)
                {
                    Verify.AreSame(data[i], repeater.TryGetElement(i), $"Element at index {i}");
                    Verify.AreEqual(i, repeater.GetElementIndex(data[i]), $"Index of item {i}");
                }
                Content = null;
            });
        }

        // Scenario: a UIElement items source e0..e5 without an ItemTemplate and a non-virtualizing layout; items 3 and 4
        //           are replaced by {X, Y, e4} in one notification (the count grows by one and e4 is reused at index 5,
        //           which is past the replaced range 3..4).
        // Expected: e3 is cleared, e4 moves from 4 to 5 once, e5 moves from 5 to 6, and every ElementIndexChanged
        //           handler finds the moved element at its new index.
        // A failure means: the reused element was moved before the elements that follow the range and then moved again
        //                  with them (to 6), or an index-changed handler found a different element at the new index.
        [TestMethod]
        [TestProperty("Description", "Verifies a growing Replace of UIElement items that reuses a replaced element past the replaced range.")]
        public void VerifyGrowingReplaceMovesReusedUIElementItemPastReplacedRange()
        {
            RunOnUIThread.Execute(() =>
            {
                var elements = Enumerable.Range(0, 6).Select(i => (UIElement)new TextBlock() { Text = "e" + i, Height = 20 }).ToList();
                var data = new RangeReplaceCollection<UIElement>(elements);
                var repeater = new ItemsRepeater() {
                    ItemsSource = data,
                    Layout = new NonVirtualStackLayout(),
                    VerticalAlignment = VerticalAlignment.Top
                };
                Content = repeater;
                Content.UpdateLayout();

                var cleared = new List<UIElement>();
                var lookupFailures = new List<string>();
                var indexChanges = new List<string>();
                repeater.ElementClearing += (sender, args) => cleared.Add(args.Element);
                repeater.ElementIndexChanged += (sender, args) =>
                {
                    indexChanges.Add($"{((TextBlock)args.Element).Text}:{args.OldIndex}->{args.NewIndex}");
                    if (repeater.TryGetElement(args.NewIndex) != args.Element)
                    {
                        lookupFailures.Add($"TryGetElement({args.NewIndex}) did not return {((TextBlock)args.Element).Text}");
                    }
                };

                var x = new TextBlock() { Text = "X", Height = 20 };
                var y = new TextBlock() { Text = "Y", Height = 20 };
                data.ReplaceRange(3, 2, new UIElement[] { x, y, elements[4] });
                Content.UpdateLayout();

                Log.Comment("Index changes: " + string.Join(", ", indexChanges));
                Verify.AreEqual(0, lookupFailures.Count, string.Join("; ", lookupFailures));
                Verify.AreEqual(1, cleared.Count, "Only e3 is cleared.");
                Verify.AreSame(elements[3], cleared[0]);
                Verify.AreEqual(1, indexChanges.Count(change => change.StartsWith("e4:")), "e4 moves once.");
                Verify.IsTrue(indexChanges.Contains("e4:4->5"), "e4 moves to 5.");
                Verify.IsTrue(indexChanges.Contains("e5:5->6"), "e5 moves to 6.");
                for (int i = 0; i < data.Count; i++)
                {
                    Verify.AreSame(data[i], repeater.TryGetElement(i), $"Element at index {i}");
                    Verify.AreEqual(i, repeater.GetElementIndex(data[i]), $"Index of item {i}");
                }
                Content = null;
            });
        }

        // Scenario: a UIElement items source e0..e5 without an ItemTemplate and a non-virtualizing layout; items 1..3
        //           are replaced by {e3} in one notification (the count shrinks by two and e3 is reused at index 1).
        // Expected: e1 and e2 are cleared; e3 moves from 3 to 1, e4 from 4 to 2 and e5 from 5 to 3, each once; every
        //           ElementIndexChanged handler finds the moved element at its new index.
        // A failure means: the elements that follow the range were moved before the reused element, so e5 took index 3
        //                  while e3 still had it, and the index-changed handler of e5 found e3 at index 3.
        [TestMethod]
        [TestProperty("Description", "Verifies a shrinking Replace of UIElement items that reuses a replaced element: the reused element moves before the following elements.")]
        public void VerifyShrinkingReplaceMovesReusedUIElementItemBeforeFollowingItems()
        {
            RunOnUIThread.Execute(() =>
            {
                var elements = Enumerable.Range(0, 6).Select(i => (UIElement)new TextBlock() { Text = "e" + i, Height = 20 }).ToList();
                var data = new RangeReplaceCollection<UIElement>(elements);
                var repeater = new ItemsRepeater() {
                    ItemsSource = data,
                    Layout = new NonVirtualStackLayout(),
                    VerticalAlignment = VerticalAlignment.Top
                };
                Content = repeater;
                Content.UpdateLayout();

                var cleared = new List<UIElement>();
                var lookupFailures = new List<string>();
                var indexChanges = new List<string>();
                repeater.ElementClearing += (sender, args) => cleared.Add(args.Element);
                repeater.ElementIndexChanged += (sender, args) =>
                {
                    indexChanges.Add($"{((TextBlock)args.Element).Text}:{args.OldIndex}->{args.NewIndex}");
                    var found = repeater.TryGetElement(args.NewIndex);
                    if (found != args.Element)
                    {
                        lookupFailures.Add($"TryGetElement({args.NewIndex}) returned {(found as TextBlock)?.Text ?? "null"} instead of {((TextBlock)args.Element).Text}");
                    }
                };

                data.ReplaceRange(1, 3, new UIElement[] { elements[3] });
                Content.UpdateLayout();

                Log.Comment("Index changes: " + string.Join(", ", indexChanges));
                Verify.AreEqual(0, lookupFailures.Count, string.Join("; ", lookupFailures));
                Verify.AreEqual(2, cleared.Count, "e1 and e2 are cleared.");
                Verify.IsTrue(cleared.Contains(elements[1]) && cleared.Contains(elements[2]), "The cleared elements are e1 and e2.");
                Verify.AreEqual(3, indexChanges.Count, "e3, e4 and e5 move once each.");
                Verify.IsTrue(indexChanges.Contains("e3:3->1"), "e3 moves to 1.");
                Verify.IsTrue(indexChanges.Contains("e4:4->2"), "e4 moves to 2.");
                Verify.IsTrue(indexChanges.Contains("e5:5->3"), "e5 moves to 3.");
                for (int i = 0; i < data.Count; i++)
                {
                    Verify.AreSame(data[i], repeater.TryGetElement(i), $"Element at index {i}");
                    Verify.AreEqual(i, repeater.GetElementIndex(data[i]), $"Index of item {i}");
                }
                Content = null;
            });
        }

        // Scenario: a non-virtualizing layout with a TextBlock template over "Item #0".."Item #4"; item 1 is replaced by
        //           {X, Y} in one notification (the count grows by one).
        // Expected: only the element of "Item #1" is cleared and only X and Y get new elements; the elements of
        //           "Item #2".."Item #4" are the same instances, now at indices 3..5.
        // A failure means: the elements of the items that follow the range did not move with their items, so they were
        //                  cleared and new elements were created for those items.
        [TestMethod]
        [TestProperty("Description", "Verifies that a growing Replace with a non-virtualizing layout keeps the elements of the following items.")]
        public void VerifyGrowingNonVirtualReplaceKeepsElementsOfFollowingItems()
        {
            RunOnUIThread.Execute(() =>
            {
                var data = new RangeReplaceCollection<string>(Enumerable.Range(0, 5).Select(i => "Item #" + i));
                var repeater = CreateTextRepeater(data, new NonVirtualStackLayout());
                Content = repeater;
                Content.UpdateLayout();

                var elementsBefore = Enumerable.Range(0, 5).Select(i => repeater.TryGetElement(i)).ToList();
                var cleared = new List<UIElement>();
                var prepared = new List<int>();
                repeater.ElementClearing += (sender, args) => cleared.Add(args.Element);
                repeater.ElementPrepared += (sender, args) => prepared.Add(args.Index);

                data.ReplaceRange(1, 1, new[] { "X", "Y" });
                Content.UpdateLayout();

                Log.Comment("Prepared indices: " + string.Join(", ", prepared) + "; cleared: " + cleared.Count);
                Verify.AreEqual(1, cleared.Count, "Only the element of item 1 is cleared.");
                Verify.AreSame(elementsBefore[1], cleared[0]);
                Verify.AreEqual(2, prepared.Count, "Only X and Y get elements.");
                Verify.IsTrue(prepared.Contains(1) && prepared.Contains(2), "X and Y are prepared at 1 and 2.");
                for (int i = 2; i < 5; i++)
                {
                    Verify.AreSame(elementsBefore[i], repeater.TryGetElement(i + 1), $"Item #{i} keeps its element at index {i + 1}.");
                }
                VerifyElementMapping(repeater, data, "after the growing Replace");
                Content = null;
            });
        }

        // Scenario: a UIElement items source e0..e3 without an ItemTemplate and a non-virtualizing layout, laid out once;
        //           items 0 and 1 are replaced by {e1} in one notification. Clearing e0 shrinks the realized range that
        //           ItemsRepeater caches for lookups to 1..3, and e1 then moves to index 0, below that range.
        // Expected: e0 is cleared; e1, e2 and e3 keep their elements at 0, 1 and 2; layout prepares no element.
        // A failure means: the realized range cached before the Replace was kept, so the layout's lookup of index 0 did not
        //                  find e1 and asked the element factory for it again (ownership assert on checked builds, or a
        //                  second ElementPrepared for e1).
        [TestMethod]
        [TestProperty("Description", "Verifies that a Replace that moves a reused UIElement item below the cached realized range finds it on the next layout.")]
        public void VerifyReplaceMovingReusedUIElementItemToClearedFirstIndex()
        {
            RunOnUIThread.Execute(() =>
            {
                var elements = Enumerable.Range(0, 4).Select(i => (UIElement)new TextBlock() { Text = "e" + i, Height = 20 }).ToList();
                var data = new RangeReplaceCollection<UIElement>(elements);
                var repeater = new ItemsRepeater() {
                    ItemsSource = data,
                    Layout = new NonVirtualStackLayout(),
                    VerticalAlignment = VerticalAlignment.Top
                };
                Content = repeater;
                Content.UpdateLayout();

                var cleared = new List<UIElement>();
                var prepared = new List<string>();
                repeater.ElementClearing += (sender, args) => cleared.Add(args.Element);
                repeater.ElementPrepared += (sender, args) => prepared.Add($"{((TextBlock)args.Element).Text}@{args.Index}");

                data.ReplaceRange(0, 2, new UIElement[] { elements[1] });
                Content.UpdateLayout();

                Log.Comment("Prepared: " + string.Join(", ", prepared));
                Verify.AreEqual(1, cleared.Count, "Only e0 is cleared.");
                Verify.AreSame(elements[0], cleared[0]);
                Verify.AreEqual(0, prepared.Count, "Layout prepares no element.");
                for (int i = 0; i < data.Count; i++)
                {
                    Verify.AreSame(data[i], repeater.TryGetElement(i), $"Element at index {i}");
                    Verify.AreEqual(i, repeater.GetElementIndex(data[i]), $"Index of item {i}");
                }
                Content = null;
            });
        }

        // Scenario: a non-virtualizing layout over 5 items; the source raises a malformed Replace at index 3 that claims
        //           4 new items although only 2 items follow index 3.
        // Expected: the notification does not throw (the repeater does not read items past the end of the source).
        // A failure means: the Replace handling reads new items beyond the source's Count.
        [TestMethod]
        [TestProperty("Description", "Verifies that a Replace notification claiming more new items than the source holds does not read past its end.")]
        public void VerifyReplaceClaimingMoreItemsThanSourceDoesNotThrow()
        {
            RunOnUIThread.Execute(() =>
            {
                var dataSource = new RawNotificationItemsSource(Enumerable.Range(0, 5).ToList());
                var repeater = new ItemsRepeater() {
                    ItemsSource = dataSource,
                    Layout = new NonVirtualStackLayout(),
                    ItemTemplate = XamlReader.Load(@"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><TextBlock Text='{Binding}' Height='20'/></DataTemplate>"),
                    VerticalAlignment = VerticalAlignment.Top
                };
                Content = repeater;
                Content.UpdateLayout();

                Verify.AreEqual(0, CaptureHResult(() => dataSource.RaiseReplace(index: 3, oldCount: 1, newCount: 4)));
                Content = null;
            });
        }

        // Scenario: a non-virtualizing layout; while the replaced element is being cleared, an ElementClearing handler
        //           tries to change the items source.
        // Expected: the nested change is rejected (it throws in the handler), and after layout every item shows its data.
        // A failure means: the replaced element was not cleared (the handler never ran) or a nested change corrupted
        //                  the element mapping.
        [TestMethod]
        [TestProperty("Description", "Verifies that ElementClearing handlers cannot change the source while a Replace is processed.")]
        public void VerifyElementClearingHandlerCannotChangeSourceDuringReplace()
        {
            RunOnUIThread.Execute(() =>
            {
                var dataSource = new RawNotificationItemsSource(Enumerable.Range(0, 5).ToList());
                var repeater = CreateTextRepeater(dataSource, new NonVirtualStackLayout());
                Content = repeater;
                Content.UpdateLayout();

                int handlerCalls = 0;
                int nestedChangeHResult = 0;
                repeater.ElementClearing += (sender, args) =>
                {
                    handlerCalls++;
                    nestedChangeHResult = CaptureHResult(() => dataSource.RaiseReplace(index: 0, oldCount: 1, newCount: 1));
                };

                dataSource.Inner[2] = 100;
                dataSource.RaiseReplace(index: 2, oldCount: 1, newCount: 1);
                Verify.AreEqual(1, handlerCalls, "The replaced element is cleared once.");
                Verify.AreEqual(E_FAIL, nestedChangeHResult, "Changing the source from ElementClearing during a Replace is rejected.");
                Content.UpdateLayout();
                VerifyElementMapping(repeater, dataSource.Inner.Select(i => i.ToString()).ToList(), "after the Replace");
                Content = null;
            });
        }

        // Scenario: a non-virtualizing layout over "Item #0".."Item #4" whose ItemTemplate is element factory A; item 2 is
        //           replaced (or removed), and while its element is being cleared, an ElementClearing handler sets
        //           ItemTemplate to element factory B. Changing ItemTemplate clears every realized element, including the
        //           element whose ElementClearing event is in progress.
        // Expected: no exception; every element created by A is recycled exactly once, into A; nothing is recycled into B;
        //           after layout every item has an element created by B.
        // A failure means: the clear in progress went on after the handler had already cleared its element, so the element
        //                  was recycled a second time, into B's pool (an ownership assert on checked builds).
        [TestMethod]
        [TestProperty("Description", "Verifies that an element cleared again by an ElementClearing handler that changes ItemTemplate is recycled only once.")]
        public void VerifyElementClearingHandlerThatChangesItemTemplateRecyclesElementOnce()
        {
            foreach (string operation in new[] { "Replace", "Remove" })
            {
                Log.Comment(operation);
                RunOnUIThread.Execute(() =>
                {
                    var data = new ObservableCollection<string>(Enumerable.Range(0, 5).Select(i => "Item #" + i));
                    var factoryA = new RecordingElementFactory("A");
                    var factoryB = new RecordingElementFactory("B");
                    var repeater = new ItemsRepeater() {
                        ItemsSource = data,
                        Layout = new NonVirtualStackLayout(),
                        ItemTemplate = factoryA,
                        VerticalAlignment = VerticalAlignment.Top
                    };
                    Content = repeater;
                    Content.UpdateLayout();
                    Verify.AreEqual(5, factoryA.Created.Count, "A created the 5 elements.");

                    int handlerCalls = 0;
                    repeater.ElementClearing += (sender, args) =>
                    {
                        if (handlerCalls++ == 0)
                        {
                            repeater.ItemTemplate = factoryB;
                        }
                    };

                    int hresult = CaptureHResult(() =>
                    {
                        if (operation == "Replace")
                        {
                            data[2] = "X";
                        }
                        else
                        {
                            data.RemoveAt(2);
                        }
                    });
                    Verify.AreEqual(0, hresult, $"The {operation} does not throw.");
                    Verify.IsTrue(handlerCalls > 0, "The ElementClearing handler ran.");
                    Log.Comment($"Recycled into A: {factoryA.Recycled.Count}, into B: {factoryB.Recycled.Count}");
                    Verify.AreEqual(factoryA.Created.Count, factoryA.Recycled.Count, "Each element of A is recycled once.");
                    Verify.AreEqual(factoryA.Recycled.Count, factoryA.Recycled.Distinct().Count(), "No element is recycled into A twice.");
                    Verify.IsTrue(factoryA.Created.All(element => factoryA.Recycled.Contains(element)), "Every element of A is recycled into A.");
                    Verify.AreEqual(0, factoryB.Recycled.Count, "No element is recycled into B.");

                    Content.UpdateLayout();
                    VerifyElementMapping(repeater, data, $"after the {operation}");
                    for (int i = 0; i < data.Count; i++)
                    {
                        Verify.AreEqual("B", (string)((FrameworkElement)repeater.TryGetElement(i)).Tag, $"Element {i} was created by B.");
                    }
                    Content = null;
                });
            }
        }

        // Scenario: a non-virtualizing layout with a Button template; item 2 has focus; items 1..3 are replaced by one
        //           item X in one notification.
        // Expected: focus moves straight to the element of the item that followed the range ("Item #4", now at index 2),
        //     without visiting another replaced element.
        // A failure means: a replaced element kept focus, focus went to an unrelated item, or focus first moved to
        //     another replaced element that was cleared next (extra focus events on a recycled element).
        [TestMethod]
        [TestProperty("Description", "Verifies that focus moves to the first following item, without visiting other replaced items, when a range Replace removes the focused item.")]
        public void VerifyFocusAfterRangeReplaceOfFocusedItem()
        {
            RangeReplaceCollection<string> data = null;
            ItemsRepeater repeater = null;
            var focusTargets = new List<string>();

            RunOnUIThread.Execute(() =>
            {
                data = new RangeReplaceCollection<string>(Enumerable.Range(0, 6).Select(i => "Item #" + i));
                repeater = new ItemsRepeater() {
                    ItemsSource = data,
                    Layout = new NonVirtualStackLayout(),
                    ItemTemplate = XamlReader.Load(@"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><Button Content='{Binding}' Height='30'/></DataTemplate>"),
                    VerticalAlignment = VerticalAlignment.Top
                };
                Content = repeater;
                Content.UpdateLayout();
            });

            FocusItem(repeater, 2);
            RunOnUIThread.Execute(() =>
            {
                repeater.GettingFocus += (sender, args) => focusTargets.Add((args.NewFocusedElement as Button)?.Content?.ToString() ?? "(other)");
                data.ReplaceRange(1, 3, new[] { "X" });
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();
            VerifyFocusedItem(repeater, expectedIndex: 2, expectedContent: "Item #4");
            RunOnUIThread.Execute(() =>
            {
                Log.Comment("GettingFocus targets: " + string.Join(", ", focusTargets));
                Verify.IsFalse(focusTargets.Any(target => target == "Item #1" || target == "Item #3"), "Focus does not visit another replaced element.");
                Content = null;
            });
            IdleSynchronizer.Wait();
        }

        private static ItemsRepeater CreateTextRepeater(object itemsSource, Layout layout)
        {
            return new ItemsRepeater() {
                ItemsSource = itemsSource,
                Layout = layout,
                ItemTemplate = XamlReader.Load(@"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><TextBlock Text='{Binding}' Width='60' Height='10'/></DataTemplate>"),
                VerticalAlignment = VerticalAlignment.Top
            };
        }

        private static Layout CreateSequenceLayout(string layoutName)
        {
            switch (layoutName)
            {
                case "StackLayout":
                    return new StackLayout();
                case "UniformGridLayout":
                    return new UniformGridLayout() { MinItemWidth = 60, MinItemHeight = 10 };
                case "NonVirtualStackLayout":
                    return new NonVirtualStackLayout();
                default:
                    throw new ArgumentException(layoutName);
            }
        }

        private static ItemCollectionTransitionProviderDerived CreateRemoveAnimatingTransitionProvider()
        {
            return new ItemCollectionTransitionProviderDerived() {
                ShouldAnimateFunc = transition => transition.Operation == ItemCollectionTransitionOperation.Remove,
                StartTransitionsFunc = transitions =>
                {
                    foreach (var transition in transitions)
                    {
                        transition.Start().Complete();
                    }
                }
            };
        }

        internal static void VerifyElementMapping(ItemsRepeater repeater, IList<string> data, string context)
        {
            var seenIndices = new HashSet<int>();
            int childCount = VisualTreeHelper.GetChildrenCount(repeater);
            for (int c = 0; c < childCount; c++)
            {
                var child = (UIElement)VisualTreeHelper.GetChild(repeater, c);
                int index = repeater.GetElementIndex(child);
                if (index < 0)
                {
                    continue;
                }

                Verify.IsTrue(index < data.Count, $"{context}: element index {index} is out of range.");
                Verify.IsTrue(seenIndices.Add(index), $"{context}: two realized elements have index {index}.");
                Verify.AreEqual(data[index], GetElementText(child), $"{context}: element with index {index}.");
            }

            for (int i = 0; i < data.Count; i++)
            {
                var element = repeater.TryGetElement(i);
                Verify.IsNotNull(element, $"{context}: item {i} is realized.");
                Verify.AreEqual(data[i], GetElementText(element), $"{context}: TryGetElement({i}).");
            }
        }

        private static string GetElementText(UIElement element)
        {
            if (element is TextBlock textBlock)
            {
                return textBlock.Text;
            }
            return (element as ContentControl)?.Content as string;
        }

        private static void WaitForRenderingFrames(int frameCount)
        {
            var framesRendered = new AutoResetEvent(false);
            int remaining = frameCount;
            EventHandler<object> onRendering = null;
            RunOnUIThread.Execute(() =>
            {
                onRendering = (sender, args) =>
                {
                    if (--remaining == 0)
                    {
                        CompositionTarget.Rendering -= onRendering;
                        framesRendered.Set();
                    }
                };
                CompositionTarget.Rendering += onRendering;
            });
            Verify.IsTrue(framesRendered.WaitOne(DefaultWaitTimeInMS), $"Waiting for {frameCount} rendering frames.");
        }

        // An ObservableCollection that can raise a single Replace notification for a range of items.
        private class RangeReplaceCollection<T> : ObservableCollection<T>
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

        // Creates a TextBlock showing the item (Tag = the factory name) and records the elements it creates and recycles.
        private partial class RecordingElementFactory : ElementFactory
        {
            private readonly string _name;

            public RecordingElementFactory(string name)
            {
                _name = name;
            }

            public List<UIElement> Created { get; } = new List<UIElement>();
            public List<UIElement> Recycled { get; } = new List<UIElement>();

            protected override UIElement GetElementCore(ElementFactoryGetArgs args)
            {
                var element = new TextBlock() { Text = args.Data as string, Tag = _name, Width = 60, Height = 10 };
                Created.Add(element);
                return element;
            }

            protected override void RecycleElementCore(ElementFactoryRecycleArgs args)
            {
                Recycled.Add(args.Element);
            }
        }

        private static int CaptureHResult(Action action)
        {
            try
            {
                action();
            }
            catch (Exception e)
            {
                Log.Comment($"Caught {e.GetType().Name}: HResult=0x{e.HResult:X8} '{e.Message}'");
                return e.HResult;
            }
            return 0;
        }

        // Scenario: with the ItemsRepeater item log index (RepeaterTestHooks, DBG builds) set to item 0, focus item 0,
        //           scroll it away (pinned pool), make it the anchor again with GetOrCreateElement, scroll back, scroll
        //           away again and move focus to another item.
        // Expected: GetOrCreateElement returns the pinned focused element itself (no new element, no ElementPrepared),
        //           it keeps focus and index 0 and is placed at the top when scrolled back; once focus moves away it is
        //           recycled. The item log index test hook round-trips and is restored to -1.
        // A failure means: bring-into-view of a focused, scrolled-away item would recreate it (losing focus/state), or
        //                  enabling the per-item diagnostics would change the repeater's behavior.
        [TestMethod]
        [TestProperty("Description", "Verifies GetOrCreateElement reuses a pinned focused element as anchor while the item log index test hook enables per-item diagnostics for that item.")]
        public void VerifyPinnedAndAnchorTransitionsWithLogItemIndexSet()
        {
            const int loggedIndex = 0;
            var data = new ObservableCollection<string>(Enumerable.Range(0, 100).Select(i => "Item #" + i));
            ScrollViewer scrollViewer = null;
            ItemsRepeater repeater = null;
            Button element0 = null;
            var preparedIndexes = new List<int>();
            TypedEventHandler<ItemsRepeater, ItemsRepeaterElementPreparedEventArgs> onPrepared = (sender, args) => preparedIndexes.Add(args.Index);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(-1, global::Microsoft.UI.Private.Controls.RepeaterTestHooks.GetLogItemIndex(), "The item log index is off by default.");
                // The log index makes the DBG-only per-item diagnostics run for item 0 during the scenario below. The trace
                // text is not part of the contract and is not asserted.
                global::Microsoft.UI.Private.Controls.RepeaterTestHooks.SetLogItemIndex(loggedIndex);
                Log.Comment("Item log index supported (DBG build): " + (global::Microsoft.UI.Private.Controls.RepeaterTestHooks.GetLogItemIndex() == loggedIndex));
            });

            try
            {
                StackLayout layout = null;
                RunOnUIThread.Execute(() => layout = new StackLayout());
                repeater = SetupRepeater(data, layout, out scrollViewer);

                RunOnUIThread.Execute(() =>
                {
                    element0 = (Button)repeater.TryGetElement(0);
                    Verify.IsNotNull(element0);
                });
                FocusAndWaitForGotFocus(element0);

                ScrollTo(scrollViewer, 5000);

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsNotNull(repeater.TryGetElement(50), "Item 50 is realized after scrolling.");
                    Verify.AreEqual(0, repeater.GetElementIndex(element0), "The focused element is pinned and keeps its index.");

                    repeater.ElementPrepared += onPrepared;
                    var anchor = repeater.GetOrCreateElement(0);
                    Verify.AreSame(element0, anchor, "GetOrCreateElement returns the pinned focused element.");
                    repeater.UpdateLayout();
                    Verify.AreSame(element0, repeater.TryGetElement(0));
                    Verify.AreEqual(0, repeater.GetElementIndex(element0));
                    Verify.AreSame(element0, FocusManager.GetFocusedElement(repeater.XamlRoot), "The anchor keeps focus.");
                });

                ScrollTo(scrollViewer, 0);

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Prepared indexes since GetOrCreateElement: " + string.Join(",", preparedIndexes));
                    Verify.AreSame(element0, repeater.TryGetElement(0), "The same element is reused for item 0.");
                    Verify.AreEqual("Item #0", element0.Content);
                    Verify.IsFalse(preparedIndexes.Contains(0), "Item 0 was never re-prepared.");
                    var offset = element0.TransformToVisual(repeater).TransformPoint(new Point(0, 0));
                    Verify.AreEqual(0.0, offset.Y, "Item 0 is at the top.");
                    Verify.AreSame(element0, FocusManager.GetFocusedElement(repeater.XamlRoot));
                });

                ScrollTo(scrollViewer, 5000);

                Button element50 = null;
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(0, repeater.GetElementIndex(element0), "Still focused, so still pinned.");
                    element50 = (Button)repeater.TryGetElement(50);
                    Verify.IsNotNull(element50);
                });
                FocusAndWaitForGotFocus(element50);

                RunOnUIThread.Execute(() =>
                {
                    repeater.InvalidateMeasure();
                    repeater.UpdateLayout();
                    Verify.IsNull(repeater.TryGetElement(0), "Once unfocused, the scrolled-away element is no longer pinned.");
                    Verify.AreEqual(-1, repeater.GetElementIndex(element0));
                    Verify.AreSame(element50, FocusManager.GetFocusedElement(repeater.XamlRoot));
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    global::Microsoft.UI.Private.Controls.RepeaterTestHooks.SetLogItemIndex(-1);
                    Verify.AreEqual(-1, global::Microsoft.UI.Private.Controls.RepeaterTestHooks.GetLogItemIndex(), "The item log index is restored.");
                    if (repeater != null)
                    {
                        repeater.ElementPrepared -= onPrepared;
                    }
                    Content = null;
                });
            }
        }

        // Scenario: with the item log index set to 2 on a keyed source and a removal-animating transition provider, do a
        //           stable Reset, insert an item at 0, then remove the item at index 2.
        // Expected: the Reset reuses every element for its key (no ElementPrepared); the insert raises ElementIndexChanged
        //           i -> i + 1 for every realized element; the removed element is handed to the transition provider
        //           (TransitionCompleted for a Remove) and then recycled while the others show their items. Enabling the
        //           item log index diagnostics for index 2 does not change any of this.
        // A failure means: elements would be recreated or bound to the wrong items around resets, inserts and animated
        //                  removals while per-item diagnostics are enabled.
        [TestMethod]
        [TestProperty("Description", "Verifies element reuse across a keyed stable reset, index updates on insert and recycling after an animated removal while the item log index enables per-item diagnostics.")]
        public void VerifyResetPoolIndexShiftsAndAnimatorWithLogItemIndexSet()
        {
            const int loggedIndex = 2;
            var data = new WinRTCollection(Enumerable.Range(0, 6).Select(i => (object)("Item #" + i)));
            ItemsRepeater repeater = null;
            LinedFlowLayoutItemCollectionTransitionProvider provider = null;
            UIElement removedElement = null;
            var removeCompleted = new ManualResetEvent(false);
            var preparedIndexes = new List<int>();
            var indexChanges = new List<Tuple<UIElement, int, int>>();
            TypedEventHandler<ItemsRepeater, ItemsRepeaterElementPreparedEventArgs> onPrepared = (sender, args) => preparedIndexes.Add(args.Index);
            TypedEventHandler<ItemsRepeater, ItemsRepeaterElementIndexChangedEventArgs> onIndexChanged = (sender, args) => indexChanges.Add(Tuple.Create(args.Element, args.OldIndex, args.NewIndex));
            TypedEventHandler<ItemCollectionTransitionProvider, ItemCollectionTransitionCompletedEventArgs> onTransitionCompleted = (sender, args) =>
            {
                if (removedElement != null && args.Element == removedElement && args.Transition.Operation == ItemCollectionTransitionOperation.Remove)
                {
                    removeCompleted.Set();
                }
            };

            try
            {
                List<UIElement> before = null;
                RunOnUIThread.Execute(() =>
                {
                    // The log index makes the DBG-only per-item diagnostics run for index 2 during the scenario below. The
                    // trace text is not part of the contract and is not asserted.
                    global::Microsoft.UI.Private.Controls.RepeaterTestHooks.SetLogItemIndex(loggedIndex);
                    Log.Comment("Item log index supported (DBG build): " + (global::Microsoft.UI.Private.Controls.RepeaterTestHooks.GetLogItemIndex() == loggedIndex));

                    provider = new LinedFlowLayoutItemCollectionTransitionProvider();
                    provider.TransitionCompleted += onTransitionCompleted;
                    repeater = new ItemsRepeater() {
                        ItemsSource = MockItemsSource.CreateDataSource(data, supportsUniqueIds: true),
                        ItemTemplate = XamlReader.Load(@"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><TextBlock Text='{Binding}' Height='20'/></DataTemplate>"),
                        ItemTransitionProvider = provider,
                        VerticalAlignment = VerticalAlignment.Top
                    };
                    Content = repeater;
                    Content.UpdateLayout();
                    before = Enumerable.Range(0, 6).Select(i => repeater.TryGetElement(i)).ToList();
                    Verify.IsTrue(before.All(e => e != null), "All six items are realized.");
                    Verify.IsTrue(repeater.ItemsSourceView.HasKeyIndexMapping);
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Stable reset: every element goes to the unique id reset pool and comes back for its key.");
                    repeater.ElementPrepared += onPrepared;
                    repeater.ElementIndexChanged += onIndexChanged;
                    data.Reset();
                    Verify.IsNull(repeater.TryGetElement(loggedIndex), "An element in the reset pool is not realized.");
                    Verify.AreEqual(loggedIndex, repeater.GetElementIndex(before[loggedIndex]), "An element in the reset pool keeps its index.");
                    repeater.UpdateLayout();
                    for (int i = 0; i < 6; i++)
                    {
                        Verify.AreSame(before[i], repeater.TryGetElement(i), $"Element {i} is reused after the stable reset.");
                    }
                    Verify.AreEqual(0, preparedIndexes.Count, "No element is prepared for a stable reset with unchanged keys.");
                    Verify.AreEqual(0, indexChanges.Count, "No index changes for a stable reset with unchanged keys.");

                    Log.Comment("Insert at 0: every realized element moves one index down.");
                    data.Insert(0, "Inserted");
                    Log.Comment("Index changes: " + string.Join(",", indexChanges.Select(c => $"{c.Item2}->{c.Item3}")));
                    Verify.AreEqual(6, indexChanges.Count);
                    for (int i = 0; i < 6; i++)
                    {
                        var change = indexChanges.Single(c => c.Item1 == before[i]);
                        Verify.AreEqual(i, change.Item2);
                        Verify.AreEqual(i + 1, change.Item3);
                    }
                    repeater.UpdateLayout();
                    Verify.AreEqual("Inserted", ((TextBlock)repeater.TryGetElement(0)).Text);
                    for (int i = 0; i < 6; i++)
                    {
                        Verify.AreSame(before[i], repeater.TryGetElement(i + 1));
                    }

                    Log.Comment("Remove the item at index 2 ('Item #1'): the element goes to the transition provider.");
                    removedElement = repeater.TryGetElement(2);
                    Verify.AreSame(before[1], removedElement);
                    data.RemoveAt(2);
                    Verify.AreEqual(-1, repeater.GetElementIndex(removedElement), "The removed element no longer has an index.");
                });

                Verify.IsTrue(removeCompleted.WaitOne(DefaultWaitTimeInMS), "TransitionCompleted is raised for the removed element.");
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    repeater.UpdateLayout();
                    Verify.AreEqual(-1, repeater.GetElementIndex(removedElement));
                    for (int i = 0; i < data.Count; i++)
                    {
                        var element = repeater.TryGetElement(i) as TextBlock;
                        Verify.IsNotNull(element, $"Item {i} is realized.");
                        Verify.AreEqual((string)data[i], element.Text);
                        Verify.AreNotSame(removedElement, element);
                    }
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    global::Microsoft.UI.Private.Controls.RepeaterTestHooks.SetLogItemIndex(-1);
                    Verify.AreEqual(-1, global::Microsoft.UI.Private.Controls.RepeaterTestHooks.GetLogItemIndex(), "The item log index is restored.");
                    if (provider != null)
                    {
                        provider.TransitionCompleted -= onTransitionCompleted;
                    }
                    if (repeater != null)
                    {
                        repeater.ElementPrepared -= onPrepared;
                        repeater.ElementIndexChanged -= onIndexChanged;
                    }
                    Content = null;
                });
            }
        }

        // Scenario: raise a Replace notification whose OldStartingIndex (2) differs from its NewStartingIndex (3), then a
        //           valid Replace.
        // Expected: the malformed Replace is rejected with E_FAIL without touching the realized elements; the valid
        //           Replace that follows is applied.
        // A failure means: a malformed Replace could be applied at the wrong index and corrupt element bookkeeping.
        [TestMethod]
        [TestProperty("Description", "Verifies that a Replace notification with different old and new starting indices is rejected with E_FAIL and leaves the repeater usable.")]
        public void VerifyReplaceNotificationWithDifferentStartingIndicesThrows()
        {
            RunOnUIThread.Execute(() =>
            {
                var dataSource = new MismatchedReplaceItemsSource(Enumerable.Range(0, 10).ToList());
                var repeater = new ItemsRepeater() {
                    ItemsSource = dataSource,
                    ItemTemplate = XamlReader.Load(@"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><TextBlock Text='{Binding}' Height='20'/></DataTemplate>"),
                    VerticalAlignment = VerticalAlignment.Top
                };
                Content = repeater;
                Content.UpdateLayout();

                var elements = Enumerable.Range(0, 10).Select(i => repeater.TryGetElement(i)).ToList();
                int notifications = 0;
                TypedEventHandler<ItemsRepeater, ItemsRepeaterElementIndexChangedEventArgs> onIndexChanged = delegate { notifications++; };
                TypedEventHandler<ItemsRepeater, ItemsRepeaterElementClearingEventArgs> onClearing = delegate { notifications++; };
                repeater.ElementIndexChanged += onIndexChanged;
                repeater.ElementClearing += onClearing;

                Verify.AreEqual(E_FAIL, CaptureHResult(() => dataSource.RaiseReplace(oldStartingIndex: 2, newStartingIndex: 3)));
                Verify.AreEqual(0, notifications, "The rejected notification does not touch realized elements.");
                repeater.UpdateLayout();
                for (int i = 0; i < 10; i++)
                {
                    Verify.AreSame(elements[i], repeater.TryGetElement(i));
                    Verify.AreEqual(i, repeater.GetElementIndex(elements[i]));
                    Verify.AreEqual(i.ToString(), ((TextBlock)elements[i]).Text);
                }

                Log.Comment("A valid Replace is still applied after the rejected one.");
                dataSource.Replace(index: 2, oldCount: 1, newCount: 1, reset: false);
                repeater.UpdateLayout();
                Verify.AreEqual("10000", ((TextBlock)repeater.TryGetElement(2)).Text);
                Verify.AreEqual("3", ((TextBlock)repeater.TryGetElement(3)).Text);
                Verify.AreSame(elements[3], repeater.TryGetElement(3));

                repeater.ElementIndexChanged -= onIndexChanged;
                repeater.ElementClearing -= onClearing;
                Content = null;
            });
        }

        // Scenario: on a keyed source, focus item 2 and move focus outside the repeater; while the element is losing focus
        //           (its own LostFocus handler, before the event reaches the repeater) do a stable Reset that keeps item 2's
        //           key, and again in a second repeater with a Reset that removes item 2's key.
        // Expected: when the key is kept, the element is reused for item 2 and, once scrolled away, recycled (its focus
        //           pin was released); when the key is removed, the element is cleared and every item shows its data.
        //           Focus stays outside the repeater in both cases.
        // A failure means: a focused container could stay pinned forever (leak) or be bound to a removed item when a
        //                  keyed reset happens while focus leaves it.
        [TestMethod]
        [TestProperty("Description", "Verifies the focus pin of an element that loses focus while it is in the unique id reset pool is released, whether its key survives the reset or not.")]
        public void VerifyFocusPinReleasedWhenFocusLeavesElementInUniqueIdResetPool()
        {
            VerifyFocusLeavesElementDuringUniqueIdReset(removeFocusedKey: false);
            VerifyFocusLeavesElementDuringUniqueIdReset(removeFocusedKey: true);
        }

        private void VerifyFocusLeavesElementDuringUniqueIdReset(bool removeFocusedKey)
        {
            Log.Comment("removeFocusedKey: " + removeFocusedKey);
            var data = new WinRTCollection(Enumerable.Range(0, 100).Select(i => (object)("Item #" + i)));
            object dataSource = null;
            RunOnUIThread.Execute(() => dataSource = MockItemsSource.CreateDataSource(data, supportsUniqueIds: true));
            var repeater = SetupFocusTestRepeater(dataSource, "<Button Height='50' Content='{Binding}'/>", null, out var scrollViewer, out var outsideButton);
            Button anchor = null;
            bool resetDone = false;
            int indexDuringReset = int.MinValue;
            UIElement realizedDuringReset = null;
            var cleared = new List<UIElement>();
            Exception handlerException = null;
            RoutedEventHandler onAnchorLostFocus = (sender, args) =>
            {
                if (resetDone)
                {
                    return;
                }

                resetDone = true;
                try
                {
                    if (removeFocusedKey)
                    {
                        var remaining = data.Where(item => (string)item != "Item #2").ToList();
                        data.ResetWith(remaining);
                    }
                    else
                    {
                        data.Reset();
                    }
                    indexDuringReset = repeater.GetElementIndex(anchor);
                    realizedDuringReset = repeater.TryGetElement(2);
                }
                catch (Exception e)
                {
                    // Asserted on the test thread; an exception escaping a queued focus event would end the test host.
                    handlerException = e;
                }
            };
            TypedEventHandler<ItemsRepeater, ItemsRepeaterElementClearingEventArgs> onClearing = (sender, args) => cleared.Add(args.Element);

            RunOnUIThread.Execute(() =>
            {
                anchor = (Button)repeater.TryGetElement(2);
                Verify.IsNotNull(anchor);
            });
            FocusAndWaitForGotFocus(anchor);

            RunOnUIThread.Execute(() =>
            {
                anchor.LostFocus += onAnchorLostFocus;
                repeater.ElementClearing += onClearing;
            });
            FocusAndWaitForGotFocus(outsideButton);

            RunOnUIThread.Execute(() =>
            {
                anchor.LostFocus -= onAnchorLostFocus;
                Verify.IsNull(handlerException, "The reset in the LostFocus handler did not throw: " + handlerException?.Message);
                Verify.IsTrue(resetDone, "The reset ran while the element was losing focus.");
                Verify.AreEqual(2, indexDuringReset, "During the reset the element was in the unique id reset pool with its index.");
                Verify.IsNull(realizedDuringReset, "During the reset the element was not realized.");

                repeater.UpdateLayout();
                Verify.AreSame(outsideButton, FocusManager.GetFocusedElement(repeater.XamlRoot));
                if (removeFocusedKey)
                {
                    Verify.IsTrue(cleared.Contains(anchor), "The element of the removed key is cleared.");
                    for (int i = 0; i < 10; i++)
                    {
                        var element = repeater.TryGetElement(i) as Button;
                        if (element != null)
                        {
                            Verify.AreEqual((string)data[i], (string)element.Content, $"Item {i} shows its data.");
                            Verify.AreNotEqual("Item #2", (string)element.Content);
                        }
                    }
                    Verify.AreEqual("Item #3", (string)((Button)repeater.TryGetElement(2)).Content);
                }
                else
                {
                    Verify.IsFalse(cleared.Contains(anchor), "The element of a kept key is not cleared.");
                    Verify.AreSame(anchor, repeater.TryGetElement(2), "The element is reused for its key.");
                    Verify.AreEqual(2, repeater.GetElementIndex(anchor));
                    Verify.AreEqual("Item #2", (string)anchor.Content);
                }
            });

            ScrollTo(scrollViewer, 3000);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(repeater.TryGetElement(2), "Item 2 is not kept realized by a leaked focus pin.");
                if (!removeFocusedKey)
                {
                    VerifyContainerRecycledAwayFrom(repeater, anchor, 2, data.Select(item => (string)item).ToList());
                }
                repeater.ElementClearing -= onClearing;
                Content = null;
            });
            IdleSynchronizer.Wait();
        }

        // Scenario: on a keyed source, focus item 2 and move focus outside the repeater; the element's LostFocus handler
        //           does a stable Reset (keeping the key) and a repeater LostFocus handler that runs after the repeater's
        //           own handling focuses the element again while it is still in the unique id reset pool.
        // Expected: the element is reused for item 2 and focused; it stays pinned (realized) while focused and scrolled
        //           away, and is recycled once focus leaves it.
        // A failure means: a container refocused during a keyed reset could lose focus tracking (recycled while focused)
        //                  or leak its pin.
        [TestMethod]
        [TestProperty("Description", "Verifies an element refocused while it is in the unique id reset pool keeps focus tracking: it stays pinned while focused and is released afterwards.")]
        public void VerifyRefocusingElementInUniqueIdResetPoolKeepsFocusTracking()
        {
            var data = new WinRTCollection(Enumerable.Range(0, 100).Select(i => (object)("Item #" + i)));
            object dataSource = null;
            RunOnUIThread.Execute(() => dataSource = MockItemsSource.CreateDataSource(data, supportsUniqueIds: true));
            var repeater = SetupFocusTestRepeater(dataSource, "<Button Height='50' Content='{Binding}'/>", null, out var scrollViewer, out var outsideButton);
            Button anchor = null;
            bool resetDone = false;
            bool refocused = false;
            bool refocusResult = false;
            int indexAtRefocus = int.MinValue;
            UIElement realizedAtRefocus = null;
            var anchorGotFocus = new ManualResetEvent(false);
            Exception handlerException = null;
            RoutedEventHandler onAnchorLostFocus = (sender, args) =>
            {
                if (!resetDone)
                {
                    resetDone = true;
                    try
                    {
                        data.Reset();
                    }
                    catch (Exception e)
                    {
                        // Asserted on the test thread; an exception escaping a queued focus event would end the test host.
                        handlerException = e;
                    }
                }
            };
            RoutedEventHandler onRepeaterLostFocus = (sender, args) =>
            {
                if (resetDone && !refocused)
                {
                    refocused = true;
                    try
                    {
                        indexAtRefocus = repeater.GetElementIndex(anchor);
                        realizedAtRefocus = repeater.TryGetElement(2);
                        refocusResult = anchor.Focus(FocusState.Programmatic);
                    }
                    catch (Exception e)
                    {
                        handlerException = handlerException ?? e;
                    }
                }
            };
            RoutedEventHandler onAnchorGotFocus = (sender, args) => anchorGotFocus.Set();

            RunOnUIThread.Execute(() =>
            {
                anchor = (Button)repeater.TryGetElement(2);
                Verify.IsNotNull(anchor);
            });
            FocusAndWaitForGotFocus(anchor);

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    anchor.LostFocus += onAnchorLostFocus;
                    // Registered after the repeater subscribed during its first layout, so it runs after the repeater
                    // has processed the LostFocus.
                    repeater.LostFocus += onRepeaterLostFocus;
                    anchor.GotFocus += onAnchorGotFocus;
                    Verify.IsTrue(outsideButton.Focus(FocusState.Programmatic));
                });

                Verify.IsTrue(anchorGotFocus.WaitOne(DefaultWaitTimeInMS), "Waiting for the element to be focused again.");
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsNull(handlerException, "The focus event handlers did not throw: " + handlerException?.Message);
                    Verify.IsTrue(resetDone);
                    Verify.IsTrue(refocused);
                    Verify.IsTrue(refocusResult, "The element in the reset pool can take focus.");
                    Verify.AreEqual(2, indexAtRefocus, "The element was refocused while in the reset pool with its index.");
                    Verify.IsNull(realizedAtRefocus, "The element was not realized when it was refocused.");
                    Verify.AreSame(anchor, FocusManager.GetFocusedElement(repeater.XamlRoot));
                    Verify.AreSame(anchor, repeater.TryGetElement(2), "The focused element is reused for its key.");
                    Verify.AreEqual("Item #2", (string)anchor.Content);
                });

                ScrollTo(scrollViewer, 3000);

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(2, repeater.GetElementIndex(anchor), "The focused element stays pinned while scrolled away.");
                    Verify.AreSame(anchor, repeater.TryGetElement(2));
                    Verify.AreSame(anchor, FocusManager.GetFocusedElement(repeater.XamlRoot));
                });

                FocusAndWaitForGotFocus(outsideButton);

                RunOnUIThread.Execute(() =>
                {
                    repeater.InvalidateMeasure();
                    repeater.UpdateLayout();
                    Verify.IsNull(repeater.TryGetElement(2), "Once unfocused, the scrolled-away element is released.");
                    Verify.AreEqual(-1, repeater.GetElementIndex(anchor));
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    anchor.LostFocus -= onAnchorLostFocus;
                    repeater.LostFocus -= onRepeaterLostFocus;
                    anchor.GotFocus -= onAnchorGotFocus;
                    Content = null;
                });
            }
        }

        // Scenario: focus item 0 and let the focus events settle; then in one UI tick focus item 1, switch the repeater's
        //           Layout, lay out and focus item 0 again, before the queued focus events are dispatched.
        // Expected: item 0 ends up focused and reused for index 0, each index has exactly one container, and after focus
        //           leaves the repeater and the view scrolls away neither item 0 nor item 1 stays realized.
        // A failure means: refocusing an element during a layout switch could leak a focus pin and keep a container
        //                  realized forever.
        [TestMethod]
        [TestProperty("Description", "Verifies focus pins stay balanced when the previously focused item is focused again in the same tick as a Layout switch, before queued focus events run.")]
        public void VerifyRefocusingPreviousItemDuringLayoutSwitchBalancesPins()
        {
            var data = new ObservableCollection<string>(Enumerable.Range(0, 100).Select(i => "Item #" + i));
            var repeater = SetupFocusTestRepeater(data, "<Button Height='50' Content='{Binding}'/>", null, out var scrollViewer, out var outsideButton);
            Button item0 = null;
            Button item1 = null;
            var item0GotFocus = new ManualResetEvent(false);
            RoutedEventHandler onItem0GotFocus = (sender, args) => item0GotFocus.Set();

            RunOnUIThread.Execute(() =>
            {
                item0 = (Button)repeater.TryGetElement(0);
                item1 = (Button)repeater.TryGetElement(1);
                Verify.IsNotNull(item0);
                Verify.IsNotNull(item1);
            });
            FocusAndWaitForGotFocus(item0);

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    item0.GotFocus += onItem0GotFocus;
                    Verify.IsTrue(item1.Focus(FocusState.Programmatic));
                    repeater.Layout = new StackLayout();
                    Content.UpdateLayout();
                    Verify.AreSame(item0, repeater.TryGetElement(0), "The previously focused element is reused after the layout switch.");
                    Verify.AreSame(item1, repeater.TryGetElement(1), "The focused element is reused after the layout switch.");
                    Verify.IsTrue(item0.Focus(FocusState.Programmatic));
                });

                Verify.IsTrue(item0GotFocus.WaitOne(DefaultWaitTimeInMS), "Waiting for item 0 to get focus again.");
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreSame(item0, FocusManager.GetFocusedElement(repeater.XamlRoot));
                    Verify.AreSame(item0, repeater.TryGetElement(0));
                    Verify.AreSame(item1, repeater.TryGetElement(1));
                    int containersFor0 = 0;
                    int containersFor1 = 0;
                    for (int i = 0; i < VisualTreeHelper.GetChildrenCount(repeater); i++)
                    {
                        int index = repeater.GetElementIndex((UIElement)VisualTreeHelper.GetChild(repeater, i));
                        containersFor0 += index == 0 ? 1 : 0;
                        containersFor1 += index == 1 ? 1 : 0;
                    }
                    Verify.AreEqual(1, containersFor0, "One container for item 0.");
                    Verify.AreEqual(1, containersFor1, "One container for item 1.");
                });

                FocusAndWaitForGotFocus(outsideButton);
                ScrollTo(scrollViewer, 3000);

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsNull(repeater.TryGetElement(0), "Item 0 is not kept realized by a leaked pin.");
                    Verify.IsNull(repeater.TryGetElement(1), "Item 1 is not kept realized by a leaked pin.");
                    VerifyContainerRecycledAwayFrom(repeater, item0, 0, data);
                    VerifyContainerRecycledAwayFrom(repeater, item1, 1, data);
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    item0.GotFocus -= onItem0GotFocus;
                    Content = null;
                });
            }
        }

        // Scenario: focus item 0 and let the focus events settle; then in one UI tick focus item 1 and switch the
        //           repeater's Layout (before the queued LostFocus/GotFocus run). Item 0 is not focused again: the focus
        //           events settle with item 1 focused. Scroll far away while item 1 keeps focus, then move focus outside.
        // Expected: after the switch both elements are reused for their items. Once the focus events ran, item 0 is no
        //           longer pinned: scrolled away it is not realized (its container is recycled) while the focused item 1
        //           stays realized for its item; after focus leaves the repeater item 1 is released too.
        // A failure means: moving focus in the same tick as a Layout switch could leak the previously focused item's pin
        //                  and keep its container realized forever.
        [TestMethod]
        [TestProperty("Description", "Verifies the previously focused item's pin is released when focus moves to another item in the same tick as a Layout switch and the previous item is not focused again.")]
        public void VerifyPreviousFocusPinReleasedAfterLayoutSwitchWithoutRefocus()
        {
            var data = new ObservableCollection<string>(Enumerable.Range(0, 100).Select(i => "Item #" + i));
            var repeater = SetupFocusTestRepeater(data, "<Button Height='50' Content='{Binding}'/>", null, out var scrollViewer, out var outsideButton);
            Button item0 = null;
            Button item1 = null;
            var item0LostFocus = new ManualResetEvent(false);
            var item1GotFocus = new ManualResetEvent(false);
            RoutedEventHandler onItem0LostFocus = (sender, args) => item0LostFocus.Set();
            RoutedEventHandler onItem1GotFocus = (sender, args) => item1GotFocus.Set();

            RunOnUIThread.Execute(() =>
            {
                item0 = (Button)repeater.TryGetElement(0);
                item1 = (Button)repeater.TryGetElement(1);
                Verify.IsNotNull(item0);
                Verify.IsNotNull(item1);
            });
            FocusAndWaitForGotFocus(item0);

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    item0.LostFocus += onItem0LostFocus;
                    item1.GotFocus += onItem1GotFocus;
                    Verify.IsTrue(item1.Focus(FocusState.Programmatic));
                    repeater.Layout = new StackLayout();
                    Content.UpdateLayout();
                    Verify.AreSame(item1, FocusManager.GetFocusedElement(repeater.XamlRoot), "Focus moved to item 1 synchronously.");
                    Verify.AreSame(item0, repeater.TryGetElement(0), "The previously focused element is reused after the layout switch.");
                    Verify.AreSame(item1, repeater.TryGetElement(1), "The focused element is reused after the layout switch.");
                });

                Verify.IsTrue(item0LostFocus.WaitOne(DefaultWaitTimeInMS), "Waiting for item 0 to lose focus.");
                Verify.IsTrue(item1GotFocus.WaitOne(DefaultWaitTimeInMS), "Waiting for item 1 to get focus.");
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreSame(item1, FocusManager.GetFocusedElement(repeater.XamlRoot));
                    Verify.AreSame(item0, repeater.TryGetElement(0));
                    Verify.AreSame(item1, repeater.TryGetElement(1));
                    Verify.AreEqual("Item #0", (string)item0.Content);
                    Verify.AreEqual("Item #1", (string)item1.Content);
                    VerifyRealizedContainersShowTheirItems(repeater, data);
                });

                ScrollTo(scrollViewer, 3000);

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsNull(repeater.TryGetElement(0), "Item 0 is not kept realized by a leaked focus pin.");
                    VerifyContainerRecycledAwayFrom(repeater, item0, 0, data);
                    Verify.AreSame(item1, FocusManager.GetFocusedElement(repeater.XamlRoot), "Item 1 keeps focus while scrolled away.");
                    Verify.AreSame(item1, repeater.TryGetElement(1), "The focused item 1 stays pinned while scrolled away.");
                    Verify.AreEqual(1, repeater.GetElementIndex(item1));
                    Verify.AreEqual("Item #1", (string)item1.Content);
                    VerifyRealizedContainersShowTheirItems(repeater, data);
                });

                FocusAndWaitForGotFocus(outsideButton);

                RunOnUIThread.Execute(() =>
                {
                    repeater.InvalidateMeasure();
                    repeater.UpdateLayout();
                    Verify.IsNull(repeater.TryGetElement(1), "Once unfocused, the scrolled-away item 1 is released.");
                    VerifyContainerRecycledAwayFrom(repeater, item1, 1, data);
                    Verify.IsNull(repeater.TryGetElement(0), "Item 0 stays released.");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    item0.LostFocus -= onItem0LostFocus;
                    item1.GotFocus -= onItem1GotFocus;
                    Content = null;
                });
            }
        }

        // Scenario: on a keyed source, focus item 2 and let the focus events settle; then focus item 3. Item 2's own
        //           LostFocus handler (which runs before the event reaches the repeater) switches the repeater's Layout:
        //           focus is already on item 3, so item 2's element waits for its focus event while every element is in
        //           the unique id reset pool, and the repeater then handles the focus events while item 2 is still there.
        //           Let the layout and focus events settle with item 3 focused and, WITHOUT any further focus change,
        //           scroll far away; then move focus outside the repeater.
        // Expected: both elements are reused for their keys after the switch. Scrolled away, item 2 is not realized (its
        //           container is recycled) while the focused item 3 stays realized for its item; once focus leaves the
        //           repeater item 3 is released too.
        // A failure means: switching the Layout of a keyed repeater while focus moves between items could keep the
        //                  previously focused container pinned until some later, unrelated focus change.
        [TestMethod]
        [TestProperty("Description", "Verifies the pin of an item that loses focus while a Layout switch puts it in the unique id reset pool is released when it leaves the pool, without another focus change.")]
        public void VerifyFocusPinReleasedWhenLayoutSwitchesWhileItemLosesFocus()
        {
            var data = new WinRTCollection(Enumerable.Range(0, 100).Select(i => (object)("Item #" + i)));
            var items = data.Select(item => (string)item).ToList();
            object dataSource = null;
            RunOnUIThread.Execute(() => dataSource = MockItemsSource.CreateDataSource(data, supportsUniqueIds: true));
            var repeater = SetupFocusTestRepeater(dataSource, "<Button Height='50' Content='{Binding}'/>", null, out var scrollViewer, out var outsideButton);
            Button item2 = null;
            Button item3 = null;
            bool layoutSwitched = false;
            object focusedDuringSwitch = null;
            int item2IndexAfterSwitch = int.MinValue;
            UIElement realized2AfterSwitch = null;
            bool item3GotFocusSeen = false;
            int item2IndexAtItem3GotFocus = int.MinValue;
            UIElement realized2AtItem3GotFocus = null;
            var item3GotFocus = new ManualResetEvent(false);
            Exception handlerException = null;
            RoutedEventHandler onItem2LostFocus = (sender, args) =>
            {
                if (layoutSwitched)
                {
                    return;
                }

                layoutSwitched = true;
                try
                {
                    focusedDuringSwitch = FocusManager.GetFocusedElement(repeater.XamlRoot);
                    repeater.Layout = new StackLayout();
                    item2IndexAfterSwitch = repeater.GetElementIndex(item2);
                    realized2AfterSwitch = repeater.TryGetElement(2);
                }
                catch (Exception e)
                {
                    // Asserted on the test thread; an exception escaping a queued focus event would end the test host.
                    handlerException = e;
                }
            };
            RoutedEventHandler onItem3GotFocus = (sender, args) =>
            {
                if (!item3GotFocusSeen)
                {
                    item3GotFocusSeen = true;
                    item2IndexAtItem3GotFocus = repeater.GetElementIndex(item2);
                    realized2AtItem3GotFocus = repeater.TryGetElement(2);
                }
                item3GotFocus.Set();
            };

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(repeater.ItemsSourceView.HasKeyIndexMapping, "The source has unique ids.");
                item2 = (Button)repeater.TryGetElement(2);
                item3 = (Button)repeater.TryGetElement(3);
                Verify.IsNotNull(item2);
                Verify.IsNotNull(item3);
            });
            FocusAndWaitForGotFocus(item2);

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    item2.LostFocus += onItem2LostFocus;
                    item3.GotFocus += onItem3GotFocus;
                    Verify.IsTrue(item3.Focus(FocusState.Programmatic));
                });

                Verify.IsTrue(item3GotFocus.WaitOne(DefaultWaitTimeInMS), "Waiting for item 3 to get focus.");
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsNull(handlerException, "Switching the Layout in the LostFocus handler did not throw: " + handlerException?.Message);
                    Verify.IsTrue(layoutSwitched, "The Layout was switched while item 2 was losing focus.");
                    Verify.AreSame(item3, focusedDuringSwitch, "Focus was already on item 3 when the Layout was switched.");
                    Verify.AreEqual(2, item2IndexAfterSwitch, "After the switch item 2's element keeps its index in the reset pool.");
                    Verify.IsNull(realized2AfterSwitch, "After the switch item 2's element is not realized.");
                    Log.Comment($"At item 3's GotFocus: item 2's element index {item2IndexAtItem3GotFocus}, realized: {realized2AtItem3GotFocus != null}");
                    Verify.IsTrue(item3GotFocusSeen, "Scenario precondition: item 3's GotFocus was raised.");
                    Verify.AreEqual(2, item2IndexAtItem3GotFocus, "Scenario precondition: item 3's GotFocus was handled while item 2's element was still in the reset pool (index 2).");
                    Verify.IsNull(realized2AtItem3GotFocus, "Scenario precondition: item 3's GotFocus was handled before the new layout realized item 2 again.");

                    Verify.AreSame(item3, FocusManager.GetFocusedElement(repeater.XamlRoot));
                    Verify.AreSame(item2, repeater.TryGetElement(2), "Item 2's element is reused for its key.");
                    Verify.AreSame(item3, repeater.TryGetElement(3), "Item 3's element is reused for its key.");
                    Verify.AreEqual("Item #2", (string)item2.Content);
                    Verify.AreEqual("Item #3", (string)item3.Content);
                    VerifyRealizedContainersShowTheirItems(repeater, items);
                });

                // No focus change from here until the checks below.
                ScrollTo(scrollViewer, 3000);

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreSame(item3, FocusManager.GetFocusedElement(repeater.XamlRoot), "Item 3 keeps focus while scrolled away.");
                    Verify.IsNull(repeater.TryGetElement(2), "Item 2 is released once it leaves the reset pool, without another focus change.");
                    VerifyContainerRecycledAwayFrom(repeater, item2, 2, items);
                    Verify.AreSame(item3, repeater.TryGetElement(3), "The focused item 3 stays pinned while scrolled away.");
                    Verify.AreEqual(3, repeater.GetElementIndex(item3));
                    Verify.AreEqual("Item #3", (string)item3.Content);
                    VerifyRealizedContainersShowTheirItems(repeater, items);
                });

                FocusAndWaitForGotFocus(outsideButton);

                RunOnUIThread.Execute(() =>
                {
                    repeater.InvalidateMeasure();
                    repeater.UpdateLayout();
                    Verify.IsNull(repeater.TryGetElement(3), "Once unfocused, the scrolled-away item 3 is released.");
                    VerifyContainerRecycledAwayFrom(repeater, item3, 3, items);
                    Verify.IsNull(repeater.TryGetElement(2), "Item 2 stays released.");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    item2.LostFocus -= onItem2LostFocus;
                    item3.GotFocus -= onItem3GotFocus;
                    Content = null;
                });
            }
        }

        // Scenario: on a keyed source whose items 0 and 1 have the same key, realize all items and do a stable Reset.
        // Expected: the Reset is rejected with E_FAIL.
        // A failure means: duplicate keys would silently map two items to one container during a stable reset.
        [TestMethod]
        [TestProperty("Description", "Verifies a stable reset of a keyed source with duplicate unique ids is rejected with E_FAIL.")]
        public void VerifyDuplicateUniqueIdsAreRejectedDuringStableReset()
        {
            var data = new WinRTCollection(new object[] { "A", "A", "B", "C" });
            RunOnUIThread.Execute(() =>
            {
                var repeater = new ItemsRepeater() {
                    ItemsSource = MockItemsSource.CreateDataSource(data, supportsUniqueIds: true),
                    ItemTemplate = XamlReader.Load(@"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><TextBlock Text='{Binding}' Height='20'/></DataTemplate>"),
                    VerticalAlignment = VerticalAlignment.Top
                };
                Content = repeater;
                Content.UpdateLayout();

                Verify.IsTrue(repeater.ItemsSourceView.HasKeyIndexMapping);
                Verify.AreEqual(repeater.ItemsSourceView.KeyFromIndex(0), repeater.ItemsSourceView.KeyFromIndex(1), "Items 0 and 1 share a key.");
                for (int i = 0; i < 4; i++)
                {
                    Verify.AreEqual((string)data[i], ((TextBlock)repeater.TryGetElement(i)).Text);
                }

                Exception caught = null;
                try
                {
                    data.Reset();
                }
                catch (Exception e)
                {
                    caught = e;
                }

                Verify.IsNotNull(caught, "A stable reset with duplicate keys is rejected.");
                Log.Comment($"Caught {caught.GetType().Name}: HResult=0x{caught.HResult:X8} '{caught.Message}'");
                Verify.AreEqual(E_FAIL, caught.HResult);

                Content = null;
            });
        }

        // Scenario: remove the focused item (a) when it is the last item and containers are Buttons, (b) when containers
        //           are StackPanels whose Button has focus, (c) when a transition provider animates the removal of a
        //           middle item and (d) of the last item.
        // Expected: focus stays on a Button of a remaining item inside the repeater, every realized container shows its
        //           item, and once focus leaves and the view scrolls away no container stays realized (no leaked pin).
        //           When the removal is animated, focus moves to the adjacent item: the next one, or the previous one
        //           when the last item was removed. Which remaining item ends up focused after a non-animated removal is
        //           not asserted (product concern PC-FOCUS-ON-REMOVE).
        // A failure means: removing the focused item could leave focus on a recycled container, move it away from the
        //                  removed item's neighbor, or leak focus pins.
        [TestMethod]
        [TestProperty("Description", "Verifies removing the focused item keeps focus on a remaining item inside the repeater and leaks no focus pin, for the last item, non-Control containers and animated removals; animated removals focus the adjacent item.")]
        public void VerifyRemovingFocusedItemKeepsFocusInRepeaterWithoutLeakingPins()
        {
            VerifyRemovingFocusedItem("Last Button item", "<Button Height='50' Content='{Binding}'/>", useTransitionProvider: false, removeLastItem: true, expectedFocusedItem: null);
            VerifyRemovingFocusedItem("StackPanel container", "<StackPanel Height='50'><Button Content='{Binding}'/></StackPanel>", useTransitionProvider: false, removeLastItem: false, expectedFocusedItem: null);
            VerifyRemovingFocusedItem("Animated removal", "<Button Height='50' Content='{Binding}'/>", useTransitionProvider: true, removeLastItem: false, expectedFocusedItem: "Item #3");
            VerifyRemovingFocusedItem("Animated removal of the last item", "<Button Height='50' Content='{Binding}'/>", useTransitionProvider: true, removeLastItem: true, expectedFocusedItem: "Item #4");
        }

        // expectedFocusedItem: the item whose Button must have focus after the removal, or null when it is not asserted.
        private void VerifyRemovingFocusedItem(string scenario, string itemContent, bool useTransitionProvider, bool removeLastItem, string expectedFocusedItem)
        {
            Log.Comment("Scenario: " + scenario);
            // Six 50px items fill the 300px viewport exactly, so every item is realized and nothing scrolls before the
            // removal.
            var data = new ObservableCollection<string>(Enumerable.Range(0, 6).Select(i => "Item #" + i));
            ItemCollectionTransitionProvider provider = null;
            if (useTransitionProvider)
            {
                RunOnUIThread.Execute(() => provider = new LinedFlowLayoutItemCollectionTransitionProvider());
            }
            var repeater = SetupFocusTestRepeater(data, itemContent, provider, out var scrollViewer, out var outsideButton);

            int removedIndex = removeLastItem ? data.Count - 1 : 2;
            string removedItem = data[removedIndex];
            Control focusTarget = null;
            RunOnUIThread.Execute(() =>
            {
                for (int i = 0; i < data.Count; i++)
                {
                    Verify.IsNotNull(repeater.TryGetElement(i), $"Item {i} is realized.");
                }
                focusTarget = GetFocusableControl(repeater.TryGetElement(removedIndex));
                Verify.IsNotNull(focusTarget);
            });
            FocusAndWaitForGotFocus(focusTarget);

            RunOnUIThread.Execute(() => data.RemoveAt(removedIndex));
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var focused = FocusManager.GetFocusedElement(repeater.XamlRoot) as Button;
                Log.Comment($"Focused after removing '{removedItem}': {(focused == null ? "null" : focused.Content)}");
                Verify.IsNotNull(focused, "A Button has focus.");
                UIElement container = focused;
                while (container != null && VisualTreeHelper.GetParent(container) != repeater)
                {
                    container = VisualTreeHelper.GetParent(container) as UIElement;
                }
                Verify.IsNotNull(container, "Focus stays inside the repeater.");
                int focusedIndex = repeater.GetElementIndex(container);
                Verify.IsGreaterThanOrEqual(focusedIndex, 0, "The focused container represents a remaining item.");
                Verify.AreEqual(data[focusedIndex], (string)focused.Content, "The focused container shows its item.");
                Verify.AreNotEqual(removedItem, (string)focused.Content);
                if (expectedFocusedItem != null)
                {
                    Verify.AreEqual(expectedFocusedItem, (string)focused.Content, "Focus moved to the removed item's neighbor.");
                }
                VerifyRealizedContainersShowTheirItems(repeater, data);
            });

            FocusAndWaitForGotFocus(outsideButton);

            // Make the list scrollable and scroll to its end: unpinned containers of the first items must be recycled.
            double scrollableHeight = 0;
            RunOnUIThread.Execute(() =>
            {
                for (int i = 0; i < 20; i++)
                {
                    data.Add("Added #" + i);
                }
                Content.UpdateLayout();
                scrollableHeight = scrollViewer.ScrollableHeight;
            });
            IdleSynchronizer.Wait();
            ScrollTo(scrollViewer, scrollableHeight);

            RunOnUIThread.Execute(() =>
            {
                repeater.InvalidateMeasure();
                repeater.UpdateLayout();
                for (int i = 0; i < 5; i++)
                {
                    Verify.IsNull(repeater.TryGetElement(i), $"Item {i} is not kept realized by a leaked pin.");
                }
                VerifyRealizedContainersShowTheirItems(repeater, data);
                Content = null;
            });
            IdleSynchronizer.Wait();
        }

        // The container no longer represents its original item: it is either unrealized (-1) or was recycled and reused
        // for another realized item, which it then shows.
        private static void VerifyContainerRecycledAwayFrom(ItemsRepeater repeater, Button container, int originalIndex, IList<string> data)
        {
            int index = repeater.GetElementIndex(container);
            Log.Comment($"Container of item {originalIndex} now has index {index}.");
            Verify.AreNotEqual(originalIndex, index, $"The container of item {originalIndex} no longer represents it.");
            if (index >= 0)
            {
                Verify.AreSame(container, repeater.TryGetElement(index), "A reused container is the realized element of its new index.");
                Verify.AreEqual(data[index], (string)container.Content, "A reused container shows its new item.");
            }
        }

        private static void VerifyRealizedContainersShowTheirItems(ItemsRepeater repeater, IList<string> data)
        {
            for (int i = 0; i < data.Count; i++)
            {
                var element = repeater.TryGetElement(i);
                if (element != null)
                {
                    var button = (element as Button) ?? (Button)((Panel)element).Children[0];
                    Verify.AreEqual(data[i], (string)button.Content, $"Item {i} shows its data.");
                }
            }
        }

        private ItemsRepeater SetupFocusTestRepeater(object itemsSource, string itemContent, ItemCollectionTransitionProvider transitionProvider, out ScrollViewer scrollViewer, out Button outsideButton)
        {
            ItemsRepeater repeater = null;
            ScrollViewer sv = null;
            Button outside = null;
            RunOnUIThread.Execute(() =>
            {
                repeater = new ItemsRepeater() {
                    ItemsSource = itemsSource,
                    ItemTemplate = XamlReader.Load(@"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>" + itemContent + @"</DataTemplate>"),
                    Layout = new StackLayout(),
                    HorizontalCacheLength = 0.0,
                    VerticalCacheLength = 0.0
                };
                if (transitionProvider != null)
                {
                    repeater.ItemTransitionProvider = transitionProvider;
                }

                sv = new ScrollViewer() { Content = repeater, Width = 200, Height = 300 };
                outside = new Button() { Content = "Outside" };
                var root = new StackPanel();
                root.Children.Add(outside);
                root.Children.Add(sv);
                Content = root;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();
            scrollViewer = sv;
            outsideButton = outside;
            return repeater;
        }

        private void FocusAndWaitForGotFocus(Control control)
        {
            var gotFocus = new ManualResetEvent(false);
            RoutedEventHandler onGotFocus = (sender, args) => gotFocus.Set();
            RunOnUIThread.Execute(() =>
            {
                control.GotFocus += onGotFocus;
                if (FocusManager.GetFocusedElement(control.XamlRoot) == control)
                {
                    gotFocus.Set();
                }
                else
                {
                    Verify.IsTrue(control.Focus(FocusState.Programmatic), "Focus() succeeded.");
                }
            });
            bool received = gotFocus.WaitOne(DefaultWaitTimeInMS);
            RunOnUIThread.Execute(() => control.GotFocus -= onGotFocus);
            Verify.IsTrue(received, "Waiting for GotFocus.");
            IdleSynchronizer.Wait();
        }

        // Builds a Replace whose old and new starting indices differ (ViewManager::OnItemsSourceChanged rejects it). No
        // public route produces such args from a test: every .NET NotifyCollectionChangedEventArgs Replace constructor
        // takes a single starting index, its index properties are non-virtual, and CsWinRT creates the native WinRT
        // args from those properties when the event crosses the ABI. RawNotificationItemsSource (used by
        // VerifyInvalidReplaceNotificationsThrow) can only raise equal indices. So the old starting index is set on the
        // args object; the Verify calls below fail loudly if the field ever changes instead of silently testing nothing.
        private class MismatchedReplaceItemsSource : CustomItemsSource
        {
            public MismatchedReplaceItemsSource(List<int> source) : base(source) { }

            public void RaiseReplace(int oldStartingIndex, int newStartingIndex)
            {
                var args = CollectionChangeEventArgsConverters.CreateNotifyArgs(
                    global::System.Collections.Specialized.NotifyCollectionChangedAction.Replace,
                    oldStartingIndex: newStartingIndex,
                    oldItemsCount: 1,
                    newStartingIndex: newStartingIndex,
                    newItemsCount: 1);
                var field = typeof(global::System.Collections.Specialized.NotifyCollectionChangedEventArgs).GetField(
                    "_oldStartingIndex",
                    global::System.Reflection.BindingFlags.Instance | global::System.Reflection.BindingFlags.NonPublic);
                Verify.IsNotNull(field, "NotifyCollectionChangedEventArgs._oldStartingIndex exists.");
                field.SetValue(args, oldStartingIndex);
                Verify.AreEqual(oldStartingIndex, args.OldStartingIndex);
                Verify.AreEqual(newStartingIndex, args.NewStartingIndex);
                OnItemsSourceChanged(args);
            }
        }

        // Raises collection change notifications without modifying the underlying data.
        private class RawNotificationItemsSource : CustomItemsSource
        {
            public RawNotificationItemsSource(List<int> source) : base(source) { }

            public void RaiseReplace(int index, int oldCount, int newCount)
            {
                OnItemsSourceChanged(CollectionChangeEventArgsConverters.CreateNotifyArgs(
                    global::System.Collections.Specialized.NotifyCollectionChangedAction.Replace,
                    oldStartingIndex: index,
                    oldItemsCount: oldCount,
                    newStartingIndex: index,
                    newItemsCount: newCount));
            }
        }

        private int DefaultWaitTime = 2000;
    }
}
