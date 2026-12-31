// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests.Common;
using Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests.Common.Mocks;
using MUXControlsTestApp.Utilities;
using System;
using System.Collections.ObjectModel;
using System.Diagnostics;
using System.Linq;
using System.Runtime.InteropServices;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using Common;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests
{
    [TestClass]
    public partial class RecyclePoolTests : ApiTestBase
    {
        // This test was missing its [TestMethod] attribute and therefore never ran.
        // Scenario: store Buttons, TextBlocks and StackPanels under different keys (and one under the empty key), then
        //           retrieve them.
        // Expected: each key returns only its own elements until empty, the empty key is a regular key, and non-Panel
        //           owners fail.
        // A failure means: recycled elements could come back for the wrong template (previously this test never ran).
        [TestMethod]
        [TestProperty("Description", "Verifies RecyclePool returns elements only for the key they were stored under and rejects non-Panel owners.")]
        public void ValidateElementsHaveCorrectKeys()
        {
            RunOnUIThread.Execute(() =>
            {
                var element = new Button();
                const string buttonKey = "ButtonKey";
                const string textBlockKey = "TextBlockKey";
                const string stackPanelKey = "StackPanelKey";

                RecyclePool pool = new RecyclePool();
                pool.PutElement(new Button(), buttonKey);
                pool.PutElement(new TextBlock(), textBlockKey);
                pool.PutElement(new StackPanel(), stackPanelKey);
                pool.PutElement(new Button(), buttonKey);
                pool.PutElement(new TextBlock(), textBlockKey);
                pool.PutElement(new StackPanel(), stackPanelKey);
                pool.PutElement(new Button(), buttonKey);
                pool.PutElement(new TextBlock(), textBlockKey);
                pool.PutElement(new StackPanel(), stackPanelKey);

                Verify.IsNotNull((Button)pool.TryGetElement(buttonKey));
                Verify.IsNotNull((Button)pool.TryGetElement(buttonKey));
                Verify.IsNotNull((Button)pool.TryGetElement(buttonKey));
                Verify.IsNull(pool.TryGetElement(buttonKey));

                Verify.IsNotNull((TextBlock)pool.TryGetElement(textBlockKey));
                Verify.IsNotNull((TextBlock)pool.TryGetElement(textBlockKey));
                Verify.IsNotNull((TextBlock)pool.TryGetElement(textBlockKey));
                Verify.IsNull(pool.TryGetElement(textBlockKey));

                Verify.IsNotNull((StackPanel)pool.TryGetElement(stackPanelKey));
                Verify.IsNotNull((StackPanel)pool.TryGetElement(stackPanelKey));
                Verify.IsNotNull((StackPanel)pool.TryGetElement(stackPanelKey));
                Verify.IsNull(pool.TryGetElement(stackPanelKey));


                // A null key cannot be distinguished from an empty key through the C# projection (both marshal
                // as an empty HSTRING), and RecyclePool treats the empty key as a regular key.
                var emptyKeyElement = new Button();
                pool.PutElement(emptyKeyElement, null, null);
                Verify.IsNull(pool.TryGetElement(buttonKey), "Elements stored under the empty key are not returned for another key.");
                Verify.AreSame(emptyKeyElement, pool.TryGetElement(string.Empty, null));
                Verify.IsNull(pool.TryGetElement(null, null), "The empty-key element was already returned.");

                Verify.Throws<COMException>(delegate
                {
                    pool.PutElement(new Button(), buttonKey, new Button() /* not a panel */);
                });
            });
        }

        [TestMethod]
        public void ValidateOwnershipWithStackPanel()
        {
            RunOnUIThread.Execute(() =>
            {
                RecyclePool pool = new RecyclePool();
                var owner = new StackPanel();
                var child = new Button();
                owner.Children.Add(child);
                pool.PutElement(child, "Key", owner);
                var recycled = pool.TryGetElement("Key", owner);
                Verify.AreSame(child, recycled);
                Verify.AreEqual(0, owner.Children.IndexOf(child));
            });
        }

        // Validate that if the pool has an element for the requested owner,
        // then that is given preference over other elements.
        [TestMethod]
        public void ValidateRecycledElementOwnerAffinity()
        {
            RunOnUIThread.Execute(() =>
            {
                ItemsRepeater repeater1 = null;
                ItemsRepeater repeater2 = null;
                const int numItems = 10;
                var dataCollection = new ObservableCollection<int>(Enumerable.Range(0, numItems));
                const string recycleKey = "key";

                var dataSource = MockItemsSource.CreateDataSource<int>(dataCollection, true);
                var layout = new StackLayout();
                var recyclePool = new RecyclePool();
                var itemTemplate = (DataTemplate)XamlReader.Load(
                    @"<DataTemplate  xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                         <TextBlock Text='{Binding}' />
                    </DataTemplate>");

                repeater1 = new ItemsRepeater()
                {
                    ItemsSource = dataSource,
                    Layout = layout,
                    ItemTemplate = new RecyclingElementFactoryDerived()
                    {
                        Templates = { { "key", itemTemplate } },
                        RecyclePool = recyclePool,
                        SelectTemplateIdFunc = (object data, UIElement owner) => recycleKey
                    }
                };

                repeater2 = new ItemsRepeater()
                {
                    ItemsSource = dataSource,
                    Layout = layout,
                    ItemTemplate = new RecyclingElementFactoryDerived()
                    {
                        Templates = { { "key", itemTemplate } },
                        RecyclePool = recyclePool,
                        SelectTemplateIdFunc = (object data, UIElement owner) => recycleKey
                    }
                };

                var root = new StackPanel();
                root.Children.Add(repeater1);
                root.Children.Add(repeater2);

                Content = new ItemsRepeaterScrollHost()
                {
                    Width = 400,
                    Height = 400,
                    ScrollViewer = new ScrollViewer()
                    {
                        Content = root
                    }
                };

                Content.UpdateLayout();
                Verify.AreEqual(numItems, VisualTreeHelper.GetChildrenCount(repeater1));
                Verify.AreEqual(numItems, VisualTreeHelper.GetChildrenCount(repeater2));

                // Throw all the elements into the recycle pool
                dataCollection.Clear();
                Content.UpdateLayout();

                for (int i = 0; i < numItems; i++)
                {
                    var element1 = (FrameworkElement)recyclePool.TryGetElement(recycleKey, repeater1);
                    Verify.AreSame(repeater1, element1.Parent);

                    var element2 = (FrameworkElement)recyclePool.TryGetElement(recycleKey, repeater2);
                    Verify.AreSame(repeater2, element2.Parent);
                }
            });
        }

        // When the owner is not the same, the element we get out of the recycle
        // pool should be disconnected from its previous parent.
        [TestMethod]
        public void ValidateChildRemovedFromParentWhenOwnerIsDifferent()
        {
            RunOnUIThread.Execute(() =>
            {
                var element = new Button();
                const string key1 = "Key1";
                const string key2 = "Key2";

                RecyclePool pool = new RecyclePool();
                var parent1 = new StackPanel();
                var child1 = new Button();
                var child2 = new Button();
                parent1.Children.Add(child1);
                parent1.Children.Add(child2);
                
                pool.PutElement(child1, key1);
                pool.PutElement(child2, key2);

                var parent2 = new StackPanel();
                // Recycle the second child for a different parent. It should be disconnected
                var recycled1 = (FrameworkElement)pool.TryGetElement(key2, parent2);
                Verify.IsNull(recycled1.Parent);
                var recycled2 = (FrameworkElement)pool.TryGetElement(key1, parent2);
                Verify.IsNull(recycled2.Parent);
            });
        }

        // Scenario: attach a custom RecyclePool to a DataTemplate with SetPoolInstance, use the template as an
        //           ItemsRepeater's ItemTemplate, remove an item and then add one.
        // Expected: GetPoolInstance and GetValue(PoolInstanceProperty) return the pool, the removed item's element is found
        //           in that pool, and clearing or setting null detaches the pool.
        // A failure means: apps that share or customize element pools per template would not get their elements recycled.
        [TestMethod]
        [TestProperty("Description", "Verifies RecyclePool.SetPoolInstance/GetPoolInstance/PoolInstanceProperty and that ItemsRepeater recycles DataTemplate elements through the attached pool.")]
        public void VerifyPoolInstanceIsUsedForDataTemplateRecycling()
        {
            RunOnUIThread.Execute(() =>
            {
                var template = (DataTemplate)XamlReader.Load(
                    "<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><TextBlock Text='{Binding}' Height='20'/></DataTemplate>");
                Verify.IsNull(RecyclePool.GetPoolInstance(template), "A template has no pool until one is attached.");

                var pool = new RecyclePool();
                RecyclePool.SetPoolInstance(template, pool);
                Verify.AreSame(pool, RecyclePool.GetPoolInstance(template));
                Verify.AreSame(pool, template.GetValue(RecyclePool.PoolInstanceProperty));

                var data = new ObservableCollection<string>(Enumerable.Range(0, 3).Select(i => "Item #" + i));
                var repeater = new ItemsRepeater() { ItemsSource = data, ItemTemplate = template };
                Content = repeater;
                Content.UpdateLayout();
                Verify.IsNull(pool.TryGetElement(string.Empty, repeater), "Nothing is recycled while all items are shown.");

                var removedElement = repeater.TryGetElement(2);
                Verify.IsNotNull(removedElement);
                data.RemoveAt(2);
                Content.UpdateLayout();
                Verify.AreSame(removedElement, pool.TryGetElement(string.Empty, repeater), "The removed item's element was recycled into the attached pool.");
                Verify.IsNull(pool.TryGetElement(string.Empty, repeater), "Only that element was recycled.");

                data.Add("Item #3");
                Content.UpdateLayout();
                var newElement = (TextBlock)repeater.TryGetElement(2);
                Verify.AreNotSame(removedElement, newElement, "The element taken out of the pool is not reused.");
                Verify.AreEqual("Item #3", newElement.Text);

                Content = null;
                template.ClearValue(RecyclePool.PoolInstanceProperty);
                Verify.IsNull(RecyclePool.GetPoolInstance(template));
                RecyclePool.SetPoolInstance(template, pool);
                RecyclePool.SetPoolInstance(template, null);
                Verify.IsNull(RecyclePool.GetPoolInstance(template), "SetPoolInstance(null) detaches the pool.");
            });
        }

        // Scenario: attach a RecyclePool subclass that overrides PutElementCore and TryGetElementCore to a DataTemplate used
        //           by an ItemsRepeater, remove an item and add one.
        // Expected: the repeater's put and get calls reach the overrides (the removed element is put with the empty key).
        // Ignored: reproduces RecyclePool overrides being bypassed (PC-RECYCLEPOOL-OVERRIDES); currently fails because
        //          RecyclePool.PutElement/TryGetElement call the base implementation directly.
        [TestMethod]
        [TestProperty("Ignore", "True")] // Product concern PC-RECYCLEPOOL-OVERRIDES: expected PutElementCore/TryGetElementCore overrides to be called; actual: 0 calls, RecyclePool::PutElement/TryGetElement call the base *Core directly (RecyclePool.cpp).
        [TestProperty("Description", "Verifies RecyclePool PutElementCore/TryGetElementCore overrides are used when ItemsRepeater recycles through the pool.")]
        public void VerifyRecyclePoolOverridesAreCalled()
        {
            RunOnUIThread.Execute(() =>
            {
                var template = (DataTemplate)XamlReader.Load(
                    "<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><TextBlock Text='{Binding}' Height='20'/></DataTemplate>");
                var pool = new CountingRecyclePool();
                RecyclePool.SetPoolInstance(template, pool);
                var data = new ObservableCollection<string>(Enumerable.Range(0, 3).Select(i => "Item #" + i));
                var repeater = new ItemsRepeater() { ItemsSource = data, ItemTemplate = template };
                Content = repeater;
                Content.UpdateLayout();

                var removedElement = repeater.TryGetElement(2);
                data.RemoveAt(2);
                Content.UpdateLayout();
                Verify.AreEqual(1, pool.PutCount, "The removed item's element is put through the override.");
                Verify.AreSame(removedElement, pool.LastPutElement);
                Verify.AreEqual(string.Empty, pool.LastPutKey);

                data.Add("Item #3");
                Content.UpdateLayout();
                Verify.IsGreaterThanOrEqual(pool.TryGetCount, 1, "The repeater asks the override for an element.");
                Content = null;
            });
        }

        // GH #10488. Scenario: an ItemsRepeater uses a DataTemplate as its ItemTemplate, and removing items recycles
        //           their elements into the RecyclePool that is attached to the DataTemplate. The test compares native
        //           reference counts while the elements are in the pool with the counts after they are taken out.
        // Expected: the pool holds no references to the repeater or to the recycled elements, which stay alive
        //           because they are still the repeater's children. The recycled elements are reused when items come back.
        // A failure means: the DataTemplate's pool keeps the repeater and its elements alive. In an app without a
        //           .NET garbage collector (C++/WinRT), the cycles DataTemplate -> pool -> repeater -> ItemTemplate
        //           -> DataTemplate and DataTemplate -> pool -> element -> origin template -> DataTemplate are never
        //           broken, so every page that used the repeater leaks its repeater and item elements.
        [TestMethod]
        [TestProperty("Description", "Verifies that a DataTemplate's RecyclePool does not keep the ItemsRepeater or its recycled elements alive.")]
        public void VerifyRecyclePoolDoesNotKeepOwnerOrOwnedElementsAlive()
        {
            RunOnUIThread.Execute(() =>
            {
                const int itemCount = 5;
                var template = (DataTemplate)XamlReader.Load(
                    "<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><TextBlock Text='{Binding}' Height='20'/></DataTemplate>");
                var data = new ObservableCollection<string>(Enumerable.Range(0, itemCount).Select(i => "Item #" + i));
                var repeater = new ItemsRepeater() { ItemsSource = data, ItemTemplate = template };
                Content = repeater;
                Content.UpdateLayout();

                var elements = Enumerable.Range(0, itemCount).Select(i => repeater.TryGetElement(i)).ToArray();
                Verify.IsTrue(elements.All(e => e != null), "All items are realized.");

                data.Clear();
                Content.UpdateLayout();
                var pool = RecyclePool.GetPoolInstance(template);
                Verify.IsNotNull(pool, "Recycling created a pool on the DataTemplate.");
                Verify.AreEqual(itemCount, VisualTreeHelper.GetChildrenCount(repeater), "Recycled elements stay in the repeater's Children.");

                int repeaterRefsWithPooledElements = GetNativeRefCount(repeater);
                int[] elementRefsInPool = elements.Select(GetNativeRefCount).ToArray();

                var pooledElements = Enumerable.Range(0, itemCount).Select(i => pool.TryGetElement(string.Empty, repeater)).ToArray();
                Verify.IsNull(pool.TryGetElement(string.Empty, repeater), "The pool held exactly the recycled elements.");
                Verify.IsTrue(elements.All(e => pooledElements.Contains(e)), "Every recycled element was in the pool.");

                int repeaterRefsWithEmptyPool = GetNativeRefCount(repeater);
                Log.Comment($"ItemsRepeater references: {repeaterRefsWithPooledElements} with {itemCount} elements in the pool, {repeaterRefsWithEmptyPool} with an empty pool.");
                Verify.AreEqual(repeaterRefsWithEmptyPool, repeaterRefsWithPooledElements, "The RecyclePool must not hold references to the ItemsRepeater that owns the recycled elements.");
                for (int i = 0; i < itemCount; i++)
                {
                    int elementRefsOutOfPool = GetNativeRefCount(elements[i]);
                    Log.Comment($"Element {i} references: {elementRefsInPool[i]} in the pool, {elementRefsOutOfPool} out of the pool.");
                    Verify.AreEqual(elementRefsOutOfPool, elementRefsInPool[i], $"The RecyclePool must not hold a reference to recycled element {i}, which its owner still contains.");
                }

                foreach (var element in pooledElements)
                {
                    pool.PutElement(element, string.Empty, repeater);
                }
                for (int i = 0; i < itemCount; i++)
                {
                    data.Add("New item #" + i);
                }
                Content.UpdateLayout();
                for (int i = 0; i < itemCount; i++)
                {
                    var element = (TextBlock)repeater.TryGetElement(i);
                    Verify.IsTrue(elements.Contains(element), $"Item {i} reuses a recycled element.");
                    Verify.AreEqual("New item #" + i, element.Text);
                }
                Verify.AreEqual(itemCount, VisualTreeHelper.GetChildrenCount(repeater), "No new elements were created.");

                Content = null;
            });
        }

        // Scenario: put an element in a RecyclePool without an owner and drop every other reference to it.
        // Expected: the pool keeps the element and returns it.
        // A failure means: the pool lost an element that nothing else was keeping alive.
        [TestMethod]
        [TestProperty("Description", "Verifies that a RecyclePool keeps elements that are put without an owner.")]
        public void VerifyRecyclePoolKeepsElementsWithoutOwner()
        {
            RunOnUIThread.Execute(() =>
            {
                var pool = new RecyclePool();
                var element = new Button();
                int elementRefs = GetNativeRefCount(element);
                pool.PutElement(element, "Key");
                Verify.IsGreaterThan(GetNativeRefCount(element), elementRefs, "The pool holds a reference to an element without an owner.");
                Verify.AreSame(element, pool.TryGetElement("Key"));
            });
        }

        // Scenario: a RecyclingElementFactory consumer removes an element from its panel and then recycles it with that
        //           panel as the parent, and every other reference to the element is dropped.
        // Expected: the pool keeps the element (it is no longer the panel's child, so the pool is its only holder) and
        //           the factory reuses it for the same parent.
        // A failure means: the pool held a detached element weakly and lost it.
        [TestMethod]
        [TestProperty("Description", "Verifies that RecyclingElementFactory retains a detached recycled element for reuse by the same parent.")]
        public void VerifyRecyclingElementFactoryRetainsDetachedElementForSameParent()
        {
            RecyclingElementFactory factory = null;
            StackPanel owner = null;
            const string recycledMarker = "Detached recycled element";

            RunOnUIThread.Execute(() =>
            {
                owner = new StackPanel();
                factory = new RecyclingElementFactory() { RecyclePool = new RecyclePool() };
                factory.Templates["Key"] = (DataTemplate)XamlReader.Load(
                    "<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><TextBlock/></DataTemplate>");

                var element = (FrameworkElement)factory.GetElement(new ElementFactoryGetArgs() { Data = 0, Parent = owner });
                element.Tag = recycledMarker;
                owner.Children.Add(element);

                // A factory consumer can detach its child before returning it with its former parent for affinity.
                owner.Children.Remove(element);
                factory.RecycleElement(new ElementFactoryRecycleArgs() { Element = element, Parent = owner });
                Verify.AreEqual(0, owner.Children.Count);
            });

            for (int i = 0; i < 5; i++)
            {
                GC.Collect();
                GC.WaitForPendingFinalizers();
                IdleSynchronizer.Wait();
            }

            RunOnUIThread.Execute(() =>
            {
                var element = (FrameworkElement)factory.GetElement(new ElementFactoryGetArgs() { Data = 1, Parent = owner });
                Verify.IsNotNull(element);
                Verify.AreEqual(recycledMarker, element.Tag as string, "The factory must reuse the detached element rather than create a replacement.");
                Verify.IsNull(element.Parent);
                Verify.AreEqual(0, owner.Children.Count);
                Verify.IsNull(factory.RecyclePool.TryGetElement("Key", owner), "The only recycled element was consumed.");
            });
        }

        // Scenario: put a child of panel A in the pool with A as its owner, then ask for an element for panel B.
        // Expected: the pool returns the child after removing it from A's Children.
        // A failure means: an element recycled by one owner is handed to another owner while it is still A's child.
        [TestMethod]
        [TestProperty("Description", "Verifies that RecyclePool removes an element from its previous owner when another owner takes it.")]
        public void VerifyRecyclePoolRemovesElementFromPreviousOwner()
        {
            RunOnUIThread.Execute(() =>
            {
                var pool = new RecyclePool();
                var ownerA = new StackPanel();
                var ownerB = new StackPanel();
                var child = new Button();
                ownerA.Children.Add(child);
                pool.PutElement(child, "Key", ownerA);

                Verify.AreSame(child, pool.TryGetElement("Key", ownerB));
                Verify.AreEqual(0, ownerA.Children.Count, "The element was removed from its previous owner.");
                Verify.IsNull(child.Parent);
                Verify.IsNull(pool.TryGetElement("Key", ownerB), "The pool had only that element.");
            });
        }

        // Scenario: put two children of a panel in the pool with the panel as owner, then remove the first one from the
        //           panel and release every other reference to it.
        // Expected: the pool skips the released element and returns the second one; after that it is empty.
        // A failure means: the pool keeps elements that their owner no longer contains alive, or returns stale entries.
        [TestMethod]
        [TestProperty("Description", "Verifies that RecyclePool skips an owned element that was released while it was in the pool.")]
        public void VerifyRecyclePoolSkipsReleasedOwnedElement()
        {
            var pool = default(RecyclePool);
            var owner = default(StackPanel);
            var liveChild = default(Button);
            WeakReference releasedChild = null;

            RunOnUIThread.Execute(() =>
            {
                pool = new RecyclePool();
                owner = new StackPanel();
                liveChild = new Button();
                releasedChild = PutChildThenRemoveItFromOwner(pool, owner);
                owner.Children.Add(liveChild);
                pool.PutElement(liveChild, "Key", owner);
            });

            for (int i = 0; i < 5; i++)
            {
                GC.Collect();
                GC.WaitForPendingFinalizers();
                IdleSynchronizer.Wait();
            }
            Verify.IsFalse(releasedChild.IsAlive, "The released element's projection was collected.");

            RunOnUIThread.Execute(() =>
            {
                Verify.AreSame(liveChild, pool.TryGetElement("Key", owner), "The pool skipped the released element.");
                Verify.IsNull(pool.TryGetElement("Key", owner), "The pool is empty.");
            });
        }

        [global::System.Runtime.CompilerServices.MethodImpl(global::System.Runtime.CompilerServices.MethodImplOptions.NoInlining)]
        private static WeakReference PutChildThenRemoveItFromOwner(RecyclePool pool, StackPanel owner)
        {
            var child = new Button();
            owner.Children.Add(child);
            pool.PutElement(child, "Key", owner);
            owner.Children.Remove(child);
            return new WeakReference(child);
        }

        // Scenario: a pool has an element that is a child of its owner. App code keeps the element, and the owner is
        //           released. The pool is then asked for an element for another panel: before the UI thread is idle again,
        //           so that the owner's destruction can still be pending, and after it.
        // Expected: the pool returns no element, or one that can be added to the other panel.
        // A failure means: the pool hands out an element that is still in the panel being destroyed.
        [TestMethod]
        [TestProperty("Description", "Verifies that RecyclePool doesn't return an element that is still in a released owner.")]
        public void VerifyRecyclePoolDoesNotReturnChildOfReleasedOwner()
        {
            foreach (bool waitForIdle in new[] { false, true })
            {
                RecyclePool pool = null;
                Button child = null;
                WeakReference releasedOwner = null;

                RunOnUIThread.Execute(() =>
                {
                    pool = new RecyclePool();
                    child = new Button();
                    releasedOwner = PutChildOfShownOwner(pool, child);
                });
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() => Content = null);
                IdleSynchronizer.Wait();

                if (waitForIdle)
                {
                    for (int i = 0; i < 5 && releasedOwner.IsAlive; i++)
                    {
                        GC.Collect();
                        GC.WaitForPendingFinalizers();
                        IdleSynchronizer.Wait();
                    }
                }

                RunOnUIThread.Execute(() =>
                {
                    GC.Collect();
                    GC.WaitForPendingFinalizers();
                    Verify.IsFalse(releasedOwner.IsAlive, "Precondition: the owner was released.");

                    var newOwner = new StackPanel();
                    var element = pool.TryGetElement("Key", newOwner);
                    Log.Comment($"waitForIdle={waitForIdle}: element returned={element != null}, child.Parent={child.Parent}");

                    string error = null;
                    try
                    {
                        if (element != null)
                        {
                            newOwner.Children.Add(element);
                        }
                    }
                    catch (Exception e)
                    {
                        error = e.Message;
                    }
                    Verify.IsNull(error, "The returned element can be added to the new owner. Error: " + error);
                });
            }
        }

        [global::System.Runtime.CompilerServices.MethodImpl(global::System.Runtime.CompilerServices.MethodImplOptions.NoInlining)]
        private WeakReference PutChildOfShownOwner(RecyclePool pool, Button child)
        {
            var owner = new StackPanel();
            owner.Children.Add(child);
            Content = owner;
            Content.UpdateLayout();
            pool.PutElement(child, "Key", owner);
            return new WeakReference(owner);
        }

        // Scenario: put a null element in the pool with an owner.
        // Expected: no failure, and the pool returns no element for that key.
        // A failure means: PutElement crashes for a null element with an owner.
        [TestMethod]
        [TestProperty("Description", "Verifies that RecyclePool accepts a null element with an owner.")]
        public void VerifyRecyclePoolAcceptsNullElementWithOwner()
        {
            RunOnUIThread.Execute(() =>
            {
                var pool = new RecyclePool();
                var owner = new StackPanel();
                pool.PutElement(null, "Key", owner);
                Verify.IsNull(pool.TryGetElement("Key", owner));
            });
        }

        // Scenario: a first ItemsRepeater recycles its elements into its DataTemplate's pool, the pool gets many more
        //           entries whose elements are children of their owner panel, and the repeater and the panel are
        //           released (so those entries' elements and their owners are gone). One live element is then put
        //           in the pool, and a second ItemsRepeater that uses the same template realizes an item.
        // Expected: the repeater gets the live element, and the released entries are dropped in one pass, so the
        //           lookup stays fast (it was quadratic when they were erased from the front one at a time).
        // A failure means: realizing an item after another repeater using the same template was released either
        //           returns the wrong element or takes time proportional to the square of the released entries.
        [TestMethod]
        [TestProperty("Description", "Verifies that a shared DataTemplate's RecyclePool drops released entries in one pass and returns the live element.")]
        public void VerifyRecyclePoolDropsReleasedEntriesInOnePass()
        {
            const int releasedCount = 30000;
            DataTemplate template = null;
            TextBlock liveElement = null;
            WeakReference[] releasedOwners = null;

            RunOnUIThread.Execute(() =>
            {
                template = (DataTemplate)XamlReader.Load(
                    "<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><TextBlock Text='{Binding}' Height='20'/></DataTemplate>");
                releasedOwners = RecycleIntoTemplatePoolFromRepeater(template, releasedCount);
            });

            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() => Content = null);
            IdleSynchronizer.Wait();

            for (int i = 0; i < 5 && releasedOwners.Any(w => w.IsAlive); i++)
            {
                GC.Collect();
                GC.WaitForPendingFinalizers();
                IdleSynchronizer.Wait();
            }
            Verify.IsFalse(releasedOwners.Any(w => w.IsAlive), "The first ItemsRepeater and the panel that owned the pooled elements were released.");

            RunOnUIThread.Execute(() =>
            {
                var pool = RecyclePool.GetPoolInstance(template);
                Verify.IsNotNull(pool, "The first repeater created a pool on the shared template.");
                liveElement = (TextBlock)template.LoadContent();
                pool.PutElement(liveElement, string.Empty);

                var repeater = new ItemsRepeater() { ItemsSource = new[] { "Item #0" }, ItemTemplate = template };
                var stopwatch = Stopwatch.StartNew();
                Content = repeater;
                Content.UpdateLayout();
                stopwatch.Stop();
                Log.Comment($"Realizing one item with {releasedCount} released entries in the pool took {stopwatch.ElapsedMilliseconds} ms.");

                var element = repeater.TryGetElement(0);
                Verify.AreSame(liveElement, element, "The repeater reused the live element from the shared pool.");
                Verify.AreEqual("Item #0", liveElement.Text);
                Verify.IsNull(pool.TryGetElement(string.Empty, repeater), "The released entries were dropped from the pool.");
                Verify.IsLessThan(stopwatch.ElapsedMilliseconds, 2000L, "Released entries are dropped in one pass, not erased one at a time.");

                Content = null;
            });
        }

        [global::System.Runtime.CompilerServices.MethodImpl(global::System.Runtime.CompilerServices.MethodImplOptions.NoInlining)]
        private WeakReference[] RecycleIntoTemplatePoolFromRepeater(DataTemplate template, int extraCount)
        {
            var data = new ObservableCollection<string>(Enumerable.Range(0, 5).Select(i => "Old item #" + i));
            var repeater = new ItemsRepeater() { ItemsSource = data, ItemTemplate = template };
            // The panel is in the live tree, like a shown ItemsRepeater whose children are recycled.
            var panel = new StackPanel() { Visibility = Visibility.Collapsed };
            var root = new StackPanel();
            root.Children.Add(repeater);
            root.Children.Add(panel);
            Content = root;
            Content.UpdateLayout();
            data.Clear();
            Content.UpdateLayout();

            var pool = RecyclePool.GetPoolInstance(template);
            for (int i = 0; i < extraCount; i++)
            {
                var child = new Border();
                panel.Children.Add(child);
                pool.PutElement(child, string.Empty, panel);
            }
            return new[] { new WeakReference(repeater), new WeakReference(panel) };
        }

        // Scenario: an ItemsRepeater with a NonVirtualizingLayout replaces its ItemsSource, so its elements are recycled
        //           into the DataTemplate's pool without an owner and removed from its children; then items come back.
        // Expected (pins main's behavior, not changed by this PR): each element in the pool still references its template
        //           through OriginTemplate, and the pooled elements are reused for the new items. In an app without a
        //           .NET garbage collector, DataTemplate -> pool -> element -> DataTemplate is then a cycle; that path is a
        //           tracked follow-up to GH #10488.
        // A failure means: the ownerless path changed; update the follow-up and this test together.
        [TestMethod]
        [TestProperty("Description", "Pins that elements pooled without an owner keep referencing their DataTemplate and are reused.")]
        public void VerifyElementsPooledWithoutOwnerKeepTheirTemplate()
        {
            RunOnUIThread.Execute(() =>
            {
                var template = (DataTemplate)XamlReader.Load(
                    "<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><TextBlock Text='{Binding}' Height='20'/></DataTemplate>");
                var repeater = new ItemsRepeater()
                {
                    ItemTemplate = template,
                    Layout = new ResetGenerationNonVirtualizingLayout(),
                    ItemsSource = new string[0]
                };
                Content = repeater;
                Content.UpdateLayout();

                repeater.ItemsSource = new[] { "Old #0", "Old #1", "Old #2" };
                Content.UpdateLayout();
                var elements = Enumerable.Range(0, 3).Select(i => repeater.TryGetElement(i)).ToArray();
                Verify.IsTrue(elements.All(e => e != null), "3 items are realized.");
                int referencesWithRealizedElements = GetNativeRefCount(template);

                repeater.ItemsSource = new string[0];
                Content.UpdateLayout();
                Verify.AreEqual(0, VisualTreeHelper.GetChildrenCount(repeater), "Replacing ItemsSource removed the elements from the repeater.");
                int referencesWithPooledElements = GetNativeRefCount(template);
                Log.Comment($"Template references: {referencesWithRealizedElements} with 3 realized elements, {referencesWithPooledElements} with 3 elements pooled without an owner.");
                Verify.AreEqual(referencesWithRealizedElements, referencesWithPooledElements, "Elements pooled without an owner keep referencing their template, as on main.");

                repeater.ItemsSource = new[] { "New #0", "New #1", "New #2" };
                Content.UpdateLayout();
                for (int i = 0; i < 3; i++)
                {
                    var element = (TextBlock)repeater.TryGetElement(i);
                    Verify.IsTrue(elements.Contains(element), $"Item {i} reuses a pooled element.");
                    Verify.AreEqual("New #" + i, element.Text);
                }

                Content = null;
            });
        }

        // Scenario: a DataTemplateSelector returns a new pair of templates for each generation of items, and an
        //           ItemsRepeater with a NonVirtualizingLayout replaces its ItemsSource 16 times; GC runs while the repeater
        //           is still shown.
        // Expected: the obsolete templates (whose elements are only in their pools, without an owner) are released.
        // A failure means: the live repeater keeps every obsolete template and its pool alive in a .NET app.
        //           (Written by the try-to-break review step.)
        [TestMethod]
        [TestProperty("Description", "Verifies repeated NonVirtualizingLayout ItemsSource replacements release obsolete selected templates and their ownerless pools while the ItemsRepeater remains alive.")]
        public void VerifyItemsSourceResetReleasesObsoleteSelectedTemplates()
        {
            const int generationCount = 16;
            const int itemCount = 8;
            ItemsRepeater repeater = null;
            ResetGenerationTemplateSelector selector = null;

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    selector = new ResetGenerationTemplateSelector();
                    selector.UseGeneration(0);
                    repeater = new ItemsRepeater()
                    {
                        Width = 200,
                        ItemTemplate = selector,
                        Layout = new ResetGenerationNonVirtualizingLayout()
                    };
                    Content = repeater;

                    for (int generation = 0; generation < generationCount; generation++)
                    {
                        if (generation != 0)
                        {
                            selector.UseGeneration(generation);
                        }
                        repeater.ItemsSource = Enumerable.Range(generation * itemCount, itemCount).ToArray();
                        Content.UpdateLayout();

                        Verify.AreEqual(itemCount, VisualTreeHelper.GetChildrenCount(repeater),
                            "Replacing the source clears the previous generation's children.");
                        for (int index = 0; index < itemCount; index++)
                        {
                            var element = (TextBlock)repeater.TryGetElement(index);
                            Verify.IsNotNull(element);
                            Verify.AreEqual((generation * itemCount + index).ToString(), element.Text);
                            Verify.AreEqual(generation + (index % 2 == 0 ? ":even" : ":odd"), element.Tag);
                        }
                    }

                    Verify.AreEqual(2 * generationCount, selector.TemplateReferences.Count,
                        "Each generation used two distinct templates; the selector only keeps the current pair.");
                });
                IdleSynchronizer.Wait();

                // Keep the repeater and its current selector in use. Every earlier source and
                // its visual children have been released, and those template pairs can never
                // be returned by this selector again.
                for (int i = 0; i < 5; i++)
                {
                    GC.Collect();
                    GC.WaitForPendingFinalizers();
                    IdleSynchronizer.Wait();
                }

                int obsoleteTemplatesAlive = -1;
                RunOnUIThread.Execute(() =>
                {
                    int obsoleteTemplateCount = selector.TemplateReferences.Count - 2;
                    obsoleteTemplatesAlive = selector.TemplateReferences
                        .Take(obsoleteTemplateCount).Count(reference => reference.IsAlive);
                    Verify.IsTrue(selector.TemplateReferences[obsoleteTemplateCount].IsAlive);
                    Verify.IsTrue(selector.TemplateReferences[obsoleteTemplateCount + 1].IsAlive);
                    Verify.AreEqual(((generationCount - 1) * itemCount).ToString(),
                        ((TextBlock)repeater.TryGetElement(0)).Text,
                        "The repeater is still displaying the latest source.");
                    Log.Comment($"Obsolete selected templates alive after {generationCount - 1} source replacements and GC: {obsoleteTemplatesAlive}/{obsoleteTemplateCount}.");
                });

                Verify.AreEqual(0, obsoleteTemplatesAlive,
                    "Replacing ItemsSource must not turn a live repeater into an ever-growing cache of obsolete template pairs and their ownerless element pools.");
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    Content = null;
                    if (repeater != null)
                    {
                        repeater.ItemsSource = null;
                    }
                    selector?.Dispose();
                });
            }
        }

        private partial class ResetGenerationTemplateSelector : DataTemplateSelector, IDisposable
        {
            private DataTemplate evenTemplate;
            private DataTemplate oddTemplate;

            public ObservableCollection<ResetGenerationTemplateWeakProbe> TemplateReferences { get; }
                = new ObservableCollection<ResetGenerationTemplateWeakProbe>();

            [global::System.Runtime.CompilerServices.MethodImpl(global::System.Runtime.CompilerServices.MethodImplOptions.NoInlining)]
            public void UseGeneration(int generation)
            {
                evenTemplate = CreateTemplate(generation, "even");
                oddTemplate = CreateTemplate(generation, "odd");
                TemplateReferences.Add(new ResetGenerationTemplateWeakProbe(evenTemplate));
                TemplateReferences.Add(new ResetGenerationTemplateWeakProbe(oddTemplate));
            }

            private static DataTemplate CreateTemplate(int generation, string kind)
            {
                return (DataTemplate)XamlReader.Load(
                    "<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>" +
                    "<TextBlock Text='{Binding}' Height='20' Tag='" + generation + ":" + kind + "'/>" +
                    "</DataTemplate>");
            }

            protected override DataTemplate SelectTemplateCore(object item)
            {
                return (int)item % 2 == 0 ? evenTemplate : oddTemplate;
            }

            public void Dispose()
            {
                evenTemplate = null;
                oddTemplate = null;
                foreach (var reference in TemplateReferences)
                {
                    reference.Dispose();
                }
                TemplateReferences.Clear();
            }
        }

        private partial class ResetGenerationNonVirtualizingLayout : NonVirtualizingLayout
        {
            protected override global::Windows.Foundation.Size MeasureOverride(
                NonVirtualizingLayoutContext context, global::Windows.Foundation.Size availableSize)
            {
                foreach (var child in context.Children)
                {
                    child.Measure(new global::Windows.Foundation.Size(200, 20));
                }
                return new global::Windows.Foundation.Size(200, 20 * context.Children.Count);
            }

            protected override global::Windows.Foundation.Size ArrangeOverride(
                NonVirtualizingLayoutContext context, global::Windows.Foundation.Size finalSize)
            {
                double top = 0;
                foreach (var child in context.Children)
                {
                    child.Arrange(new global::Windows.Foundation.Rect(0, top, finalSize.Width, 20));
                    top += 20;
                }
                return finalSize;
            }
        }

        // A managed WeakReference could die while its native DataTemplate remains pooled.
        private partial class ResetGenerationTemplateWeakProbe : IDisposable
        {
            private IntPtr weakReference;

            [UnmanagedFunctionPointer(CallingConvention.StdCall)]
            private delegate int GetWeakReferenceAbi(IntPtr instance, out IntPtr value);

            [UnmanagedFunctionPointer(CallingConvention.StdCall)]
            private delegate int ResolveWeakReferenceAbi(IntPtr instance, ref Guid iid, out IntPtr value);

            public ResetGenerationTemplateWeakProbe(DataTemplate template)
            {
                var iid = new Guid("00000038-0000-0000-C000-000000000046");
                IntPtr source;
                Marshal.ThrowExceptionForHR(Marshal.QueryInterface(
                    ((WinRT.IWinRTObject)template).NativeObject.ThisPtr, ref iid, out source));
                try
                {
                    var getWeakReference = Marshal.GetDelegateForFunctionPointer<GetWeakReferenceAbi>(
                        Marshal.ReadIntPtr(Marshal.ReadIntPtr(source), 3 * IntPtr.Size));
                    Marshal.ThrowExceptionForHR(getWeakReference(source, out weakReference));
                }
                finally
                {
                    Marshal.Release(source);
                }
            }

            public bool IsAlive
            {
                get
                {
                    var iid = new Guid("AF86E2E0-B12D-4C6A-9C5A-D7AA65101E90");
                    var resolve = Marshal.GetDelegateForFunctionPointer<ResolveWeakReferenceAbi>(
                        Marshal.ReadIntPtr(Marshal.ReadIntPtr(weakReference), 3 * IntPtr.Size));
                    IntPtr value;
                    Marshal.ThrowExceptionForHR(resolve(weakReference, ref iid, out value));
                    if (value == IntPtr.Zero)
                    {
                        return false;
                    }

                    Marshal.Release(value);
                    return true;
                }
            }

            public void Dispose()
            {
                if (weakReference != IntPtr.Zero)
                {
                    Marshal.Release(weakReference);
                    weakReference = IntPtr.Zero;
                }
            }
        }

        // Returns the native reference count of a projected WinRT object.
        private static int GetNativeRefCount(object value)
        {
            IntPtr pointer = ((WinRT.IWinRTObject)value).NativeObject.ThisPtr;
            Marshal.AddRef(pointer);
            return Marshal.Release(pointer);
        }

        private partial class CountingRecyclePool : RecyclePool
        {
            public int PutCount { get; private set; }
            public int TryGetCount { get; private set; }
            public UIElement LastPutElement { get; private set; }
            public string LastPutKey { get; private set; }

            protected override void PutElementCore(UIElement element, string key, UIElement owner)
            {
                PutCount++;
                LastPutElement = element;
                LastPutKey = key;
                base.PutElementCore(element, key, owner);
            }

            protected override UIElement TryGetElementCore(string key, UIElement owner)
            {
                TryGetCount++;
                return base.TryGetElementCore(key, owner);
            }
        }
    }
}
