// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using MUXControlsTestApp.Utilities;
using System;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.Linq;
using System.Runtime.InteropServices;
using Microsoft.UI.Xaml.Controls;
using Common;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;
using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests.Common.HResults;
using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests.RepeaterApiTestGuard;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests
{
    // SelectionModel scenarios that reach the per-node selection logic (SelectionNode), the single-item range
    // path of SelectionModel.SelectRange and the native iterators behind SelectedIndices/SelectedItems.
    [TestClass]
    public class SelectionNodeTests : ApiTestBase
    {
        // Scenario: SelectAll on a grouped source whose second entry is null (a null "group"). The leaves are ints: a
        //           string leaf would itself be enumerable (characters) and thus a group.
        // Expected: the null entry is treated as a selectable leaf: it is reported as selected (also through
        //           SelectedIndices/SelectedItems), the real groups and their leaves are selected, and deselecting the
        //           null entry only affects that entry.
        // A failure means: grouped sources with null entries would crash or report a wrong selection after Select all.
        [TestMethod]
        [TestProperty("Description", "Verifies SelectAll on a nested source with a null entry selects that entry as a leaf, and that it can be deselected on its own.")]
        public void VerifySelectAllTreatsNullChildAsLeaf()
        {
            RunGuarded("VerifySelectAllTreatsNullChildAsLeaf", () =>
            {
                var source = new List<object>()
                {
                    new List<int>() { 1, 2 },
                    null,
                    new List<int>() { 3 }
                };
                var selectionModel = new SelectionModel() { Source = source };
                int selectionChangedCount = 0;
                selectionModel.SelectionChanged += (sender, args) => selectionChangedCount++;

                selectionModel.SelectAll();

                Verify.AreEqual(1, selectionChangedCount, "SelectAll raises SelectionChanged once.");
                Verify.IsTrue(selectionModel.IsSelectedAt(Path(1)).Value, "The null entry is selected.");
                Verify.IsTrue(selectionModel.IsSelected(1).Value, "IsSelected(1) agrees with IsSelectedAt.");
                Verify.IsTrue(selectionModel.IsSelectedAt(Path(0)).Value, "Group 0 is selected.");
                Verify.IsTrue(selectionModel.IsSelectedAt(Path(0, 0)).Value);
                Verify.IsTrue(selectionModel.IsSelectedAt(Path(0, 1)).Value);
                Verify.IsTrue(selectionModel.IsSelectedAt(Path(2)).Value, "Group 2 is selected.");
                Verify.IsTrue(selectionModel.IsSelectedAt(Path(2, 0)).Value);

                var indices = SelectedPaths(selectionModel);
                Log.Comment("SelectedIndices: " + string.Join(" ", indices));
                Verify.AreEqual("R.0 R.0.0 R.0.1 R.1 R.2 R.2.0", string.Join(" ", indices.OrderBy(s => s, StringComparer.Ordinal)), "Every entry and every leaf is reported once.");

                var items = selectionModel.SelectedItems.ToList();
                Verify.AreEqual(indices.Count, items.Count, "SelectedItems and SelectedIndices have the same count.");
                Verify.AreEqual(1, items.Count(i => i == null), "The null entry is reported once as a null item.");
                Verify.AreEqual("1,2,3", string.Join(",", items.OfType<int>().OrderBy(i => i)), "Every leaf item is reported.");
                Verify.AreEqual(2, items.Count(i => i is global::System.Collections.IEnumerable), "Both groups are reported as selected items.");

                selectionModel.Deselect(1);

                Verify.AreEqual(2, selectionChangedCount, "Deselect(1) raises SelectionChanged.");
                Verify.IsFalse(selectionModel.IsSelectedAt(Path(1)).Value, "The null entry is deselected.");
                Verify.IsTrue(selectionModel.IsSelectedAt(Path(0)).Value, "Group 0 stays selected.");
                Verify.IsTrue(selectionModel.IsSelectedAt(Path(2, 0)).Value, "Leaves of group 2 stay selected.");
                Verify.AreEqual("R.0 R.0.0 R.0.1 R.2 R.2.0", string.Join(" ", SelectedPaths(selectionModel).OrderBy(s => s, StringComparer.Ordinal)));
                Verify.AreEqual(0, selectionModel.SelectedItems.Count(i => i == null), "The null item is no longer selected.");
            });
        }

        // Scenario: on a flat 10-item source with item 2 selected (multiple selection), select index 10 and 15,
        //           select/deselect ranges from the anchor to index 20 and -1; on a grouped source, select item 15 of
        //           a 2-item group and select a range from the anchor (1,0) to (1,15).
        // Expected: none of these out-of-range requests selects or deselects anything, the anchor stays where it was,
        //           and the range requests do not raise SelectionChanged; valid requests still work afterwards.
        // A failure means: an out-of-range index from an app (e.g. a stale index) could select the wrong items or
        //                  silently drop the existing selection.
        [TestMethod]
        [TestProperty("Description", "Verifies out-of-range Select/SelectRangeFromAnchor/DeselectRangeFromAnchor requests on flat and grouped sources change neither the selection nor the anchor.")]
        public void VerifyOutOfRangeSelectionRequestsChangeNothing()
        {
            RunGuarded("VerifyOutOfRangeSelectionRequestsChangeNothing", () =>
            {
                var flat = Enumerable.Range(0, 10).Select(i => "Item #" + i).ToList();
                var selectionModel = new SelectionModel() { Source = flat };
                int selectionChangedCount = 0;
                selectionModel.SelectionChanged += (sender, args) => selectionChangedCount++;

                selectionModel.Select(2);
                Verify.AreEqual(1, selectionChangedCount);
                Action verifyOnlyItem2 = () =>
                {
                    Verify.AreEqual("R.2", string.Join(" ", SelectedPaths(selectionModel)), "Only item 2 is selected.");
                    Verify.AreEqual("Item #2", selectionModel.SelectedItem);
                    Verify.AreEqual("R.2", selectionModel.AnchorIndex?.ToString(), "The anchor is still item 2.");
                    for (int i = 0; i < flat.Count; i++)
                    {
                        Verify.AreEqual(i == 2, selectionModel.IsSelected(i).Value, $"IsSelected({i})");
                    }
                };

                foreach (int index in new int[] { 10, 15 })
                {
                    Log.Comment($"Select({index}) on a 10-item source.");
                    selectionModel.Select(index);
                    verifyOnlyItem2();
                    Verify.IsFalse(selectionModel.IsSelected(index).Value, $"IsSelected({index}) is false.");
                }

                foreach (int endIndex in new int[] { 20, 10, -1 })
                {
                    int countBefore = selectionChangedCount;
                    Log.Comment($"SelectRangeFromAnchor({endIndex}) from anchor 2.");
                    selectionModel.SelectRangeFromAnchor(endIndex);
                    verifyOnlyItem2();
                    Verify.AreEqual(countBefore, selectionChangedCount, "An invalid range does not raise SelectionChanged.");

                    Log.Comment($"DeselectRangeFromAnchor({endIndex}) from anchor 2.");
                    selectionModel.DeselectRangeFromAnchor(endIndex);
                    verifyOnlyItem2();
                    Verify.AreEqual(countBefore, selectionChangedCount, "An invalid range does not raise SelectionChanged.");
                }

                Log.Comment("The model still accepts valid requests: SelectRangeFromAnchor(9) selects 2..9.");
                selectionModel.SelectRangeFromAnchor(9);
                Verify.AreEqual("R.2 R.3 R.4 R.5 R.6 R.7 R.8 R.9", string.Join(" ", SelectedPaths(selectionModel)));

                Log.Comment("Grouped source: group 0 has 3 items, group 1 has 2 items.");
                var grouped = new List<object>()
                {
                    new List<string>() { "a", "b", "c" },
                    new List<string>() { "d", "e" }
                };
                var groupedModel = new SelectionModel() { Source = grouped };
                int groupedChangedCount = 0;
                groupedModel.SelectionChanged += (sender, args) => groupedChangedCount++;
                groupedModel.Select(1, 0);
                Verify.AreEqual(1, groupedChangedCount);
                Action verifyOnlyD = () =>
                {
                    Verify.AreEqual("R.1.0", string.Join(" ", SelectedPaths(groupedModel)), "Only item (1,0) is selected.");
                    Verify.AreEqual("d", groupedModel.SelectedItem);
                    Verify.AreEqual("R.1.0", groupedModel.AnchorIndex?.ToString(), "The anchor is still (1,0).");
                    Verify.IsFalse(groupedModel.IsSelected(1, 1).Value);
                    Verify.IsFalse(groupedModel.IsSelected(0, 0).Value);
                };

                groupedModel.Select(1, 15);
                verifyOnlyD();
                Verify.IsFalse(groupedModel.IsSelected(1, 15).Value, "IsSelected(1, 15) is false.");

                int groupedBefore = groupedChangedCount;
                groupedModel.SelectRangeFromAnchor(1, 15);
                verifyOnlyD();
                Verify.AreEqual(groupedBefore, groupedChangedCount, "An invalid grouped range does not raise SelectionChanged.");

                groupedModel.DeselectRangeFromAnchor(1, 15);
                verifyOnlyD();
                Verify.AreEqual(groupedBefore, groupedChangedCount, "An invalid grouped range does not raise SelectionChanged.");

                Log.Comment("A valid grouped range still works: SelectRangeFromAnchor(1, 1) selects (1,0) and (1,1).");
                groupedModel.SelectRangeFromAnchor(1, 1);
                Verify.AreEqual("R.1.0 R.1.1", string.Join(" ", SelectedPaths(groupedModel)));
                Verify.AreEqual(groupedBefore + 1, groupedChangedCount);
            });
        }

        // Scenario: select items 0..2, move the anchor to item 5 and deselect the range from the anchor to item 8 (no
        //           selected item in it); then deselect from the anchor down to item 1.
        // Expected: the first deselection leaves items 0..2 selected and nothing else; the second one deselects items 1
        //           and 2 only.
        // A failure means: deselecting a range that contains no selected item could drop or corrupt other selections.
        [TestMethod]
        [TestProperty("Description", "Verifies DeselectRangeFromAnchor over a range without selected items keeps the selection, and a range overlapping the selection deselects exactly the overlap.")]
        public void VerifyDeselectRangeOutsideSelectionKeepsSelection()
        {
            RunGuarded("VerifyDeselectRangeOutsideSelectionKeepsSelection", () =>
            {
                var source = Enumerable.Range(0, 10).Select(i => "Item #" + i).ToList();
                var selectionModel = new SelectionModel() { Source = source };
                selectionModel.Select(0);
                selectionModel.Select(1);
                selectionModel.Select(2);
                Verify.AreEqual("R.0 R.1 R.2", string.Join(" ", SelectedPaths(selectionModel)));

                selectionModel.AnchorIndex = Path(5);
                Verify.AreEqual("R.5", selectionModel.AnchorIndex.ToString());

                selectionModel.DeselectRangeFromAnchor(8);

                Verify.AreEqual("R.0 R.1 R.2", string.Join(" ", SelectedPaths(selectionModel)), "Items 0..2 stay selected.");
                Verify.AreEqual("Item #0,Item #1,Item #2", string.Join(",", selectionModel.SelectedItems));
                for (int i = 0; i < source.Count; i++)
                {
                    Verify.AreEqual(i <= 2, selectionModel.IsSelected(i).Value, $"IsSelected({i})");
                }
                Verify.AreEqual("R.5", selectionModel.AnchorIndex.ToString(), "The anchor is unchanged.");

                selectionModel.DeselectRangeFromAnchor(1);

                Verify.AreEqual("R.0", string.Join(" ", SelectedPaths(selectionModel)), "Only item 0 remains selected.");
                Verify.AreEqual("Item #0", selectionModel.SelectedItem);
            });
        }

        // Scenario: a three-level source root -> group 0 -> subgroups 0 and 1; select leaf (0,1,0) and then remove the
        //           unselected leaf after it from subgroup 1 (observable collection). Also with a 3-leaf subgroup.
        // Expected: with 2 leaves, subgroup 1 becomes fully selected once its only unselected leaf is gone, group 0
        //           stays partially selected (subgroup 0 is not selected) and SelectionChanged is raised; with 3 leaves
        //           the subgroup stays partially selected. The selected leaf keeps its index and item.
        // A failure means: grouped UIs would keep showing a group as partially selected (or show it as selected) after
        //                  items are removed under it.
        [TestMethod]
        [TestProperty("Description", "Verifies removing an unselected leaf after the selected leaf of an untracked subgroup re-evaluates the subgroup and its partially selected ancestors.")]
        public void VerifyRemovingItemAfterSelectionReevaluatesPartialAncestors()
        {
            RunGuarded("VerifyRemovingItemAfterSelectionReevaluatesPartialAncestors", () =>
            {
                foreach (int leafCount in new int[] { 2, 3 })
                {
                    Log.Comment($"Subgroup (0,1) has {leafCount} leaves.");
                    var subgroup0 = new ObservableCollection<object>() { "s0", "s1" };
                    var subgroup1 = new ObservableCollection<object>(Enumerable.Range(0, leafCount).Select(i => (object)("x" + i)));
                    var source = new ObservableCollection<object>()
                    {
                        new ObservableCollection<object>() { subgroup0, subgroup1 }
                    };
                    var selectionModel = new SelectionModel() { Source = source };
                    selectionModel.SelectAt(Path(0, 1, 0));
                    Verify.IsNull(selectionModel.IsSelectedAt(Path(0, 1)), "The subgroup starts partially selected.");
                    Verify.IsNull(selectionModel.IsSelectedAt(Path(0)), "Group 0 starts partially selected.");

                    int selectionChangedCount = 0;
                    selectionModel.SelectionChanged += (sender, args) => selectionChangedCount++;

                    subgroup1.RemoveAt(leafCount - 1);

                    Verify.AreEqual("R.0.1.0", string.Join(" ", SelectedPaths(selectionModel)), "The selected leaf keeps its index.");
                    Verify.AreEqual("x0", selectionModel.SelectedItem);
                    Verify.IsTrue(selectionModel.IsSelectedAt(Path(0, 1, 0)).Value);
                    Verify.IsFalse(selectionModel.IsSelectedAt(Path(0, 0)).Value, "Subgroup 0 is not selected.");
                    Verify.IsNull(selectionModel.IsSelectedAt(Path(0)), "Group 0 stays partially selected.");
                    if (leafCount == 2)
                    {
                        Verify.IsTrue(selectionModel.IsSelectedAt(Path(0, 1)).Value, "Its only remaining leaf is selected, so the subgroup is selected.");
                        Verify.IsGreaterThan(selectionChangedCount, 0, "The subgroup's selection state changed, so SelectionChanged is raised.");
                    }
                    else
                    {
                        Verify.IsNull(selectionModel.IsSelectedAt(Path(0, 1)), "One of two remaining leaves is selected, so the subgroup stays partial.");
                        Log.Comment($"SelectionChanged raised {selectionChangedCount} time(s).");
                    }
                }
            });
        }

        // Scenario: on root -> group 0 -> subgroups 0 and 1 (2 leaves each), select subgroup 0 as a whole through
        //           SelectAt(0,0) (it is never realized as a node) and leaf (0,1,0); then select leaf (0,1,1); then
        //           deselect (0,0).
        // Expected: group 0 is partially selected, then fully selected once both subgroups are selected (the
        //           unrealized subgroup 0 counts as selected), then partially selected again.
        // A failure means: group check boxes would show the wrong state when some subgroups were selected as a whole.
        [TestMethod]
        [TestProperty("Description", "Verifies a group's selection state counts subgroups selected as a whole (not realized) together with realized subgroups.")]
        public void VerifyGroupStateCountsUnrealizedSelectedChildren()
        {
            RunGuarded("VerifyGroupStateCountsUnrealizedSelectedChildren", () =>
            {
                var source = new List<object>()
                {
                    new List<object>()
                    {
                        new List<string>() { "a0", "a1" },
                        new List<string>() { "b0", "b1" }
                    }
                };
                var selectionModel = new SelectionModel() { Source = source };

                selectionModel.SelectAt(Path(0, 0));
                selectionModel.SelectAt(Path(0, 1, 0));

                Verify.IsTrue(selectionModel.IsSelectedAt(Path(0, 0)).Value, "Subgroup 0 is selected as a whole.");
                Verify.IsNull(selectionModel.IsSelectedAt(Path(0, 1)), "Subgroup 1 is partially selected.");
                Verify.IsNull(selectionModel.IsSelectedAt(Path(0)), "Group 0 is partially selected.");

                selectionModel.SelectAt(Path(0, 1, 1));

                Verify.IsTrue(selectionModel.IsSelectedAt(Path(0, 1)).Value, "Subgroup 1 is fully selected.");
                Verify.IsTrue(selectionModel.IsSelectedAt(Path(0)).Value, "Both subgroups are selected, so group 0 is selected.");
                Verify.AreEqual("R.0.0 R.0.1.0 R.0.1.1", string.Join(" ", SelectedPaths(selectionModel).OrderBy(s => s, StringComparer.Ordinal)));

                selectionModel.DeselectAt(Path(0, 0));

                Verify.IsFalse(selectionModel.IsSelectedAt(Path(0, 0)).Value, "Subgroup 0 is deselected.");
                Verify.IsTrue(selectionModel.IsSelectedAt(Path(0, 1)).Value, "Subgroup 1 stays selected.");
                Verify.IsNull(selectionModel.IsSelectedAt(Path(0)), "Group 0 is partially selected again.");
            });
        }

        // Scenario: SelectRange and DeselectRange with identical start and end paths, on a flat and a grouped source.
        // Expected: exactly that item is selected (and becomes the anchor) or deselected; other selected items are kept;
        //           SelectionChanged is raised. (The number of SelectionChanged events is not checked: product concern
        //           PC-SELECTION-DOUBLE-EVENT, it is currently raised twice.)
        // A failure means: a one-item range (e.g. shift+click on the anchor itself) would select the wrong items.
        [TestMethod]
        [TestProperty("Description", "Verifies SelectRange/DeselectRange with start equal to end select or deselect exactly that item on flat and grouped sources.")]
        public void VerifySingleItemSelectRangeSelectsAndDeselectsIt()
        {
            RunGuarded("VerifySingleItemSelectRangeSelectsAndDeselectsIt", () =>
            {
                var source = Enumerable.Range(0, 10).Select(i => "Item #" + i).ToList();
                var selectionModel = new SelectionModel() { Source = source };
                int selectionChangedCount = 0;
                selectionModel.SelectionChanged += (sender, args) => selectionChangedCount++;

                selectionModel.SelectRange(Path(3), Path(3));
                Verify.AreEqual("R.3", string.Join(" ", SelectedPaths(selectionModel)), "Only item 3 is selected.");
                Verify.AreEqual("R.3", selectionModel.AnchorIndex.ToString(), "Item 3 becomes the anchor.");
                Verify.AreEqual("Item #3", selectionModel.SelectedItem);
                Verify.IsGreaterThan(selectionChangedCount, 0, "SelectionChanged is raised.");

                selectionModel.SelectRange(Path(5), Path(5));
                Verify.AreEqual("R.3 R.5", string.Join(" ", SelectedPaths(selectionModel)), "Item 5 is added; item 3 stays selected.");
                Verify.AreEqual("R.5", selectionModel.AnchorIndex.ToString());
                Verify.IsFalse(selectionModel.IsSelected(4).Value, "Item 4 between them is not selected.");

                int countBefore = selectionChangedCount;
                selectionModel.DeselectRange(Path(3), Path(3));
                Verify.AreEqual("R.5", string.Join(" ", SelectedPaths(selectionModel)), "Only item 3 is deselected.");
                Verify.IsGreaterThan(selectionChangedCount, countBefore, "SelectionChanged is raised.");

                var grouped = new List<object>()
                {
                    new List<string>() { "a", "b", "c" },
                    new List<string>() { "d", "e", "f" }
                };
                var groupedModel = new SelectionModel() { Source = grouped };
                groupedModel.SelectRange(Path(1, 2), Path(1, 2));
                Verify.AreEqual("R.1.2", string.Join(" ", SelectedPaths(groupedModel)), "Only item (1,2) is selected.");
                Verify.AreEqual("f", groupedModel.SelectedItem);
                Verify.AreEqual("R.1.2", groupedModel.AnchorIndex.ToString());
                Verify.IsNull(groupedModel.IsSelectedAt(Path(1)), "Group 1 is partially selected.");
                Verify.IsFalse(groupedModel.IsSelectedAt(Path(0)).Value);

                groupedModel.DeselectRange(Path(1, 2), Path(1, 2));
                Verify.AreEqual(0, groupedModel.SelectedIndices.Count, "Nothing is selected anymore.");
                Verify.IsFalse(groupedModel.IsSelectedAt(Path(1)).Value);
            });
        }

        // Scenario: iterate SelectedIndices and SelectedItems through their native IIterator<T> (the C# projection never
        //           calls IIterator.GetMany and never reads past the end): GetMany with capacity 0, 2 and 100,
        //           Current/MoveNext past the end, and GetMany on an empty selection.
        // Expected: GetMany(0) returns 0 without advancing; batches return the selected entries in order and advance;
        //           at the end GetMany returns 0, HasCurrent is false and Current/MoveNext fail with E_BOUNDS; an empty
        //           selection yields 0 entries.
        // A failure means: native and other non-C# consumers of SelectedIndices/SelectedItems would skip, repeat or
        //                  read invalid entries.
        [TestMethod]
        [TestProperty("Description", "Verifies the native IIterator<T> of SelectionModel.SelectedIndices and SelectedItems: GetMany batching, end of iteration and E_BOUNDS past the end.")]
        public void VerifySelectionIteratorsNativeBoundsAndGetMany()
        {
            RunGuarded("VerifySelectionIteratorsNativeBoundsAndGetMany", () =>
            {
                var source = Enumerable.Range(0, 10).Select(i => "Item #" + i).ToList();
                var selectionModel = new SelectionModel() { Source = source };
                var empty = SelectionIteratorAbi.ReadAll<IndexPath>(selectionModel.SelectedIndices, capacity: 4, out int emptyCalls);
                Verify.AreEqual(0, empty.Count, "An empty selection yields no index.");
                Verify.AreEqual(1, emptyCalls, "The first GetMany on an empty selection returns 0.");

                foreach (int i in new int[] { 1, 3, 4, 7, 9 })
                {
                    selectionModel.Select(i);
                }

                VerifyIteratorBatches<IndexPath>(selectionModel.SelectedIndices, p => p.ToString(), new string[] { "R.1", "R.3", "R.4", "R.7", "R.9" });
                VerifyIteratorBatches<object>(selectionModel.SelectedItems, o => (string)o, new string[] { "Item #1", "Item #3", "Item #4", "Item #7", "Item #9" });

                var emptyItems = SelectionIteratorAbi.ReadAll<object>(new SelectionModel() { Source = source }.SelectedItems, capacity: 3, out int emptyItemsCalls);
                Verify.AreEqual(0, emptyItems.Count, "An empty selection yields no item.");
            });
        }

        private static void VerifyIteratorBatches<T>(IReadOnlyList<T> projected, Func<T, string> describe, string[] expected)
        {
            Verify.AreEqual(expected.Length, projected.Count);
            IntPtr iterator = SelectionIteratorAbi.First(projected);
            try
            {
                Verify.IsTrue(SelectionIteratorAbi.HasCurrent(iterator), "A new iterator is on the first entry.");

                var batch = new List<T>();
                Verify.AreEqual(0, SelectionIteratorAbi.GetMany(iterator, 0, batch, out int hr), "GetMany(0) returns nothing.");
                Verify.AreEqual(0, hr, "GetMany(0) HRESULT");
                Verify.AreEqual(expected[0], describe(SelectionIteratorAbi.Current<T>(iterator, out hr)), "GetMany(0) does not advance.");
                Verify.AreEqual(0, hr);

                Verify.AreEqual(2, SelectionIteratorAbi.GetMany(iterator, 2, batch, out hr), "GetMany(2) fills the buffer.");
                Verify.AreEqual(0, hr);
                Verify.AreEqual(expected[0] + "," + expected[1], string.Join(",", batch.Select(describe)));
                Verify.AreEqual(expected[2], describe(SelectionIteratorAbi.Current<T>(iterator, out hr)), "The iterator advanced past the returned batch.");

                batch.Clear();
                Verify.AreEqual(expected.Length - 2, SelectionIteratorAbi.GetMany(iterator, 100, batch, out hr), "GetMany(100) returns the remaining entries.");
                Verify.AreEqual(0, hr);
                Verify.AreEqual(string.Join(",", expected.Skip(2)), string.Join(",", batch.Select(describe)));

                Verify.IsFalse(SelectionIteratorAbi.HasCurrent(iterator), "The iterator is at the end.");
                batch.Clear();
                Verify.AreEqual(0, SelectionIteratorAbi.GetMany(iterator, 1, batch, out hr), "GetMany at the end returns nothing.");
                Verify.AreEqual(0, hr);

                SelectionIteratorAbi.Current<T>(iterator, out hr);
                Verify.AreEqual(E_BOUNDS, hr, "Current at the end fails with E_BOUNDS.");
                Verify.AreEqual(E_BOUNDS, SelectionIteratorAbi.MoveNext(iterator, out bool hasCurrent), "MoveNext at the end fails with E_BOUNDS.");
                Verify.IsFalse(hasCurrent);
            }
            finally
            {
                Marshal.Release(iterator);
            }

            Log.Comment("MoveNext on the last entry returns false, the following MoveNext fails.");
            iterator = SelectionIteratorAbi.First(projected);
            try
            {
                for (int i = 1; i < expected.Length; i++)
                {
                    Verify.AreEqual(0, SelectionIteratorAbi.MoveNext(iterator, out bool hasCurrent), $"MoveNext #{i}");
                    Verify.IsTrue(hasCurrent);
                }
                Verify.AreEqual(expected[expected.Length - 1], describe(SelectionIteratorAbi.Current<T>(iterator, out int hr)));
                Verify.AreEqual(0, SelectionIteratorAbi.MoveNext(iterator, out bool lastHasCurrent), "MoveNext from the last entry succeeds.");
                Verify.IsFalse(lastHasCurrent, "... and reports the end.");
                Verify.AreEqual(E_BOUNDS, SelectionIteratorAbi.MoveNext(iterator, out _), "MoveNext past the end fails with E_BOUNDS.");
            }
            finally
            {
                Marshal.Release(iterator);
            }
        }

        private static List<string> SelectedPaths(SelectionModel selectionModel)
        {
            return selectionModel.SelectedIndices.Select(p => p.ToString()).ToList();
        }

        private static IndexPath Path(params int[] path)
        {
            return IndexPath.CreateFromIndices(path);
        }

        // Calls Windows.Foundation.Collections.IIterable<T>/IIterator<T> members through the vtable.
        // IIterable<T>: IInspectable's 6 slots, then First (6).
        // IIterator<T>: IInspectable's 6 slots, then get_Current (6), get_HasCurrent (7), MoveNext (8), GetMany (9).
        private static class SelectionIteratorAbi
        {
            private const int FirstSlot = 6;
            private const int CurrentSlot = 6;
            private const int HasCurrentSlot = 7;
            private const int MoveNextSlot = 8;
            private const int GetManySlot = 9;

            // Returns an owned IIterator<T> pointer; the caller releases it.
            public static unsafe IntPtr First<T>(IEnumerable<T> projected)
            {
                var iid = WinRT.GuidGenerator.CreateIID(typeof(IEnumerable<T>));
                IntPtr iterable = IntPtr.Zero;
                try
                {
                    int hr = ((WinRT.IWinRTObject)projected).NativeObject.TryAs(iid, out iterable);
                    Verify.IsTrue(hr >= 0 && iterable != IntPtr.Zero, "The collection is a native IIterable<T>.");
                    IntPtr iterator = IntPtr.Zero;
                    hr = ((delegate* unmanaged[Stdcall]<IntPtr, IntPtr*, int>)(*(IntPtr**)iterable)[FirstSlot])(iterable, &iterator);
                    if (hr < 0 && iterator != IntPtr.Zero)
                    {
                        Marshal.Release(iterator);
                        iterator = IntPtr.Zero;
                    }
                    Verify.AreEqual(0, hr, "IIterable.First HRESULT");
                    Verify.AreNotEqual(IntPtr.Zero, iterator, "IIterable.First returns an iterator.");
                    return iterator;
                }
                finally
                {
                    if (iterable != IntPtr.Zero)
                    {
                        Marshal.Release(iterable);
                    }
                }
            }

            // Calls IIterator.GetMany with the given capacity, appends the returned elements and returns their count.
            public static unsafe int GetMany<T>(IntPtr iterator, int capacity, List<T> results, out int hresult)
            {
                var items = new IntPtr[Math.Max(capacity, 1)];
                uint actual = 0;
                fixed (IntPtr* itemsPointer = items)
                {
                    hresult = ((delegate* unmanaged[Stdcall]<IntPtr, uint, IntPtr*, uint*, int>)(*(IntPtr**)iterator)[GetManySlot])(
                        iterator, (uint)capacity, itemsPointer, &actual);
                }

                for (int i = 0; i < (int)actual; i++)
                {
                    if (items[i] == IntPtr.Zero)
                    {
                        results.Add(default(T));
                        continue;
                    }

                    try
                    {
                        results.Add(WinRT.MarshalInspectable<T>.FromAbi(items[i]));
                    }
                    finally
                    {
                        Marshal.Release(items[i]);
                    }
                }

                return (int)actual;
            }

            public static unsafe T Current<T>(IntPtr iterator, out int hresult)
            {
                IntPtr current = IntPtr.Zero;
                hresult = ((delegate* unmanaged[Stdcall]<IntPtr, IntPtr*, int>)(*(IntPtr**)iterator)[CurrentSlot])(iterator, &current);
                if (current == IntPtr.Zero)
                {
                    return default(T);
                }

                try
                {
                    return WinRT.MarshalInspectable<T>.FromAbi(current);
                }
                finally
                {
                    Marshal.Release(current);
                }
            }

            public static unsafe bool HasCurrent(IntPtr iterator)
            {
                byte hasCurrent = 0;
                int hr = ((delegate* unmanaged[Stdcall]<IntPtr, byte*, int>)(*(IntPtr**)iterator)[HasCurrentSlot])(iterator, &hasCurrent);
                Verify.AreEqual(0, hr, "IIterator.get_HasCurrent HRESULT");
                return hasCurrent != 0;
            }

            // Returns the HRESULT of IIterator.MoveNext.
            public static unsafe int MoveNext(IntPtr iterator, out bool hasCurrent)
            {
                byte result = 0;
                int hr = ((delegate* unmanaged[Stdcall]<IntPtr, byte*, int>)(*(IntPtr**)iterator)[MoveNextSlot])(iterator, &result);
                hasCurrent = result != 0;
                return hr;
            }

            // Drains a fresh iterator with GetMany batches of the given capacity; returns the entries and the number of
            // GetMany calls (the last one returns 0).
            public static List<T> ReadAll<T>(IEnumerable<T> projected, int capacity, out int calls)
            {
                var results = new List<T>();
                calls = 0;
                IntPtr iterator = First(projected);
                try
                {
                    int count;
                    do
                    {
                        count = GetMany(iterator, capacity, results, out int hr);
                        Verify.AreEqual(0, hr, "GetMany HRESULT");
                        calls++;
                    }
                    while (count > 0 && calls < 100);
                }
                finally
                {
                    Marshal.Release(iterator);
                }

                return results;
            }
        }
    }

    // UI-thread runner shared by the SelectionNodeTests, LinedFlowLayoutTests and LayoutContextAdapterTests.
    internal static class RepeaterApiTestGuard
    {
        // Runs the body on the UI thread. An exception thrown by a product call is turned into a test failure on the test
        // thread instead of escaping the UI-thread callback (which can take down te.processhost); Verify failures keep
        // propagating unchanged.
        internal static void RunGuarded(string context, Action body)
        {
            Exception failure = null;
            RunOnUIThread.Execute(() =>
            {
                try
                {
                    body();
                }
                catch (Exception e) when (!(e is VerifyFailureException))
                {
                    failure = e;
                }
            });

            if (failure != null)
            {
                Verify.Fail($"{context}: unexpected {failure.GetType().Name} HResult=0x{failure.HResult:X8}: {failure}");
            }
        }
    }
}
