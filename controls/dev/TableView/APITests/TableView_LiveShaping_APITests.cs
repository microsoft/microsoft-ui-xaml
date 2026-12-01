// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Tabular;
using MUXControlsTestApp.Utilities;
using System;
using System.Collections.ObjectModel;
using System.Linq;

using WEX.Logging.Interop;
using WEX.TestExecution;
using WEX.TestExecution.Markup;

using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.TableViewTestHelpers;
using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.TableViewTreeTestHelpers;
using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.TableViewEditingTestHelpers;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    // TableViewSource.IsLiveShaping on flat, grouped and tree projections.
    //
    // "Mutate" means setting a property on an observable item, which raises PropertyChanged. A live
    // reshape is posted to the dispatcher rather than run inside PropertyChanged, so every test settles
    // the layout before it reads the projection. Projections are compared as TreeLabels strings: a flat
    // row is its bare name, a tree row is Name + Level + '-'/'+' (expanded/collapsed), a group header is
    // [key]. Live-off staleness and the default flag value are covered by TableViewSourceShapingTests.
    [TestClass]
    public class TableViewLiveShapingTests : TableViewApiTestBase
    {
        // PENDING DECISION (not implemented): live reshape and keyboard focus.
        // The dev spec says focus stays at the same position across a reshape (FocusStaysAtSamePositionWhenSortReordersRows,
        // currently Ignored as a product gap). Whether a live reshape keeps focus on the moved item or on the position
        // needs an owner decision before a focus test is added. Selection-follows-item is covered by VerifySelectionFollowsItem.

        #region 4.2 Sort

        [TestMethod]
        [TestProperty("Description", "Verifies a sort key edit on a live source re-sorts the moved row.")]
        public void VerifyLiveOnRowMoves()
        {
            var list = MakeLiveFlat();
            var tableView = Place(MakeSource(list, s => s.Sort(LiveByScore, SortDirection.Ascending), live: true));
            Verify.AreEqual("A B C D", Labels(tableView), "Precondition: sorted by Score ascending.");

            Verify.AreEqual("B C D A", After(tableView, () => Named(list, "A").Score = 50),
                "A live sort key edit must move the row to its new sorted slot.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a live reshape is posted to the dispatcher rather than run inside PropertyChanged.")]
        public void VerifyReshapeIsPostedNotInline()
        {
            var list = MakeLiveFlat();
            var tableView = Place(MakeSource(list, s => s.Sort(LiveByScore, SortDirection.Ascending), live: true));

            string inline = null;
            RunOnUIThread.Execute(() =>
            {
                Named(list, "A").Score = 50;
                tableView.UpdateLayout();
                inline = TreeLabels(tableView);
            });

            SettleLayout(tableView);

            Verify.AreEqual("A B C D", inline, "The reshape must not run synchronously inside PropertyChanged.");
            Verify.AreEqual("B C D A", Labels(tableView), "The posted reshape must have run once the dispatcher is idle.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies several sort key edits in one turn produce one consistent order.")]
        public void VerifyBulkMutationOneTurn()
        {
            var list = MakeLiveFlat();
            var tableView = Place(MakeSource(list, s => s.Sort(LiveByScore, SortDirection.Ascending), live: true));

            var actual = After(tableView, () =>
            {
                Named(list, "A").Score = 50;
                Named(list, "B").Score = 45;
                Named(list, "C").Score = 1;
            });

            Verify.AreEqual("C D B A", actual, "Edits made in one turn must settle into the final sorted order.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies an edit to a property the shaping does not read leaves the order alone.")]
        public void VerifyUnrelatedPropertyKeepsOrder()
        {
            var list = MakeLiveFlat();
            var tableView = Place(MakeSource(list, s => s.Sort(LiveByScore, SortDirection.Ascending), live: true));

            Verify.AreEqual("A B2 C D", After(tableView, () => Named(list, "B").Name = "B2"),
                "Renaming a row must not reorder a Score sort.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a property-path sort key is tracked live.")]
        public void VerifyPathAxis()
        {
            var list = MakeLiveFlat();
            var tableView = Place(MakeSource(list, s => s.Sort(nameof(LiveRow.Score), SortDirection.Ascending), live: true));

            Verify.AreEqual("D A B C", After(tableView, () => Named(list, "D").Score = 5),
                "A Sort(path) key edit must move the row live.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies selection stays on the item a live reshape moved.")]
        public void VerifySelectionFollowsItem()
        {
            var list = MakeLiveFlat();
            var tableView = Place(MakeSource(list, s => s.Sort(LiveByScore, SortDirection.Ascending), live: true));

            RunOnUIThread.Execute(() => tableView.Select(0));
            SettleLayout(tableView);

            After(tableView, () => Named(list, "A").Score = 50);

            RunOnUIThread.Execute(() =>
            {
                var selected = tableView.SelectedItem as LiveRow;
                Verify.AreEqual("A", selected?.Name ?? "(none)", "Selection must follow the moved item.");
                Verify.AreEqual(3, tableView.SelectedIndex, "SelectedIndex must report the item's new position.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies an app selector that throws during a live reshape does not crash or drop rows.")]
        public void VerifyThrowingSelectorNoCrash()
        {
            var list = MakeLiveFlat();
            var throwing = LiveKey(r => r.Score == 99 ? throw new InvalidOperationException("boom") : (object)r.Score);
            var tableView = Place(MakeSource(list, s => s.Sort(throwing, SortDirection.Ascending), live: true));

            After(tableView, () => Named(list, "A").Score = 99);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(4, GetProjectedCount(tableView), "A throwing selector must not crash or drop rows.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies turning IsLiveShaping off stops tracking edits.")]
        public void VerifyDisableStopsTracking()
        {
            var list = MakeLiveFlat();
            var source = MakeSource(list, s => s.Sort(LiveByScore, SortDirection.Ascending), live: true);
            var tableView = Place(source);

            RunOnUIThread.Execute(() => source.IsLiveShaping = false);

            Verify.AreEqual("A B C D", After(tableView, () => Named(list, "A").Score = 50),
                "Edits made after live shaping is turned off must not reshape.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies turning IsLiveShaping on runs one catch-up reshape for edits made while it was off.")]
        public void VerifyTurnOnPicksUpUntrackedEdit()
        {
            var list = MakeLiveFlat();
            var source = MakeSource(list, s => s.Sort(LiveByScore, SortDirection.Ascending), live: false);
            var tableView = Place(source);

            Verify.AreEqual("A B C D", After(tableView, () => Named(list, "A").Score = 50),
                "With live shaping off, the edit must stay stale.");
            Verify.AreEqual("B C D A", After(tableView, () => source.IsLiveShaping = true),
                "Turning live shaping on must catch up the untracked edit.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a sort key edit followed by an Add in the same turn settles into one correct order.")]
        public void VerifySortKeyEditThenAddInOneTurnKeepsOrder()
        {
            var list = MakeLiveFlat();
            var tableView = Place(MakeSource(list, s => s.Sort(LiveByScore, SortDirection.Ascending), live: true));
            Verify.AreEqual("A B C D", Labels(tableView), "Precondition: sorted by Score ascending.");

            // The live reshape is posted, so the Add arrives while the projection still reflects A's
            // old Score. The incremental sorted insert must not binary-search that stale order.
            var actual = After(tableView, () =>
            {
                Named(list, "A").Score = 50;
                list.Add(new LiveRow { Id = 5, Name = "E", Score = 25, Team = "X" });
            });

            Verify.AreEqual("B E C D A", actual,
                "An edit and an Add in one turn must settle into the fully sorted order.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies turning IsLiveShaping off hands sort key staleness back to the next-collection-change repair.")]
        public void VerifyDisableHandsStalenessBackToTheCollectionChangeRepair()
        {
            var list = MakeLiveFlat();
            var source = MakeSource(list, s => s.Sort(LiveByScore, SortDirection.Ascending), live: true);
            var tableView = Place(source);

            RunOnUIThread.Execute(() => source.IsLiveShaping = false);

            Verify.AreEqual("A B C D", After(tableView, () => Named(list, "A").Score = 50),
                "With live shaping off, the edit must stay stale until a collection change.");

            Verify.AreEqual("B C D A E",
                After(tableView, () => list.Add(new LiveRow { Id = 5, Name = "E", Score = 60, Team = "X" })),
                "The next collection change must repair the stale row before applying the add.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a live reshape waits for an open cell edit and runs once the edit closes.")]
        public void VerifyHeldWhileEditing()
        {
            var list = MakeLiveFlat();
            var tableView = Place(MakeSource(list, s => s.Sort(LiveByScore, SortDirection.Ascending), live: true), editable: true);

            // A vetoed commit keeps the editor opened by SetValue open.
            var veto = true;
            var began = false;
            RunOnUIThread.Execute(() =>
            {
                tableView.CellEditEnding += (s, e) => e.Cancel = veto;
                CaptureSetValue(GetValueProvider(tableView, Named(list, "C"), columnIndex: 0), "Zed");
                began = tableView.IsEditing;
                veto = false;
            });

            SettleLayout(tableView);
            Verify.IsTrue(began, "Precondition: SetValue with a vetoed commit must leave an edit open.");

            var during = After(tableView, () => Named(list, "A").Score = 50);
            var editingDuring = false;
            RunOnUIThread.Execute(() => editingDuring = tableView.IsEditing);

            Verify.AreEqual("A B C D", during, "A live reshape must wait while a cell edit is open.");
            Verify.IsTrue(editingDuring, "A live change must not end the user's edit.");

            var after = After(tableView, () => tableView.CancelEdit());
            var editingAfter = true;
            RunOnUIThread.Execute(() => editingAfter = tableView.IsEditing);

            Verify.IsFalse(editingAfter, "CancelEdit must close the edit.");
            Verify.AreEqual("B C D A", after, "The held reshape must run once the edit closes.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies bulk expand and collapse calls on a flat source during an open edit do not end it.")]
        public void VerifyBulkOnFlatDoesNotEndEdit()
        {
            var items = MakeTree();
            var tableView = Place(MakeSource(items, s => s.Sort(EmpKey(e => e.Name), SortDirection.Ascending), live: false), editable: true);

            var veto = true;
            var endings = 0;
            var editing = false;
            var kept = false;
            var observed = -1;

            RunOnUIThread.Execute(() =>
            {
                tableView.CellEditEnding += (s, e) =>
                {
                    endings++;
                    if (veto)
                    {
                        e.Cancel = true;
                    }
                };

                // The vetoed commit leaves the editor open.
                CaptureSetValue(GetValueProvider(tableView, Named(items, "Ada"), columnIndex: 0), "Zed");
                veto = false;
                editing = tableView.IsEditing;
                endings = 0;

                tableView.ExpandAllRows();
                tableView.CollapseAllRows();
                tableView.ExpandAllGroups();
                tableView.CollapseAllGroups();

                kept = tableView.IsEditing;
                observed = endings;
                tableView.CancelEdit();
            });

            SettleLayout(tableView);

            Verify.IsTrue(editing, "Precondition: SetValue with a vetoed commit must leave an edit open.");
            Verify.IsTrue(kept, "Expand/collapse-all calls with nothing to do must not end the edit.");
            Verify.AreEqual(0, observed, "No CellEditEnding may be raised by the no-op bulk calls.");
        }

        #endregion

        #region 4.3 Custom comparer

        [TestMethod]
        [TestProperty("Description", "Verifies a CustomSortComparer sort is stale with live shaping off and re-places a changed row with it on.")]
        public void VerifyComparerLiveOffThenOn()
        {
            var offList = MakeLiveFlat();
            var offTable = Place(MakeSource(offList, s => s, live: false));
            SortByComparerColumn(offTable, SortDirection.Descending);
            Verify.AreEqual("D C B A", Labels(offTable), "Precondition: comparer sort, Score descending.");
            Verify.AreEqual("D C B A", After(offTable, () => Named(offList, "A").Score = 25),
                "With live shaping off, a comparer sort must stay stale.");

            var onList = MakeLiveFlat();
            var onTable = Place(MakeSource(onList, s => s, live: true));
            SortByComparerColumn(onTable, SortDirection.Descending);
            Verify.AreEqual("D C B A", Labels(onTable), "Precondition: comparer sort, Score descending.");
            Verify.AreEqual("D C A B", After(onTable, () => Named(onList, "A").Score = 25),
                "With live shaping on, the comparer must re-place the changed row.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies turning IsLiveShaping on re-ranks a comparer sort for edits made while it was off.")]
        public void VerifyComparerTurnOnPicksUpUntrackedEdit()
        {
            var list = MakeLiveFlat();
            var source = MakeSource(list, s => s, live: false);
            var tableView = Place(source);
            SortByComparerColumn(tableView, SortDirection.Descending);

            Verify.AreEqual("D C B A", After(tableView, () => Named(list, "A").Score = 25),
                "With live shaping off, the comparer sort must stay stale.");
            Verify.AreEqual("D C A B", After(tableView, () => source.IsLiveShaping = true),
                "Turning live shaping on must re-rank the untracked edit.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a row edited while out of the source is re-placed by the comparer when re-inserted.")]
        public void VerifyComparerReinsertedRowIsReplaced()
        {
            var list = MakeLiveFlat();
            var tableView = Place(MakeSource(list, s => s, live: true));
            SortByComparerColumn(tableView, SortDirection.Descending);

            var actual = After(tableView, () =>
            {
                var a = Named(list, "A");
                list.Remove(a);
                a.Score = 25;
                list.Add(a);
            });

            Verify.AreEqual("D C A B", actual, "A re-inserted row must not keep the rank it had before the edit.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a row leaving a comparer tie re-ranks the former partner correctly.")]
        public void VerifyComparerLeavesTie()
        {
            var list = MakeLiveFlat();
            Named(list, "C").Score = 20;
            var tableView = Place(MakeSource(list, s => s, live: true));
            SortByComparerColumn(tableView, SortDirection.Ascending);

            Verify.AreEqual("A B C D", Labels(tableView), "Precondition: B and C tie at 20.");
            Verify.AreEqual("A C B D", After(tableView, () => Named(list, "C").Score = 15),
                "C leaving the tie must move ahead of B.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a burst of comparer key edits in one turn is re-ranked in a single pass.")]
        public void VerifyComparerBulkReranks()
        {
            var list = MakeLiveFlat();
            var tableView = Place(MakeSource(list, s => s, live: true));
            SortByComparerColumn(tableView, SortDirection.Ascending);

            var actual = After(tableView, () =>
            {
                Named(list, "A").Score = 40;
                Named(list, "B").Score = 30;
                Named(list, "C").Score = 20;
                Named(list, "D").Score = 10;
            });

            Verify.AreEqual("D C B A", actual, "Every changed row must be re-ranked exactly once.");
        }

        #endregion

        #region 4.4 Filter and group

        [TestMethod]
        [TestProperty("Description", "Verifies rows leave and join a live filter when the predicate input changes.")]
        public void VerifyFilterLiveOnLeaveAndJoin()
        {
            var list = MakeLiveFlat();
            var tableView = Place(MakeSource(list, s => s.Filter(MinScore(20)), live: true));
            Verify.AreEqual("B C D", Labels(tableView), "Precondition: Score >= 20.");

            Verify.AreEqual("C D", After(tableView, () => Named(list, "B").Score = 5), "B must leave the filter.");
            Verify.AreEqual("A C D", After(tableView, () => Named(list, "A").Score = 25), "A must join the filter.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies one edit that moves both the sort key and the filter verdict re-applies both.")]
        public void VerifySortKeyEditAlsoRefilters()
        {
            var list = MakeLiveFlat();
            var tableView = Place(MakeSource(list, s => s.Filter(MinScore(20)).Sort(LiveByScore, SortDirection.Ascending), live: true));

            Verify.AreEqual("C D", After(tableView, () => Named(list, "B").Score = 5),
                "The edit must remove the row, not just re-sort it.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a live group key change moves the row, creates the new group and orders groups by first appearance.")]
        public void VerifyGroupLiveOnRowChangesBucket()
        {
            var list = MakeLiveFlat();
            var tableView = Place(MakeSource(list, s => s.GroupBy(LiveByTeam), live: true));
            Verify.AreEqual("[X] A C [Y] B D", Labels(tableView), "Precondition: grouped by Team.");

            // The rebuild orders groups by first appearance, so A now opens [Y] ahead of [X].
            Verify.AreEqual("[Y] A B D [X] C", After(tableView, () => Named(list, "A").Team = "Y"),
                "A must move to the [Y] group.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies object group keys regroup by the group identity selector.")]
        public void VerifyObjectKeyRegroup()
        {
            var list = MakeLiveObjectTree();
            var tableView = Place(MakeSource(list,
                s => s.GroupBy(LiveKey(r => r.ParentRow ?? r), new TableViewIdentitySelector(o => ((LiveRow)o).Name)),
                live: true));

            // Object keys print as the type name; shorten it so the expectation reads.
            var actual = After(tableView, () => Named(list, "Eli").ParentRow = Named(list, "Ann"))
                .Replace(typeof(LiveRow).FullName, "g");

            Verify.AreEqual("[g] Ann Bob Cat Eli [g] Dee", actual, "Eli must move to Ann's group.");
        }

        #endregion

        #region 4.5 Source tracking

        [TestMethod]
        [TestProperty("Description", "Verifies an item added to the source is tracked live.")]
        public void VerifyAddedItemIsTracked()
        {
            var list = MakeLiveFlat();
            var tableView = Place(MakeSource(list, s => s.Sort(LiveByScore, SortDirection.Ascending), live: true));
            var added = new LiveRow { Id = 5, Name = "E", Score = 25, Team = "X" };

            Verify.AreEqual("A B E C D", After(tableView, () => list.Add(added)), "The added row must sort into place.");
            Verify.AreEqual("A B C D E", After(tableView, () => added.Score = 100), "The added row must be tracked.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies an item removed from the source is no longer tracked.")]
        public void VerifyRemovedItemIsUntracked()
        {
            var list = MakeLiveFlat();
            var tableView = Place(MakeSource(list, s => s.Sort(LiveByScore, SortDirection.Ascending), live: true));
            var removed = Named(list, "A");

            Verify.AreEqual("B C D", After(tableView, () => list.Remove(removed)), "Precondition: A removed.");
            Verify.AreEqual("B C D", After(tableView, () => removed.Score = 100),
                "Editing a removed item must not reshape the projection.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a replace untracks the old item and tracks the new one.")]
        public void VerifyReplacedItemOldOutNewIn()
        {
            var list = MakeLiveFlat();
            var tableView = Place(MakeSource(list, s => s.Sort(LiveByScore, SortDirection.Ascending), live: true));
            var oldA = list[0];
            var newA = new LiveRow { Id = 1, Name = "A2", Score = 10, Team = "X" };

            After(tableView, () => list[0] = newA);

            Verify.AreEqual("A2 B C D", After(tableView, () => oldA.Score = 100), "Edits to the replaced item must be ignored.");
            Verify.AreEqual("B C D A2", After(tableView, () => newA.Score = 100), "Edits to the new item must be tracked.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a Reset re-subscribes the items it brings back.")]
        public void VerifyResetRetracks()
        {
            var list = MakeLiveFlat();
            var items = list.ToList();
            var tableView = Place(MakeSource(list, s => s.Sort(LiveByScore, SortDirection.Ascending), live: true));

            After(tableView, () =>
            {
                list.Clear();
                foreach (var item in items)
                {
                    list.Add(item);
                }
            });

            Verify.AreEqual("B C D A", After(tableView, () => Named(list, "A").Score = 50),
                "Items must be tracked again after a Reset.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies items without INotifyPropertyChanged are ignored safely.")]
        public void VerifyNoINPCNotTracked()
        {
            var list = new ObservableCollection<PlainRow>(new[]
            {
                new PlainRow { Name = "A", Score = 10 },
                new PlainRow { Name = "B", Score = 20 },
                new PlainRow { Name = "C", Score = 30 },
                new PlainRow { Name = "D", Score = 40 },
            });
            var tableView = Place(MakeSource(list, s => s.Sort(nameof(PlainRow.Score), SortDirection.Ascending), live: true));

            Verify.AreEqual("A B C D", After(tableView, () => list[0].Score = 50),
                "A non-observable item cannot be tracked, and must not throw.");
        }

        #endregion

        #region 4.6 Live shaping on a tree

        [TestMethod]
        [TestProperty("Description", "Verifies a live re-sort on a tree stays inside the sibling set.")]
        public void VerifyLiveSortWithinSiblings()
        {
            var list = MakeLiveTree();
            var tableView = Place(MakeSource(list, s => s.ParentBy(LiveById, LiveByParent).Sort(LiveByScore, SortDirection.Ascending), live: true),
                expandRows: true);
            Verify.AreEqual("Dee1- Eli2 Ann1- Cat2 Bob2", Labels(tableView), "Precondition: siblings sorted by Score.");

            Verify.AreEqual("Dee1- Eli2 Ann1- Bob2 Cat2", After(tableView, () => Named(list, "Cat").Score = 40),
                "Bob and Cat must swap under Ann, keeping the tree.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a live parent-key edit reparents the row and keeps other nodes' expansion.")]
        public void VerifyLiveOnReparentByProperty()
        {
            var list = MakeLiveTree();
            var tableView = Place(MakeSource(list, s => s.ParentBy(LiveById, LiveByParent), live: true), expandRows: true);
            Verify.AreEqual("Ann1- Bob2 Cat2 Dee1- Eli2", Labels(tableView), "Precondition: fully expanded.");

            Verify.AreEqual("Ann1- Bob2 Cat2 Eli2 Dee1", After(tableView, () => Named(list, "Eli").ParentId = 1),
                "Eli must move under Ann, and Ann must stay expanded.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a parent-key edit stays stale with live shaping off and is picked up by a re-sort.")]
        public void VerifyLiveOffReparentStaysStaleUntilResort()
        {
            var staleList = MakeLiveTree();
            var staleTable = Place(MakeSource(staleList, s => s.ParentBy(LiveById, LiveByParent), live: false), expandRows: true);
            Verify.AreEqual("Ann1- Bob2 Cat2 Dee1- Eli2", After(staleTable, () => Named(staleList, "Eli").ParentId = 1),
                "With live shaping off, a parent-key edit must not reparent.");

            var list = MakeLiveTree();
            var source = MakeSource(list, s => s.ParentBy(LiveById, LiveByParent), live: false);
            var tableView = Place(source, expandRows: true);
            var actual = After(tableView, () =>
            {
                Named(list, "Eli").ParentId = 1;
                source.Sort(LiveByScore, SortDirection.Ascending);
            });

            Verify.AreEqual("Dee1 Ann1- Eli2 Cat2 Bob2", actual, "A re-sort must re-read parent keys.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a sort key edit and a reparent in the same turn compose correctly.")]
        public void VerifyReparentAfterSortEditSameTurn()
        {
            var list = MakeLiveTree();
            var tableView = Place(MakeSource(list, s => s.ParentBy(LiveById, LiveByParent).Sort(LiveByScore, SortDirection.Ascending), live: true),
                expandRows: true);

            var actual = After(tableView, () =>
            {
                Named(list, "Cat").Score = 40;
                Named(list, "Eli").ParentId = 1;
            });

            Verify.AreEqual("Dee1 Ann1- Eli2 Bob2 Cat2", actual, "Both the reparent and the sort edit must apply.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies turning live shaping on catches up a parent-key edit made while it was off.")]
        public void VerifyLiveTurnedOnAfterUntrackedReparent()
        {
            var list = MakeLiveTree();
            var source = MakeSource(list, s => s.ParentBy(LiveById, LiveByParent), live: false);
            var tableView = Place(source, expandRows: true);

            Verify.AreEqual("Ann1- Bob2 Cat2 Dee1- Eli2", After(tableView, () => Named(list, "Eli").ParentId = 1),
                "Precondition: the untracked reparent stays stale.");

            var actual = After(tableView, () =>
            {
                source.IsLiveShaping = true;
                source.Sort(LiveByScore, SortDirection.Ascending);
            });

            Verify.AreEqual("Dee1 Ann1- Eli2 Cat2 Bob2", actual, "The catch-up must include the parent axis.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies object parent keys live-reparent, and a later sort does not reuse the old tree.")]
        public void VerifyObjectKeyReparent()
        {
            var list = MakeLiveObjectTree();
            var source = MakeSource(list, s => s.ParentBy(LiveByObject, LiveByParentObject), live: true);
            var tableView = Place(source, expandRows: true);

            Verify.AreEqual("Ann1- Bob2 Cat2 Eli2 Dee1", After(tableView, () => Named(list, "Eli").ParentRow = Named(list, "Ann")),
                "Eli must move under Ann by key identity.");
            Verify.AreEqual("Dee1 Ann1- Eli2 Cat2 Bob2", After(tableView, () => source.Sort(LiveByScore, SortDirection.Ascending)),
                "A later sort must use the new parent.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a live filter match pulls in its ancestors.")]
        public void VerifyLiveFilterMatchBringsAncestor()
        {
            var list = MakeLiveTree();
            var tableView = Place(MakeSource(list, s => s.ParentBy(LiveById, LiveByParent).Filter(MinScore(35)), live: true),
                expandRows: true);
            Verify.AreEqual("Ann1", Labels(tableView), "Precondition: only Ann matches.");

            Verify.AreEqual("Ann1 Dee1- Eli2", After(tableView, () => Named(list, "Eli").Score = 40),
                "Eli's live match must bring in Dee as its ancestor.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a root's live group-key edit moves its whole subtree.")]
        public void VerifyGroupedRootMovesWithSubtree()
        {
            var list = MakeLiveTree();
            var tableView = Place(MakeSource(list, s => s.ParentBy(LiveById, LiveByParent).GroupBy(LiveByTeam), live: true),
                expandRows: true);

            Verify.AreEqual("[Y] Ann1- Bob2 Cat2 Dee1- Eli2", After(tableView, () => Named(list, "Ann").Team = "Y"),
                "Ann's subtree must move with it to [Y].");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a descendant's group key does not regroup it; only roots are grouped.")]
        public void VerifyGroupedDescendantKeyIgnored()
        {
            var list = MakeLiveTree();
            var tableView = Place(MakeSource(list, s => s.ParentBy(LiveById, LiveByParent).GroupBy(LiveByTeam), live: true),
                expandRows: true);

            Verify.AreEqual("[X] Ann1- Bob2 Cat2 [Y] Dee1- Eli2", After(tableView, () => Named(list, "Bob").Team = "Z"),
                "Bob must stay under Ann.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a live edit that creates a cycle keeps the last good projection and recovers once fixed.")]
        public void VerifyCycleKeepsProjectionThenRecovers()
        {
            var list = MakeLiveTree();
            var tableView = Place(MakeSource(list, s => s.ParentBy(LiveById, LiveByParent), live: true), expandRows: true);

            Verify.AreEqual("Ann1- Bob2 Cat2 Dee1- Eli2", After(tableView, () => Named(list, "Ann").ParentId = 2),
                "A cycle must keep the last good projection.");

            After(tableView, () => Named(list, "Ann").ParentId = null);

            Verify.AreEqual("Ann1- Bob2 Cat2 Eli2 Dee1", After(tableView, () => Named(list, "Eli").ParentId = 1),
                "Live shaping must recover once the cycle is fixed.");
        }

        #endregion

        #region Flat rows view kept across rebuilds

        // A flat rebuild over the same rows keeps the repeater's ItemsSourceView (no source swap); the rows' own Reset
        // re-realizes the repeater. These pin what that keeps.

        // Scenario: three live ticks re-sort a flat source.
        // Expected: the repeater shows the same ItemsSourceView (native identity) throughout, sorted after each tick.
        // A failure means: every tick mints a new view and leaves the previous one listening to the rows.
        [TestMethod]
        [TestProperty("Description", "Verifies live ticks on a flat source keep the repeater's ItemsSourceView and re-sort it.")]
        public void VerifyLiveTicksKeepTheFlatRowsView()
        {
            var list = MakeLiveFlat();
            var tableView = Place(MakeSource(list, s => s.Sort(LiveByScore, SortDirection.Ascending), live: true));
            var view = RowsViewIdentity(tableView);

            Verify.AreEqual("B C D A", After(tableView, () => Named(list, "A").Score = 50), "First tick.");
            Verify.AreEqual(view, RowsViewIdentity(tableView), "The first tick kept the rows view.");
            Verify.AreEqual("C D B A", After(tableView, () => Named(list, "B").Score = 45), "Second tick.");
            Verify.AreEqual(view, RowsViewIdentity(tableView), "The second tick kept the rows view.");
            Verify.AreEqual("D C B A", After(tableView, () => Named(list, "C").Score = 41), "Third tick.");
            Verify.AreEqual(view, RowsViewIdentity(tableView), "The third tick kept the rows view.");
        }

        // Scenario: a header sort, then a live tick, with a row selected.
        // Expected: the selected item stays selected at its new index and SelectionChanged is not raised.
        // A failure means: keeping the view lost the selection, or reported an unchanged selection as a change.
        [TestMethod]
        [TestProperty("Description", "Verifies a header sort and a live tick on a flat source keep the selected item without raising SelectionChanged.")]
        public void VerifyFlatHeaderSortKeepsSelectionWithoutSelectionChanged()
        {
            var list = MakeLiveFlat();
            var tableView = Place(MakeSource(list, s => s.Sort(LiveByScore, SortDirection.Ascending), live: true));
            var selectionChanged = 0;

            RunOnUIThread.Execute(() =>
            {
                tableView.Select(1);
                tableView.SelectionChanged += (s, e) => selectionChanged++;
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() => Verify.IsTrue(tableView.SortByColumn(tableView.Columns[0], SortDirection.Descending), "Precondition: the Name column sorts."));
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("D C B A", TreeLabels(tableView), "Sorted by Name, descending.");
                Verify.AreEqual("B", NameOf(tableView.SelectedItem), "The header sort kept the selected item.");
                Verify.AreEqual(2, tableView.SelectedIndex, "SelectedIndex follows the item.");
            });

            After(tableView, () => Named(list, "B").Name = "E");

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("E D C A", TreeLabels(tableView), "The live tick re-sorted the renamed row.");
                Verify.AreEqual("E", NameOf(tableView.SelectedItem), "The live tick kept the selected item.");
                Verify.AreEqual(0, tableView.SelectedIndex, "SelectedIndex follows the item.");
                Verify.AreEqual(0, selectionChanged, "An unchanged selection raises no SelectionChanged.");
            });
        }

        // Scenario: scroll a long flat source, focus a realized row, then sort by the header and run a live tick.
        // Expected: as for any re-shape, focus stays on the row at the same index (whichever item now occupies it), that row
        // is in the viewport, and the body is not scrolled back to the top.
        // A failure means: a rebuild over the same rows reset the scroll position, dropped or moved focus to another row,
        // or left the focused row out of view.
        [TestMethod]
        [TestProperty("Description", "Verifies a header sort and a live tick on a long scrolled flat source keep focus on the row at the same index, in the viewport, and do not scroll back to the top.")]
        public void VerifyFlatSortAndLiveTickKeepFocusInViewWithoutScrollReset()
        {
            var list = new ObservableCollection<LiveRow>(Enumerable.Range(0, 200).Select(i => new LiveRow { Id = i, Name = $"R{i:D3}", Score = i }));
            var tableView = Place(MakeSource(list, s => s.Sort(LiveByScore, SortDirection.Ascending), live: true));
            double offset = 0;
            var focusedIndex = -1;

            RunOnUIThread.Execute(() => GetBodyScroller(tableView).ChangeView(null, 1000, null, true));
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                offset = GetBodyScroller(tableView).VerticalOffset;
                Verify.IsGreaterThan(offset, 0.0, "Precondition: the body scrolled.");
                var row = GetRealizedRows(tableView).OrderBy(r => Math.Abs(r.ActualOffset.Y - offset)).First();
                Verify.IsTrue(row.Focus(FocusState.Programmatic), "Precondition: a realized row takes focus.");
                focusedIndex = GetRowsRepeater(tableView).GetElementIndex(row);
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() => Verify.IsTrue(tableView.SortByColumn(tableView.Columns[0], SortDirection.Descending), "Precondition: the Name column sorts."));
            SettleLayout(tableView);
            VerifyFocusInViewWithoutScrollReset(tableView, focusedIndex, "after the header sort");

            RunOnUIThread.Execute(() => Named(list, "R100").Name = "R100b");
            SettleLayout(tableView);
            VerifyFocusInViewWithoutScrollReset(tableView, focusedIndex, "after the live tick");
        }

        // Scenario: group a live flat source, ungroup it, then run a live tick.
        // Expected: each shape shows its rows; grouping swaps in the grouped view, ungrouping a new flat view, which the
        // next live tick keeps.
        // A failure means: a shape change reused a view of the wrong shape, or the flat view went stale.
        [TestMethod]
        [TestProperty("Description", "Verifies flat to grouped to flat swaps the rows view per shape and the final flat view is kept by a live tick.")]
        public void VerifyFlatToGroupedToFlatSwapsViewsPerShape()
        {
            var list = MakeLiveFlat();
            var source = MakeSource(list, s => s.Sort(LiveByScore, SortDirection.Ascending), live: true);
            var tableView = Place(source);
            var flat = RowsViewIdentity(tableView);

            RunOnUIThread.Execute(() => source.GroupBy(LiveByTeam));
            SettleLayout(tableView);
            Verify.AreEqual("[X] A C [Y] B D", Labels(tableView), "Grouped by Team.");
            var grouped = RowsViewIdentity(tableView);
            Verify.AreNotEqual(flat, grouped, "Grouping swaps in the grouped view.");

            RunOnUIThread.Execute(() => source.ClearGroupBy());
            SettleLayout(tableView);
            Verify.AreEqual("A B C D", Labels(tableView), "Flat again.");
            var flatAgain = RowsViewIdentity(tableView);
            Verify.AreNotEqual(grouped, flatAgain, "Ungrouping swaps in a flat view.");

            Verify.AreEqual("B C D A", After(tableView, () => Named(list, "A").Score = 50), "A live tick re-sorts the flat rows.");
            Verify.AreEqual(flatAgain, RowsViewIdentity(tableView), "The live tick kept the flat view.");
        }

        // Scenario: a filter removes the selected row from a flat source.
        // Expected: the selection clears and SelectionChanged reports it.
        // A failure means: a rebuild over the kept view left a selection on a row that is no longer shown.
        [TestMethod]
        [TestProperty("Description", "Verifies a filter that removes the selected row from a flat source clears the selection and raises SelectionChanged.")]
        public void VerifyFilterRemovingSelectedFlatRowClearsSelection()
        {
            var list = MakeLiveFlat();
            var source = MakeSource(list, s => s.Sort(LiveByScore, SortDirection.Ascending), live: true);
            var tableView = Place(source);
            var selectionChanged = 0;

            RunOnUIThread.Execute(() =>
            {
                tableView.Select(0);
                tableView.SelectionChanged += (s, e) => selectionChanged++;
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() => source.Filter(MinScore(15)));
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("B C D", TreeLabels(tableView), "The filter removed A.");
                Verify.IsNull(tableView.SelectedItem, "The filtered-out row is no longer selected.");
                Verify.AreEqual(-1, tableView.SelectedIndex, "No row is selected.");
                Verify.IsGreaterThanOrEqual(selectionChanged, 1, "SelectionChanged reported the cleared selection.");
            });
        }

        private static void VerifyFocusInViewWithoutScrollReset(TableView tableView, int focusedIndex, string when)
        {
            WaitForBodyScrollerIdle(tableView);
            RunOnUIThread.Execute(() =>
            {
                var scroller = GetBodyScroller(tableView);
                var offset = scroller.VerticalOffset;
                Log.Comment($"Vertical offset {when}: {offset}.");
                Verify.IsGreaterThan(offset, 0.0, $"The body is not scrolled back to the top {when}.");

                var focused = Microsoft.UI.Xaml.Input.FocusManager.GetFocusedElement(tableView.XamlRoot) as DependencyObject;
                TableViewRow row = null;
                var inTable = false;
                for (var current = focused; current != null; current = Microsoft.UI.Xaml.Media.VisualTreeHelper.GetParent(current))
                {
                    row = row ?? current as TableViewRow;
                    inTable |= ReferenceEquals(current, tableView);
                }
                Verify.IsTrue(inTable, $"Focus stays inside the TableView {when}.");
                Verify.IsNotNull(row, $"Focus is on a row {when}.");

                var height = row.ActualHeight;
                var top = row.TransformToVisual(scroller).TransformPoint(new global::Windows.Foundation.Point(0, 0)).Y;
                Log.Comment($"Focused row top {when}: {top}, height {height}, viewport {scroller.ViewportHeight}.");
                Verify.IsTrue(top >= -0.5 && top + height <= scroller.ViewportHeight + 0.5, $"The focused row is in the viewport {when} (top {top}).");

                // The row sits at its index, so the offset is the one that shows the item's new position.
                var repeater = GetRowsRepeater(tableView);
                var index = repeater.GetElementIndex(row);
                Verify.AreEqual(focusedIndex, index, $"Focus stays on the row at the same index {when}.");
                var inRepeater = row.TransformToVisual(repeater).TransformPoint(new global::Windows.Foundation.Point(0, 0)).Y;
                Verify.IsTrue(Math.Abs(inRepeater - index * height) < height / 2, $"The focused row is laid out at its index {index} {when} (at {inRepeater}).");
                var expectedTop = inRepeater + repeater.TransformToVisual(scroller).TransformPoint(new global::Windows.Foundation.Point(0, 0)).Y + offset;
                Verify.IsTrue(offset >= expectedTop + height - scroller.ViewportHeight - 0.5 && offset <= expectedTop + 0.5,
                    $"The offset {offset} shows the row at {expectedTop} {when}.");
            });
        }

        // The reshape brings the focused row into view, which can still be scrolling after the dispatcher is idle: wait for
        // a final (not intermediate) view change and a stable offset.
        private static void WaitForBodyScrollerIdle(TableView tableView)
        {
            ScrollViewer scroller = null;
            var intermediate = false;
            EventHandler<ScrollViewerViewChangedEventArgs> onViewChanged = (s, e) => intermediate = e.IsIntermediate;
            RunOnUIThread.Execute(() =>
            {
                scroller = GetBodyScroller(tableView);
                scroller.ViewChanged += onViewChanged;
            });
            try
            {
                var last = double.NaN;
                for (var poll = 0; poll < 50; poll++)
                {
                    IdleSynchronizer.Wait();
                    var offset = 0.0;
                    var busy = false;
                    RunOnUIThread.Execute(() =>
                    {
                        offset = scroller.VerticalOffset;
                        busy = intermediate;
                    });
                    if (!busy && offset == last)
                    {
                        return;
                    }
                    last = offset;
                    global::System.Threading.Thread.Sleep(50);
                }
                Log.Warning("The body scroller did not settle.");
            }
            finally
            {
                RunOnUIThread.Execute(() => scroller.ViewChanged -= onViewChanged);
            }
        }
        // The repeater's ItemsSourceView, as its native IUnknown identity (a sender or a new projection can be a different
        // managed wrapper over the same object).
        private static IntPtr RowsViewIdentity(TableView tableView)
        {
            var identity = IntPtr.Zero;
            RunOnUIThread.Execute(() =>
            {
                using (var unknown = ((global::WinRT.IWinRTObject)GetRowsRepeater(tableView).ItemsSourceView).NativeObject.As(new Guid("00000000-0000-0000-C000-000000000046")))
                {
                    identity = unknown.ThisPtr;
                }
            });
            return identity;
        }

        #endregion

        #region Helpers

        private static TableViewSource MakeSource(object items, Func<TableViewSource, TableViewSource> shape, bool live)
        {
            TableViewSource source = null;
            RunOnUIThread.Execute(() =>
            {
                source = shape(TableViewSource.From(items));
                source.IsLiveShaping = live;
            });

            return source;
        }

        private TableView Place(TableViewSource source, bool expandRows = false, bool editable = false)
        {
            TableView tableView = null;
            RunOnUIThread.Execute(() =>
            {
                EnsureTabularControlsResources();
                tableView = CreateTreeTable(source, editable);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            if (expandRows)
            {
                RunOnUIThread.Execute(() => tableView.ExpandAllRows());
                SettleLayout(tableView);
            }

            return tableView;
        }

        private static string Labels(TableView tableView)
        {
            string labels = null;
            RunOnUIThread.Execute(() => labels = TreeLabels(tableView));
            return labels;
        }

        // Mutates on the UI thread, lets the posted reshape run, and returns the projection.
        private static string After(TableView tableView, Action mutate)
        {
            RunOnUIThread.Execute(mutate);
            SettleLayout(tableView);
            return Labels(tableView);
        }

        // Adds a Score column that sorts only through a CustomSortComparer, then sorts by it.
        private static void SortByComparerColumn(TableView tableView, SortDirection direction)
        {
            TableViewTextColumn column = null;
            RunOnUIThread.Execute(() =>
            {
                column = MakeTextColumn("Score");
                column.CustomSortComparer = new LiveScoreComparer();
                tableView.Columns.Add(column);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(tableView.SortByColumn(column, direction), "Precondition: the comparer column must sort.");
            });

            SettleLayout(tableView);
        }

        #endregion
    }
}
