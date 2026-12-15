// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections.Generic;
using System.Linq;
using System.Runtime.InteropServices;
using Common;
using Microsoft.UI.Xaml.Controls;
using MUXControlsTestApp.Utilities;
using Windows.Foundation.Collections;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    // Tests for the MUXC collection types behind SelectorBar.Items: ObservableVector<SelectorBarItem>
    // (controls\dev\Collections\Vector.h), which implements both IObservableVector<SelectorBarItem> and
    // IObservableVector<IInspectable>, and its VectorIterator (controls\dev\Collections\VectorIterator.h).
    // Members that the C# projection does not expose (GetMany, GetView, RemoveAtEnd, ReplaceAll, IIterator.GetMany)
    // are called through the WinRT ABI, like TreeViewTests.NativeTreeViewNodeVector does.
    [TestClass]
    public class CollectionsObservableVectorTests : ApiTestBase
    {
        private const int S_OK = 0;
        private const int E_NOTIMPL = unchecked((int)0x80004001);
        private const int E_NOINTERFACE = unchecked((int)0x80004002);
        private const int E_BOUNDS = unchecked((int)0x8000000B);

        // Scenario: edit a SelectorBar's Items through its IList<object> view (IVector<IInspectable>): Append, InsertAt at 0
        //           and at Count, IndexOf/Contains of present and absent items, SetAt (also at the last index, through both
        //           views), RemoveAt, Remove of the last item and Clear.
        // Expected: every valid edit succeeds (including the boundary indexes Count for InsertAt and Count - 1 for SetAt and
        //           Remove), the typed IList<SelectorBarItem> view always shows the same items in the same order, IndexOf
        //           reports the position (or -1), and both IObservableVector<SelectorBarItem> and IObservableVector<object>
        //           raise exactly one VectorChanged per change with the right kind and index.
        // A failure means: ObservableVector's IInspectable members do not forward to the shared storage, or raise wrong
        //           change notifications, so ItemsControls bound to the IInspectable view get out of sync.
        [TestMethod]
        [TestProperty("Description", "Verifies edits through the IVector<IInspectable> view of SelectorBar.Items update the typed view and raise matching VectorChanged events on both observable interfaces.")]
        public void CollectionsObservableVectorInspectableViewEditsTypedItems()
        {
            RunOnUIThreadGuarded(() =>
            {
                var selectorBar = new SelectorBar();
                IList<SelectorBarItem> typed = selectorBar.Items;
                var objects = (IList<object>)(object)typed;
                var recorder = new ChangeRecorder(typed);
                try
                {
                    var a = Item("A");
                    var b = Item("B");
                    var c = Item("C");
                    var d = Item("D");
                    var absent = Item("Absent");

                    VerifySucceeds(() => objects.Add(a), "Append of A");
                    VerifySucceeds(() => objects.Add(b), "Append of B");
                    VerifySucceeds(() => objects.Insert(0, c), "InsertAt(0) of C");
                    VerifySucceeds(() => objects.Insert(3, d), "InsertAt(Count) of D"); // InsertAt(Count) appends.
                    VerifyItems("C,A,B,D", typed, objects, "after Append and InsertAt");
                    recorder.Verify("ItemInserted@0,ItemInserted@1,ItemInserted@0,ItemInserted@3", "Append/InsertAt");

                    Verify.AreEqual(0, objects.IndexOf(c), "IndexOf of the first item");
                    Verify.AreEqual(1, objects.IndexOf(a), "IndexOf of a middle item");
                    Verify.AreEqual(3, objects.IndexOf(d), "IndexOf of the last item");
                    Verify.AreEqual(-1, objects.IndexOf(absent), "IndexOf of an item that is not in the collection");
                    Verify.IsTrue(objects.Contains(b), "Contains of a present item");
                    Verify.IsFalse(objects.Contains(absent), "Contains of an absent item");
                    Verify.AreSame(c, objects[0], "GetAt through the IInspectable view returns the stored item");

                    var e = Item("E");
                    VerifySucceeds(() => objects[2] = e, "SetAt(2) through the IInspectable view"); // Replaces B.
                    VerifyItems("C,A,E,D", typed, objects, "after SetAt");
                    Verify.AreEqual(-1, objects.IndexOf(b), "The replaced item is no longer in the collection");
                    Verify.AreEqual(2, typed.IndexOf(e), "The typed view sees the item set through the IInspectable view");

                    // SetAt of the last valid index (Count - 1), through both views.
                    var f = Item("F");
                    VerifySucceeds(() => objects[3] = f, "SetAt(Count - 1) through the IInspectable view"); // Replaces D.
                    VerifyItems("C,A,E,F", typed, objects, "after SetAt(Count - 1) through the IInspectable view");
                    Verify.AreEqual(-1, objects.IndexOf(d), "The item replaced at the last index is no longer in the collection");
                    var g = Item("G");
                    VerifySucceeds(() => typed[3] = g, "typed SetAt(Count - 1)"); // Replaces F.
                    VerifyItems("C,A,E,G", typed, objects, "after typed SetAt(Count - 1)");
                    Verify.AreEqual(3, objects.IndexOf(g), "The IInspectable view sees the item set at the last index");
                    recorder.Verify("ItemChanged@2,ItemChanged@3,ItemChanged@3", "SetAt including the last index");

                    VerifySucceeds(() => objects.RemoveAt(1), "RemoveAt(1)");
                    VerifyItems("C,E,G", typed, objects, "after RemoveAt(1)");
                    bool removed = false;
                    VerifySucceeds(() => removed = objects.Remove(g), "Remove of the last item");
                    Verify.IsTrue(removed, "Remove of a present item returns true");
                    VerifyItems("C,E", typed, objects, "after Remove(G)");
                    Verify.IsFalse(objects.Remove(d), "Remove of an item that was replaced earlier returns false");
                    Verify.IsFalse(objects.Remove(absent), "Remove of an absent item returns false");
                    VerifyItems("C,E", typed, objects, "after Remove of absent items");
                    recorder.Verify("ItemRemoved@1,ItemRemoved@2", "RemoveAt/Remove");

                    VerifySucceeds(() => objects.Clear(), "Clear");
                    VerifyItems("", typed, objects, "after Clear");
                    recorder.Verify("Reset@0", "Clear");

                    VerifySucceeds(() => objects.Insert(0, a), "InsertAt(0) on an empty collection");
                    VerifyItems("A", typed, objects, "after InsertAt(0) on an empty collection");
                    recorder.Verify("ItemInserted@0", "InsertAt on empty");
                }
                finally
                {
                    recorder.Dispose();
                }
            });
        }

        // Scenario: enumerate the IEnumerable<object> view (IIterable<IInspectable>) of SelectorBar.Items when it is empty,
        //           has one item and has three items, also with an explicit enumerator after the end, and after an edit.
        // Expected: every enumeration returns exactly the stored SelectorBarItems in index order, an empty collection
        //           yields nothing, and MoveNext stays false after the end.
        // A failure means: ObservableVector's IIterator<IInspectable> wrapper does not forward Current/HasCurrent/MoveNext to
        //           the typed iterator, so foreach over the IInspectable view skips, repeats or misses items.
        [TestMethod]
        [TestProperty("Description", "Verifies enumeration of the IIterable<IInspectable> view of SelectorBar.Items returns the stored items in order for empty, single and multi-item collections.")]
        public void CollectionsObservableVectorInspectableViewEnumerates()
        {
            RunOnUIThreadGuarded(() =>
            {
                var selectorBar = new SelectorBar();
                IList<SelectorBarItem> typed = selectorBar.Items;
                var enumerable = (IEnumerable<object>)(object)typed;

                Verify.AreEqual("", Enumerate(enumerable), "An empty collection enumerates nothing");

                typed.Add(Item("Only"));
                Verify.AreEqual("Only", Enumerate(enumerable), "A single-item collection enumerates that item");

                typed.Add(Item("Second"));
                typed.Add(Item("Third"));
                Verify.AreEqual("Only,Second,Third", Enumerate(enumerable), "Items are enumerated in index order");

                using (var enumerator = enumerable.GetEnumerator())
                {
                    for (int i = 0; i < 3; i++)
                    {
                        Verify.IsTrue(enumerator.MoveNext(), "MoveNext to item " + i);
                        Verify.AreSame(typed[i], enumerator.Current, "Current is the item at index " + i);
                    }
                    Verify.IsFalse(enumerator.MoveNext(), "MoveNext past the last item");
                    Verify.IsFalse(enumerator.MoveNext(), "MoveNext stays false after the end");
                }

                typed.RemoveAt(0);
                Verify.AreEqual("Second,Third", Enumerate(enumerable), "A new enumeration sees the removal");
            });
        }

        // Scenario: write values of the wrong type through the IList<object> view, and use out-of-range indexes on both the
        //           typed and the IInspectable views (SetAt at Count, InsertAt past Count, RemoveAt at Count); repeat the
        //           out-of-range calls through the typed IVector ABI to check the exact HRESULT; then store a null item and
        //           look up values of other types again.
        // Expected: writing a wrong type fails with E_NOINTERFACE (InvalidCastException); looking up a wrong type (IndexOf,
        //           Contains) either reports "not found" or rejects the type, and never reports the position of a stored
        //           null item; out-of-range indexes fail with E_BOUNDS (ArgumentOutOfRangeException); and no failed call
        //           changes the items or raises VectorChanged. A null item is stored, counted, read back and found as null.
        // A failure means: the vector accepts foreign objects or indexes outside [0, Count], corrupting the item list.
        [TestMethod]
        [TestProperty("Description", "Verifies SelectorBar.Items rejects wrong item types and out-of-range indexes without changing the collection or raising VectorChanged.")]
        public void CollectionsObservableVectorRejectsWrongTypeAndOutOfRange()
        {
            RunOnUIThreadGuarded(() =>
            {
                var selectorBar = new SelectorBar();
                IList<SelectorBarItem> typed = selectorBar.Items;
                var objects = (IList<object>)(object)typed;
                typed.Add(Item("A"));
                typed.Add(Item("B"));
                var recorder = new ChangeRecorder(typed);
                IntPtr typedVector = IntPtr.Zero;
                IntPtr[] firstItem = new IntPtr[1];
                try
                {
                    VerifyWrongType(() => objects.Add("not an item"), "Append of a string");
                    VerifyWrongType(() => objects.Insert(0, new Button()), "InsertAt of a Button");
                    VerifyWrongType(() => objects[0] = 42, "SetAt of a boxed integer");

                    // IndexOf is a lookup: the contract allows "not found" for a value that cannot be in the vector. The
                    // product currently rejects it with E_NOINTERFACE (ObservableVector<T>::IndexOf calls value.as<T>() in
                    // Vector.h), so either outcome is accepted, but nothing may change.
                    VerifyForeignLookupNotFound(objects, "A", "a string");
                    VerifyItems("A,B", typed, objects, "after wrong-type calls");

                    VerifyOutOfRange(() => typed[2] = Item("X"), "typed SetAt(Count)");
                    VerifyOutOfRange(() => typed.Insert(3, Item("X")), "typed InsertAt(Count + 1)");
                    VerifyOutOfRange(() => typed.RemoveAt(2), "typed RemoveAt(Count)");
                    VerifyOutOfRange(() => objects[2] = Item("X"), "IInspectable SetAt(Count)");
                    VerifyOutOfRange(() => objects.Insert(3, Item("X")), "IInspectable InsertAt(Count + 1)");
                    VerifyOutOfRange(() => objects.RemoveAt(2), "IInspectable RemoveAt(Count)");
                    VerifyItems("A,B", typed, objects, "after out-of-range calls");

                    typedVector = NativeCollection.Query(typed, typeof(IList<SelectorBarItem>));
                    Verify.AreEqual(S_OK, NativeCollection.VectorGetMany(typedVector, 0, firstItem, out uint actual), "GetMany of the first item");
                    Verify.AreEqual(1u, actual, "GetMany returns one item");
                    Verify.AreEqual(E_BOUNDS, NativeCollection.VectorSetAt(typedVector, 2, firstItem[0]), "ABI SetAt(Count)");
                    Verify.AreEqual(E_BOUNDS, NativeCollection.VectorSetAt(typedVector, uint.MaxValue, firstItem[0]), "ABI SetAt(uint.MaxValue)");
                    Verify.AreEqual(E_BOUNDS, NativeCollection.VectorInsertAt(typedVector, 3, firstItem[0]), "ABI InsertAt(Count + 1)");
                    Verify.AreEqual(E_BOUNDS, NativeCollection.VectorRemoveAt(typedVector, 2), "ABI RemoveAt(Count)");
                    VerifyItems("A,B", typed, objects, "after ABI out-of-range calls");

                    recorder.Verify("", "failed calls");

                    // A vector may hold null items. A value of another type is never equal to a null item, so looking it
                    // up must not report the null item's position.
                    VerifySucceeds(() => typed.Insert(1, null), "InsertAt(1) of a null item");
                    recorder.Verify("ItemInserted@1", "InsertAt of a null item");
                    Verify.AreEqual(3, typed.Count, "The null item is counted");
                    Verify.AreEqual(3, objects.Count, "The IInspectable view counts the null item");
                    Verify.IsNull(typed[1], "The typed view returns the null item");
                    Verify.IsNull(objects[1], "The IInspectable view returns the null item");
                    Verify.AreEqual(1, typed.IndexOf(null), "Typed IndexOf finds the null item");
                    VerifyForeignLookupNotFound(objects, "A", "a string, with a null item stored");
                    VerifyForeignLookupNotFound(objects, 42, "a boxed integer, with a null item stored");
                    VerifySucceeds(() => typed.RemoveAt(1), "RemoveAt(1) of the null item");
                    VerifyItems("A,B", typed, objects, "after removing the null item");
                    recorder.Verify("ItemRemoved@1", "RemoveAt of the null item");
                }
                finally
                {
                    NativeCollection.ReleaseAll(firstItem);
                    NativeCollection.Release(typedVector);
                    recorder.Dispose();
                }
            });
        }

        // Scenario: call the vector members that only the ABI exposes: typed IVector<SelectorBarItem>.GetMany with windows
        //           inside, at and past the end and with a buffer smaller than the remaining items; and the IVector<IInspectable>
        //           view's GetView, GetMany, ReplaceAll and RemoveAtEnd (including on an empty vector).
        // Expected: GetMany copies min(capacity, Count - startIndex) items starting at startIndex (0 when startIndex == Count;
        //           nothing, or E_BOUNDS, when startIndex > Count) and leaves the rest of the buffer empty; the IInspectable view's GetView/GetMany/ReplaceAll either work
        //           as the IVector contract says or fail with E_NOTIMPL (current product behavior) and change nothing;
        //           RemoveAtEnd removes the last item with an ItemRemoved at the new Count, and changes nothing on an empty
        //           vector.
        // A failure means: native consumers (XAML, C++ apps) reading SelectorBar.Items in batches get wrong items, or the
        //           unsupported members silently modify the collection.
        [TestMethod]
        [TestProperty("Description", "Verifies the ABI-only IVector members of SelectorBar.Items: GetMany windows and clamping, GetView/GetMany/ReplaceAll on the IInspectable view, and RemoveAtEnd.")]
        public void CollectionsObservableVectorAbiOnlyMembers()
        {
            RunOnUIThreadGuarded(() =>
            {
                var selectorBar = new SelectorBar();
                IList<SelectorBarItem> typed = selectorBar.Items;
                var objects = (IList<object>)(object)typed;
                typed.Add(Item("A"));
                typed.Add(Item("B"));
                typed.Add(Item("C"));
                var recorder = new ChangeRecorder(typed);
                IntPtr typedVector = IntPtr.Zero;
                IntPtr objectVector = IntPtr.Zero;
                try
                {
                    typedVector = NativeCollection.Query(typed, typeof(IList<SelectorBarItem>));
                    objectVector = NativeCollection.Query(typed, typeof(IList<object>));

                    VerifyGetMany(typedVector, 0, 3, "A,B,C", "the whole vector");
                    VerifyGetMany(typedVector, 1, 1, "B", "a buffer smaller than the remaining items");
                    VerifyGetMany(typedVector, 0, 2, "A,B", "the first two items");
                    VerifyGetMany(typedVector, 1, 5, "B,C", "a buffer larger than the remaining items");
                    VerifyGetMany(typedVector, 2, 0, "", "a zero-capacity buffer");
                    VerifyGetMany(typedVector, 3, 2, "", "startIndex == Count");

                    // startIndex > Count is not defined by the IVector contract: S_OK with nothing copied and E_BOUNDS are both
                    // seen in WinRT vectors. Nothing may be copied either way.
                    var pastEnd = new IntPtr[2];
                    try
                    {
                        int pastEndHr = NativeCollection.VectorGetMany(typedVector, 7, pastEnd, out uint pastEndCopied);
                        Verify.IsTrue(pastEndHr == E_BOUNDS || (pastEndHr == S_OK && pastEndCopied == 0),
                            $"GetMany with startIndex > Count copies nothing or fails with E_BOUNDS (HRESULT 0x{pastEndHr:X8}, copied {pastEndCopied})");
                        Verify.IsTrue(pastEnd.All(item => item == IntPtr.Zero), "GetMany with startIndex > Count leaves the buffer empty");
                    }
                    finally
                    {
                        NativeCollection.ReleaseAll(pastEnd);
                    }

                    VerifyInspectableViewBatchMembers();
                    VerifyItems("A,B,C", typed, objects, "after the batch members of another vector");
                    recorder.Verify("", "typed GetMany");

                    Verify.AreEqual(S_OK, NativeCollection.VectorRemoveAtEnd(objectVector), "RemoveAtEnd of C");
                    VerifyItems("A,B", typed, objects, "after the first RemoveAtEnd");
                    recorder.Verify("ItemRemoved@2", "first RemoveAtEnd");
                    Verify.AreEqual(S_OK, NativeCollection.VectorRemoveAtEnd(objectVector), "RemoveAtEnd of B");
                    Verify.AreEqual(S_OK, NativeCollection.VectorRemoveAtEnd(objectVector), "RemoveAtEnd of A");
                    VerifyItems("", typed, objects, "after removing every item from the end");
                    recorder.Verify("ItemRemoved@1,ItemRemoved@0", "RemoveAtEnd down to empty");
                    // RemoveAtEnd on an empty vector: a no-op (S_OK) or E_BOUNDS are both seen in WinRT vectors; it must not
                    // change anything either way.
                    int removeAtEndEmptyHr = NativeCollection.VectorRemoveAtEnd(objectVector);
                    Verify.IsTrue(removeAtEndEmptyHr == S_OK || removeAtEndEmptyHr == E_BOUNDS,
                        $"RemoveAtEnd on an empty vector is a no-op or fails with E_BOUNDS (HRESULT 0x{removeAtEndEmptyHr:X8})");
                    VerifyItems("", typed, objects, "after RemoveAtEnd on an empty vector");
                    recorder.Verify("", "RemoveAtEnd on an empty vector");
                }
                finally
                {
                    NativeCollection.Release(objectVector);
                    NativeCollection.Release(typedVector);
                    recorder.Dispose();
                }
            });
        }

        // GetView, GetMany and ReplaceAll of the IVector<IInspectable> view, on a separate SelectorBar with items A,B,C.
        // The IVector contract requires these members; the product currently fails them with E_NOTIMPL. Either outcome is
        // accepted: E_NOTIMPL with the vector unchanged and no VectorChanged, or S_OK with the contract's results.
        private static void VerifyInspectableViewBatchMembers()
        {
            var selectorBar = new SelectorBar();
            IList<SelectorBarItem> typed = selectorBar.Items;
            var objects = (IList<object>)(object)typed;
            typed.Add(Item("A"));
            typed.Add(Item("B"));
            typed.Add(Item("C"));
            var recorder = new ChangeRecorder(typed);
            IntPtr typedVector = IntPtr.Zero;
            IntPtr objectVector = IntPtr.Zero;
            IntPtr view = IntPtr.Zero;
            IntPtr[] firstItem = new IntPtr[1];
            var buffer = new IntPtr[4];
            try
            {
                typedVector = NativeCollection.Query(typed, typeof(IList<SelectorBarItem>));
                objectVector = NativeCollection.Query(typed, typeof(IList<object>));

                int getViewHr = NativeCollection.VectorGetView(objectVector, out view);
                if (getViewHr == E_NOTIMPL)
                {
                    Verify.AreEqual(IntPtr.Zero, view, "A not-implemented GetView returns no view");
                }
                else
                {
                    Verify.AreEqual(S_OK, getViewHr, "IVector<IInspectable>.GetView succeeds or is not implemented (E_NOTIMPL)");
                    Verify.AreNotEqual(IntPtr.Zero, view, "GetView returns a view");
                    Verify.AreEqual(S_OK, NativeCollection.VectorViewSize(view, out uint viewSize), "IVectorView.Size HRESULT");
                    Verify.AreEqual(3u, viewSize, "The view has the vector's items");
                }

                int getManyHr = NativeCollection.VectorGetMany(objectVector, 0, buffer, out uint copied);
                if (getManyHr == E_NOTIMPL)
                {
                    Verify.IsTrue(buffer.All(item => item == IntPtr.Zero), "A not-implemented GetMany copies nothing");
                }
                else
                {
                    Verify.AreEqual(S_OK, getManyHr, "IVector<IInspectable>.GetMany succeeds or is not implemented (E_NOTIMPL)");
                    Verify.AreEqual(3u, copied, "GetMany copies every item");
                    Verify.AreEqual("A,B,C", string.Join(",", buffer.Take(3).Select(ItemText)), "GetMany copies the items in order");
                    Verify.AreEqual(IntPtr.Zero, buffer[3], "GetMany leaves the rest of the buffer empty");
                }
                VerifyItems("A,B,C", typed, objects, "after GetView and GetMany");
                recorder.Verify("", "GetView and GetMany");

                Verify.AreEqual(S_OK, NativeCollection.VectorGetMany(typedVector, 1, firstItem, out uint _), "Typed GetMany of item B");
                int replaceOneHr = NativeCollection.VectorReplaceAll(objectVector, firstItem);
                if (replaceOneHr == E_NOTIMPL)
                {
                    VerifyItems("A,B,C", typed, objects, "after a not-implemented ReplaceAll");
                    recorder.Verify("", "a not-implemented ReplaceAll");
                }
                else
                {
                    Verify.AreEqual(S_OK, replaceOneHr, "IVector<IInspectable>.ReplaceAll succeeds or is not implemented (E_NOTIMPL)");
                    VerifyItems("B", typed, objects, "after ReplaceAll with item B");
                    recorder.VerifyChangedOnBothViews("ReplaceAll with item B");
                }

                int replaceNoneHr = NativeCollection.VectorReplaceAll(objectVector, new IntPtr[0]);
                Verify.AreEqual(replaceOneHr, replaceNoneHr, "ReplaceAll is either implemented or not implemented for any number of items");
                if (replaceNoneHr == E_NOTIMPL)
                {
                    VerifyItems("A,B,C", typed, objects, "after a not-implemented ReplaceAll with no items");
                    recorder.Verify("", "a not-implemented ReplaceAll with no items");
                }
                else
                {
                    Verify.AreEqual(S_OK, replaceNoneHr, "IVector<IInspectable>.ReplaceAll with no items succeeds or is not implemented (E_NOTIMPL)");
                    VerifyItems("", typed, objects, "after ReplaceAll with no items");
                    recorder.VerifyChangedOnBothViews("ReplaceAll with no items");
                }
            }
            finally
            {
                NativeCollection.ReleaseAll(buffer);
                NativeCollection.ReleaseAll(firstItem);
                NativeCollection.Release(view);
                NativeCollection.Release(objectVector);
                NativeCollection.Release(typedVector);
                recorder.Dispose();
            }
        }

        // Scenario: iterate SelectorBar.Items through the ABI: the typed IIterable<SelectorBarItem> iterator with GetMany
        //           using zero, smaller, larger and exhausted buffers (also on an empty vector), and the IIterable<IInspectable>
        //           iterator with HasCurrent/Current/MoveNext to the end, Current past the end and GetMany.
        // Expected: typed GetMany returns min(capacity, remaining) items in order and leaves the iterator on the next item;
        //           the IInspectable iterator walks the same items and fails Current past the end with E_BOUNDS; its GetMany
        //           either copies the first items or is not implemented (E_NOTIMPL, current product behavior).
        // A failure means: batched iteration by native consumers skips or repeats items, or the IInspectable iterator
        //           wrapper reports wrong positions.
        [TestMethod]
        [TestProperty("Description", "Verifies the ABI iterators of SelectorBar.Items: typed IIterator.GetMany batching and position, and the IIterator<IInspectable> wrapper's Current/HasCurrent/MoveNext/GetMany.")]
        public void CollectionsVectorIteratorsAbiGetMany()
        {
            RunOnUIThreadGuarded(() =>
            {
                var emptyBar = new SelectorBar();
                IntPtr emptyIterable = IntPtr.Zero;
                IntPtr emptyIterator = IntPtr.Zero;
                var selectorBar = new SelectorBar();
                IList<SelectorBarItem> typed = selectorBar.Items;
                typed.Add(Item("A"));
                typed.Add(Item("B"));
                typed.Add(Item("C"));
                IntPtr typedIterable = IntPtr.Zero;
                IntPtr typedIterator = IntPtr.Zero;
                IntPtr objectIterable = IntPtr.Zero;
                IntPtr objectIterator = IntPtr.Zero;
                try
                {
                    emptyIterable = NativeCollection.Query(emptyBar.Items, typeof(IEnumerable<SelectorBarItem>));
                    Verify.AreEqual(S_OK, NativeCollection.IterableFirst(emptyIterable, out emptyIterator), "First on an empty vector");
                    Verify.IsFalse(NativeCollection.IteratorHasCurrent(emptyIterator), "An empty vector's iterator has no current item");
                    VerifyIteratorGetMany(emptyIterator, 2, "", "GetMany on an empty vector");

                    typedIterable = NativeCollection.Query(typed, typeof(IEnumerable<SelectorBarItem>));
                    Verify.AreEqual(S_OK, NativeCollection.IterableFirst(typedIterable, out typedIterator), "First on the typed vector");
                    VerifyIteratorGetMany(typedIterator, 0, "", "GetMany with a zero-capacity buffer");
                    Verify.AreEqual("A", CurrentText(typedIterator), "A zero-capacity GetMany does not move the iterator");
                    VerifyIteratorGetMany(typedIterator, 2, "A,B", "GetMany with a buffer smaller than the items");
                    Verify.IsTrue(NativeCollection.IteratorHasCurrent(typedIterator), "The iterator stops on the next item");
                    Verify.AreEqual("C", CurrentText(typedIterator), "The iterator is on the item after the copied ones");
                    VerifyIteratorGetMany(typedIterator, 5, "C", "GetMany with a buffer larger than the remaining items");
                    Verify.IsFalse(NativeCollection.IteratorHasCurrent(typedIterator), "GetMany consumed every item");
                    VerifyIteratorGetMany(typedIterator, 3, "", "GetMany on an exhausted iterator");

                    objectIterable = NativeCollection.Query(typed, typeof(IEnumerable<object>));
                    Verify.AreEqual(S_OK, NativeCollection.IterableFirst(objectIterable, out objectIterator), "First on the IInspectable view");
                    var walked = new List<string>();
                    while (NativeCollection.IteratorHasCurrent(objectIterator))
                    {
                        walked.Add(CurrentText(objectIterator));
                        bool moved = NativeCollection.IteratorMoveNext(objectIterator);
                        Verify.AreEqual(walked.Count < 3, moved, "MoveNext reports whether there is another item after " + walked.Last());
                        if (walked.Count > 3)
                        {
                            Verify.Fail("The IInspectable iterator stops after the last item");
                            break;
                        }
                    }
                    Verify.AreEqual("A,B,C", string.Join(",", walked), "The IInspectable iterator walks the items in order");
                    Verify.AreEqual(E_BOUNDS, NativeCollection.IteratorCurrent(objectIterator, out IntPtr pastEnd), "Current past the end");
                    NativeCollection.Release(pastEnd);
                    // IIterator<IInspectable>.GetMany on a fresh iterator: the IIterator contract requires it, the product
                    // currently fails it with E_NOTIMPL. Accept E_NOTIMPL with nothing copied, or the first two items.
                    IntPtr freshIterator = IntPtr.Zero;
                    var buffer = new IntPtr[2];
                    try
                    {
                        Verify.AreEqual(S_OK, NativeCollection.IterableFirst(objectIterable, out freshIterator), "First on the IInspectable view again");
                        int getManyHr = NativeCollection.IteratorGetMany(freshIterator, buffer, out uint copied);
                        if (getManyHr == E_NOTIMPL)
                        {
                            Verify.IsTrue(buffer.All(item => item == IntPtr.Zero), "A not-implemented IIterator<IInspectable>.GetMany copies nothing");
                        }
                        else
                        {
                            Verify.AreEqual(S_OK, getManyHr, "IIterator<IInspectable>.GetMany succeeds or is not implemented (E_NOTIMPL)");
                            Verify.AreEqual(2u, copied, "IIterator<IInspectable>.GetMany fills the buffer");
                            Verify.AreEqual("A,B", string.Join(",", buffer.Select(ItemText)), "IIterator<IInspectable>.GetMany copies the first items in order");
                            Verify.AreEqual("C", CurrentText(freshIterator), "IIterator<IInspectable>.GetMany leaves the iterator on the item after the copied ones");
                        }
                    }
                    finally
                    {
                        NativeCollection.ReleaseAll(buffer);
                        NativeCollection.Release(freshIterator);
                    }
                    Verify.AreEqual(3, typed.Count, "Iterating does not change the vector");
                }
                finally
                {
                    NativeCollection.Release(objectIterator);
                    NativeCollection.Release(objectIterable);
                    NativeCollection.Release(typedIterator);
                    NativeCollection.Release(typedIterable);
                    NativeCollection.Release(emptyIterator);
                    NativeCollection.Release(emptyIterable);
                }
            });
        }

        private static SelectorBarItem Item(string text) => new SelectorBarItem() { Text = text };

        // Runs a test body on the UI thread and turns an unexpected exception into a test failure. RunOnUIThread rethrows
        // on the UI thread, which would end the test host instead of failing the test.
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

        // A product call that must succeed: an exception fails the test here instead of escaping the UI thread.
        private static void VerifySucceeds(Action action, string context)
        {
            Exception caught = Capture(action);
            Verify.IsNull(caught, context + " succeeds" + (caught == null ? "" : $" (threw {caught.GetType().Name} 0x{caught.HResult:X8})"));
        }

        private static string Describe(IList<SelectorBarItem> items) => string.Join(",", items.Select(item => item.Text));

        private static string Enumerate(IEnumerable<object> items)
        {
            var texts = new List<string>();
            foreach (object item in items)
            {
                Verify.IsTrue(item is SelectorBarItem, "Every enumerated item is a SelectorBarItem");
                texts.Add(((SelectorBarItem)item).Text);
            }
            return string.Join(",", texts);
        }

        private static void VerifyItems(string expected, IList<SelectorBarItem> typed, IList<object> objects, string context)
        {
            Verify.AreEqual(expected, Describe(typed), "Typed items " + context);
            Verify.AreEqual(typed.Count, objects.Count, "Both views have the same Count " + context);
            for (int i = 0; i < objects.Count; i++)
            {
                Verify.AreSame(typed[i], objects[i], "Both views return the same item at index " + i + " " + context);
            }
        }

        private static void VerifyGetMany(IntPtr vector, uint startIndex, int capacity, string expected, string context)
        {
            var items = new IntPtr[capacity];
            try
            {
                Verify.AreEqual(S_OK, NativeCollection.VectorGetMany(vector, startIndex, items, out uint actual), "GetMany HRESULT for " + context);
                string[] expectedTexts = expected.Length == 0 ? new string[0] : expected.Split(',');
                Verify.AreEqual((uint)expectedTexts.Length, actual, "GetMany count for " + context);
                for (int i = 0; i < items.Length; i++)
                {
                    if (i < expectedTexts.Length)
                    {
                        Verify.AreEqual(expectedTexts[i], ItemText(items[i]), "GetMany item " + i + " for " + context);
                    }
                    else
                    {
                        Verify.AreEqual(IntPtr.Zero, items[i], "GetMany leaves slot " + i + " empty for " + context);
                    }
                }
            }
            finally
            {
                NativeCollection.ReleaseAll(items);
            }
        }

        private static void VerifyIteratorGetMany(IntPtr iterator, int capacity, string expected, string context)
        {
            var items = new IntPtr[capacity];
            try
            {
                Verify.AreEqual(S_OK, NativeCollection.IteratorGetMany(iterator, items, out uint actual), "GetMany HRESULT for " + context);
                string[] expectedTexts = expected.Length == 0 ? new string[0] : expected.Split(',');
                Verify.AreEqual((uint)expectedTexts.Length, actual, "GetMany count for " + context);
                for (int i = 0; i < items.Length; i++)
                {
                    if (i < expectedTexts.Length)
                    {
                        Verify.AreEqual(expectedTexts[i], ItemText(items[i]), "GetMany item " + i + " for " + context);
                    }
                    else
                    {
                        Verify.AreEqual(IntPtr.Zero, items[i], "GetMany leaves slot " + i + " empty for " + context);
                    }
                }
            }
            finally
            {
                NativeCollection.ReleaseAll(items);
            }
        }

        private static string CurrentText(IntPtr iterator)
        {
            IntPtr current = IntPtr.Zero;
            try
            {
                Verify.AreEqual(S_OK, NativeCollection.IteratorCurrent(iterator, out current), "IIterator.Current HRESULT");
                return ItemText(current);
            }
            finally
            {
                NativeCollection.Release(current);
            }
        }

        private static string ItemText(IntPtr item)
        {
            Verify.AreNotEqual(IntPtr.Zero, item, "The native item pointer is set");
            var selectorBarItem = WindowsRuntimeTestHelpers.ToManaged(item) as SelectorBarItem;
            Verify.IsNotNull(selectorBarItem, "The native item is a SelectorBarItem");
            return selectorBarItem.Text;
        }

        private static void VerifyWrongType(Action action, string context)
        {
            Exception caught = Capture(action);
            Verify.IsNotNull(caught, context + " must throw");
            Verify.IsTrue(caught is InvalidCastException || caught.HResult == E_NOINTERFACE,
                context + " fails because the value is not a SelectorBarItem (E_NOINTERFACE)");
        }

        // IndexOf/Contains of a value that is not a SelectorBarItem: either "not found" or a rejected type (E_NOINTERFACE),
        // never a position.
        private static void VerifyForeignLookupNotFound(IList<object> objects, object foreign, string context)
        {
            int index = -2;
            Exception indexOfError = Capture(() => index = objects.IndexOf(foreign));
            if (indexOfError == null)
            {
                Verify.AreEqual(-1, index, "IndexOf of " + context + " reports not found");
            }
            else
            {
                Verify.IsTrue(indexOfError is InvalidCastException || indexOfError.HResult == E_NOINTERFACE,
                    "IndexOf of " + context + " either reports not found or rejects the type (E_NOINTERFACE)");
            }

            bool contains = false;
            Exception containsError = Capture(() => contains = objects.Contains(foreign));
            if (containsError == null)
            {
                Verify.IsFalse(contains, "Contains of " + context + " is false");
            }
            else
            {
                Verify.IsTrue(containsError is InvalidCastException || containsError.HResult == E_NOINTERFACE,
                    "Contains of " + context + " either is false or rejects the type (E_NOINTERFACE)");
            }
        }

        private static void VerifyOutOfRange(Action action, string context)
        {
            Exception caught = Capture(action);
            Verify.IsNotNull(caught, context + " must throw");
            Verify.IsTrue(caught is ArgumentOutOfRangeException || caught.HResult == E_BOUNDS,
                context + " fails because the index is out of range (E_BOUNDS)");
        }

        private static Exception Capture(Action action)
        {
            try
            {
                action();
            }
            catch (Exception e)
            {
                Log.Comment($"Caught {e.GetType().Name}: HResult=0x{e.HResult:X8} '{e.Message}'");
                return e;
            }
            return null;
        }

        // Records the VectorChanged events of both observable interfaces of the same vector.
        private sealed class ChangeRecorder : IDisposable
        {
            private readonly IObservableVector<SelectorBarItem> _typed;
            private readonly IObservableVector<object> _objects;
            private readonly List<string> _typedChanges = new List<string>();
            private readonly List<string> _objectChanges = new List<string>();

            public ChangeRecorder(IList<SelectorBarItem> items)
            {
                _typed = (IObservableVector<SelectorBarItem>)items;
                _objects = (IObservableVector<object>)(object)items;
                _typed.VectorChanged += OnTypedChanged;
                _objects.VectorChanged += OnObjectChanged;
            }

            public void Verify(string expected, string context)
            {
                WEX.TestExecution.Verify.AreEqual(expected, string.Join(",", _typedChanges), "IObservableVector<SelectorBarItem>.VectorChanged for " + context);
                WEX.TestExecution.Verify.AreEqual(expected, string.Join(",", _objectChanges), "IObservableVector<object>.VectorChanged for " + context);
                _typedChanges.Clear();
                _objectChanges.Clear();
            }

            // A change whose exact notifications the contract leaves open (e.g. ReplaceAll): both observable interfaces
            // must report at least one change, and the same ones.
            public void VerifyChangedOnBothViews(string context)
            {
                string typedChanges = string.Join(",", _typedChanges);
                WEX.TestExecution.Verify.AreNotEqual("", typedChanges, "IObservableVector<SelectorBarItem>.VectorChanged for " + context);
                WEX.TestExecution.Verify.AreEqual(typedChanges, string.Join(",", _objectChanges), "Both observable interfaces report the same changes for " + context);
                Clear();
            }

            public void Clear()
            {
                _typedChanges.Clear();
                _objectChanges.Clear();
            }

            public void Dispose()
            {
                _typed.VectorChanged -= OnTypedChanged;
                _objects.VectorChanged -= OnObjectChanged;
            }

            private void OnTypedChanged(IObservableVector<SelectorBarItem> sender, IVectorChangedEventArgs args)
            {
                _typedChanges.Add(args.CollectionChange + "@" + args.Index);
            }

            private void OnObjectChanged(IObservableVector<object> sender, IVectorChangedEventArgs args)
            {
                _objectChanges.Add(args.CollectionChange + "@" + args.Index);
            }
        }

        // Calls WinRT collection members through their ABI vtables. The slot numbers follow IInspectable's 6 slots:
        // IVector: GetAt 6, Size 7, GetView 8, IndexOf 9, SetAt 10, InsertAt 11, RemoveAt 12, Append 13, RemoveAtEnd 14,
        //          Clear 15, GetMany 16, ReplaceAll 17. IIterable: First 6. IIterator: Current 6, HasCurrent 7, MoveNext 8,
        //          GetMany 9. Every returned pointer is owned by the caller and must be released.
        private static unsafe class NativeCollection
        {
            // The IID of a projected WinRT interface type the tests query for.
            private static Guid GetIid(Type projectedInterface)
            {
#if CSWINRT3_0
                // CsWinRT 3.0 precomputes generic IIDs only for the constructed types it sees at build time.
                if (projectedInterface == typeof(IList<SelectorBarItem>)) { return global::WindowsRuntime.InteropServices.WindowsRuntimeMarshal.GetIid<IList<SelectorBarItem>>(); }
                if (projectedInterface == typeof(IList<object>)) { return global::WindowsRuntime.InteropServices.WindowsRuntimeMarshal.GetIid<IList<object>>(); }
                if (projectedInterface == typeof(IEnumerable<SelectorBarItem>)) { return global::WindowsRuntime.InteropServices.WindowsRuntimeMarshal.GetIid<IEnumerable<SelectorBarItem>>(); }
                if (projectedInterface == typeof(IEnumerable<object>)) { return global::WindowsRuntime.InteropServices.WindowsRuntimeMarshal.GetIid<IEnumerable<object>>(); }
                throw new NotSupportedException("Add " + projectedInterface + " to NativeCollection.GetIid.");
#else
                return WinRT.GuidGenerator.CreateIID(projectedInterface);
#endif
            }

            public static IntPtr Query(object collection, Type projectedInterface)
            {
                Guid iid = GetIid(projectedInterface);
                int hr = WindowsRuntimeTestHelpers.TryQueryNativeInterface(collection, iid, out IntPtr pointer);
                Verify.IsTrue(hr >= 0 && pointer != IntPtr.Zero, $"The native collection implements {projectedInterface} (HRESULT 0x{hr:X8})");
                return pointer;
            }

            public static void Release(IntPtr pointer)
            {
                if (pointer != IntPtr.Zero)
                {
                    Marshal.Release(pointer);
                }
            }

            public static void ReleaseAll(IntPtr[] pointers)
            {
                for (int i = 0; i < pointers.Length; i++)
                {
                    Release(pointers[i]);
                    pointers[i] = IntPtr.Zero;
                }
            }

            // IVectorView.Size (slot 7).
            public static int VectorViewSize(IntPtr view, out uint size)
            {
                uint result = 0;
                int hr = ((delegate* unmanaged[Stdcall]<IntPtr, uint*, int>)Slot(view, 7))(view, &result);
                size = result;
                return hr;
            }

            public static int VectorGetView(IntPtr vector, out IntPtr view)
            {
                IntPtr result = IntPtr.Zero;
                int hr = ((delegate* unmanaged[Stdcall]<IntPtr, IntPtr*, int>)Slot(vector, 8))(vector, &result);
                view = result;
                return hr;
            }

            public static int VectorSetAt(IntPtr vector, uint index, IntPtr value)
            {
                return ((delegate* unmanaged[Stdcall]<IntPtr, uint, IntPtr, int>)Slot(vector, 10))(vector, index, value);
            }

            public static int VectorInsertAt(IntPtr vector, uint index, IntPtr value)
            {
                return ((delegate* unmanaged[Stdcall]<IntPtr, uint, IntPtr, int>)Slot(vector, 11))(vector, index, value);
            }

            public static int VectorRemoveAt(IntPtr vector, uint index)
            {
                return ((delegate* unmanaged[Stdcall]<IntPtr, uint, int>)Slot(vector, 12))(vector, index);
            }

            public static int VectorRemoveAtEnd(IntPtr vector)
            {
                return ((delegate* unmanaged[Stdcall]<IntPtr, int>)Slot(vector, 14))(vector);
            }

            public static int VectorGetMany(IntPtr vector, uint startIndex, IntPtr[] items, out uint actual)
            {
                uint count = 0;
                int hr;
                fixed (IntPtr* itemsPointer = items)
                {
                    hr = ((delegate* unmanaged[Stdcall]<IntPtr, uint, uint, IntPtr*, uint*, int>)Slot(vector, 16))(
                        vector, startIndex, (uint)items.Length, itemsPointer, &count);
                }
                actual = count;
                return hr;
            }

            public static int VectorReplaceAll(IntPtr vector, IntPtr[] items)
            {
                fixed (IntPtr* itemsPointer = items)
                {
                    return ((delegate* unmanaged[Stdcall]<IntPtr, uint, IntPtr*, int>)Slot(vector, 17))(vector, (uint)items.Length, itemsPointer);
                }
            }

            public static int IterableFirst(IntPtr iterable, out IntPtr iterator)
            {
                IntPtr result = IntPtr.Zero;
                int hr = ((delegate* unmanaged[Stdcall]<IntPtr, IntPtr*, int>)Slot(iterable, 6))(iterable, &result);
                iterator = result;
                return hr;
            }

            public static int IteratorCurrent(IntPtr iterator, out IntPtr current)
            {
                IntPtr result = IntPtr.Zero;
                int hr = ((delegate* unmanaged[Stdcall]<IntPtr, IntPtr*, int>)Slot(iterator, 6))(iterator, &result);
                current = result;
                return hr;
            }

            public static bool IteratorHasCurrent(IntPtr iterator)
            {
                byte result = 0;
                int hr = ((delegate* unmanaged[Stdcall]<IntPtr, byte*, int>)Slot(iterator, 7))(iterator, &result);
                Verify.AreEqual(S_OK, hr, "IIterator.HasCurrent HRESULT");
                return result != 0;
            }

            public static bool IteratorMoveNext(IntPtr iterator)
            {
                byte result = 0;
                int hr = ((delegate* unmanaged[Stdcall]<IntPtr, byte*, int>)Slot(iterator, 8))(iterator, &result);
                Verify.AreEqual(S_OK, hr, "IIterator.MoveNext HRESULT");
                return result != 0;
            }

            public static int IteratorGetMany(IntPtr iterator, IntPtr[] items, out uint actual)
            {
                uint count = 0;
                int hr;
                fixed (IntPtr* itemsPointer = items)
                {
                    hr = ((delegate* unmanaged[Stdcall]<IntPtr, uint, IntPtr*, uint*, int>)Slot(iterator, 9))(
                        iterator, (uint)items.Length, itemsPointer, &count);
                }
                actual = count;
                return hr;
            }

            private static IntPtr Slot(IntPtr instance, int slot)
            {
                // Verify does not throw in this test app, so a failed Query/First/GetView check can leave a null pointer
                // behind; fail with a managed exception instead of reading a vtable through it.
                if (instance == IntPtr.Zero)
                {
                    throw new InvalidOperationException("Calling vtable slot " + slot + " on a null native pointer");
                }
                return (*(IntPtr**)instance)[slot];
            }
        }
    }
}
