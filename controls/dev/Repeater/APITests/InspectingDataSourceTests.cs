// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests.Common;
using MUXControlsTestApp.Utilities;
using System.Collections;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.Collections.Specialized;
using System.Linq;
using Windows.Foundation.Collections;
using Common;
using System;
using Microsoft.UI.Xaml.Controls;
using MUXControlsTestApp.Utils;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;
using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests.Common.HResults;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests
{
    
    [TestClass]
    public partial class InspectingDataSourceTests : ApiTestBase
    {

        // Scenario: create an ItemsSourceView from null and from an object that is not a supported collection.
        // Expected: both fail with E_INVALIDARG.
        // A failure means: unsupported items sources would be accepted and fail later in less obvious ways.
        [TestMethod]
        [TestProperty("Description", "Verifies ItemsSourceView rejects a null source and a source that is not a supported collection with E_INVALIDARG.")]
        public void VerifyItemsSourceViewRejectsInvalidSources()
        {
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(E_INVALIDARG, CaptureHResult(() => new ItemsSourceView(null)), "null source");
                Verify.AreEqual(E_INVALIDARG, CaptureHResult(() => new ItemsSourceView(42)), "int source");
                Verify.AreEqual(E_INVALIDARG, CaptureHResult(() => new ItemsSourceView(new object())), "object source");

                Log.Comment("Positive control: a list is a supported source.");
                var view = new ItemsSourceView(new List<int>() { 7, 8 });
                Verify.AreEqual(2, view.Count);
                Verify.AreEqual(8, view.GetAt(1));
            });
        }

        // Scenario: call KeyFromIndex and IndexFromKey on an ItemsSourceView over a plain list without key mapping.
        // Expected: both fail with E_NOTIMPL.
        // A failure means: apps could get made-up keys for sources that do not provide unique ids.
        [TestMethod]
        [TestProperty("Description", "Verifies KeyFromIndex and IndexFromKey fail with E_NOTIMPL when the source does not implement IKeyIndexMapping.")]
        public void VerifyKeyIndexMappingNotImplementedWithoutMappingSource()
        {
            RunOnUIThread.Execute(() =>
            {
                var view = new ItemsSourceView(new ObservableCollection<int>(Enumerable.Range(0, 5)));
                Verify.IsFalse(view.HasKeyIndexMapping);
                Verify.AreEqual(E_NOTIMPL, CaptureHResult(() => view.KeyFromIndex(0)), "KeyFromIndex");
                Verify.AreEqual(E_NOTIMPL, CaptureHResult(() => view.IndexFromKey("0")), "IndexFromKey");
            });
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

        [TestMethod]
        public void CanCreateFromIBindableIterable()
        {
            RunOnUIThread.Execute(() =>
            {
                var dataSource = new ItemsSourceView(AsIterableOnly(Enumerable.Range(0, 100)));
                Verify.AreEqual(100, dataSource.Count);
                Verify.AreEqual(4, dataSource.GetAt(4));
            });
        }

        //[TestMethod] 24022837
        public void CanCreateFromInccIBindableVector()
        {
            RunOnUIThread.Execute(() =>
            {
                var data = new ObservableCollection<string>(Enumerable.Range(0, 100).Select(i => string.Format("Item #{0}", i)));
                var dataSource = new ItemsSourceView(data);
                var recorder = new CollectionChangeRecorder(dataSource);
                Verify.AreEqual(100, dataSource.Count);
                Verify.AreEqual("Item #4", (string)dataSource.GetAt(4));

                data.Insert(4, "Inserted Item");
                data.RemoveAt(7);
                data[15] = "Replaced Item";
                data.Clear();

                VerifyRecordedCollectionChanges(
                    expected: new NotifyCollectionChangedEventArgs[]
                    {
                        CollectionChangeEventArgsConverters.CreateNotifyArgs(NotifyCollectionChangedAction.Add, -1, 0, 4, 1),
                        CollectionChangeEventArgsConverters.CreateNotifyArgs(NotifyCollectionChangedAction.Remove, 7, 1, -1, 0),
                        CollectionChangeEventArgsConverters.CreateNotifyArgs(NotifyCollectionChangedAction.Replace, 15, 1, 15, 1),
                        CollectionChangeEventArgsConverters.CreateNotifyArgs(NotifyCollectionChangedAction.Reset, -1, 0, -1, 0)
                    },
                    actual: recorder.RecordedArgs);
            });
        }

        [TestMethod]
        [TestProperty("Ignore", "True")] // TODO 33571470: MUXC desktop disabled test: CanCreateFromIObservableVector
        public void CanCreateFromIObservableVector()
        {
            RunOnUIThread.Execute(() =>
            {
                var data = new WinRTObservableVector(Enumerable.Range(0, 100).Select(i => string.Format("Item #{0}", i)));
                var dataSource = new ItemsSourceView(data);
                var recorder = new CollectionChangeRecorder(dataSource);
                Verify.AreEqual(100, dataSource.Count);
                Verify.AreEqual("Item #4", (string)dataSource.GetAt(4));
                Verify.IsFalse(dataSource.HasKeyIndexMapping);

                data.Insert(4, "Inserted Item");
                data.RemoveAt(7);
                data[15] = "Replaced Item";
                data.Clear();

                VerifyRecordedCollectionChanges(
                    expected: new NotifyCollectionChangedEventArgs[]
                    {
                     CollectionChangeEventArgsConverters.CreateNotifyArgs(NotifyCollectionChangedAction.Add, -1, 0, 4, 1),
                     CollectionChangeEventArgsConverters.CreateNotifyArgs(NotifyCollectionChangedAction.Remove, 7, 1, -1, 0),
                     CollectionChangeEventArgsConverters.CreateNotifyArgs(NotifyCollectionChangedAction.Replace, 15, 1, 15, 1),
                     CollectionChangeEventArgsConverters.CreateNotifyArgs(NotifyCollectionChangedAction.Reset, -1, 0, -1, 0),
                    },
                    actual: recorder.RecordedArgs);
            });
        }

        [TestMethod]
        public void VerifyUniqueIdMappingInterface()
        {
            RunOnUIThread.Execute(() =>
            {
                var data = new ObservableVectorWithUniqueIds(Enumerable.Range(0, 10));
                var dataSource = new ItemsSourceView(data);
                Verify.AreEqual(10, dataSource.Count);
                Verify.AreEqual(true, dataSource.HasKeyIndexMapping);
                Verify.AreEqual(5, dataSource.IndexFromKey("5"));
                Verify.AreEqual("5", dataSource.KeyFromIndex(5));
            });
        }

        [TestMethod]
        public void VerifyIndexOfBehavior()
        {
            RunOnUIThread.Execute(() =>
            {
                var collections = new List<IEnumerable>();
                collections.Add(new ObservableVectorWithUniqueIds(Enumerable.Range(0, 10)));
                collections.Add(new ObservableCollection<int>(Enumerable.Range(0,10)));

                foreach(var collection in collections)
                {
                    var dataSource = new ItemsSourceView(collection);
                    foreach(int i in collection)
                    {
                        Verify.AreEqual(i, dataSource.IndexOf(i));
                    }

                    Verify.AreEqual(-1, dataSource.IndexOf(11));
                }

                // Enumerabl.Range returns IEnumerable which does not provide IndexOf
                var testingItemsSourceView = new ItemsSourceView(AsIterableOnly(Enumerable.Range(0, 10)));
                var index = -1;
                try
                {
                    index = testingItemsSourceView.IndexOf(0);
                }catch(Exception){ }
                Verify.AreEqual(-1, index);


                var nullContainingEnumerable = new CustomEnumerable();
                testingItemsSourceView = new ItemsSourceView(nullContainingEnumerable);

                Verify.AreEqual(1,testingItemsSourceView.IndexOf(null));

            });
        }

        // Calling Reset multiple times before layout runs causes a crash
        // in unique ids. We end up thinking we have multiple elements with the same id.
        #if MUX_PRERELEASE // 35797846
        [TestMethod]
        #endif
        public void VerifyCallingResetMultipleTimesOnUniqueIdItemsSource()
        {
            RunOnUIThread.Execute(() =>
            {
                var data = new CustomItemsSourceWithUniqueId(Enumerable.Range(0, 5).ToList());
                var repeater = new ItemsRepeater() 
                {
                    ItemsSource = data,
                    ItemTransitionProvider = new DefaultItemCollectionTransitionProvider()
                };

                Content = new Microsoft.UI.Xaml.Controls.ScrollViewer() 
                {
                    Width=400,
                    Height=400,
                    Content = repeater
                };
                Content.UpdateLayout();

                data.Reset();
                data.Reset();

                Content.UpdateLayout();

                Verify.AreEqual(5, repeater.ItemsSourceView.Count);
                for(int i=0; i< 5; i++)
                {
                    Verify.IsNotNull(repeater.TryGetElement(i));
                }
            });
        }

        [TestMethod]
        public void ValidateSwitchingItemsSourceRefreshesElementsNonVirtualLayout()
        {
            ValidateSwitchingItemsSourceRefreshesElements(isVirtualLayout: false);
        }

        [TestMethod]
        public void ValidateSwitchingItemsSourceRefreshesElementsVirtualLayout()
        {
            ValidateSwitchingItemsSourceRefreshesElements(isVirtualLayout: true);
        }

        [TestMethod]
        [TestProperty("Ignore", "True")] // TODO 31348426: Re-enable when fixed.
        public void VerifyReadOnlyListCompatibility()
        {
            RunOnUIThread.Execute(() =>
            {
                var collection = new ReadOnlyNotifyPropertyChangedCollection<object>();
                var firstItem = "something1";
                
                collection.Data = new ObservableCollection<object>();

                collection.Data.Add(firstItem);
                collection.Data.Add("something2");
                collection.Data.Add("something3");

                var itemsSourceView = new ItemsSourceView(collection);
                Verify.AreEqual(3, itemsSourceView.Count);

                collection.Data.Add("something4");
                Verify.AreEqual(4, itemsSourceView.Count);

                Verify.AreEqual(firstItem,itemsSourceView.GetAt(0));
                Verify.AreEqual(0, itemsSourceView.IndexOf(firstItem));
            });
        }

        [TestMethod]
        [TestProperty("Ignore", "True")] // TODO 31348426: Re-enable when fixed.
        public void VerifyNotifyCollectionChangeWithReadonlyListBehavior()
        {
            int invocationCount = 0;

            RunOnUIThread.Execute(() =>
            {
                var collection = new ReadOnlyNotifyPropertyChangedCollection<object>();

                var itemsSourceView = new ItemsSourceView(collection);
                itemsSourceView.CollectionChanged += ItemsSourceView_CollectionChanged;

                var underlyingData = new ObservableCollection<object>();
                collection.Data = underlyingData;

                Verify.AreEqual(1, invocationCount);
            });

            void ItemsSourceView_CollectionChanged(object sender, NotifyCollectionChangedEventArgs e)
            {
                invocationCount++;
            }
        }

        // Scenario: use a read-only list (IReadOnlyList<object> + INotifyCollectionChanged, no IList) as the source of an
        //           ItemsSourceView and of an ItemsRepeater, then add an item to it.
        // Expected: Count, GetAt and IndexOf read through the list (IndexOf of a missing item is -1), the view raises
        //           CollectionChanged for the add, and the repeater shows the new item.
        // A failure means: apps exposing read-only observable collections would see wrong counts or stale items.
        [TestMethod]
        [TestProperty("Description", "Verifies ItemsSourceView and ItemsRepeater over a read-only observable list (vector view) read items and follow changes.")]
        public void VerifyReadOnlyObservableListSource()
        {
            RunOnUIThread.Execute(() =>
            {
                var source = new ReadOnlyObservableList(new object[] { "A", "B", "C" });
                var view = new ItemsSourceView(source);
                Verify.AreEqual(3, view.Count);
                Verify.AreEqual("B", view.GetAt(1));
                Verify.AreEqual(2, view.IndexOf("C"));
                Verify.AreEqual(-1, view.IndexOf("Z"));

                var changes = new List<NotifyCollectionChangedAction>();
                view.CollectionChanged += (sender, args) => changes.Add(args.Action);

                var repeater = new ItemsRepeater() {
                    ItemsSource = source,
                    ItemTemplate = (DataTemplate)Microsoft.UI.Xaml.Markup.XamlReader.Load(
                        "<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><TextBlock Text='{Binding}' Height='20'/></DataTemplate>")
                };
                Content = repeater;
                Content.UpdateLayout();
                Verify.AreEqual(3, repeater.ItemsSourceView.Count);

                source.Add("D");
                Content.UpdateLayout();

                Verify.AreEqual(4, view.Count);
                Verify.AreEqual("D", view.GetAt(3));
                Verify.AreEqual(1, changes.Count, "The view raises one CollectionChanged for the add.");
                Verify.AreEqual(NotifyCollectionChangedAction.Add, changes[0]);
                var element = repeater.TryGetElement(3) as TextBlock;
                Verify.IsNotNull(element, "The repeater realizes the added item.");
                Verify.AreEqual("D", element.Text);
                Content = null;
            });
        }

        // Scenario: create an ItemsSourceView over an app list that implements IBindableObservableVector (and IList) but
        //           not INotifyCollectionChanged, then release the view.
        // Expected: the view reads Count, GetAt and IndexOf through the list, has no key index mapping, subscribes to the
        //           list's VectorChanged exactly once, and unsubscribes when it is released and collected.
        // A failure means: bindable observable collections would not be followed, or the view would keep a handler on
        //                  the app's collection after it is gone.
        [TestMethod]
        [TestProperty("Description", "Verifies ItemsSourceView over an IBindableObservableVector reads items through it, subscribes to VectorChanged once and unsubscribes when collected.")]
        public void VerifyBindableObservableVectorSourceSubscriptionLifetime()
        {
            BindableObservableList source = null;
            WeakReference viewReference = null;

            RunOnUIThread.Execute(() =>
            {
                source = new BindableObservableList(new object[] { "A", "B", "C" });
                Verify.AreEqual(0, source.SubscriberCount);

                var view = new ItemsSourceView(source);
                viewReference = new WeakReference(view);
                Verify.AreEqual(1, source.AddCount, "The view subscribes to VectorChanged once.");
                Verify.AreEqual(0, source.RemoveCount);
                Verify.AreEqual(3, view.Count);
                Verify.AreEqual("A", view.GetAt(0));
                Verify.AreEqual("C", view.GetAt(2));
                Verify.AreEqual(1, view.IndexOf("B"));
                Verify.AreEqual(-1, view.IndexOf("Z"));
                Verify.IsFalse(view.HasKeyIndexMapping);
                Verify.AreEqual(1, source.SubscriberCount);
            });

            IdleSynchronizer.Wait();

            for (int i = 0; i < 10 && (viewReference.IsAlive || source.SubscriberCount != 0); i++)
            {
                GC.Collect();
                GC.WaitForPendingFinalizers();
                IdleSynchronizer.Wait();
            }

            RunOnUIThread.Execute(() =>
            {
                Log.Comment($"VectorChanged add calls: {source.AddCount}, remove calls: {source.RemoveCount}, view alive: {viewReference.IsAlive}");
                Verify.IsFalse(viewReference.IsAlive, "The ItemsSourceView was collected.");
                Verify.AreEqual(1, source.AddCount);
                Verify.AreEqual(1, source.RemoveCount, "The released view unsubscribed from VectorChanged.");
                Verify.AreEqual(0, source.SubscriberCount);
            });
        }

        // A read-only list exposed to WinRT as IBindableVector + IBindableObservableVector (no INotifyCollectionChanged)
        // that counts VectorChanged subscriptions. It never raises VectorChanged.
        private sealed partial class BindableObservableList : Microsoft.UI.Xaml.Interop.IBindableObservableVector
        {
            private readonly List<object> _items;
            private readonly object _lock = new object();
            private Microsoft.UI.Xaml.Interop.BindableVectorChangedEventHandler _vectorChanged;
            private int _addCount;
            private int _removeCount;

            public BindableObservableList(IEnumerable<object> items)
            {
                _items = new List<object>(items);
            }

            public int AddCount { get { lock (_lock) { return _addCount; } } }
            public int RemoveCount { get { lock (_lock) { return _removeCount; } } }
            public int SubscriberCount { get { lock (_lock) { return _vectorChanged == null ? 0 : _vectorChanged.GetInvocationList().Length; } } }

            public event Microsoft.UI.Xaml.Interop.BindableVectorChangedEventHandler VectorChanged
            {
                add { lock (_lock) { _addCount++; _vectorChanged += value; } }
                remove { lock (_lock) { _removeCount++; _vectorChanged -= value; } }
            }

            public object this[int index]
            {
                get { return _items[index]; }
                set { throw new NotSupportedException(); }
            }

            public bool IsFixedSize { get { return true; } }
            public bool IsReadOnly { get { return true; } }
            public int Count { get { return _items.Count; } }
            public bool IsSynchronized { get { return false; } }
            public object SyncRoot { get { return _lock; } }

            public int Add(object value) { throw new NotSupportedException(); }
            public void Clear() { throw new NotSupportedException(); }
            public bool Contains(object value) { return _items.Contains(value); }
            public int IndexOf(object value) { return _items.IndexOf(value); }
            public void Insert(int index, object value) { throw new NotSupportedException(); }
            public void Remove(object value) { throw new NotSupportedException(); }
            public void RemoveAt(int index) { throw new NotSupportedException(); }
            public void CopyTo(Array array, int index) { ((ICollection)_items).CopyTo(array, index); }
            public IEnumerator GetEnumerator() { return _items.GetEnumerator(); }
        }

        private partial class ReadOnlyObservableList : IReadOnlyList<object>, INotifyCollectionChanged
        {
            private readonly List<object> _items;

            public ReadOnlyObservableList(IEnumerable<object> items)
            {
                _items = new List<object>(items);
            }

            public event NotifyCollectionChangedEventHandler CollectionChanged;

            public object this[int index] => _items[index];

            public int Count => _items.Count;

            public void Add(object item)
            {
                _items.Add(item);
                CollectionChanged?.Invoke(this, new NotifyCollectionChangedEventArgs(NotifyCollectionChangedAction.Add, item, _items.Count - 1));
            }

            public IEnumerator<object> GetEnumerator()
            {
                return _items.GetEnumerator();
            }

            IEnumerator IEnumerable.GetEnumerator()
            {
                return _items.GetEnumerator();
            }
        }

        public void ValidateSwitchingItemsSourceRefreshesElements(bool isVirtualLayout)
        {
            RunOnUIThread.Execute(() =>
            {
                ItemsRepeater repeater = null;
                const int numItems = 10;

                repeater = new ItemsRepeater() {
                    ItemsSource = Enumerable.Range(0, numItems).ToList(),
                };

                // By default we use stack layout that is virtualizing.
                if (!isVirtualLayout)
                {
                    repeater.Layout = new NonVirtualStackLayout();
                }

                Content = new ItemsRepeaterScrollHost() {
                    Width = 400,
                    Height = 400,
                    ScrollViewer = new Microsoft.UI.Xaml.Controls.ScrollViewer() {
                        Content = repeater
                    }
                };

                Content.UpdateLayout();
                for (int i = 0; i < numItems; i++)
                {
                    var element = (TextBlock)repeater.TryGetElement(i);
                    Verify.AreEqual(i.ToString(), element.Text);
                }

                repeater.ItemsSource = Enumerable.Range(20, numItems).ToList();
                Content.UpdateLayout();

                for (int i = 0; i < numItems; i++)
                {
                    var element = (TextBlock)repeater.TryGetElement(i);
                    Verify.AreEqual((i + 20).ToString(), element.Text);
                }
            });
        }

        private static void VerifyRecordedCollectionChanges(NotifyCollectionChangedEventArgs[] expected, List<NotifyCollectionChangedEventArgs> actual)
        {
            Verify.AreEqual(expected.Length, actual.Count);

            for (int i = 0; i < expected.Length; ++i)
            {
                Verify.AreEqual(expected[i].Action, actual[i].Action);
                Verify.AreEqual(expected[i].NewStartingIndex, actual[i].NewStartingIndex);
                Verify.AreEqual(expected[i].OldStartingIndex, actual[i].OldStartingIndex);
                Verify.AreEqual(GetCount(expected[i].NewItems), GetCount(actual[i].NewItems));
                Verify.AreEqual(GetCount(expected[i].OldItems), GetCount(actual[i].OldItems));
            }
        }

        private static int GetCount(IList vector)
        {
            return vector == null ? -1 : (int)vector.Count;
        }

        class CollectionChangeRecorder
        {
            private List<NotifyCollectionChangedEventArgs> _recordedArgs = new List<NotifyCollectionChangedEventArgs>();

            public List<NotifyCollectionChangedEventArgs> RecordedArgs { get { return _recordedArgs; } }

            public CollectionChangeRecorder(ItemsSourceView source)
            {
                source.CollectionChanged += (sender, args) => RecordedArgs.Add(Clone(args));
            }

            private static NotifyCollectionChangedEventArgs Clone(NotifyCollectionChangedEventArgs args)
            {
                return CollectionChangeEventArgsConverters.CreateNotifyArgs(
                    args.Action,
                    args.OldStartingIndex,
                    args.OldItems == null ? -1 : (int)args.OldItems.Count,
                    args.NewStartingIndex,
                    args.NewItems == null ? -1 : (int)args.NewItems.Count);
            }
        }

        partial class WinRTObservableVector : IObservableVector<object>
        {
            private IList<object> _items;

            public object this[int index]
            {
                get { return _items[index]; }
                set
                {
                    _items[index] = value;
                    if (VectorChanged != null) { VectorChanged(this, new WinRTVectorChangedEventArgs(CollectionChange.ItemChanged, index)); }
                }
            }

            public int Count { get { return _items.Count; } }

            public bool IsReadOnly { get { return false; } }

            public event VectorChangedEventHandler<object> VectorChanged;

            public WinRTObservableVector()
            {
                _items = new List<object>();
            }

            public WinRTObservableVector(IEnumerable<object> items)
            {
                _items = new List<object>(items);
            }

            public void Add(object item)
            {
                _items.Add(item);
                if (VectorChanged != null) { VectorChanged(this, new WinRTVectorChangedEventArgs(CollectionChange.ItemInserted, _items.Count - 1)); }
            }

            public void Clear()
            {
                _items.Clear();
                if (VectorChanged != null) { VectorChanged(this, new WinRTVectorChangedEventArgs(CollectionChange.Reset, 0)); }
            }

            public bool Contains(object item)
            {
                return _items.Contains(item);
            }

            public void CopyTo(object[] array, int arrayIndex)
            {
                _items.CopyTo(array, arrayIndex);
            }

            public IEnumerator<object> GetEnumerator()
            {
                return _items.GetEnumerator();
            }

            public int IndexOf(object item)
            {
                return _items.IndexOf(item);
            }

            public void Insert(int index, object item)
            {
                _items.Insert(index, item);
                if (VectorChanged != null) { VectorChanged(this, new WinRTVectorChangedEventArgs(CollectionChange.ItemInserted, index)); }
            }

            public bool Remove(object item)
            {
                RemoveAt(_items.IndexOf(item));
                return true;
            }

            public void RemoveAt(int index)
            {
                _items.RemoveAt(index);
                if (VectorChanged != null) { VectorChanged(this, new WinRTVectorChangedEventArgs(CollectionChange.ItemRemoved, index)); }
            }

            IEnumerator IEnumerable.GetEnumerator()
            {
                return _items.GetEnumerator();
            }

            private partial class WinRTVectorChangedEventArgs : IVectorChangedEventArgs
            {
                public CollectionChange CollectionChange { get; private set; }

                private uint _index;
                public uint Index
                {
                    get
                    {
                        if (CollectionChange == CollectionChange.Reset)
                        {
                            // C++/CX observable collection fails if accessing index 
                            // when the args is for a Reset, so emulating that behavior here.
                            throw new InvalidOperationException();
                        }

                        return _index;
                    }

                    private set
                    {
                        _index = value;
                    }
                }

                public WinRTVectorChangedEventArgs(CollectionChange change, int index)
                {
                    CollectionChange = change;
                    Index = (uint)index;
                }
            }
        }

        partial class ObservableVectorWithUniqueIds : ObservableCollection<int>, IKeyIndexMapping
        {
            public ObservableVectorWithUniqueIds(IEnumerable<int> data) : base(data) { }

            // Note: In real world scenarios the mapping would be based on the object,
            // but for testing purposes we can just use the index here.
            public string KeyFromIndex(int index)
            {
                return index.ToString();
            }

            public int IndexFromKey(string id)
            {
                return int.Parse(id);
            }
        }

        class CustomEnumerable : IEnumerable<object>
        {
            private List<string> myList = new List<string>();
            
            public CustomEnumerable()
            {
                myList.Add("text");
                myList.Add(null);
                myList.Add("foobar");
                myList.Add("WinUI is awesome");
            }

            public IEnumerator<object> GetEnumerator()
            {
                return myList.GetEnumerator();
            }

            IEnumerator IEnumerable.GetEnumerator()
            {
                return myList.GetEnumerator();
            }
        }

        // Iterable-only (not a vector) source, standing in for LINQ iterators that use internal BCL types CsWinRT can't see.
        private static IEnumerable<T> AsIterableOnly<T>(IEnumerable<T> items)
        {
            foreach (var item in items)
            {
                yield return item;
            }
        }
    }
}
