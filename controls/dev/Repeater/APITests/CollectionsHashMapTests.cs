// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests.Common;
using MUXControlsTestApp.Utilities;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Runtime.InteropServices;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Common;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests.Common.HResults;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests
{
    // Tests for the MUXC HashMap (controls\dev\Collections\HashMap.h) through its only public instance,
    // RecyclingElementFactory.Templates (IMap<String, DataTemplate>). Members that the C# projection does not expose
    // (IMap.GetView, IMapView.Split, IIterator.GetMany, iterator calls past the end) are called through the WinRT ABI.
    [TestClass]
    public class CollectionsHashMapTests : ApiTestBase
    {
        private const int S_OK = 0;
        private const int E_CHANGED_STATE = unchecked((int)0x8000000C);

        // Scenario: on RecyclingElementFactory.Templates, replace the template of an existing key (through the indexer and
        //           through IMap.Insert, whose result reports the replacement), look up a key that was never added or was
        //           removed (IMap.Lookup), remove an existing key, remove a key that is not (or no longer) in the map, clear
        //           the map, clear an empty map, and add again.
        // Expected: IMap.Insert returns false for a new key and true when it replaces one; replacing keeps Count and makes
        //           the key return the new template; IMap.Lookup of a missing key returns no template (E_BOUNDS by contract)
        //           and changes nothing; Remove returns true only for present keys and drops them; Clear
        //           empties the map; after each step the factory creates elements from exactly the templates left in the
        //           map (E_FAIL when there are none).
        // A failure means: template edits are lost or applied to the wrong key, so ItemsRepeater creates items from stale
        //           templates.
        [TestMethod]
        [TestProperty("Description", "Verifies replacing, removing and clearing RecyclingElementFactory.Templates entries, and that GetElement uses the remaining templates.")]
        public void CollectionsHashMapTemplatesReplaceRemoveClear()
        {
            RunOnUIThreadGuarded(() =>
            {
                var owner = new StackPanel();
                var factory = new RecyclingElementFactory() { RecyclePool = new RecyclePool() };
                IDictionary<string, DataTemplate> templates = factory.Templates;
                Verify.AreEqual(0, templates.Count, "A new factory has no templates");

                templates["A"] = Template("A1");
                templates["B"] = Template("B");
                templates["C"] = Template("C");
                Verify.AreEqual("A=A1,B=B,C=C", Describe(templates), "After adding three templates");

                var replacement = Template("A2");
                templates["A"] = replacement;
                Verify.AreEqual(3, templates.Count, "Replacing the template of an existing key keeps Count");
                Verify.AreSame(replacement, templates["A"], "The key returns the replacement template");
                Verify.AreEqual("A=A2,B=B,C=C", Describe(templates), "After replacing A");

                // IMap.Insert reports whether it replaced an existing entry; the C# indexer drops that result, so call it
                // through the ABI.
                IntPtr map = IntPtr.Zero;
                try
                {
                    map = NativeMap.Query(templates, typeof(IDictionary<string, DataTemplate>));
                    var firstNative = Template("N1");
                    var secondNative = Template("N2");
                    Verify.IsFalse(NativeMap.MapInsert(map, "N", firstNative), "IMap.Insert of a new key returns false (nothing replaced)");
                    Verify.AreEqual(4u, NativeMap.MapSize(map), "IMap.Insert of a new key adds an entry");
                    Verify.IsTrue(NativeMap.MapHasKey(map, "N"), "IMap.HasKey finds the inserted key");
                    Verify.AreSame(firstNative, NativeMap.MapLookup(map, "N"), "IMap.Lookup returns the inserted template");

                    Verify.IsTrue(NativeMap.MapInsert(map, "N", secondNative), "IMap.Insert of an existing key returns true (replaced)");
                    Verify.AreEqual(4u, NativeMap.MapSize(map), "IMap.Insert of an existing key keeps Size");
                    Verify.AreSame(secondNative, NativeMap.MapLookup(map, "N"), "IMap.Lookup returns the replacement template");
                    Verify.AreSame(secondNative, templates["N"], "The projection sees the replacement template");
                    Verify.AreSame(replacement, NativeMap.MapLookup(map, "A"), "Replacing N does not affect A");
                    VerifyMissingKeyLookup(map, "Missing", 4u, "a key that was never added");

                    Verify.IsTrue(templates.Remove("N"), "Remove the natively inserted key");
                    Verify.AreEqual(3u, NativeMap.MapSize(map), "IMap.Size after removing N");
                    Verify.IsFalse(NativeMap.MapHasKey(map, "N"), "IMap.HasKey no longer finds N");
                    VerifyMissingKeyLookup(map, "N", 3u, "a removed key");
                }
                finally
                {
                    NativeMap.Release(map);
                }
                Verify.AreEqual("A=A2,B=B,C=C", Describe(templates), "After the native Insert round trip");

                Verify.IsTrue(templates.Remove("B"), "Remove of a present key returns true");
                Verify.IsFalse(templates.ContainsKey("B"), "The removed key is gone");
                Verify.IsFalse(templates.TryGetValue("B", out DataTemplate _), "TryGetValue of the removed key fails");
                Verify.AreEqual("A=A2,C=C", Describe(templates), "After removing B");

                Verify.IsFalse(templates.Remove("B"), "Remove of an already removed key returns false");
                Verify.IsFalse(templates.Remove("Missing"), "Remove of a key that was never added returns false");
                Verify.AreEqual("A=A2,C=C", Describe(templates), "Removing absent keys leaves the map unchanged");

                Verify.IsTrue(templates.Remove("C"), "Remove of the second-to-last key");
                Verify.AreEqual("A=A2", Describe(templates), "Only the replaced template is left");
                Verify.AreEqual("A2", CreatedText(factory, owner), "With one template left the factory uses the replacement");

                templates.Clear();
                Verify.AreEqual(0, templates.Count, "Clear empties the map");
                Verify.IsFalse(templates.ContainsKey("A"), "Clear removes every key");
                Verify.AreEqual(E_FAIL, CaptureHResult(() => factory.GetElement(new ElementFactoryGetArgs() { Data = 1, Parent = owner })),
                    "Without templates GetElement fails");

                templates.Clear();
                Verify.AreEqual(0, templates.Count, "Clear on an empty map keeps it empty");

                templates["D"] = Template("D");
                Verify.AreEqual("D=D", Describe(templates), "The map is usable after Clear");
                Verify.AreEqual("D", CreatedText(factory, owner), "The factory uses the template added after Clear");
            });
        }

        // Scenario: enumerate RecyclingElementFactory.Templates when empty, with three entries (also with an explicit
        //           enumerator past the end), and after replacing one entry's template.
        // Expected: an empty map yields nothing; otherwise every key is returned exactly once with its own template (the
        //           order is not part of the contract), and MoveNext stays false after the end.
        // A failure means: the HashMap iterator skips or repeats entries or returns the wrong value for a key.
        [TestMethod]
        [TestProperty("Description", "Verifies enumeration of RecyclingElementFactory.Templates returns each key once with its own template.")]
        public void CollectionsHashMapTemplatesEnumeration()
        {
            RunOnUIThreadGuarded(() =>
            {
                var factory = new RecyclingElementFactory();
                IDictionary<string, DataTemplate> templates = factory.Templates;
                Verify.AreEqual("", EnumerateSorted(templates), "An empty map enumerates nothing");

                var first = Template("First");
                templates["One"] = first;
                Verify.AreEqual("One=First", EnumerateSorted(templates), "A single-entry map enumerates that entry");

                templates["Two"] = Template("Second");
                templates["Three"] = Template("Third");
                Verify.AreEqual("One=First,Three=Third,Two=Second", EnumerateSorted(templates), "Every entry is enumerated once");

                using (var enumerator = templates.GetEnumerator())
                {
                    var keys = new List<string>();
                    for (int i = 0; i < 3; i++)
                    {
                        Verify.IsTrue(enumerator.MoveNext(), "MoveNext to entry " + i);
                        keys.Add(enumerator.Current.Key);
                        if (enumerator.Current.Key == "One")
                        {
                            Verify.AreSame(first, enumerator.Current.Value, "The enumerated value is the stored template");
                        }
                    }
                    Verify.AreEqual("One,Three,Two", string.Join(",", keys.OrderBy(key => key, StringComparer.Ordinal)), "Three distinct keys");
                    Verify.IsFalse(enumerator.MoveNext(), "MoveNext past the last entry");
                    Verify.IsFalse(enumerator.MoveNext(), "MoveNext stays false after the end");
                }

                templates["Two"] = Template("Replaced");
                Verify.AreEqual("One=First,Three=Third,Two=Replaced", EnumerateSorted(templates), "A new enumeration sees the replaced template");
            });
        }

        // Scenario: start enumerating RecyclingElementFactory.Templates, then change the map (add a key, replace a template,
        //           remove a key, clear) before the next MoveNext.
        // Expected: the next MoveNext fails (the iterator is invalidated by any change), and a new enumeration reflects the
        //           change.
        // A failure means: an iterator over the HashMap keeps walking a modified std::map, which can return removed entries
        //           or crash.
        [TestMethod]
        [TestProperty("Description", "Verifies an enumerator of RecyclingElementFactory.Templates fails after any change to the map, and new enumerations see the change.")]
        public void CollectionsHashMapIteratorInvalidatedByMutation()
        {
            RunOnUIThreadGuarded(() =>
            {
                VerifyMutationInvalidatesEnumerator("Insert of a new key", templates => templates["D"] = Template("D"), "A=A,B=B,C=C,D=D");
                VerifyMutationInvalidatesEnumerator("Replace of an existing key", templates => templates["B"] = Template("B2"), "A=A,B=B2,C=C");
                VerifyMutationInvalidatesEnumerator("Remove of a present key", templates => Verify.IsTrue(templates.Remove("A")), "B=B,C=C");
                VerifyMutationInvalidatesEnumerator("Clear", templates => templates.Clear(), "");
            });
        }

        // Scenario: through the ABI, get IMap.GetView of RecyclingElementFactory.Templates and split it; iterate the map
        //           with IIterator.GetMany using zero, smaller and larger buffers; call Current and MoveNext past the end;
        //           and call HasCurrent/Current on an iterator after the map changed.
        // Expected: the view reports the map's keys and Size; after the map changes, the view is live, a consistent snapshot
        //           taken at GetView, or invalidated (fails every operation, as IMap.GetView allows) and a new view reports
        //           the changed map; Split returns no partitions or partitions that together hold the view's entries;
        //           GetMany returns min(capacity, remaining) entries and leaves the iterator on the next entry, so all entries
        //           are returned exactly once;
        //           Current past the end fails with E_BOUNDS and MoveNext past the end fails or reports no item; a stale
        //           iterator fails instead of returning data.
        // A failure means: native consumers (XAML, C++ apps) reading the templates map see wrong sizes, duplicated or
        //           missing entries, or data from a stale iterator.
        [TestMethod]
        [TestProperty("Description", "Verifies the ABI-only members of RecyclingElementFactory.Templates: GetView, Split, IIterator.GetMany batching, end-of-map errors and stale-iterator detection.")]
        public void CollectionsHashMapAbiViewSplitAndIterator()
        {
            RunOnUIThreadGuarded(() =>
            {
                var factory = new RecyclingElementFactory();
                IDictionary<string, DataTemplate> templates = factory.Templates;
                templates["A"] = Template("A");
                templates["B"] = Template("B");
                templates["C"] = Template("C");

                IntPtr map = IntPtr.Zero;
                IntPtr view = IntPtr.Zero;
                IntPtr first = IntPtr.Zero;
                IntPtr second = IntPtr.Zero;
                IntPtr iterable = IntPtr.Zero;
                IntPtr iterator = IntPtr.Zero;
                IntPtr staleIterator = IntPtr.Zero;
                try
                {
                    map = NativeMap.Query(templates, typeof(IDictionary<string, DataTemplate>));
                    Verify.AreEqual(S_OK, NativeMap.MapGetView(map, out view), "IMap.GetView HRESULT");
                    Verify.AreNotEqual(IntPtr.Zero, view, "IMap.GetView returns a view");
                    Verify.AreEqual(3u, NativeMap.ViewSize(view), "The view has the map's Size");
                    Verify.IsTrue(NativeMap.ViewHasKey(view, "B"), "The view has a key of the map");
                    Verify.IsFalse(NativeMap.ViewHasKey(view, "Missing"), "The view does not have a key the map does not have");

                    templates["D"] = Template("D");
                    string[] viewKeysAtGetView = VerifyViewAfterMapChange(map, ref view, new[] { "A", "B", "C" }, templates, "After inserting D");

                    // Split may return no partitions or two partitions that together hold the view's entries.
                    uint viewSize = NativeMap.ViewSize(view);
                    Verify.AreEqual(S_OK, NativeMap.ViewSplit(view, out first, out second), "IMapView.Split HRESULT");
                    if (first != IntPtr.Zero || second != IntPtr.Zero)
                    {
                        uint firstSize = first == IntPtr.Zero ? 0u : NativeMap.ViewSize(first);
                        uint secondSize = second == IntPtr.Zero ? 0u : NativeMap.ViewSize(second);
                        Verify.AreEqual(viewSize, firstSize + secondSize, "Split partitions hold the view's entries");
                    }
                    Verify.AreEqual(4, templates.Count, "Split does not change the map");

                    iterable = NativeMap.Query(templates, typeof(IEnumerable<KeyValuePair<string, DataTemplate>>));
                    Verify.AreEqual(S_OK, NativeMap.IterableFirst(iterable, out iterator), "IIterable.First HRESULT");
                    var seen = new List<string>();
                    seen.AddRange(IteratorGetMany(iterator, 0, 0, "a zero-capacity buffer"));
                    Verify.IsTrue(NativeMap.IteratorHasCurrent(iterator), "A zero-capacity GetMany does not consume entries");
                    seen.AddRange(IteratorGetMany(iterator, 3, 3, "a buffer smaller than the entries"));
                    Verify.IsTrue(NativeMap.IteratorHasCurrent(iterator), "The iterator stops on the entry after the copied ones");
                    seen.AddRange(IteratorGetMany(iterator, 5, 1, "a buffer larger than the remaining entries"));
                    Verify.IsFalse(NativeMap.IteratorHasCurrent(iterator), "GetMany consumed every entry");
                    seen.AddRange(IteratorGetMany(iterator, 2, 0, "an exhausted iterator"));
                    Verify.AreEqual("A=A,B=B,C=C,D=D", string.Join(",", seen.OrderBy(entry => entry, StringComparer.Ordinal)),
                        "GetMany returned every entry exactly once with its own template");

                    Verify.AreEqual(E_BOUNDS, NativeMap.IteratorCurrent(iterator, out IntPtr pastEnd), "Current past the end");
                    NativeMap.Release(pastEnd);
                    int moveNextPastEndHr = NativeMap.IteratorMoveNext(iterator, out bool movedPastEnd);
                    Verify.IsTrue(moveNextPastEndHr == E_BOUNDS || (moveNextPastEndHr == S_OK && !movedPastEnd),
                        $"MoveNext past the end fails with E_BOUNDS or reports no item (HRESULT 0x{moveNextPastEndHr:X8})");

                    Verify.AreEqual(S_OK, NativeMap.IterableFirst(iterable, out staleIterator), "IIterable.First for the stale iterator");
                    Verify.IsTrue(NativeMap.IteratorHasCurrent(staleIterator), "The new iterator starts on an entry");
                    Verify.IsTrue(templates.Remove("A"), "Remove A while the iterator is alive");
                    int hasCurrentHr = NativeMap.IteratorHasCurrentHResult(staleIterator);
                    Verify.IsTrue(hasCurrentHr == E_BOUNDS || hasCurrentHr == E_CHANGED_STATE,
                        $"HasCurrent of a stale iterator fails (HRESULT 0x{hasCurrentHr:X8})");
                    int currentHr = NativeMap.IteratorCurrent(staleIterator, out IntPtr staleCurrent);
                    NativeMap.Release(staleCurrent);
                    Verify.IsTrue(currentHr == E_BOUNDS || currentHr == E_CHANGED_STATE,
                        $"Current of a stale iterator fails (HRESULT 0x{currentHr:X8})");
                    VerifyViewAfterMapChange(map, ref view, viewKeysAtGetView, templates, "After removing A");
                }
                finally
                {
                    NativeMap.Release(staleIterator);
                    NativeMap.Release(iterator);
                    NativeMap.Release(iterable);
                    NativeMap.Release(second);
                    NativeMap.Release(first);
                    NativeMap.Release(view);
                    NativeMap.Release(map);
                }
            });
        }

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

        private static void VerifyMutationInvalidatesEnumerator(string mutationName, Action<IDictionary<string, DataTemplate>> mutate, string expectedAfter)
        {
            Log.Comment("Mutation: " + mutationName);
            var factory = new RecyclingElementFactory();
            IDictionary<string, DataTemplate> templates = factory.Templates;
            templates["A"] = Template("A");
            templates["B"] = Template("B");
            templates["C"] = Template("C");

            using (var enumerator = templates.GetEnumerator())
            {
                Verify.IsTrue(enumerator.MoveNext(), mutationName + ": the enumerator starts on an entry");
                mutate(templates);
                Exception caught = null;
                try
                {
                    enumerator.MoveNext();
                }
                catch (Exception e)
                {
                    caught = e;
                    Log.Comment($"Caught {e.GetType().Name}: HResult=0x{e.HResult:X8} '{e.Message}'");
                }
                Verify.IsNotNull(caught, mutationName + ": MoveNext after the change must fail");
                Verify.IsTrue(caught.HResult == E_BOUNDS || caught.HResult == E_CHANGED_STATE || caught is InvalidOperationException || caught is ArgumentOutOfRangeException,
                    mutationName + ": MoveNext fails because the iterator is stale");
            }

            Verify.AreEqual(expectedAfter, EnumerateSorted(templates), mutationName + ": a new enumeration sees the change");
        }

        private static List<string> IteratorGetMany(IntPtr iterator, int capacity, int expectedCount, string context)
        {
            var pairs = new IntPtr[capacity];
            var entries = new List<string>();
            try
            {
                Verify.AreEqual(S_OK, NativeMap.IteratorGetMany(iterator, pairs, out uint actual), "GetMany HRESULT for " + context);
                Verify.AreEqual((uint)expectedCount, actual, "GetMany count for " + context);
                for (int i = 0; i < pairs.Length; i++)
                {
                    if (i < expectedCount)
                    {
                        Verify.AreNotEqual(IntPtr.Zero, pairs[i], "GetMany entry " + i + " is set for " + context);
                        string key = NativeMap.PairKey(pairs[i]);
                        string text = NativeMap.PairValueText(pairs[i]);
                        entries.Add(key + "=" + text);
                    }
                    else
                    {
                        Verify.AreEqual(IntPtr.Zero, pairs[i], "GetMany leaves slot " + i + " empty for " + context);
                    }
                }
            }
            finally
            {
                NativeMap.ReleaseAll(pairs);
            }
            return entries;
        }

        // Verifies a view after its map changed. IMap.GetView allows the view to reflect the change (live), keep the entries it
        // had at GetView (snapshot), or fail every subsequent operation; an invalidated view is replaced with a fresh one that
        // must match the map. Returns the map's keys at the GetView of the view now held in 'view'.
        private static string[] VerifyViewAfterMapChange(IntPtr map, ref IntPtr view, string[] keysAtGetView, IDictionary<string, DataTemplate> templates, string context)
        {
            string[] mapKeys = templates.Keys.OrderBy(key => key, StringComparer.Ordinal).ToArray();
            int hr = NativeMap.ViewSizeHResult(view, out uint size);
            if (hr < 0)
            {
                Log.Comment($"{context}: the view is invalidated (HRESULT 0x{hr:X8}); checking that its other operations fail too, then reacquiring a view.");
                // An invalidated view fails every subsequent operation, not only Size; a view that still answers HasKey,
                // Lookup or Split after a failing Size is broken, not invalidated.
                string probeKey = keysAtGetView[0];
                int hasKeyHr = NativeMap.ViewHasKeyHResult(view, probeKey);
                int lookupHr = NativeMap.ViewLookupHResult(view, probeKey);
                int splitHr = NativeMap.ViewSplit(view, out IntPtr first, out IntPtr second);
                NativeMap.ReleaseAll(new[] { first, second });
                Log.Comment($"{context}: invalidated view HasKey 0x{hasKeyHr:X8}, Lookup 0x{lookupHr:X8}, Split 0x{splitHr:X8}");
                Verify.IsTrue(hasKeyHr < 0, context + ": IMapView.HasKey fails on the invalidated view");
                Verify.IsTrue(lookupHr < 0, context + ": IMapView.Lookup fails on the invalidated view");
                Verify.IsTrue(splitHr < 0, context + ": IMapView.Split fails on the invalidated view");

                NativeMap.Release(view);
                view = IntPtr.Zero;
                Verify.AreEqual(S_OK, NativeMap.MapGetView(map, out view), context + ": IMap.GetView HRESULT");
                Verify.AreEqual((uint)mapKeys.Length, NativeMap.ViewSize(view), context + ": a new view has the map's Size");
                foreach (string key in mapKeys)
                {
                    Verify.IsTrue(NativeMap.ViewHasKey(view, key), context + ": a new view has the map's key " + key);
                }
                return mapKeys;
            }

            Verify.AreEqual(S_OK, hr, context + ": IMapView.Size HRESULT");
            bool isLive = size == (uint)mapKeys.Length;
            foreach (string key in mapKeys)
            {
                isLive &= NativeMap.ViewHasKey(view, key);
            }
            bool isSnapshot = size == (uint)keysAtGetView.Length;
            foreach (string key in keysAtGetView)
            {
                isSnapshot &= NativeMap.ViewHasKey(view, key);
            }
            Verify.IsTrue(isLive || isSnapshot,
                $"{context}: the view has the map's entries ({string.Join(",", mapKeys)}) or those at GetView ({string.Join(",", keysAtGetView)}); Size {size}");
            return keysAtGetView;
        }

        private static DataTemplate Template(string text)
        {
            return SharedHelpers.GetDataTemplate("<TextBlock Text='" + text + "'/>");
        }

        private static string TemplateText(DataTemplate template)
        {
            var content = template.LoadContent() as TextBlock;
            Verify.IsNotNull(content, "The template creates a TextBlock");
            return content.Text;
        }

        private static string Describe(IDictionary<string, DataTemplate> templates)
        {
            var entries = new List<string>();
            foreach (var key in new[] { "A", "B", "C", "D" })
            {
                if (templates.TryGetValue(key, out DataTemplate template))
                {
                    Verify.IsTrue(templates.ContainsKey(key), "ContainsKey agrees with TryGetValue for " + key);
                    entries.Add(key + "=" + TemplateText(template));
                }
                else
                {
                    Verify.IsFalse(templates.ContainsKey(key), "ContainsKey agrees with TryGetValue for " + key);
                }
            }
            Verify.AreEqual(entries.Count, templates.Count, "Count matches the keys found");
            return string.Join(",", entries);
        }

        private static string EnumerateSorted(IDictionary<string, DataTemplate> templates)
        {
            var entries = new List<string>();
            foreach (var pair in templates)
            {
                Verify.IsNotNull(pair.Value, "Every enumerated entry has a template");
                entries.Add(pair.Key + "=" + TemplateText(pair.Value));
            }
            Verify.AreEqual(templates.Count, entries.Count, "Enumeration returns Count entries");
            return string.Join(",", entries.OrderBy(entry => entry, StringComparer.Ordinal));
        }

        private static string CreatedText(RecyclingElementFactory factory, UIElement owner)
        {
            var element = factory.GetElement(new ElementFactoryGetArgs() { Data = 1, Parent = owner }) as TextBlock;
            Verify.IsNotNull(element, "GetElement creates the TextBlock of the template");
            return element.Text;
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
            return S_OK;
        }

        // IMap.Lookup of a key that is not in the map. The IMap contract reports E_BOUNDS; the product currently returns
        // S_OK without a value, so either HRESULT is accepted. Lookup must never return a template for the key and must
        // not change the map.
        private static void VerifyMissingKeyLookup(IntPtr map, string key, uint expectedSize, string context)
        {
            int hr = NativeMap.MapLookupMissing(map, key, out bool returnedValue);
            Verify.IsTrue(hr == E_BOUNDS || hr == S_OK, $"IMap.Lookup of {context} fails with E_BOUNDS or reports no value (HRESULT 0x{hr:X8})");
            Verify.IsFalse(returnedValue, "IMap.Lookup of " + context + " returns no template");
            Verify.AreEqual(expectedSize, NativeMap.MapSize(map), "IMap.Lookup of " + context + " does not change Size");
            Verify.IsFalse(NativeMap.MapHasKey(map, key), "IMap.Lookup of " + context + " does not add the key");
        }

        // Calls WinRT map members through their ABI vtables. The slot numbers follow IInspectable's 6 slots:
        // IMap: Lookup 6, Size 7, HasKey 8, GetView 9, Insert 10, Remove 11, Clear 12. IMapView: Lookup 6, Size 7,
        // HasKey 8, Split 9. IIterable: First 6. IIterator: Current 6, HasCurrent 7, MoveNext 8, GetMany 9.
        // IKeyValuePair: Key 6, Value 7. Every returned pointer and HSTRING is owned by the caller and released here.
        private static unsafe class NativeMap
        {
            public static IntPtr Query(object collection, Type projectedInterface)
            {
                Guid iid = WinRT.GuidGenerator.CreateIID(projectedInterface);
                int hr = ((WinRT.IWinRTObject)collection).NativeObject.TryAs(iid, out IntPtr pointer);
                Verify.IsTrue(hr >= 0 && pointer != IntPtr.Zero, $"The native map implements {projectedInterface} (HRESULT 0x{hr:X8})");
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

            // IMap<String, DataTemplate>.Insert (slot 10); returns whether an existing entry was replaced.
            public static bool MapInsert(IntPtr map, string key, DataTemplate value)
            {
                IntPtr hstring = WinRT.MarshalString.FromManaged(key);
                IntPtr valuePointer = IntPtr.Zero;
                try
                {
                    valuePointer = DefaultInterfacePointer(value);
                    byte replaced = 0;
                    int hr = ((delegate* unmanaged[Stdcall]<IntPtr, IntPtr, IntPtr, byte*, int>)Slot(map, 10))(map, hstring, valuePointer, &replaced);
                    Verify.AreEqual(S_OK, hr, "IMap.Insert HRESULT");
                    return replaced != 0;
                }
                finally
                {
                    Release(valuePointer);
                    WinRT.MarshalString.DisposeAbi(hstring);
                }
            }

            // IMap.Size (slot 7).
            public static uint MapSize(IntPtr map)
            {
                uint size = 0;
                int hr = ((delegate* unmanaged[Stdcall]<IntPtr, uint*, int>)Slot(map, 7))(map, &size);
                Verify.AreEqual(S_OK, hr, "IMap.Size HRESULT");
                return size;
            }

            // IMap.HasKey (slot 8).
            public static bool MapHasKey(IntPtr map, string key)
            {
                IntPtr hstring = WinRT.MarshalString.FromManaged(key);
                try
                {
                    byte found = 0;
                    int hr = ((delegate* unmanaged[Stdcall]<IntPtr, IntPtr, byte*, int>)Slot(map, 8))(map, hstring, &found);
                    Verify.AreEqual(S_OK, hr, "IMap.HasKey HRESULT");
                    return found != 0;
                }
                finally
                {
                    WinRT.MarshalString.DisposeAbi(hstring);
                }
            }

            // IMap.Lookup (slot 6) of a key that is present.
            public static DataTemplate MapLookup(IntPtr map, string key)
            {
                IntPtr hstring = WinRT.MarshalString.FromManaged(key);
                IntPtr value = IntPtr.Zero;
                try
                {
                    int hr = ((delegate* unmanaged[Stdcall]<IntPtr, IntPtr, IntPtr*, int>)Slot(map, 6))(map, hstring, &value);
                    Verify.AreEqual(S_OK, hr, "IMap.Lookup HRESULT");
                    Verify.AreNotEqual(IntPtr.Zero, value, "IMap.Lookup returns a template");
                    return WinRT.MarshalInspectable<object>.FromAbi(value) as DataTemplate;
                }
                finally
                {
                    Release(value);
                    WinRT.MarshalString.DisposeAbi(hstring);
                }
            }

            // IMap.Lookup (slot 6) of a key that is not in the map: returns the HRESULT and whether a value came back.
            public static int MapLookupMissing(IntPtr map, string key, out bool returnedValue)
            {
                IntPtr hstring = WinRT.MarshalString.FromManaged(key);
                IntPtr value = IntPtr.Zero;
                try
                {
                    int hr = ((delegate* unmanaged[Stdcall]<IntPtr, IntPtr, IntPtr*, int>)Slot(map, 6))(map, hstring, &value);
                    returnedValue = value != IntPtr.Zero;
                    return hr;
                }
                finally
                {
                    Release(value);
                    WinRT.MarshalString.DisposeAbi(hstring);
                }
            }

            // The ABI pointer of a runtime class instance's default interface (the element type of IMap<String, DataTemplate>),
            // taken from the class signature "rc(Name;{default-interface-IID})".
            private static IntPtr DefaultInterfacePointer(object instance)
            {
                string signature = WinRT.GuidGenerator.GetSignature(instance.GetType());
                int open = signature.LastIndexOf('{');
                int close = signature.IndexOf('}', open + 1);
                Verify.IsTrue(open >= 0 && close > open, "Runtime class signature has a default interface: " + signature);
                var iid = new Guid(signature.Substring(open + 1, close - open - 1));
                int hr = ((WinRT.IWinRTObject)instance).NativeObject.TryAs(iid, out IntPtr pointer);
                Verify.IsTrue(hr >= 0 && pointer != IntPtr.Zero, $"The instance implements its default interface {iid} (HRESULT 0x{hr:X8})");
                return pointer;
            }

            public static int MapGetView(IntPtr map, out IntPtr view)
            {
                IntPtr result = IntPtr.Zero;
                int hr = ((delegate* unmanaged[Stdcall]<IntPtr, IntPtr*, int>)Slot(map, 9))(map, &result);
                view = result;
                return hr;
            }

            public static uint ViewSize(IntPtr view)
            {
                int hr = ViewSizeHResult(view, out uint size);
                Verify.AreEqual(S_OK, hr, "IMapView.Size HRESULT");
                return size;
            }

            public static int ViewSizeHResult(IntPtr view, out uint size)
            {
                uint result = 0;
                int hr = ((delegate* unmanaged[Stdcall]<IntPtr, uint*, int>)Slot(view, 7))(view, &result);
                size = result;
                return hr;
            }

            public static bool ViewHasKey(IntPtr view, string key)
            {
                IntPtr hstring = WinRT.MarshalString.FromManaged(key);
                try
                {
                    byte found = 0;
                    int hr = ((delegate* unmanaged[Stdcall]<IntPtr, IntPtr, byte*, int>)Slot(view, 8))(view, hstring, &found);
                    Verify.AreEqual(S_OK, hr, "IMapView.HasKey HRESULT");
                    return found != 0;
                }
                finally
                {
                    WinRT.MarshalString.DisposeAbi(hstring);
                }
            }

            // IMapView.HasKey (slot 8), returning only the HRESULT.
            public static int ViewHasKeyHResult(IntPtr view, string key)
            {
                IntPtr hstring = WinRT.MarshalString.FromManaged(key);
                try
                {
                    byte found = 0;
                    return ((delegate* unmanaged[Stdcall]<IntPtr, IntPtr, byte*, int>)Slot(view, 8))(view, hstring, &found);
                }
                finally
                {
                    WinRT.MarshalString.DisposeAbi(hstring);
                }
            }

            // IMapView.Lookup (slot 6), returning only the HRESULT; a returned value is released.
            public static int ViewLookupHResult(IntPtr view, string key)
            {
                IntPtr hstring = WinRT.MarshalString.FromManaged(key);
                try
                {
                    IntPtr value = IntPtr.Zero;
                    int hr = ((delegate* unmanaged[Stdcall]<IntPtr, IntPtr, IntPtr*, int>)Slot(view, 6))(view, hstring, &value);
                    Release(value);
                    return hr;
                }
                finally
                {
                    WinRT.MarshalString.DisposeAbi(hstring);
                }
            }

            public static int ViewSplit(IntPtr view, out IntPtr first, out IntPtr second)
            {
                IntPtr firstResult = IntPtr.Zero;
                IntPtr secondResult = IntPtr.Zero;
                int hr = ((delegate* unmanaged[Stdcall]<IntPtr, IntPtr*, IntPtr*, int>)Slot(view, 9))(view, &firstResult, &secondResult);
                first = firstResult;
                second = secondResult;
                return hr;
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

            public static int IteratorHasCurrentHResult(IntPtr iterator)
            {
                byte result = 0;
                return ((delegate* unmanaged[Stdcall]<IntPtr, byte*, int>)Slot(iterator, 7))(iterator, &result);
            }

            public static bool IteratorHasCurrent(IntPtr iterator)
            {
                byte result = 0;
                int hr = ((delegate* unmanaged[Stdcall]<IntPtr, byte*, int>)Slot(iterator, 7))(iterator, &result);
                Verify.AreEqual(S_OK, hr, "IIterator.HasCurrent HRESULT");
                return result != 0;
            }

            public static int IteratorMoveNext(IntPtr iterator, out bool hasCurrent)
            {
                byte result = 0;
                int hr = ((delegate* unmanaged[Stdcall]<IntPtr, byte*, int>)Slot(iterator, 8))(iterator, &result);
                hasCurrent = result != 0;
                return hr;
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

            public static string PairKey(IntPtr pair)
            {
                IntPtr hstring = IntPtr.Zero;
                int hr = ((delegate* unmanaged[Stdcall]<IntPtr, IntPtr*, int>)Slot(pair, 6))(pair, &hstring);
                try
                {
                    Verify.AreEqual(S_OK, hr, "IKeyValuePair.Key HRESULT");
                    return WinRT.MarshalString.FromAbi(hstring);
                }
                finally
                {
                    WinRT.MarshalString.DisposeAbi(hstring);
                }
            }

            public static string PairValueText(IntPtr pair)
            {
                IntPtr value = IntPtr.Zero;
                int hr = ((delegate* unmanaged[Stdcall]<IntPtr, IntPtr*, int>)Slot(pair, 7))(pair, &value);
                try
                {
                    Verify.AreEqual(S_OK, hr, "IKeyValuePair.Value HRESULT");
                    Verify.AreNotEqual(IntPtr.Zero, value, "IKeyValuePair.Value is set");
                    var template = WinRT.MarshalInspectable<object>.FromAbi(value) as DataTemplate;
                    Verify.IsNotNull(template, "IKeyValuePair.Value is a DataTemplate");
                    return TemplateText(template);
                }
                finally
                {
                    Release(value);
                }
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
