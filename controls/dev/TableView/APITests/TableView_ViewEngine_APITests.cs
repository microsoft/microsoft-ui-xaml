// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Tabular;
using Microsoft.UI.Xaml.Data;
using MUXControlsTestApp.Utilities;
using System;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.ComponentModel;
using System.Linq;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices.WindowsRuntime;
using System.Threading;
using System.Threading.Tasks;
using Windows.Foundation;

using WEX.Logging.Interop;
using WEX.TestExecution;
using WEX.TestExecution.Markup;

using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.TableViewTestHelpers;
using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.TableViewTreeTestHelpers;

using CollectionChange = global::Windows.Foundation.Collections.CollectionChange;
using SortDescription = Microsoft.UI.Xaml.Data.SortDescription;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    // The CollectionViewSource shaping engine (VectorCollectionView) as TableView consumes it: incremental
    // updates against a full refresh, re-entrancy, incremental loading, lifetime, currency, key comparison
    // and live shaping, plus TableView's live and tree paths over it.
    [TestClass]
    public class TableViewViewEngineTests : TableViewApiTestBase
    {
        #region Incremental updates equal a full refresh

        [TestMethod]
        [TestProperty("Description", "Verifies random source changes, rule changes and refreshes leave a flat, grouped and two-level grouped view (groups ordered by name, or by ItemCount) equal to a fresh view over the same items.")]
        public void VerifyIncrementalMatchesFreshViewFuzz()
        {
            CollectGarbageAndWaitForIdle();
            foreach (var levels in new[] { 0, 1, 2, 3 })
            {
                RunOnUIThread.Execute(() =>
                {
                    var random = new Random(4711 + levels);
                    var fixture = new EngineFixture(random, levels, isLive: false);
                    for (var step = 0; step < 250; step++)
                    {
                        var op = fixture.ApplyRandomOperation(allowPropertyEdits: false);
                        fixture.VerifyMatchesFresh($"levels {levels}, step {step} ({op})");
                    }
                    fixture.VerifyMatchesFresh($"levels {levels}, last step", isNewOracle: true);
                });
            }
            CollectGarbageAndWaitForIdle();
        }

        // Views and groups the GC finds unreachable are released on the UI thread; drained here, not inside the next
        // test's setup.
        private static void CollectGarbageAndWaitForIdle([CallerMemberName] string caller = null)
        {
            var stopwatch = global::System.Diagnostics.Stopwatch.StartNew();
            GC.Collect();
            GC.WaitForPendingFinalizers();
            GC.Collect();
            for (var attempt = 1; ; attempt++)
            {
                string error;
                try
                {
                    error = IdleSynchronizer.TryWait();
                }
                catch (global::System.Runtime.InteropServices.COMException ex)
                {
                    error = ex.Message;
                }
                if (string.IsNullOrEmpty(error))
                {
                    break;
                }
                Log.Comment($"{caller}: idle wait {attempt} failed after {stopwatch.ElapsedMilliseconds} ms: {error}");
                if (attempt == 6)
                {
                    Verify.Fail($"{caller}: the UI thread did not go idle within a minute.");
                }
            }
            if (stopwatch.ElapsedMilliseconds > 2000)
            {
                Log.Warning($"{caller}: settling took {stopwatch.ElapsedMilliseconds} ms, {GcCounts()}");
            }
            Log.Comment($"{caller}: settled in {stopwatch.ElapsedMilliseconds} ms, {GcCounts()}");
        }

        private static string GcCounts() => $"gc {GC.CollectionCount(0)}/{GC.CollectionCount(1)}/{GC.CollectionCount(2)}";

        [TestMethod]
        [TestProperty("Description", "Verifies the shaped view's slot storage (StableTrackerPtrVector) under GC stress: random inserts, removes, replaces and moves with full collections between them keep the view equal to a fresh view, and a row removed from the source is released by the view.")]
        public void VerifySlotStorageUnderGcStress()
        {
            CollectGarbageAndWaitForIdle();
            foreach (var levels in new[] { 0, 1 })
            {
                EngineFixture fixture = null;
                RunOnUIThread.Execute(() => fixture = new EngineFixture(new Random(9001 + levels), levels, isLive: false));
                for (var round = 0; round < 30; round++)
                {
                    RunOnUIThread.Execute(() =>
                    {
                        for (var i = 0; i < 10; i++)
                        {
                            var op = fixture.ApplyRandomOperation(allowPropertyEdits: false);
                            fixture.VerifyMatchesFresh($"levels {levels}, round {round}, step {i} ({op})");
                        }
                        // The reference tracker walk runs over slots freed by the removes above.
                        GC.Collect();
                    });
                    GC.Collect();
                    GC.WaitForPendingFinalizers();
                    GC.Collect();
                }
                RunOnUIThread.Execute(() => fixture.VerifyMatchesFresh($"levels {levels}, after the collections", isNewOracle: true));
            }

            ObservableCollection<EngineRow> rows = null;
            CollectionViewSource cvs = null;
            WeakReference removed = null;
            RunOnUIThread.Execute(() =>
            {
                rows = MakeEngineRows();
                cvs = new CollectionViewSource { Source = rows };
                cvs.SortDescriptions.Add(new SortDescription("Score", CollectionViewSortDirection.Ascending));
                Verify.AreEqual(rows.Count, cvs.View.Count);
                removed = RemoveLastPresentedRow(rows, cvs.View);
                rows.Add(new EngineRow(99, "Reuses the slot", 1, "X"));
            });
            CollectGarbageAndWaitForIdle();
            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(removed.IsAlive, "The view released the removed row.");
                Verify.AreEqual(rows.Count, cvs.View.Count);
                Verify.AreEqual(string.Join(",", rows.OrderBy(row => row.Score).ThenBy(row => rows.IndexOf(row)).Select(row => row.Id)),
                    string.Join(",", cvs.View.Select(item => ((EngineRow)item).Id)), "The view is in Score order.");
            });
            CollectGarbageAndWaitForIdle();
        }

        // Not the current item, which the view holds.
        [MethodImpl(MethodImplOptions.NoInlining)]
        private static WeakReference RemoveLastPresentedRow(ObservableCollection<EngineRow> rows, ICollectionView view)
        {
            var row = (EngineRow)view[view.Count - 1];
            rows.Remove(row);
            return new WeakReference(row);
        }

        [TestMethod]
        [TestProperty("Description", "Verifies random property edits on a live sorted, filtered and grouped view, mixed with source changes, settle into the view a fresh view over the same items shows.")]
        public void VerifyLiveShapingMatchesFreshViewFuzz()
        {
            CollectGarbageAndWaitForIdle();
            foreach (var levels in new[] { 0, 1, 2, 3 })
            {
                EngineFixture fixture = null;
                RunOnUIThread.Execute(() => fixture = new EngineFixture(new Random(1337 + levels), levels, isLive: true));
                for (var round = 0; round < 40; round++)
                {
                    var ops = new List<string>();
                    RunOnUIThread.Execute(() =>
                    {
                        for (var i = 0; i < 6; i++)
                        {
                            ops.Add(fixture.ApplyRandomOperation(allowPropertyEdits: true));
                        }
                    });

                    // The live restore runs on a later dispatcher turn: wait for the view to settle into the expected
                    // state rather than for the whole app to be idle.
                    var gcBefore = GcCounts();
                    var stopwatch = global::System.Diagnostics.Stopwatch.StartNew();
                    var matches = false;
                    string expected = null;
                    string actual = null;
                    while (!matches && stopwatch.Elapsed < TimeSpan.FromSeconds(30))
                    {
                        RunOnUIThread.Execute(() => matches = fixture.Matches(out expected, out actual));
                        if (!matches)
                        {
                            Thread.Sleep(20);
                        }
                    }
                    Log.Comment($"live, levels {levels}, round {round}: {string.Join(", ", ops)} [{stopwatch.ElapsedMilliseconds} ms, {gcBefore} -> {GcCounts()}]");
                    if (!matches)
                    {
                        Verify.Fail($"live, levels {levels}, round {round}: the view differs from a fresh view.\n  expected {expected}\n  actual   {actual}");
                    }

                    // A later restore must not undo the match.
                    RunOnUIThread.Execute(() => matches = fixture.Matches(out expected, out actual));
                    if (!matches)
                    {
                        Verify.Fail($"live, levels {levels}, round {round}: the view changed after it matched.\n  expected {expected}\n  actual   {actual}");
                    }
                }

                CollectGarbageAndWaitForIdle();
                RunOnUIThread.Execute(() => fixture.VerifyMatchesFresh($"live, levels {levels}, settled", isNewOracle: true));
            }
            CollectGarbageAndWaitForIdle();
        }

        #endregion

        #region Re-entrancy

        [TestMethod]
        [TestProperty("Description", "Verifies a source change made by a handler of the view's Reset is applied once the Reset unwinds.")]
        public void VerifySourceChangeInResetHandlerIsApplied()
        {
            RunOnUIThread.Execute(() =>
            {
                var rows = MakeEngineRows();
                var cvs = new CollectionViewSource { Source = rows };
                cvs.SortDescriptions.Add(new SortDescription("Score", CollectionViewSortDirection.Ascending));
                var view = cvs.View;
                var added = false;
                view.VectorChanged += (sender, args) =>
                {
                    if (args.CollectionChange == CollectionChange.Reset && !added)
                    {
                        added = true;
                        rows.Add(new EngineRow(99, "Zed", -1, "X"));
                    }
                };

                ((ICollectionViewShaping)view).Refresh();

                Verify.IsTrue(added, "Precondition: the Reset handler ran.");
                Verify.AreEqual(rows.Count, view.Count, "The row added during the Reset is in the view.");
                Verify.AreEqual("Zed", ((EngineRow)view[0]).Name, "It is at its sorted place.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a SortDescriptions change and a Refresh made by a handler of the view's change are applied, not dropped.")]
        public void VerifyRuleChangeInChangeHandlerIsApplied()
        {
            RunOnUIThread.Execute(() =>
            {
                var rows = MakeEngineRows();
                var cvs = new CollectionViewSource { Source = rows };
                cvs.SortDescriptions.Add(new SortDescription("Score", CollectionViewSortDirection.Ascending));
                var view = cvs.View;
                var shaping = (ICollectionViewShaping)view;
                var handled = 0;
                view.VectorChanged += (sender, args) =>
                {
                    if (handled++ == 0)
                    {
                        shaping.SortDescriptions[0] = new SortDescription("Score", CollectionViewSortDirection.Descending);
                    }
                };

                rows.Add(new EngineRow(50, "Mid", 25, "X"));

                Verify.IsGreaterThan(handled, 1, "The view changed again after the handler changed its sort.");
                Verify.AreEqual(string.Join(" ", rows.OrderByDescending(r => r.Score).ThenBy(r => rows.IndexOf(r)).Select(r => r.Name)), EngineNames(view),
                    "The rows follow the SortDescriptions the handler set.");

                var refreshed = false;
                NotifyOnce(view, () =>
                {
                    refreshed = true;
                    rows[0].Score = 1000;
                    shaping.Refresh();
                });
                rows.Add(new EngineRow(51, "Low", 0, "Y"));
                Verify.IsTrue(refreshed, "Precondition: the handler edited a row and refreshed.");
                Verify.AreEqual(rows[0].Name, ((EngineRow)view[0]).Name, "The Refresh the handler asked for read the edit.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a rule change made from inside a Filter callback is applied once the recompute that runs the filter finishes.")]
        public void VerifyRuleChangeInsideFilterIsApplied()
        {
            RunOnUIThread.Execute(() =>
            {
                var rows = MakeEngineRows();
                var cvs = new CollectionViewSource { Source = rows };
                var view = cvs.View;
                var shaping = (ICollectionViewShaping)view;
                var changed = false;
                shaping.Filter = new CollectionViewFilter(item =>
                {
                    if (!changed)
                    {
                        changed = true;
                        shaping.SortDescriptions.Add(new SortDescription("Name", CollectionViewSortDirection.Descending));
                    }
                    return true;
                });

                Verify.IsTrue(changed, "Precondition: the filter changed the sort.");
                Verify.AreEqual(string.Join(" ", rows.OrderByDescending(r => r.Name, StringComparer.CurrentCulture).Select(r => r.Name)), EngineNames(view),
                    "The sort set from the filter is applied.");
            });
        }

        #endregion

        #region Incremental loading, lifetime

        [TestMethod]
        [TestProperty("Description", "Verifies a shaped view forwards HasMoreItems and LoadMoreItemsAsync to an ISupportIncrementalLoading source, and the loaded items are placed by its rules.")]
        public void VerifyShapedViewForwardsIncrementalLoading()
        {
            RunOnUIThread.Execute(() =>
            {
                var rows = new IncrementalEngineRows(MakeEngineRows());
                var cvs = new CollectionViewSource { Source = rows };
                var view = cvs.View;
                Verify.IsTrue(view.HasMoreItems, "Precondition: the unshaped view forwards HasMoreItems.");

                cvs.SortDescriptions.Add(new SortDescription("Score", CollectionViewSortDirection.Descending));
                Verify.IsTrue(view.HasMoreItems, "The shaped view still forwards HasMoreItems.");

                view.LoadMoreItemsAsync(2);
                Verify.AreEqual(1, rows.LoadCount, "The shaped view forwarded LoadMoreItemsAsync.");
                Verify.AreEqual(rows.Count, view.Count, "The loaded items are in the view.");
                Verify.AreEqual(string.Join(" ", rows.OrderByDescending(r => r.Score).Select(r => r.Name)), EngineNames(view), "They are placed by the sort.");

                rows.CanLoad = false;
                Verify.IsFalse(view.HasMoreItems, "HasMoreItems follows the source.");
            });
            CollectGarbageAndWaitForIdle();
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a View the app keeps alone does not keep its CollectionViewSource alive, and once it is collected the view's Filter wrapper accepts every item, as WPF's FilterStub does, while the view keeps its sort.")]
        public void VerifyFilterEventEndsWhenOnlyViewIsHeld()
        {
            var tracked = new Dictionary<string, WeakReference>();
            ObservableCollection<EngineRow> rows = null;
            ICollectionView view = null;
            RunOnUIThread.Execute(() =>
            {
                rows = MakeEngineRows();
                view = CreateViewWithFilterEvent(rows, tracked);
                Verify.AreEqual(rows.Count(r => r.Score >= 20), view.Count, "Precondition: the event filters.");
                Verify.IsNotNull(((ICollectionViewShaping)view).Filter, "Precondition: the view's Filter is the event's wrapper.");
            });

            TableViewLifetimeTestHelpers.AssertCollected(tracked);

            RunOnUIThread.Execute(() =>
            {
                rows.Add(new EngineRow(70, "Low", 1, "X"));
                ((ICollectionViewShaping)view).Refresh();
                Verify.AreEqual(rows.Count, view.Count, "Without the CollectionViewSource, the view accepts every item.");
                Verify.AreEqual(string.Join(" ", rows.OrderBy(r => r.Name, StringComparer.CurrentCulture).Select(r => r.Name)), EngineNames(view), "It keeps its sort.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies live shaping does not keep items, their owner and the CollectionViewSource alive: its listeners are visible to the GC.")]
        public void VerifyLiveShapingDoesNotLeakItemOwner()
        {
            var tracked = new Dictionary<string, WeakReference>();
            RunOnUIThread.Execute(() => CreateLiveOwner(tracked));
            TableViewLifetimeTestHelpers.AssertCollected(tracked);
        }

        [MethodImpl(MethodImplOptions.NoInlining)]
        private static ICollectionView CreateViewWithFilterEvent(ObservableCollection<EngineRow> rows, Dictionary<string, WeakReference> tracked)
        {
            var cvs = new CollectionViewSource { Source = rows };
            cvs.SortDescriptions.Add(new SortDescription("Name", CollectionViewSortDirection.Ascending));
            cvs.Filter += (sender, args) => args.Accepted = ((EngineRow)args.Item).Score >= 20;
            tracked["CollectionViewSource"] = new WeakReference(cvs);
            return cvs.View;
        }

        [MethodImpl(MethodImplOptions.NoInlining)]
        private static void CreateLiveOwner(Dictionary<string, WeakReference> tracked)
        {
            var owner = new EngineOwner();
            owner.Rows = MakeEngineRows();
            foreach (var row in owner.Rows)
            {
                row.Owner = owner;
            }

            owner.Source = new CollectionViewSource { Source = owner.Rows, IsLiveSortingRequested = true };
            owner.Source.SortDescriptions.Add(new SortDescription("Score", CollectionViewSortDirection.Ascending));
            owner.View = owner.Source.View;
            owner.Rows[0].Score = 500;
            tracked["Owner"] = new WeakReference(owner);
            tracked["Row"] = new WeakReference(owner.Rows[1]);
        }

        #endregion

        #region Groups, currency, keys

        [TestMethod]
        [TestProperty("Description", "Verifies a computed group raises PropertyChanged for ItemCount when an item joins or leaves it, as WPF's CollectionViewGroup does.")]
        public void VerifyGroupItemCountRaisesPropertyChanged()
        {
            RunOnUIThread.Execute(() =>
            {
                var rows = MakeEngineRows();
                var cvs = new CollectionViewSource { Source = rows };
                cvs.GroupDescriptions.Add(new PropertyGroupDescription("Team"));
                var group = ((ICollectionViewGroup)cvs.View.CollectionGroups[0]).Group;
                var raised = new List<string>();
                ((INotifyPropertyChanged)group).PropertyChanged += (sender, args) => raised.Add(args.PropertyName);
                var team = (string)GroupProperty(group, "Key");
                var before = (int)GroupProperty(group, "ItemCount");

                rows.Add(new EngineRow(60, "New", 5, team));
                Verify.AreEqual("ItemCount", string.Join(",", raised), "Adding an item raises ItemCount.");
                Verify.AreEqual(before + 1, (int)GroupProperty(group, "ItemCount"));

                raised.Clear();
                rows.Remove(rows.Last());
                Verify.AreEqual("ItemCount", string.Join(",", raised), "Removing an item raises ItemCount.");
                Verify.AreEqual(before, (int)GroupProperty(group, "ItemCount"));
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies GroupDescription raises PropertyChanged, as WPF's does through INotifyPropertyChanged: PropertyName, Converter and StringComparison on a PropertyGroupDescription, and CustomSort, SortDescriptions and GroupNames on any GroupDescription; setting the same CustomSort again raises nothing and does not regroup.")]
        public void VerifyGroupDescriptionRaisesPropertyChanged()
        {
            RunOnUIThread.Execute(() =>
            {
                var description = new PropertyGroupDescription("Department");
                var raised = new List<string>();
                description.PropertyChanged += (sender, args) => raised.Add(args.PropertyName);

                description.PropertyName = "City";
                Verify.AreEqual("PropertyName", string.Join(",", raised), "Changing PropertyName from Department to City raises PropertyName.");
                Verify.AreEqual("City", description.PropertyName);

                raised.Clear();
                description.Converter = new OwnerConverter();
                description.StringComparison = CollectionViewStringComparison.OrdinalIgnoreCase;
                description.GroupNames.Add("Paris");
                Verify.AreEqual("Converter,StringComparison,GroupNames", string.Join(",", raised));

                raised.Clear();
                description.SortDescriptions.Add(new SortDescription("Name", CollectionViewSortDirection.Ascending));
                description.CustomSort = (left, right) => 0;
                Verify.AreEqual("SortDescriptions,SortDescriptions,CustomSort", string.Join(",", raised),
                    "A CustomSort replaces the SortDescriptions, and both are raised.");

                raised.Clear();
                description.SortDescriptions.Add(new SortDescription("Name", CollectionViewSortDirection.Descending));
                Verify.IsNull(description.CustomSort);
                Verify.AreEqual("CustomSort,SortDescriptions", string.Join(",", raised), "Adding a SortDescription drops the CustomSort, and both are raised.");

                var cvs = new CollectionViewSource { Source = MakeEngineRows() };
                var grouping = new PropertyGroupDescription("Name");
                cvs.GroupDescriptions.Add(grouping);
                var view = cvs.View;
                var groupingRaised = new List<string>();
                var viewChanges = new List<CollectionChange>();
                grouping.PropertyChanged += (sender, args) => groupingRaised.Add(args.PropertyName);
                view.VectorChanged += (sender, args) => viewChanges.Add(args.CollectionChange);

                grouping.CustomSort = null;
                Verify.AreEqual(0, groupingRaised.Count, "Setting a null CustomSort again raises nothing.");
                Verify.AreEqual(0, viewChanges.Count, "And does not regroup.");

                CollectionViewComparer byName = (left, right) => string.CompareOrdinal(left?.ToString(), right?.ToString());
                grouping.CustomSort = byName;
                Verify.AreEqual("CustomSort", string.Join(",", groupingRaised), "Precondition: a new CustomSort is raised.");
                Verify.IsTrue(viewChanges.Count > 0, "Precondition: and regroups.");

                groupingRaised.Clear();
                viewChanges.Clear();
                grouping.CustomSort = byName;
                Verify.AreEqual(0, groupingRaised.Count, "Setting the same CustomSort again raises nothing.");
                Verify.AreEqual(0, viewChanges.Count, "And does not regroup.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies an app's own view can follow a GroupDescription it holds through INotifyPropertyChanged, as a WPF view does, and recompute when it changes.")]
        public void VerifyFactoryViewFollowsGroupDescriptionChanges()
        {
            RunOnUIThread.Execute(() =>
            {
                var view = new AppGroupFollowingView(new object[] { "bb", "a", "ccc" }) { CanGroupValue = true };
                var cvs = new CollectionViewSource { Source = new AppShapingViewFactory(view) };
                var byLength = new PropertyGroupDescription("Length");
                cvs.GroupDescriptions.Add(byLength);
                Verify.AreEqual(1, view.GroupDescriptions.Count, "Precondition: the view holds the CollectionViewSource's group description.");
                var resets = 0;
                view.VectorChanged += (sender, args) => resets++;

                byLength.PropertyName = "Chars";
                Verify.AreEqual("PropertyName=Chars", string.Join(" ", view.Changes), "The view heard the change and reads the new value.");
                Verify.AreEqual(1, resets, "And recomputed.");

                cvs.GroupDescriptions.Clear();
                byLength.PropertyName = "Length";
                Verify.AreEqual(1, view.Changes.Count, "A description the view no longer holds is not followed.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a refresh keeps currency before the first or after the last item, as WPF does, instead of moving it to the first item.")]
        public void VerifyRefreshKeepsCurrencyBeforeFirstAndAfterLast()
        {
            RunOnUIThread.Execute(() =>
            {
                var cvs = new CollectionViewSource { Source = MakeEngineRows() };
                var view = cvs.View;
                view.MoveCurrentToPosition(-1);
                Verify.IsTrue(view.IsCurrentBeforeFirst, "Precondition: before the first item.");

                cvs.SortDescriptions.Add(new SortDescription("Score", CollectionViewSortDirection.Descending));
                Verify.IsTrue(view.IsCurrentBeforeFirst, "A sort keeps it before the first item.");
                Verify.IsNull(view.CurrentItem);

                view.MoveCurrentToPosition(view.Count);
                Verify.IsTrue(view.IsCurrentAfterLast, "Precondition: after the last item.");
                ((ICollectionViewShaping)view).Refresh();
                Verify.IsTrue(view.IsCurrentAfterLast, "A refresh keeps it after the last item.");

                view.MoveCurrentToPosition(1);
                var current = view.CurrentItem;
                cvs.SortDescriptions[0] = new SortDescription("Score", CollectionViewSortDirection.Ascending);
                Verify.AreSame(current, view.CurrentItem, "A current item is followed.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a recompute announces currency as WPF's ListCollectionView.RefreshOverride: one non-cancelable CurrentChanging before the Reset, the currency already placed when the Reset is raised, then CurrentChanged once; an item the filter drops moves currency to the first item.")]
        public void VerifyRefreshRaisesCurrencyChangeOnceAroundTheReset()
        {
            RunOnUIThread.Execute(() =>
            {
                var cvs = new CollectionViewSource { Source = MakeEngineRows() };
                var view = cvs.View;
                cvs.SortDescriptions.Add(new SortDescription("Name", CollectionViewSortDirection.Ascending)); // Ada Bo Eve Kai Lin
                Verify.IsTrue(view.MoveCurrentToPosition(2));
                Verify.AreEqual("Eve", ((EngineRow)view.CurrentItem).Name, "Precondition.");

                var log = new List<string>();
                view.CurrentChanging += (sender, args) => log.Add(args.IsCancelable ? "changing(cancelable)" : "changing");
                view.CurrentChanged += (sender, args) => log.Add("changed");
                view.VectorChanged += (sender, args) => log.Add($"{args.CollectionChange}:{((EngineRow)view.CurrentItem)?.Name}@{view.CurrentPosition}");
                ((INotifyPropertyChanged)view).PropertyChanged += (sender, args) =>
                {
                    if (args.PropertyName.StartsWith("Current") || args.PropertyName.StartsWith("IsCurrent"))
                    {
                        log.Add(args.PropertyName);
                    }
                };

                cvs.SortDescriptions[0] = new SortDescription("Score", CollectionViewSortDirection.Descending); // Bo Kai Lin Eve Ada
                Verify.AreEqual("changing Reset:Eve@3 CurrentPosition changed", string.Join(" ", log), "A sort follows the item.");

                log.Clear();
                ((ICollectionViewShaping)view).Filter = item => ((EngineRow)item).Name != "Eve"; // Bo Kai Lin Ada
                Verify.AreEqual("changing Reset:Bo@0 CurrentPosition CurrentItem changed", string.Join(" ", log), "A dropped item moves currency to the first item.");

                log.Clear();
                view.MoveCurrentToPosition(-1);
                log.Clear();
                ((ICollectionViewShaping)view).Refresh();
                Verify.AreEqual("changing Reset:@-1 changed", string.Join(" ", log), "Before the first item stays there, announced once.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the items a filter hides follow the source: clearing or changing the filter after the source removed, replaced, inserted or moved items shows the source's items, and a hidden item the source removed is released.")]
        public void VerifyFilterChangesFollowSourceChangesToHiddenItems()
        {
            ObservableCollection<EngineRow> rows = null;
            CollectionViewSource cvs = null;
            WeakReference removed = null;
            RunOnUIThread.Execute(() =>
            {
                rows = MakeEngineRows(); // Kai Ada Lin Bo Eve
                cvs = new CollectionViewSource { Source = rows };
                var shaping = (ICollectionViewShaping)cvs.View;
                shaping.Filter = item => ((EngineRow)item).Score >= 30;
                Verify.AreEqual("Kai Bo", EngineNames(cvs.View));
                shaping.Filter = null;
                Verify.AreEqual("Kai Ada Lin Bo Eve", EngineNames(cvs.View), "Cleared without source changes.");

                shaping.Filter = item => ((EngineRow)item).Score >= 30;
                removed = RemoveHiddenRow(rows, "Ada");
                rows[1] = new EngineRow(6, "Lia", 20, "X"); // replaces the hidden Lin
                rows.Insert(0, new EngineRow(7, "Zoe", 5, "Z"));
                rows.Move(4, 1); // Eve
                Verify.AreEqual("Kai Bo", EngineNames(cvs.View));
                shaping.Filter = item => ((EngineRow)item).Score < 30;
                Verify.AreEqual("Zoe Eve Lia", EngineNames(cvs.View), "A changed filter shows the source's hidden items.");
                shaping.Filter = null;
                Verify.AreEqual("Zoe Eve Kai Lia Bo", EngineNames(cvs.View), "A cleared filter shows the source's items.");
                for (var i = 0; i < rows.Count; i++)
                {
                    Verify.AreSame(rows[i], cvs.View[i]);
                }
            });
            CollectGarbageAndWaitForIdle();
            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(removed.IsAlive, "The view released the hidden row the source removed.");
                GC.KeepAlive(cvs);
            });
        }

        private static WeakReference RemoveHiddenRow(ObservableCollection<EngineRow> rows, string name)
        {
            var row = rows.First(r => r.Name == name);
            rows.Remove(row);
            return new WeakReference(row);
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a filter change over a source that does not report its changes shows the source's current items.")]
        public void VerifyFilterChangeRereadsSourceWithoutChangeEvents()
        {
            RunOnUIThread.Execute(() =>
            {
                var rows = new List<EngineRow>(MakeEngineRows());
                var cvs = new CollectionViewSource { Source = rows };
                var shaping = (ICollectionViewShaping)cvs.View;
                shaping.Filter = item => ((EngineRow)item).Score >= 30;
                Verify.AreEqual("Kai Bo", EngineNames(cvs.View));
                rows[0] = new EngineRow(6, "Lia", 50, "X");
                rows[2] = new EngineRow(7, "Zoe", 60, "Z");
                shaping.Filter = null;
                Verify.AreEqual("Lia Ada Zoe Bo Eve", EngineNames(cvs.View));
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies Refresh reads a reporting source's items again, as in WPF: items the app replaced without a notification are shown, whether the filter showed or hid them.")]
        public void VerifyRefreshRereadsItemsReplacedWithoutNotification()
        {
            RunOnUIThread.Execute(() =>
            {
                var rows = new SilentlyReplaceableRows(MakeEngineRows()); // Kai Ada Lin Bo Eve
                var cvs = new CollectionViewSource { Source = rows };
                var shaping = (ICollectionViewShaping)cvs.View;
                shaping.Filter = item => ((EngineRow)item).Score >= 30;
                Verify.AreEqual("Kai Bo", EngineNames(cvs.View));
                rows.ReplaceSilently(1, new EngineRow(6, "Lia", 20, "X")); // hidden Ada
                rows.ReplaceSilently(3, new EngineRow(7, "Zoe", 60, "Z")); // shown Bo
                shaping.Refresh();
                Verify.AreEqual("Kai Zoe", EngineNames(cvs.View));
                shaping.Filter = null;
                Verify.AreEqual("Kai Lia Lin Zoe Eve", EngineNames(cvs.View));
                for (var i = 0; i < rows.Count; i++)
                {
                    Verify.AreSame(rows[i], cvs.View[i]);
                }
            });
        }

        private sealed class SilentlyReplaceableRows : ObservableCollection<EngineRow>
        {
            public SilentlyReplaceableRows(IEnumerable<EngineRow> rows) : base(rows) { }

            public void ReplaceSilently(int index, EngineRow row) => Items[index] = row;
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a source whose item read refreshes the view while a source change is applied leaves each item once, in sorted order: the refresh runs after the change.")]
        public void VerifySourceReadThatRefreshesDuringChange()
        {
            RunOnUIThread.Execute(() =>
            {
                foreach (var isGrouped in new[] { false, true })
                {
                    var rows = new ReadNotifyingRows(MakeEngineRows());
                    var cvs = new CollectionViewSource { Source = rows };
                    cvs.SortDescriptions.Add(new SortDescription("Score", CollectionViewSortDirection.Ascending));
                    if (isGrouped)
                    {
                        cvs.GroupDescriptions.Add(new PropertyGroupDescription("Team"));
                    }
                    var view = cvs.View;
                    var isRefreshed = false;
                    rows.Read = () =>
                    {
                        if (!isRefreshed)
                        {
                            isRefreshed = true;
                            ((ICollectionViewShaping)view).Refresh();
                        }
                    };
                    rows.Add(new EngineRow(6, "Zed", 25, "X"));
                    rows.Read = null;
                    Verify.IsTrue(isRefreshed, "The view read the added item.");

                    var fresh = new CollectionViewSource { Source = rows.ToList() };
                    fresh.SortDescriptions.Add(new SortDescription("Score", CollectionViewSortDirection.Ascending));
                    if (isGrouped)
                    {
                        fresh.GroupDescriptions.Add(new PropertyGroupDescription("Team"));
                    }
                    Verify.AreEqual(Describe(fresh.View), Describe(view), $"Grouped {isGrouped}: each item once, in order.");
                }
            });
        }

        // Runs Read when the view reads an item through IList (IBindableVector.GetAt).
        private sealed class ReadNotifyingRows : ObservableCollection<EngineRow>, global::System.Collections.IList
        {
            public ReadNotifyingRows(IEnumerable<EngineRow> rows) : base(rows) { }

            public Action Read { get; set; }

            object global::System.Collections.IList.this[int index]
            {
                get
                {
                    Read?.Invoke();
                    return this[index];
                }
                set => this[index] = (EngineRow)value;
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a live sort key that a Filter changes during a Refresh, after the Refresh read it, is restored: the item is moved to its place at the next live restore.")]
        public void VerifyLiveKeyChangedByFilterDuringRefreshIsRestored()
        {
            ICollectionView view = null;
            RunOnUIThread.Execute(() =>
            {
                var rows = MakeEngineRows(); // Kai Ada Lin Bo Eve
                var cvs = new CollectionViewSource { Source = rows, IsLiveSortingRequested = true };
                cvs.SortDescriptions.Add(new SortDescription("Score", CollectionViewSortDirection.Ascending));
                view = cvs.View;
                var isArmed = false;
                var shaping = (ICollectionViewShaping)view;
                shaping.Filter = item =>
                {
                    if (isArmed && ((EngineRow)item).Name == "Eve")
                    {
                        isArmed = false;
                        rows[0].Score = 50; // Kai, read before Eve
                    }
                    return true;
                };
                Verify.AreEqual("Ada Lin Eve Kai Bo", EngineNames(view), "Precondition.");
                isArmed = true;
                shaping.Refresh();
                Verify.IsFalse(isArmed, "The filter changed Kai's score during the refresh.");
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() => Verify.AreEqual("Ada Lin Eve Bo Kai", EngineNames(view), "Kai was moved by its new score."));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a getter that turns live shaping off while a live property path (Child.Score) follows a changed Child leaves the view usable: the path's listener no longer reports to the observer it removed.")]
        public void VerifyGetterTurningLiveShapingOffDuringPathChange()
        {
            RunOnUIThread.Execute(() =>
            {
                var rows = new ObservableCollection<ChildReadingRow> { new ChildReadingRow("b"), new ChildReadingRow("a") };
                var cvs = new CollectionViewSource { Source = rows, IsLiveSortingRequested = true };
                cvs.SortDescriptions.Add(new SortDescription(nameof(ChildReadingRow.Name), CollectionViewSortDirection.Ascending));
                cvs.LiveSortingProperties.Add("Child.Score");
                var view = cvs.View;
                var isTurnedOff = false;
                rows[0].ChildRead = () =>
                {
                    if (!isTurnedOff)
                    {
                        isTurnedOff = true;
                        cvs.IsLiveSortingRequested = false;
                    }
                };
                rows[0].ReplaceChild(new NotifyingChild { Score = 5 });
                Verify.IsTrue(isTurnedOff, "The path read Child again.");
                Verify.AreEqual("a b", string.Join(" ", view.Cast<ChildReadingRow>().Select(r => r.Name)));
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a Filter handler that sets Source while the view of the previous Source is created leaves View the view of the new Source, shaped by the CollectionViewSource's rules.")]
        public void VerifyFilterHandlerReplacingSourceDuringViewCreation()
        {
            RunOnUIThread.Execute(() =>
            {
                var first = MakeEngineRows();
                var second = new ObservableCollection<EngineRow> { new EngineRow(9, "Zed", 1, "X"), new EngineRow(10, "Amy", 5, "X") };
                var cvs = new CollectionViewSource();
                cvs.SortDescriptions.Add(new SortDescription("Score", CollectionViewSortDirection.Descending));
                var isArmed = true;
                cvs.Filter += (sender, args) =>
                {
                    if (isArmed)
                    {
                        isArmed = false;
                        cvs.Source = second;
                    }
                    args.Accepted = ((EngineRow)args.Item).Score != 20;
                };
                cvs.Source = first;
                Verify.IsFalse(isArmed, "Precondition: the handler set Source.");
                Verify.AreSame(second, cvs.Source);
                Verify.AreEqual("Amy Zed", EngineNames(cvs.View), "View is the new Source's, sorted.");
                second.Add(new EngineRow(11, "Lia", 3, "X"));
                second.Add(new EngineRow(12, "Hid", 20, "X"));
                Verify.AreEqual("Amy Lia Zed", EngineNames(cvs.View), "View follows the new Source with the rules and the Filter.");
                cvs.SortDescriptions[0] = new SortDescription("Score", CollectionViewSortDirection.Ascending);
                Verify.AreEqual("Zed Lia Amy", EngineNames(cvs.View), "View hears the CollectionViewSource's rule changes.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a Filter handler that clears Source during CollectionViewSource.Refresh, while nothing else holds View, ends the refresh safely with no View.")]
        public void VerifyFilterHandlerClearingSourceDuringRefresh()
        {
            RunOnUIThread.Execute(() =>
            {
                var cvs = new CollectionViewSource { Source = MakeEngineRows() };
                var isArmed = false;
                cvs.Filter += (sender, args) =>
                {
                    if (isArmed)
                    {
                        isArmed = false;
                        cvs.Source = null;
                    }
                };
                isArmed = true;
                cvs.Refresh();
                Verify.IsFalse(isArmed, "Precondition: the handler cleared Source.");
                Verify.IsNull(cvs.View);
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a view the CollectionViewSource replaced (a new Source) keeps filtering through its Filter event, as WPF's view keeps the wrapped filter: an item the event rejects stays out of it.")]
        public void VerifyReplacedViewKeepsFilterEvent()
        {
            RunOnUIThread.Execute(() =>
            {
                var rows = MakeEngineRows(); // Kai Ada Lin Bo Eve
                var cvs = new CollectionViewSource { Source = rows };
                cvs.Filter += (sender, args) => args.Accepted = ((EngineRow)args.Item).Score >= 30;
                var view = cvs.View;
                Verify.AreEqual("Kai Bo", EngineNames(view), "Precondition.");
                cvs.Source = new ObservableCollection<EngineRow>();
                Verify.AreNotSame(view, cvs.View);

                rows.Add(new EngineRow(6, "Low", 5, "X"));
                rows.Add(new EngineRow(7, "High", 50, "X"));
                Verify.AreEqual("Kai Bo High", EngineNames(view), "The replaced view still filters the items added to its source.");
                ((ICollectionViewShaping)view).Refresh();
                Verify.AreEqual("Kai Bo High", EngineNames(view), "And on a refresh.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a CurrentChanging handler that throws while a Filter change recomputes the view does not stop it: the view is recomputed, its Reset is raised, the currency is on an item, and the exception reaches the caller.")]
        public void VerifyThrowingCurrentChangingDuringRecompute()
        {
            RunOnUIThread.Execute(() =>
            {
                var cvs = new CollectionViewSource { Source = MakeEngineRows() };
                cvs.SortDescriptions.Add(new SortDescription("Name", CollectionViewSortDirection.Ascending)); // Ada Bo Eve Kai Lin
                var view = cvs.View;
                Verify.IsTrue(view.MoveCurrentToPosition(1), "Precondition: Bo is current.");
                var resets = 0;
                view.VectorChanged += (sender, args) => resets += args.CollectionChange == CollectionChange.Reset ? 1 : 0;
                var isArmed = true;
                view.CurrentChanging += (sender, args) =>
                {
                    if (isArmed)
                    {
                        isArmed = false;
                        throw new InvalidOperationException("CurrentChanging failed.");
                    }
                };

                Verify.AreNotEqual("no exception", ThrownTypeName(() => ((ICollectionViewShaping)view).Filter = item => ((EngineRow)item).Score >= 20),
                    "The handler's exception reaches the caller.");
                Verify.IsFalse(isArmed, "Precondition: the handler threw.");
                Verify.AreEqual("Bo Eve Kai Lin", EngineNames(view), "The view was recomputed.");
                Verify.AreEqual(1, resets, "Its Reset was raised.");
                Verify.AreEqual("Bo", ((EngineRow)view.CurrentItem).Name, "The currency followed its item.");
                Verify.AreEqual(0, view.CurrentPosition);
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies removing the current item, the only item of a group, moves the currency to the item now at its place (WPF: MoveCurrencyOffDeletedElement), not back to the removed item: the group goes after the item left it.")]
        public void VerifyRemovingLastItemOfCurrentGroupMovesCurrency()
        {
            RunOnUIThread.Execute(() =>
            {
                var rows = new ObservableCollection<EngineRow>
                {
                    new EngineRow(1, "A1", 1, "X"), new EngineRow(2, "B1", 2, "Y"), new EngineRow(3, "C1", 3, "Z"), new EngineRow(4, "C2", 4, "Z"),
                };
                var cvs = new CollectionViewSource { Source = rows };
                var team = new PropertyGroupDescription("Team");
                team.SortDescriptions.Add(new SortDescription("Name", CollectionViewSortDirection.Ascending));
                cvs.GroupDescriptions.Add(team);
                var view = cvs.View;
                Verify.IsTrue(view.MoveCurrentToPosition(1));
                Verify.AreEqual("B1", ((EngineRow)view.CurrentItem).Name, "Precondition.");

                rows.RemoveAt(1);
                Verify.AreEqual("A1 C1 C2", EngineNames(view));
                Verify.AreEqual(2, view.CollectionGroups.Count, "The emptied group is removed.");
                Verify.AreEqual("C1", ((EngineRow)view.CurrentItem).Name, "The currency is on the item now at the removed item's place.");
                Verify.AreEqual(1, view.CurrentPosition);
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies VectorChanged handlers of the live property lists (the CollectionViewSource's and the view's) that reach their owner do not keep it alive: the lists' handlers are visible to the GC.")]
        public void VerifyLivePropertiesHandlerDoesNotLeakOwner()
        {
            var tracked = new Dictionary<string, WeakReference>();
            RunOnUIThread.Execute(() => CreateLivePropertiesOwner(tracked));
            TableViewLifetimeTestHelpers.AssertCollected(tracked);
        }

        [MethodImpl(MethodImplOptions.NoInlining)]
        private static void CreateLivePropertiesOwner(Dictionary<string, WeakReference> tracked)
        {
            var owner = new EngineOwner { Rows = MakeEngineRows() };
            owner.Source = new CollectionViewSource { Source = owner.Rows, IsLiveSortingRequested = true };
            owner.View = owner.Source.View;
            var sourceChanges = 0;
            var viewChanges = 0;
            owner.Source.LiveSortingProperties.VectorChanged += (sender, args) => sourceChanges += owner.Rows.Count;
            ((ICollectionViewLiveShaping)owner.View).LiveFilteringProperties.VectorChanged += (sender, args) => viewChanges += owner.Rows.Count;
            owner.Source.LiveSortingProperties.Add("Score");
            ((ICollectionViewLiveShaping)owner.View).LiveFilteringProperties.Add("Score");
            Verify.IsTrue(sourceChanges > 0 && viewChanges > 0, "Precondition: both handlers ran.");
            tracked["Owner"] = new WeakReference(owner);
            tracked["Source"] = new WeakReference(owner.Source);
        }

        [TestMethod]
        [TestProperty("Description", "Verifies VectorChanged handlers of the live property lists still run after collections while their owner is alive: the owner walks them.")]
        public void VerifyLivePropertiesHandlerSurvivesCollectionWhileOwnerIsAlive()
        {
            CollectionViewSource source = null;
            ICollectionViewLiveShaping view = null;
            var counts = new int[2];

            RunOnUIThread.Execute(() =>
            {
                source = new CollectionViewSource { Source = MakeEngineRows(), IsLiveSortingRequested = true };
                view = (ICollectionViewLiveShaping)source.View;
                SubscribeLivePropertiesHandlers(source, view, counts);
            });

            TableViewLifetimeTestHelpers.CollectGarbage();

            RunOnUIThread.Execute(() =>
            {
                source.LiveSortingProperties.Add("Score");
                view.LiveFilteringProperties.Add("Score");
                Verify.IsTrue(counts[0] > 0, "The CollectionViewSource's list handler ran.");
                Verify.IsTrue(counts[1] > 0, "The view's list handler ran.");
            });
        }

        [MethodImpl(MethodImplOptions.NoInlining)]
        private static void SubscribeLivePropertiesHandlers(CollectionViewSource source, ICollectionViewLiveShaping view, int[] counts)
        {
            source.LiveSortingProperties.VectorChanged += (sender, args) => counts[0]++;
            view.LiveFilteringProperties.VectorChanged += (sender, args) => counts[1]++;
        }

        // Runs ChildRead when Child is read.
        private sealed class ChildReadingRow : INotifyPropertyChanged
        {
            private NotifyingChild _child = new NotifyingChild();

            public ChildReadingRow(string name) => Name = name;

            public string Name { get; }

            public NotifyingChild Child
            {
                get
                {
                    ChildRead?.Invoke();
                    return _child;
                }
            }

            internal Action ChildRead { get; set; }

            public event PropertyChangedEventHandler PropertyChanged;

            public void ReplaceChild(NotifyingChild child)
            {
                _child = child;
                PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(nameof(Child)));
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a Reset handler that moves the currency to an item (MoveCurrentTo) is respected, as in WPF, while one that moves it before the first item (a synchronized Selector clearing) gets the followed item back.")]
        public void VerifyResetHandlerCurrencyMoveSticks()
        {
            RunOnUIThread.Execute(() =>
            {
                var cvs = new CollectionViewSource { Source = MakeEngineRows() };
                var view = cvs.View;
                cvs.SortDescriptions.Add(new SortDescription("Name", CollectionViewSortDirection.Ascending)); // Ada Bo Eve Kai Lin
                Verify.IsTrue(view.MoveCurrentToPosition(2));
                object target = null;
                var moveToBeforeFirst = false;
                view.VectorChanged += (sender, args) =>
                {
                    if (args.CollectionChange != CollectionChange.Reset)
                    {
                        return;
                    }
                    if (moveToBeforeFirst)
                    {
                        view.MoveCurrentToPosition(-1);
                    }
                    else if (target != null)
                    {
                        view.MoveCurrentTo(target);
                    }
                };

                target = view.First(item => ((EngineRow)item).Name == "Kai");
                var log = new List<string>();
                view.CurrentChanging += (sender, args) => log.Add("changing");
                view.CurrentChanged += (sender, args) => log.Add("changed");
                cvs.SortDescriptions[0] = new SortDescription("Score", CollectionViewSortDirection.Descending); // Bo Kai Lin Eve Ada
                Verify.AreEqual("Kai", ((EngineRow)view.CurrentItem)?.Name, "The handler's MoveCurrentTo sticks.");
                Verify.AreEqual(1, view.CurrentPosition);
                // By design (VectorCollectionView::EndRefreshCurrency): the handler's move raises its own CurrentChanged inside
                // the refresh, and the refresh then raises its CurrentChanged with the final currency.
                Log.Comment($"Currency events: {string.Join(" ", log)}");
                Verify.AreEqual(2, log.Count(entry => entry == "changed"), "A respected MoveCurrentTo in a Reset handler is followed by the refresh's own CurrentChanged.");
                log.Clear();

                target = null;
                moveToBeforeFirst = true;
                cvs.SortDescriptions[0] = new SortDescription("Name", CollectionViewSortDirection.Ascending); // Ada Bo Eve Kai Lin
                Verify.AreEqual("Kai", ((EngineRow)view.CurrentItem)?.Name, "A move before the first item is undone: the view follows the item.");
                Verify.AreEqual(3, view.CurrentPosition);
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a source Replace that keeps the current item's place on a shaped view makes the replacement current, as WPF does, while an unshaped view keeps CollectionView's contract (the first item).")]
        public void VerifyReplacingTheCurrentItemInPlace()
        {
            RunOnUIThread.Execute(() =>
            {
                var rows = MakeEngineRows();
                var cvs = new CollectionViewSource { Source = rows };
                var view = cvs.View;
                cvs.SortDescriptions.Add(new SortDescription("Name", CollectionViewSortDirection.Ascending)); // Ada Bo Eve Kai Lin
                Verify.IsTrue(view.MoveCurrentToPosition(2));
                var log = new List<string>();
                view.CurrentChanging += (sender, args) => log.Add("changing");
                view.CurrentChanged += (sender, args) => log.Add("changed");

                rows[4] = new EngineRow(6, "Eva", 20, "Y"); // Eve -> Eva, same place
                Verify.AreEqual("Ada Bo Eva Kai Lin", EngineNames(view));
                Verify.AreEqual("Eva", ((EngineRow)view.CurrentItem).Name, "The replacement is current.");
                Verify.AreEqual(2, view.CurrentPosition);
                Verify.AreEqual("changing changed", string.Join(" ", log));

                var plainRows = MakeEngineRows();
                var plain = new CollectionViewSource { Source = plainRows }.View;
                Verify.IsTrue(plain.MoveCurrentToPosition(2));
                plainRows[2] = new EngineRow(6, "Max", 20, "X");
                Verify.AreEqual(0, plain.CurrentPosition, "An unshaped view moves currency to the first item, as before.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a live move keeps currency on the moved item with only CurrentPosition changing (WPF's Move), and an item that live filtering drops moves currency to the item now at its place.")]
        public void VerifyLiveMoveKeepsCurrencyOnTheItem()
        {
            ObservableCollection<EngineRow> rows = null;
            ICollectionView view = null;
            var log = new List<string>();
            RunOnUIThread.Execute(() =>
            {
                rows = MakeEngineRows();
                var cvs = new CollectionViewSource { Source = rows, IsLiveSortingRequested = true, IsLiveFilteringRequested = true };
                cvs.LiveFilteringProperties.Add("Score");
                cvs.SortDescriptions.Add(new SortDescription("Score", CollectionViewSortDirection.Ascending)); // Ada Lin Eve Kai Bo
                view = cvs.View;
                ((ICollectionViewShaping)view).Filter = item => ((EngineRow)item).Score < 100;
                Verify.IsTrue(view.MoveCurrentToPosition(1));
                Verify.AreEqual("Lin", ((EngineRow)view.CurrentItem).Name, "Precondition.");
                view.CurrentChanging += (sender, args) => log.Add("changing");
                view.CurrentChanged += (sender, args) => log.Add("changed");
                ((INotifyPropertyChanged)view).PropertyChanged += (sender, args) =>
                {
                    if (args.PropertyName == "CurrentPosition" || args.PropertyName == "CurrentItem")
                    {
                        log.Add(args.PropertyName);
                    }
                };
                rows[2].Score = 35; // Lin
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Ada Eve Kai Lin Bo", EngineNames(view));
                Verify.AreEqual("Lin", ((EngineRow)view.CurrentItem).Name, "Currency moved with the item.");
                Verify.AreEqual(3, view.CurrentPosition);
                Verify.IsFalse(log.Contains("changing") || log.Contains("changed") || log.Contains("CurrentItem"), $"Only the position changed: {string.Join(" ", log)}");
                Verify.IsTrue(log.Contains("CurrentPosition"));

                log.Clear();
                rows[2].Score = 500; // Lin leaves the view
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Ada Eve Kai Bo", EngineNames(view));
                Verify.AreEqual("Bo", ((EngineRow)view.CurrentItem).Name, "Currency is on the item now at the dropped item's place.");
                Verify.AreEqual(3, view.CurrentPosition);
                Verify.AreEqual(1, log.Count(entry => entry == "changing"));
                Verify.AreEqual(1, log.Count(entry => entry == "changed"));
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a ListView synchronized with a CollectionViewSource view keeps no selection across a sort when nothing was selected, and a TableView header sort with nothing selected selects nothing.")]
        public void VerifySortWithNothingSelectedSelectsNothing()
        {
            ListView listView = null;
            CollectionViewSource cvs = null;
            RunOnUIThread.Execute(() =>
            {
                cvs = new CollectionViewSource { Source = MakeEngineRows() };
                listView = new ListView { ItemsSource = cvs.View, Width = 300, Height = 400 };
                LoadContent(listView);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                listView.SelectedIndex = -1;
                Verify.IsTrue(cvs.View.IsCurrentBeforeFirst, "Precondition: deselecting moves currency before the first item.");
                cvs.SortDescriptions.Add(new SortDescription("Name", CollectionViewSortDirection.Ascending));
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(-1, listView.SelectedIndex, "The sort selected nothing.");
                Content = null;
            });

            TableView tableView = null;
            RunOnUIThread.Execute(() =>
            {
                EnsureTabularControlsResources();
                tableView = CreateTreeTable(MakeLiveFlat());
                LoadContent(tableView);
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => Verify.IsTrue(tableView.SortByColumn(tableView.Columns[0], SortDirection.Ascending), "Precondition: the column sorts."));
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(tableView.SelectedItem, "A header sort with nothing selected selects nothing.");
                Verify.AreEqual(-1, tableView.SelectedIndex);
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies Int64 and UInt64 sort keys compare exactly, beyond the 53 bits a double holds.")]
        public void VerifyInt64SortKeysCompareExactly()
        {
            RunOnUIThread.Execute(() =>
            {
                const long baseValue = 1L << 53;
                var rows = new ObservableCollection<EngineRow>(new[] { 1, 0, 3, 2 }.Select(i => new EngineRow(i, $"r{i}", 0, "X")
                {
                    Big = baseValue + i,
                    UBig = ulong.MaxValue - (ulong)(3 - i),
                }));
                rows.Add(new EngineRow(9, "neg", 0, "X") { Big = long.MinValue, UBig = 0 });

                var cvs = new CollectionViewSource { Source = rows };
                cvs.SortDescriptions.Add(new SortDescription("Big", CollectionViewSortDirection.Ascending));
                Verify.AreEqual("neg r0 r1 r2 r3", EngineNames(cvs.View), "Int64 keys in exact order.");

                cvs.SortDescriptions[0] = new SortDescription("UBig", CollectionViewSortDirection.Descending);
                Verify.AreEqual("r3 r2 r1 r0 neg", EngineNames(cvs.View), "UInt64 keys in exact order.");

                rows.Add(new EngineRow(10, "r1b", 0, "X") { Big = baseValue + 1, UBig = ulong.MaxValue - 2 });
                Verify.AreEqual("r3 r2 r1 r1b r0 neg", EngineNames(cvs.View), "An incremental insert places it exactly, after its equal.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies hashed group lookup matches exactly the names NamesMatch matches: each StringComparison for strings, value equality for scalars (-0 and 0 are one group, NaNs are not), and a value's type.")]
        public void VerifyGroupNamesMatchUnderEachComparison()
        {
            RunOnUIThread.Execute(() =>
            {
                string Groups(CollectionViewStringComparison comparison, params object[] names)
                {
                    var rows = new ObservableCollection<EngineRow>(names.Select((name, i) => new EngineRow(i, $"r{i}", i, "X") { Owner = name }));
                    var cvs = new CollectionViewSource { Source = rows };
                    cvs.GroupDescriptions.Add(new PropertyGroupDescription("Owner", null, comparison));
                    var before = string.Join(" ", cvs.View.CollectionGroups.Select(g => GroupProperty(((ICollectionViewGroup)g).Group, "ItemCount")));
                    rows.Add(new EngineRow(99, "late", 99, "X") { Owner = names[0] });
                    return before + " | " + string.Join(" ", cvs.View.CollectionGroups.Select(g => GroupProperty(((ICollectionViewGroup)g).Group, "ItemCount")));
                }

                var composed = "\u00e1";
                var decomposed = "a\u0301";
                Verify.AreEqual("1 1 1 1 | 2 1 1 1", Groups(CollectionViewStringComparison.Ordinal, "x", "X", composed, decomposed));
                Verify.AreEqual("2 1 1 | 3 1 1", Groups(CollectionViewStringComparison.OrdinalIgnoreCase, "x", "X", composed, decomposed));
                Verify.AreEqual("1 1 2 | 2 1 2", Groups(CollectionViewStringComparison.InvariantCulture, "x", "X", composed, decomposed));
                Verify.AreEqual("2 2 | 3 2", Groups(CollectionViewStringComparison.CurrentCultureIgnoreCase, "x", "X", composed, decomposed));
                Verify.AreEqual("2 1 1 1 1 | 3 1 1 1 1", Groups(CollectionViewStringComparison.Ordinal, 0.0, -0.0, double.NaN, double.NaN, 1, 1L),
                    "-0 joins 0; each NaN is its own group; Int32 1 and Int64 1 differ.");
                Verify.AreEqual("2 1 | 3 1", Groups(CollectionViewStringComparison.Ordinal, null, null, "1"), "Null names share a group.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies keys of different types and NaN sort in one total order (null, Boolean, numbers with NaN first, strings, then values that cannot be ordered), so a full sort and incremental inserts agree.")]
        public void VerifyMixedTypeAndNaNSortKeysHaveATotalOrder()
        {
            RunOnUIThread.Execute(() =>
            {
                var values = new object[] { "b", 3, double.NaN, null, true, "a", 1.5, new object(), 2L, false };
                var rows = new ObservableCollection<EngineRow>(values.Select((value, i) => new EngineRow(i, $"r{i}", 0, "X") { Owner = value }));
                var cvs = new CollectionViewSource { Source = rows };
                cvs.SortDescriptions.Add(new SortDescription("Owner", CollectionViewSortDirection.Ascending));
                Verify.AreEqual("r3 r9 r4 r2 r6 r8 r1 r5 r0 r7", EngineNames(cvs.View),
                    "null, false, true, NaN, 1.5, 2, 3, \"a\", \"b\", then the object.");

                rows.Insert(0, new EngineRow(10, "r10", 0, "X") { Owner = double.NaN });
                rows.Add(new EngineRow(11, "r11", 0, "X") { Owner = "aa" });
                rows.Add(new EngineRow(12, "r12", 0, "X") { Owner = 0 });
                var fresh = new CollectionViewSource { Source = rows.ToList() };
                fresh.SortDescriptions.Add(new SortDescription("Owner", CollectionViewSortDirection.Ascending));
                Verify.AreEqual(EngineNames(fresh.View), EngineNames(cvs.View), "Incremental inserts land where a full sort puts them.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a C# GroupDescription subclass groups through its overrides, with and without NamesMatch, and that adds, removes and replaces leave the view equal to a fresh view.")]
        public void VerifyCSharpGroupDescriptionMatchesFreshView()
        {
            foreach (var ignoreCase in new[] { false, true })
            {
                RunOnUIThread.Execute(() =>
                {
                    Func<GroupDescription> create = () =>
                    {
                        var description = ignoreCase ? new IgnoreCaseTeamGroupDescription() : (GroupDescription)new TeamGroupDescription();
                        description.SortDescriptions.Add(new SortDescription("Name", CollectionViewSortDirection.Ascending));
                        return description;
                    };
                    var random = new Random(77);
                    var teams = new[] { "x", "X", "y", "Y", "z" };
                    var rows = new ObservableCollection<EngineRow>(Enumerable.Range(0, 20).Select(i => new EngineRow(i, $"r{i}", random.Next(10), teams[random.Next(teams.Length)])));
                    var cvs = new CollectionViewSource { Source = rows };
                    cvs.SortDescriptions.Add(new SortDescription("Score", CollectionViewSortDirection.Ascending));
                    cvs.GroupDescriptions.Add(create());
                    Verify.IsGreaterThan(cvs.View.CollectionGroups.Count, 1, "Precondition: grouped by the subclass.");

                    for (var step = 0; step < 60; step++)
                    {
                        var row = new EngineRow(100 + step, $"n{step}", random.Next(10), teams[random.Next(teams.Length)]);
                        switch (random.Next(3))
                        {
                            case 0: rows.Insert(random.Next(rows.Count + 1), row); break;
                            case 1: rows.RemoveAt(random.Next(rows.Count)); break;
                            default: rows[random.Next(rows.Count)] = row; break;
                        }

                        var fresh = new CollectionViewSource { Source = rows.ToList() };
                        fresh.SortDescriptions.Add(new SortDescription("Score", CollectionViewSortDirection.Ascending));
                        fresh.GroupDescriptions.Add(create());
                        // An ignore-case group keeps the name its first item gave it; a fresh view may name it by another.
                        Verify.AreEqual(Describe(fresh.View).ToUpperInvariant(), Describe(cvs.View).ToUpperInvariant(), $"ignoreCase {ignoreCase}, step {step}");
                    }
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies GroupDescription.GroupNameFromItem and NamesMatch are public and call the overridables, so a view an app writes can group by any description, as in WPF.")]
        public void VerifyGroupDescriptionIsUsableByAppViews()
        {
            RunOnUIThread.Execute(() =>
            {
                var row = new EngineRow(1, "a", 3, "X");
                var property = new PropertyGroupDescription("Team");
                Verify.AreEqual("X", property.GroupNameFromItem(row, 0, string.Empty));
                Verify.IsTrue(property.NamesMatch("X", "X"));
                Verify.IsFalse(property.NamesMatch("X", "x"));
                Verify.IsTrue(new PropertyGroupDescription("Team", null, CollectionViewStringComparison.OrdinalIgnoreCase).NamesMatch("X", "x"));

                GroupDescription custom = new IgnoreCaseTeamGroupDescription();
                Verify.AreEqual("X", custom.GroupNameFromItem(row, 0, string.Empty), "The public method calls the subclass's GroupNameFromItemCore.");
                Verify.IsTrue(custom.NamesMatch("x", "X"), "The public method calls the subclass's NamesMatchCore.");
                Verify.IsTrue(new TeamGroupDescription().NamesMatch("X", "X"), "Without an override, NamesMatch is Equals.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a tick of live filtering only (no live sorting) leaves the items in place under a CustomSort whatever the tick's size, while the filter's changes apply.")]
        public void VerifyLiveFilterTickKeepsOrderWithoutLiveSorting()
        {
            foreach (var changed in new[] { 5, 1500 })
            {
                ObservableCollection<EngineRow> rows = null;
                ICollectionView view = null;
                string before = null;
                RunOnUIThread.Execute(() =>
                {
                    rows = new ObservableCollection<EngineRow>(Enumerable.Range(0, 3000).Select(i => new EngineRow(i, $"r{i}", i, "X")));
                    var cvs = new CollectionViewSource { Source = rows, IsLiveFilteringRequested = true };
                    cvs.LiveFilteringProperties.Add("Score");
                    view = cvs.View;
                    var shaping = (ICollectionViewShaping)view;
                    shaping.CustomSort = (left, right) => ((EngineRow)left).Score.CompareTo(((EngineRow)right).Score);
                    shaping.Filter = item => ((EngineRow)item).Score % 7 != 3;
                    before = EngineNames(view);
                    for (var i = 0; i < changed; i++)
                    {
                        rows[i * 2].Score = 10000 - rows[i * 2].Score * 7;
                    }
                });
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    var beforeOrder = before.Split(' ');
                    var now = new HashSet<string>(EngineNames(view).Split(' '));
                    var wasIn = new HashSet<string>(beforeOrder);
                    var kept = string.Join(" ", EngineNames(view).Split(' ').Where(wasIn.Contains));
                    Verify.AreEqual(string.Join(" ", beforeOrder.Where(now.Contains)), kept, $"{changed} changed: the items that stay keep their order.");
                    Verify.AreEqual(rows.Count(r => r.Score % 7 != 3), view.Count, $"{changed} changed: the filter applied.");
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies integer and floating-point sort keys compare exactly (2^53 + 1 sorts after 2^53 as a double), so incremental and full sorts agree.")]
        public void VerifyIntegerAndDoubleKeysCompareExactly()
        {
            RunOnUIThread.Execute(() =>
            {
                var rows = new ObservableCollection<EngineRow>
                {
                    new EngineRow(1, "big", 0, "X") { Owner = 9007199254740993L },
                    new EngineRow(2, "double", 0, "X") { Owner = 9007199254740992.0 },
                    new EngineRow(3, "small", 0, "X") { Owner = 9007199254740991L },
                };
                var cvs = new CollectionViewSource { Source = rows };
                cvs.SortDescriptions.Add(new SortDescription("Owner", CollectionViewSortDirection.Ascending));
                Verify.AreEqual("small double big", EngineNames(cvs.View));
                rows.Insert(0, new EngineRow(5, "huge", 0, "X") { Owner = ulong.MaxValue });
                rows.Insert(0, new EngineRow(6, "neg", 0, "X") { Owner = -9007199254740993L });
                rows.Insert(0, new EngineRow(7, "negd", 0, "X") { Owner = -9007199254740992.0 });
                var fresh = new CollectionViewSource { Source = rows.ToList() };
                fresh.SortDescriptions.Add(new SortDescription("Owner", CollectionViewSortDirection.Ascending));
                Verify.AreEqual(EngineNames(fresh.View), EngineNames(cvs.View), "Incremental inserts equal a fresh sort.");
                Verify.AreEqual("neg negd small double big huge", EngineNames(cvs.View));
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a shaped view forwards the source's HasMoreItems unchanged while its filter rejects every loaded item: the consumer that loads decides when to stop.")]
        public void VerifyFilteredIncrementalLoadingFollowsSourceHasMoreItems()
        {
            RunOnUIThread.Execute(() =>
            {
                var rows = new IncrementalEngineRows(MakeEngineRows());
                var cvs = new CollectionViewSource { Source = rows };
                var view = cvs.View;
                ((ICollectionViewShaping)view).Filter = item => ((EngineRow)item).Score < 100;
                var visible = view.Count;

                for (var loads = 0; loads < 15; loads++)
                {
                    view.LoadMoreItemsAsync(5);
                }

                Verify.AreEqual(15, rows.LoadCount, "Each load reached the source.");
                Verify.AreEqual(visible, view.Count, "Precondition: the filter rejected every loaded item.");
                Verify.IsTrue(rows.HasMoreItems);
                Verify.IsTrue(view.HasMoreItems, "The view reports the source's HasMoreItems.");

                rows.CanLoad = false;
                Verify.IsFalse(view.HasMoreItems, "The view follows the source when it has no more.");
            });
            CollectGarbageAndWaitForIdle();
        }

        [TestMethod]
        [TestProperty("Description", "Verifies sort and group descriptions, GroupNames and StringComparison declared in compiled XAML (XBF) load and shape the view.")]
        public void VerifyShapingDeclaredInCompiledXaml()
        {
            RunOnUIThread.Execute(() =>
            {
                var page = new MUXControlsTestApp.CollectionViewShapingMarkupPage();
                var cvs = (CollectionViewSource)page.Resources["People"];
                Verify.AreEqual(1, cvs.SortDescriptions.Count);
                Verify.AreEqual("Name", cvs.SortDescriptions[0].PropertyName);
                Verify.AreEqual(CollectionViewSortDirection.Descending, cvs.SortDescriptions[0].Direction);
                var group = (PropertyGroupDescription)cvs.GroupDescriptions[0];
                Verify.AreEqual(CollectionViewStringComparison.OrdinalIgnoreCase, group.StringComparison);
                Verify.AreEqual("Z X", string.Join(" ", group.GroupNames));

                cvs.Source = MakeEngineRows();
                Verify.AreEqual("Z X Y", string.Join(" ", cvs.View.CollectionGroups.Select(g => (string)GroupProperty(((ICollectionViewGroup)g).Group, "Key"))));
                Verify.AreEqual("Bo Lin Kai Eve Ada", EngineNames(cvs.View));
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a filtered view over a source that reports each load as one Reset (an AddRange-style collection) stays correct and forwards the source's HasMoreItems, also after the source is cleared for a new query.")]
        public void VerifyFilteredResetStyleIncrementalLoadingFollowsSource()
        {
            RunOnUIThread.Execute(() =>
            {
                var rows = new ResetIncrementalEngineRows(MakeEngineRows());
                var cvs = new CollectionViewSource { Source = rows };
                var view = cvs.View;
                Func<object, bool> filter = item => ((EngineRow)item).Score < 100;
                ((ICollectionViewShaping)view).Filter = item => filter(item);
                var visible = view.Count;

                for (var loads = 0; loads < 15; loads++)
                {
                    view.LoadMoreItemsAsync(5);
                }

                var fresh = new CollectionViewSource { Source = rows.ToList() }.View;
                ((ICollectionViewShaping)fresh).Filter = item => filter(item);
                Verify.AreEqual(visible, view.Count, "Precondition: the filter rejected every loaded item.");
                Verify.AreEqual(EngineNames(fresh), EngineNames(view), "The view equals a fresh view after the loads.");
                Verify.IsTrue(view.HasMoreItems, "The view reports the source's HasMoreItems.");

                rows.Clear();
                Verify.AreEqual(0, view.Count);
                Verify.IsTrue(view.HasMoreItems, "A cleared source still has more.");
                rows.CanLoad = false;
                Verify.IsFalse(view.HasMoreItems, "The view follows the source when it has no more.");
            });
            CollectGarbageAndWaitForIdle();
        }

        [TestMethod]
        [TestProperty("Description", "Verifies index writes through a view over a source that raises no changes (a List) fail without changing the source once the view was shaped, even with its rules removed: the view could not follow the write.")]
        public void VerifyWritesThroughViewOverNonObservableSourceFailSafely()
        {
            RunOnUIThread.Execute(() =>
            {
                var rows = MakeEngineRows().ToList();
                var cvs = new CollectionViewSource { Source = rows };
                var view = cvs.View;
                cvs.SortDescriptions.Add(new SortDescription("Score", CollectionViewSortDirection.Ascending));
                cvs.SortDescriptions.Clear();
                var before = string.Join(" ", rows.Select(row => row.Name));

                var threw = false;
                try
                {
                    view.RemoveAt(0);
                }
                catch (Exception)
                {
                    threw = true;
                }
                Verify.IsTrue(threw, "The write fails.");
                Verify.AreEqual(before, string.Join(" ", rows.Select(row => row.Name)), "The source is unchanged.");
                Verify.AreEqual(rows.Count, view.Count);
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a sparse filter (one match every few loads) keeps loading through a shaped view.")]
        public void VerifySparseFilteredIncrementalLoadingContinues()
        {
            RunOnUIThread.Execute(() =>
            {
                var rows = new IncrementalEngineRows(MakeEngineRows());
                var cvs = new CollectionViewSource { Source = rows };
                var view = cvs.View;
                var shaping = (ICollectionViewShaping)view;
                shaping.Filter = item => ((EngineRow)item).Score < 100 || ((EngineRow)item).Id % 35 == 0;
                var visible = view.Count;

                for (var loads = 0; loads < 40; loads++)
                {
                    Verify.IsTrue(view.HasMoreItems, $"Still loading after {loads} loads.");
                    view.LoadMoreItemsAsync(5);
                }
                Verify.IsGreaterThan(view.Count, visible, "The sparse matches were loaded.");
            });
            CollectGarbageAndWaitForIdle();
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a filter whose first match is many pages away (after more than ten empty pages) is reached by loading through a shaped view.")]
        public void VerifySparseFilteredIncrementalLoadingReachesLateMatch()
        {
            RunOnUIThread.Execute(() =>
            {
                var rows = new IncrementalEngineRows(MakeEngineRows());
                var cvs = new CollectionViewSource { Source = rows };
                var view = cvs.View;
                // Loaded rows get Ids from 1000, five a page: the first match is on page 16.
                ((ICollectionViewShaping)view).Filter = item => ((EngineRow)item).Score < 100 || ((EngineRow)item).Id >= 1000 + 5 * 15;
                var visible = view.Count;

                var loads = 0;
                while (view.Count == visible && view.HasMoreItems && loads < 50)
                {
                    view.LoadMoreItemsAsync(5);
                    loads++;
                }

                Verify.AreEqual(16, loads, "Loading continued until the first match.");
                Verify.AreEqual(visible + 5, view.Count, "The matching page was loaded.");
            });
            CollectGarbageAndWaitForIdle();
        }

        #endregion

        #region Lifetime of app objects, exceptions in app code

        [TestMethod]
        [TestProperty("Description", "Verifies a CustomSort, a group CustomSort, a group Converter and a GroupDescription subclass that capture their owner (a page) do not keep it alive: the view holds them through references the GC can see.")]
        public void VerifyShapingDelegatesDoNotLeakTheirOwner()
        {
            var tracked = new Dictionary<string, WeakReference>();
            RunOnUIThread.Execute(() => CreateShapingDelegateOwner(tracked));
            TableViewLifetimeTestHelpers.AssertCollected(tracked);
        }

        [MethodImpl(MethodImplOptions.NoInlining)]
        private static void CreateShapingDelegateOwner(Dictionary<string, WeakReference> tracked)
        {
            var owner = new EngineOwner();
            owner.Rows = MakeEngineRows();
            owner.Source = new CollectionViewSource { Source = owner.Rows };
            ((ICollectionViewShaping)owner.Source.View).CustomSort = (left, right) => owner.CompareScores(left, right);
            var team = new PropertyGroupDescription("Team", new OwnerConverter { Owner = owner });
            team.CustomSort = (left, right) => owner.CompareNames(left, right);
            owner.Source.GroupDescriptions.Add(team);
            owner.Source.GroupDescriptions.Add(new OwnerGroupDescription { Owner = owner });
            owner.View = owner.Source.View;
            Verify.AreEqual(3, owner.View.CollectionGroups.Count, "Precondition: grouped by the converted Team.");
            owner.Rows.Add(new EngineRow(60, "New", 25, "Y"));
            tracked["Owner"] = new WeakReference(owner);
        }

        [TestMethod]
        [TestProperty("Description", "Verifies app code that throws while the view applies a source change (Filter, CustomSort, a group Converter, GroupDescription overrides, the Filter event, a handler of a change the view or a group raises) does not reach the source's other listeners, is reported to Application.UnhandledException with its message, and leaves the view equal to a fresh view.")]
        public void VerifyThrowingAppCodeLeavesViewConsistent()
        {
            foreach (var callback in new[] { "Filter", "CustomSort", "Converter", "GroupNameFromItem", "NamesMatch", "FilterEvent", "ViewChanged", "GroupItemCount" })
            {
                foreach (var operation in new[] { "insert", "replace", "remove", "move" })
                {
                    RunOnUIThread.Execute(() =>
                    {
                        var context = $"{callback} on {operation}";
                        var thrower = new ThrowOnce();
                        var rows = new ObservableCollection<EngineRow>(Enumerable.Range(0, 12).Select(i => new EngineRow(i, $"r{i}", (i * 7) % 10, (i % 3 == 0) ? "X" : "Y")));
                        var cvs = new CollectionViewSource { Source = rows };
                        ApplyThrowingRules(cvs, callback, thrower);
                        var view = cvs.View;
                        var heard = 0;
                        rows.CollectionChanged += (sender, args) => heard++;

                        string thrown;
                        List<string> reported;
                        using (var unhandled = new UnhandledErrors())
                        {
                            thrower.IsArmed = true;
                            thrown = ThrownTypeName(() =>
                            {
                                switch (operation)
                                {
                                    case "insert": rows.Insert(2, new EngineRow(50, "New", 5, "X")); break;
                                    case "replace": rows[1] = new EngineRow(51, "Swap", 4, "X"); break;
                                    case "remove": rows.RemoveAt(4); break;
                                    default: rows.Move(0, 7); break;
                                }
                            });
                            reported = unhandled.Messages;
                        }
                        var threw = thrower.Count > 0;
                        thrower.IsArmed = false;

                        Log.Comment($"{context}: the callback {(threw ? "threw" : "did not run")}; reported: {string.Join(" | ", reported)}");
                        Verify.AreEqual("no exception", thrown, $"{context}: the failure does not reach the code that changed the source.");
                        Verify.AreEqual(1, heard, $"{context}: the source's other listeners heard the change.");
                        Verify.AreEqual(thrower.Count, reported.Count, $"{context}: each failure is reported to Application.UnhandledException.");
                        if (reported.Count > 0)
                        {
                            Verify.IsTrue(reported[0].Contains("Thrown by the test."), $"{context}: the report carries the app's message.");
                        }
                        var fresh = new CollectionViewSource { Source = rows.ToList() };
                        ApplyThrowingRules(fresh, callback, new ThrowOnce());
                        Verify.AreEqual(Describe(fresh.View), Describe(view), $"{context}: the view equals a fresh view.");
                        if (operation == "insert" || operation == "replace")
                        {
                            Verify.IsTrue(threw, $"{context}: precondition: the callback threw.");
                        }
                    });
                }
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a CustomSort that throws during a live restore leaves the view equal to a fresh view, and that a Refresh whose Filter throws throws to its caller and keeps the previous items.")]
        public void VerifyThrowingAppCodeInLiveRestoreAndRefresh()
        {
            var thrower = new ThrowOnce();
            ObservableCollection<EngineRow> rows = null;
            CollectionViewSource cvs = null;
            UnhandledErrors unhandled = null;
            RunOnUIThread.Execute(() =>
            {
                rows = MakeEngineRows();
                cvs = new CollectionViewSource { Source = rows, IsLiveSortingRequested = true };
                cvs.LiveSortingProperties.Add("Score");
                ApplyThrowingRules(cvs, "CustomSort", thrower);
                Verify.IsNotNull(cvs.View);
                unhandled = new UnhandledErrors();
                thrower.IsArmed = true;
                rows[0].Score = 1;
                rows[3].Score = 2;
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                unhandled.Dispose();
                Verify.AreEqual(1, thrower.Count, "Precondition: the comparer threw in the restore.");
                Verify.AreEqual(1, unhandled.Messages.Count, "The failed restore is reported to Application.UnhandledException.");
                var fresh = new CollectionViewSource { Source = rows.ToList() };
                ApplyThrowingRules(fresh, "CustomSort", new ThrowOnce());
                Verify.AreEqual(Describe(fresh.View), Describe(cvs.View), "The view equals a fresh view after the failed restore.");

                var shaping = (ICollectionViewShaping)cvs.View;
                var before = Describe(cvs.View);
                shaping.Filter = item =>
                {
                    thrower.Check();
                    return true;
                };
                thrower.IsArmed = true;
                Verify.AreNotEqual("no exception", ThrownTypeName(() => shaping.Refresh()), "Refresh throws the filter's exception to its caller.");
                Verify.AreEqual(before, Describe(cvs.View), "The view keeps its items.");
                rows.Add(new EngineRow(70, "Late", 0, "X"));
                fresh = new CollectionViewSource { Source = rows.ToList() };
                ApplyThrowingRules(fresh, "CustomSort", new ThrowOnce());
                Verify.AreEqual(Describe(fresh.View), Describe(cvs.View), "The next change recomputes the view.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a CustomSort that is not an order (random results), or that changes the values it compares while the view sorts, never corrupts the view: on the recompute, the live restore, a group's CustomSort and the live filter's joiners the view sorts to some order without an error, and it always holds each accepted item exactly once.")]
        public void VerifyInconsistentCustomSortKeepsViewIntact()
        {
            var random = new Random(12654);
            CollectionViewComparer randomOrder = (left, right) => random.Next(3) - 1;
            CollectionViewComparer mutatingOrder = (left, right) =>
            {
                var leftRow = (EngineRow)left;
                leftRow.Score = random.Next(50);
                return leftRow.Score.CompareTo(((EngineRow)right).Score);
            };

            foreach (var count in new[] { 2, 3, 17, 33, 64, 257, 1000 })
            {
                foreach (var mode in new[] { "random", "mutating" })
                {
                    var context = $"{mode} comparer over {count} rows";
                    var comparer = mode == "random" ? randomOrder : mutatingOrder;
                    ObservableCollection<EngineRow> rows = null;
                    CollectionViewSource sorted = null;
                    CollectionViewSource grouped = null;
                    CollectionViewSource filtered = null;
                    UnhandledErrors unhandled = null;
                    RunOnUIThread.Execute(() =>
                    {
                        rows = new ObservableCollection<EngineRow>(Enumerable.Range(0, count).Select(i => new EngineRow(i, $"r{i}", random.Next(50), (i % 4).ToString())));
                        unhandled = new UnhandledErrors();

                        sorted = new CollectionViewSource { Source = rows, IsLiveSortingRequested = true };
                        sorted.LiveSortingProperties.Add("Score");
                        var thrown = ThrownTypeName(() => ((ICollectionViewShaping)sorted.View).CustomSort = comparer);
                        Log.Comment($"{context}: setting the CustomSort: {thrown}; reported: {unhandled.Messages.Count}");
                        VerifyHoldsEachRowOnce(sorted.View, rows, true, $"{context}, recompute");
                        // Not an error, as in WPF.
                        Verify.AreEqual("no exception", thrown, $"{context}: the view keeps the order an inconsistent comparer gives.");

                        grouped = new CollectionViewSource { Source = rows };
                        var team = new PropertyGroupDescription("Team") { CustomSort = randomOrder };
                        Log.Comment($"{context}: grouping with a random group order: {ThrownTypeName(() => grouped.GroupDescriptions.Add(team))}");
                        VerifyHoldsEachRowOnce(grouped.View, rows, true, $"{context}, group order");

                        filtered = new CollectionViewSource { Source = rows, IsLiveFilteringRequested = true };
                        filtered.LiveFilteringProperties.Add("Score");
                        var filteredShaping = (ICollectionViewShaping)filtered.View;
                        Log.Comment($"{context}: filtering: {ThrownTypeName(() => { filteredShaping.Filter = item => ((EngineRow)item).Score >= 25; filteredShaping.CustomSort = randomOrder; })}");

                        // Live restores: the sorted view re-sorts the edited rows, the filtered view takes the rows that
                        // now pass among the kept ones (joiners).
                        foreach (var row in rows.Where((row, index) => index % 3 == 0).ToList())
                        {
                            row.Score = 25 + random.Next(25);
                        }
                    });
                    IdleSynchronizer.Wait();
                    RunOnUIThread.Execute(() =>
                    {
                        unhandled.Dispose();
                        Log.Comment($"{context}: reported after the live restores: {unhandled.Messages.Count}");
                        VerifyHoldsEachRowOnce(sorted.View, rows, true, $"{context}, live sort");
                        VerifyHoldsEachRowOnce(grouped.View, rows, true, $"{context}, live group order");
                        VerifyHoldsEachRowOnce(filtered.View, rows, false, $"{context}, live filter");
                    });
                }
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a CustomSort that writes the live sort key it compares does not restore the view at every dispatcher turn: as in WPF, the changes a restore's own app code makes queue no other restore.")]
        public void VerifyLiveRestoreDoesNotRequeueItsOwnChanges()
        {
            ObservableCollection<EngineRow> rows = null;
            var compares = 0;
            var comparesAfterRestore = 0;
            RunOnUIThread.Execute(() =>
            {
                rows = new ObservableCollection<EngineRow>(Enumerable.Range(0, 20).Select(i => new EngineRow(i, $"r{i}", i, "X")));
                var cvs = new CollectionViewSource { Source = rows, IsLiveSortingRequested = true };
                cvs.LiveSortingProperties.Add("Score");
                var isWriting = false;
                ((ICollectionViewShaping)cvs.View).CustomSort = (left, right) =>
                {
                    compares++;
                    var leftRow = (EngineRow)left;
                    if (isWriting)
                    {
                        leftRow.Score = leftRow.Score % 2 == 0 ? leftRow.Score + 1 : leftRow.Score - 1;
                    }
                    return leftRow.Score.CompareTo(((EngineRow)right).Score);
                };
                isWriting = true;
                compares = 0;
                rows[0].Score = 100;
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                Verify.IsGreaterThan(compares, 0, "Precondition: the restore ran the comparer.");
                comparesAfterRestore = compares;
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() => Verify.AreEqual(comparesAfterRestore, compares, "No other restore runs for the keys the comparer wrote."));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a CustomSort that never returns 0 (a > b ? 1 : -1, a common app comparer) sorts rows with duplicate keys without an error, on the recompute and on a live restore.")]
        public void VerifyCustomSortThatNeverReturnsZeroSortsDuplicateKeys()
        {
            ObservableCollection<EngineRow> rows = null;
            ICollectionView view = null;
            UnhandledErrors unhandled = null;
            RunOnUIThread.Execute(() =>
            {
                rows = new ObservableCollection<EngineRow>(Enumerable.Range(0, 40).Select(i => new EngineRow(i, $"r{i}", (i * 7) % 5, "X")));
                var cvs = new CollectionViewSource { Source = rows, IsLiveSortingRequested = true };
                cvs.LiveSortingProperties.Add("Score");
                view = cvs.View;
                unhandled = new UnhandledErrors();
                Verify.AreEqual("no exception", ThrownTypeName(() => ((ICollectionViewShaping)view).CustomSort =
                    (left, right) => ((EngineRow)left).Score > ((EngineRow)right).Score ? 1 : -1));
                VerifyHoldsEachRowOnce(view, rows, true, "recompute");
                var scores = view.Select(item => ((EngineRow)item).Score).ToList();
                Verify.IsTrue(scores.SequenceEqual(scores.OrderBy(score => score)), $"The recompute sorts by Score: {string.Join(" ", scores)}");

                rows[3].Score = 4;
                rows[17].Score = 0;
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                unhandled.Dispose();
                Verify.AreEqual(0, unhandled.Messages.Count, $"Nothing is reported: {string.Join(" | ", unhandled.Messages)}");
                VerifyHoldsEachRowOnce(view, rows, true, "live restore");
                var scores = view.Select(item => ((EngineRow)item).Score).ToList();
                Verify.IsTrue(scores.SequenceEqual(scores.OrderBy(score => score)), $"The live restore sorts by Score: {string.Join(" ", scores)}");
            });
        }

        // The view holds no row twice and nothing outside the source; an unfiltered view holds every row. (A filtered
        // view is not checked against the filter: the comparers edit scores, and a restore they fail keeps its output.)
        private static void VerifyHoldsEachRowOnce(ICollectionView view, IList<EngineRow> rows, bool isComplete, string context)
        {
            var held = view.Select(item => ((EngineRow)item).Id).ToList();
            Verify.AreEqual(held.Count, held.Distinct().Count(), $"{context}: no row is held twice.");
            Verify.IsTrue(held.All(id => rows.Any(row => row.Id == id)), $"{context}: every held row is in the source.");
            if (isComplete)
            {
                Verify.AreEqual(rows.Count, held.Count, $"{context}: every row is held.");
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a handler that refreshes the view on each of its changes ends after a bounded number of recomputes, without an exception reaching the source.")]
        public void VerifyEndlessRefreshFromHandlerIsBounded()
        {
            RunOnUIThread.Execute(() =>
            {
                var rows = MakeEngineRows();
                var cvs = new CollectionViewSource { Source = rows };
                cvs.SortDescriptions.Add(new SortDescription("Score", CollectionViewSortDirection.Ascending));
                var view = cvs.View;
                var resets = 0;
                view.VectorChanged += (sender, args) =>
                {
                    if (args.CollectionChange == CollectionChange.Reset)
                    {
                        resets++;
                    }
                    ((ICollectionViewShaping)view).Refresh();
                };

                using (var unhandled = new UnhandledErrors())
                {
                    Verify.AreEqual("no exception", ThrownTypeName(() => rows.Add(new EngineRow(60, "New", 25, "X"))));
                    Log.Comment($"Resets: {resets}; reported: {string.Join(" | ", unhandled.Messages)}");
                    Verify.AreEqual(1, unhandled.Messages.Count, "The endless recompute is reported to Application.UnhandledException.");
                }
                Verify.IsLessThanOrEqual(resets, 10, "The recomputes stop.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a view's Filter stays with that view when the CollectionViewSource replaces it, as in WPF, so a later IsSourceGrouped does not throw.")]
        public void VerifyViewFilterStaysWithItsView()
        {
            RunOnUIThread.Execute(() =>
            {
                var cvs = new CollectionViewSource { Source = MakeEngineRows() };
                var first = (ICollectionViewShaping)cvs.View;
                first.Filter = item => ((EngineRow)item).Score >= 20;
                cvs.Source = MakeEngineRows();
                Verify.IsNotNull(first.Filter, "The replaced view keeps its Filter.");
                Verify.IsNull(((ICollectionViewShaping)cvs.View).Filter, "The new view does not take it.");
                Verify.AreEqual(5, cvs.View.Count);

                var grouped = new CollectionViewSource { Source = new List<List<object>> { new List<object> { "a", "b" } } };
                ((ICollectionViewShaping)grouped.View).Filter = item => true;
                Verify.AreEqual("no exception", ThrownTypeName(() => grouped.IsSourceGrouped = true), "IsSourceGrouped after a view Filter does not throw.");
                Verify.AreEqual(1, grouped.View.CollectionGroups.Count);
            });
        }

        private static void ApplyThrowingRules(CollectionViewSource cvs, string callback, ThrowOnce thrower)
        {
            var shaping = (ICollectionViewShaping)cvs.View;
            switch (callback)
            {
                case "Filter":
                    cvs.SortDescriptions.Add(new SortDescription("Score", CollectionViewSortDirection.Ascending));
                    shaping.Filter = item =>
                    {
                        thrower.Check();
                        return ((EngineRow)item).Score != 9;
                    };
                    break;
                case "CustomSort":
                    shaping.CustomSort = (left, right) =>
                    {
                        thrower.Check();
                        return ((EngineRow)left).Score.CompareTo(((EngineRow)right).Score);
                    };
                    break;
                case "Converter":
                    cvs.SortDescriptions.Add(new SortDescription("Score", CollectionViewSortDirection.Ascending));
                    cvs.GroupDescriptions.Add(new PropertyGroupDescription("Team", new ThrowingConverter { Thrower = thrower }));
                    break;
                case "GroupNameFromItem":
                case "NamesMatch":
                    cvs.SortDescriptions.Add(new SortDescription("Score", CollectionViewSortDirection.Ascending));
                    cvs.GroupDescriptions.Add(new ThrowingGroupDescription { Thrower = thrower, ThrowsInNamesMatch = callback == "NamesMatch" });
                    break;
                case "FilterEvent":
                    cvs.Filter += (sender, args) =>
                    {
                        thrower.Check();
                        args.Accepted = ((EngineRow)args.Item).Score != 9;
                    };
                    cvs.SortDescriptions.Add(new SortDescription("Score", CollectionViewSortDirection.Ascending));
                    break;
                case "ViewChanged":
                    cvs.SortDescriptions.Add(new SortDescription("Score", CollectionViewSortDirection.Ascending));
                    cvs.View.VectorChanged += (sender, args) => thrower.Check();
                    break;
                case "GroupItemCount":
                    cvs.SortDescriptions.Add(new SortDescription("Score", CollectionViewSortDirection.Ascending));
                    cvs.GroupDescriptions.Add(new PropertyGroupDescription("Team"));
                    foreach (ICollectionViewGroup group in cvs.View.CollectionGroups)
                    {
                        ((INotifyPropertyChanged)group.Group).PropertyChanged += (sender, args) => thrower.Check();
                    }
                    break;
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a CurrentChanged handler that refreshes the view on each recompute stops after the recompute limit with InvalidOperationException, and one that refreshes once recomputes once more without an error.")]
        public void VerifyCurrentChangedRefreshIsBounded()
        {
            RunOnUIThread.Execute(() =>
            {
                var cvs = new CollectionViewSource { Source = MakeEngineRows() };
                cvs.SortDescriptions.Add(new SortDescription("Score", CollectionViewSortDirection.Ascending));
                var view = cvs.View;
                var shaping = (ICollectionViewShaping)view;
                var refreshes = 0;
                var isEndless = true;
                view.CurrentChanged += (sender, args) =>
                {
                    if (isEndless || refreshes == 0)
                    {
                        refreshes++;
                        shaping.Refresh();
                    }
                };

                Verify.AreEqual("InvalidOperationException", ThrownTypeName(() => shaping.Refresh()), "A handler that always refreshes is stopped.");
                Verify.IsLessThanOrEqual(refreshes, 10, "The recomputes stop.");
                Verify.AreEqual("Ada Lin Eve Kai Bo", EngineNames(view), "The view keeps its sorted items.");

                isEndless = false;
                refreshes = 0;
                Verify.AreEqual("no exception", ThrownTypeName(() => shaping.Refresh()), "A handler that refreshes once is not stopped.");
                Verify.AreEqual(1, refreshes, "It refreshed once.");
                Verify.AreEqual("Ada Lin Eve Kai Bo", EngineNames(view), "The view is sorted.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a descriptor collection tells its view of a change before the app's VectorChanged handlers: a handler of SortDescriptions.Clear() sees the view in source order, so RemoveAt(0) removes the item it sees first, and a handler that throws does not stop the view from sorting.")]
        public void VerifyDescriptionHandlersSeeTheReshapedView()
        {
            RunOnUIThread.Execute(() =>
            {
                var z = new EngineRow(1, "z", 0, "X");
                var a = new EngineRow(2, "a", 0, "X");
                var rows = new ObservableCollection<EngineRow> { z, a };
                var view = new CollectionViewSource { Source = rows }.View;
                var shaping = (ICollectionViewShaping)view;
                shaping.SortDescriptions.Add(new SortDescription("Name", CollectionViewSortDirection.Ascending));
                Verify.AreEqual("a z", EngineNames(view), "Precondition: sorted by Name.");

                object seenFirst = null;
                shaping.SortDescriptions.VectorChanged += (sender, args) =>
                {
                    if (seenFirst == null && shaping.SortDescriptions.Count == 0)
                    {
                        seenFirst = view[0];
                        view.RemoveAt(0);
                    }
                };
                shaping.SortDescriptions.Clear();
                Verify.AreSame(z, seenFirst, "The handler sees the view in source order.");
                Verify.IsFalse(rows.Contains((EngineRow)seenFirst), "RemoveAt(0) removed the item the handler saw at 0.");
                Verify.AreEqual("a", EngineNames(view), "The view follows the source.");

                var sorted = new CollectionViewSource { Source = MakeEngineRows() }.View;
                var sortedShaping = (ICollectionViewShaping)sorted;
                var thrower = new ThrowOnce { IsArmed = true };
                sortedShaping.SortDescriptions.VectorChanged += (sender, args) => thrower.Check();
                Verify.AreEqual("InvalidOperationException", ThrownTypeName(() => sortedShaping.SortDescriptions.Add(new SortDescription("Score", CollectionViewSortDirection.Ascending))),
                    "The handler's exception reaches the caller.");
                Verify.AreEqual(1, thrower.Count, "Precondition: the handler threw.");
                Verify.AreEqual("Ada Lin Eve Kai Bo", EngineNames(sorted), "The view sorted anyway.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies grouping that starts while a PropertyChanged(CollectionGroups) or VectorChanged handler of the view throws still finishes: the view raises its Reset and CurrentChanged, is grouped, and the exception reaches the caller.")]
        public void VerifyGroupingFinishesWhenViewHandlerThrows()
        {
            RunOnUIThread.Execute(() =>
            {
                foreach (var handler in new[] { "CollectionGroups", "VectorChanged" })
                {
                    var cvs = new CollectionViewSource { Source = MakeEngineRows() };
                    cvs.SortDescriptions.Add(new SortDescription("Score", CollectionViewSortDirection.Ascending));
                    var view = cvs.View;
                    var thrower = new ThrowOnce();
                    var resets = 0;
                    var currentChanged = 0;
                    ((INotifyPropertyChanged)view).PropertyChanged += (sender, args) =>
                    {
                        if (handler == "CollectionGroups" && args.PropertyName == "CollectionGroups")
                        {
                            thrower.Check();
                        }
                    };
                    view.VectorChanged += (sender, args) =>
                    {
                        if (args.CollectionChange == CollectionChange.Reset)
                        {
                            resets++;
                        }
                        if (handler == "VectorChanged")
                        {
                            thrower.Check();
                        }
                    };
                    view.CurrentChanged += (sender, args) => currentChanged++;

                    thrower.IsArmed = true;
                    Verify.AreEqual("InvalidOperationException", ThrownTypeName(() => cvs.GroupDescriptions.Add(new PropertyGroupDescription("Team"))),
                        $"{handler}: the handler's exception reaches the caller.");
                    Verify.AreEqual(1, thrower.Count, $"{handler}: precondition: the handler threw.");
                    Verify.AreEqual(1, resets, $"{handler}: the view raised its Reset.");
                    Verify.AreEqual(1, currentChanged, $"{handler}: the view raised CurrentChanged.");
                    Verify.AreEqual(3, view.CollectionGroups.Count, $"{handler}: the view is grouped.");
                    Verify.AreEqual("Ada Eve Lin Kai Bo", EngineNames(view), $"{handler}: the view presents the grouped items.");
                }
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a shaped view places its currency even when a handler throws: a source Replace of the current item whose VectorChanged handler throws makes the replacement current, and a live filter removing the current last row whose CurrentPosition handler throws moves CurrentItem with CurrentPosition.")]
        public void VerifyShapedCurrencyIsPlacedWhenHandlersThrow()
        {
            RunOnUIThread.Execute(() =>
            {
                var rows = MakeEngineRows();
                var cvs = new CollectionViewSource { Source = rows };
                cvs.SortDescriptions.Add(new SortDescription("Score", CollectionViewSortDirection.Ascending));
                var view = cvs.View;
                Verify.IsTrue(view.MoveCurrentToPosition(3), "Precondition: Kai is current.");
                var thrower = new ThrowOnce();
                view.VectorChanged += (sender, args) => thrower.Check();
                var replacement = new EngineRow(6, "Max", 30, "X");
                using (var unhandled = new UnhandledErrors())
                {
                    thrower.IsArmed = true;
                    rows[0] = replacement;
                    Verify.AreEqual(1, thrower.Count, "Precondition: the VectorChanged handler threw.");
                    Verify.AreEqual(1, unhandled.Messages.Count, "The failure is reported.");
                }
                Verify.AreEqual("Ada Lin Eve Max Bo", EngineNames(view), "Precondition: the replacement took Kai's place.");
                Verify.AreSame(replacement, view.CurrentItem, "The replacement is current.");
                Verify.AreEqual(3, view.CurrentPosition, "At Kai's place.");
            });

            ObservableCollection<EngineRow> liveRows = null;
            ICollectionView liveView = null;
            var positionThrower = new ThrowOnce();
            UnhandledErrors liveUnhandled = null;
            RunOnUIThread.Execute(() =>
            {
                liveRows = MakeEngineRows();
                var cvs = new CollectionViewSource { Source = liveRows, IsLiveFilteringRequested = true };
                cvs.LiveFilteringProperties.Add("Team");
                cvs.SortDescriptions.Add(new SortDescription("Score", CollectionViewSortDirection.Ascending));
                cvs.Filter += (sender, args) => args.Accepted = ((EngineRow)args.Item).Team != "Q";
                liveView = cvs.View;
                Verify.IsTrue(liveView.MoveCurrentToLast(), "Precondition: Bo is current.");
                var removed = (EngineRow)liveView.CurrentItem;
                ((INotifyPropertyChanged)liveView).PropertyChanged += (sender, args) =>
                {
                    if (args.PropertyName == "CurrentPosition")
                    {
                        positionThrower.Check();
                    }
                };
                liveUnhandled = new UnhandledErrors();
                positionThrower.IsArmed = true;
                removed.Team = "Q";
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                liveUnhandled.Dispose();
                Verify.AreEqual(1, positionThrower.Count, "Precondition: the CurrentPosition handler threw in the live restore.");
                Verify.AreEqual("Ada Lin Eve Kai", EngineNames(liveView), "Precondition: the live filter removed the current row.");
                Verify.AreEqual(3, liveView.CurrentPosition, "Currency moved to the last row.");
                Verify.AreSame(liveView[3], liveView.CurrentItem, "CurrentItem is the row at CurrentPosition.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a factory whose CreateView sets the CollectionViewSource's Source publishes the new Source's view, and later rules reach that view, not the factory's.")]
        public void VerifyFactoryCreateViewThatSetsSourceIsSuperseded()
        {
            RunOnUIThread.Execute(() =>
            {
                var factory = new AppShapingViewFactory(new object[] { "bb", "a", "ccc" });
                var rows = MakeEngineRows();
                var cvs = new CollectionViewSource();
                var isSourceSet = false;
                factory.CreatingView = () =>
                {
                    isSourceSet = true;
                    cvs.Source = rows;
                };
                cvs.Source = factory;
                var view = cvs.View;
                Verify.IsTrue(isSourceSet, "Precondition: CreateView set the Source.");
                Verify.IsNotNull(view, "A view is published.");
                Verify.IsFalse(view == factory.View, "It is the new Source's view.");

                cvs.SortDescriptions.Add(new SortDescription("Score", CollectionViewSortDirection.Ascending));
                Verify.AreEqual("Ada Lin Eve Kai Bo", EngineNames(cvs.View), "A rule reaches the published view.");
                Verify.AreEqual(0, factory.ShapingView.SortDescriptions.Count, "Not the factory's view.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a handler of an app view's LiveSortingProperties that removes a property from the CollectionViewSource's list while it is copied does not fail the copy: the view is published with the list as it is then.")]
        public void VerifyLivePropertiesShrunkWhileCopiedAreCopied()
        {
            RunOnUIThread.Execute(() =>
            {
                var view = new AppLiveShapingView(new object[] { "bb", "a" }, canChangeLiveSorting: true, canChangeLiveFiltering: false, canChangeLiveGrouping: false);
                var cvs = new CollectionViewSource { IsLiveSortingRequested = true };
                cvs.LiveSortingProperties.Add("Length");
                cvs.LiveSortingProperties.Add("Chars");
                var isArmed = true;
                view.LiveSortingProperties.VectorChanged += (sender, args) =>
                {
                    if (isArmed && args.CollectionChange == CollectionChange.ItemInserted)
                    {
                        isArmed = false;
                        cvs.LiveSortingProperties.RemoveAt(1);
                    }
                };

                var factory = new AppShapingViewFactory(view);
                Verify.AreEqual("no exception", ThrownTypeName(() => cvs.Source = factory), "The copy does not fail.");
                Verify.IsFalse(isArmed, "Precondition: the handler shrank the list.");
                Verify.AreSame(view, cvs.View, "The view is published.");
                Verify.AreEqual("Length", string.Join(" ", view.LiveSortingProperties), "With the list as it is now.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a Filter handler whose add throws (the view cannot filter, or filtering with it throws) is removed again, as the caller gets no token to remove it: the view does not filter with it later.")]
        public void VerifyFilterHandlerWhoseAddThrowsIsRemoved()
        {
            RunOnUIThread.Execute(() =>
            {
                var factory = new AppShapingViewFactory(new object[] { "bb", "a", "ccc" });
                factory.ShapingView.CanFilterValue = false;
                var cvs = new CollectionViewSource { Source = factory };
                var calls = 0;
                Verify.AreEqual("InvalidOperationException", ThrownTypeName(() => cvs.Filter += (sender, args) =>
                {
                    calls++;
                    args.Accepted = ((string)args.Item).Length > 1;
                }), "A filter the view cannot apply throws.");
                factory.ShapingView.CanFilterValue = true;
                cvs.Refresh();
                Verify.IsNull(factory.ShapingView.Filter, "Once the view can filter, it gets no Filter: the handler was removed.");
                Verify.AreEqual("bb a ccc", string.Join(" ", factory.ShapingView), "The view does not filter.");
                Verify.AreEqual(0, calls, "The handler never ran.");

                var rows = MakeEngineRows();
                var listCvs = new CollectionViewSource { Source = rows };
                var view = listCvs.View;
                var thrower = new ThrowOnce { IsArmed = true };
                var filterCalls = 0;
                Verify.AreEqual("InvalidOperationException", ThrownTypeName(() => listCvs.Filter += (sender, args) =>
                {
                    filterCalls++;
                    thrower.Check();
                }), "A handler that throws while the view filters throws from the add.");
                Verify.AreEqual(1, thrower.Count, "Precondition: the handler threw.");
                filterCalls = 0;
                rows.Add(new EngineRow(6, "New", 50, "X"));
                Verify.AreEqual(0, filterCalls, "The handler was removed, so a source change does not run it.");
                Verify.AreEqual("Kai Ada Lin Bo Eve New", EngineNames(view), "The view does not filter.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a valid Culture a property changed callback sets while an invalid Culture is undone stays and reaches the view.")]
        public void VerifyCultureSetWhileInvalidCultureIsUndoneIsApplied()
        {
            RunOnUIThread.Execute(() =>
            {
                var cvs = new CollectionViewSource { Source = MakeEngineRows() };
                cvs.SortDescriptions.Add(new SortDescription("Name", CollectionViewSortDirection.Ascending));
                var shaping = (ICollectionViewShaping)cvs.View;
                var isArmed = true;
                cvs.RegisterPropertyChangedCallback(CollectionViewSource.CultureProperty, (sender, property) =>
                {
                    if (isArmed && string.IsNullOrEmpty(cvs.Culture))
                    {
                        isArmed = false;
                        cvs.Culture = "de-DE";
                    }
                });

                cvs.SetValue(CollectionViewSource.CultureProperty, "not a culture!");
                Verify.IsFalse(isArmed, "Precondition: the callback set a Culture while the invalid one was undone.");
                Verify.AreEqual("de-DE", cvs.Culture, "The Culture the callback set stays.");
                Verify.AreEqual("de-DE", shaping.Culture, "And reaches the view.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the view deferral a CollectionViewSource takes for a factory's view follows the view that is View when the deferral is taken: a view whose DeferRefresh sets Source leaves the new view deferred instead, and a view whose DeferRefresh closes the CollectionViewSource's last deferral while it is created is not left deferred.")]
        public void VerifyFactoryViewDeferralFollowsTheCurrentView()
        {
            RunOnUIThread.Execute(() =>
            {
                var items = new object[] { "bb", "a", "ccc" };
                var first = new AppShapingViewFactory(items);
                var second = new AppShapingViewFactory(items);
                var cvs = new CollectionViewSource { Source = first };
                Verify.AreSame(first.View, cvs.View, "Precondition: the first factory's view is View.");
                first.ShapingView.DeferringRefresh = () => cvs.Source = second;
                var deferral = cvs.DeferRefresh();
                Verify.AreSame(second.View, cvs.View, "Precondition: the first view's DeferRefresh set Source.");
                Verify.IsTrue(second.ShapingView.IsDeferred, "The view that replaced it is deferred with the CollectionViewSource.");
                Verify.IsFalse(first.ShapingView.IsDeferred, "The replaced view's deferral was closed.");
                deferral.Dispose();
                Verify.IsFalse(second.ShapingView.IsDeferred, "Closing the CollectionViewSource's deferral closes the view's.");

                var factory = new AppShapingViewFactory(items);
                var creating = new CollectionViewSource();
                IDisposable opened = null;
                factory.CreatingView = () => opened = creating.DeferRefresh();
                factory.ShapingView.DeferringRefresh = () => opened.Dispose();
                creating.Source = factory;
                Verify.AreSame(factory.View, creating.View, "The factory's view is published.");
                Verify.IsFalse(factory.ShapingView.IsDeferred, "It is not left deferred once the CollectionViewSource's deferral closed.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a Refresh a Reset handler asks for while grouping starts runs before the failure of another handler (PropertyChanged(CollectionGroups)) is returned.")]
        public void VerifyRefreshRequestedWhileGroupingStartsRunsWhenHandlerThrows()
        {
            RunOnUIThread.Execute(() =>
            {
                var cvs = new CollectionViewSource { Source = MakeEngineRows() };
                cvs.SortDescriptions.Add(new SortDescription("Score", CollectionViewSortDirection.Ascending));
                var view = cvs.View;
                var thrower = new ThrowOnce();
                var resets = 0;
                var isRefreshArmed = false;
                ((INotifyPropertyChanged)view).PropertyChanged += (sender, args) =>
                {
                    if (args.PropertyName == "CollectionGroups")
                    {
                        thrower.Check();
                    }
                };
                view.VectorChanged += (sender, args) =>
                {
                    if (args.CollectionChange == CollectionChange.Reset)
                    {
                        resets++;
                        if (isRefreshArmed)
                        {
                            isRefreshArmed = false;
                            ((ICollectionViewShaping)view).Refresh();
                        }
                    }
                };

                thrower.IsArmed = true;
                isRefreshArmed = true;
                Verify.AreEqual("InvalidOperationException", ThrownTypeName(() => cvs.GroupDescriptions.Add(new PropertyGroupDescription("Team"))),
                    "The handler's exception reaches the caller.");
                Verify.AreEqual(1, thrower.Count, "Precondition: the handler threw.");
                Verify.AreEqual(2, resets, "The Refresh the Reset handler asked for ran.");
                Verify.AreEqual("Ada Eve Lin Kai Bo", EngineNames(view), "The view is grouped.");
            });
        }

        #endregion

        #region Live restore cost

        [TestMethod]
        [TestProperty("Description", "Verifies a live tick publishes moves while they are cheap and keep the realized rows: nine of ten rows changing move, a large tick whose keys changed but kept their order raises nothing, a few moves among many changed keys raise only those moves, and a large shuffle raises one Reset.")]
        public void VerifyMassLiveSortChangeIsOneReset()
        {
            ObservableCollection<EngineRow> rows = null;
            ICollectionView view = null;
            var changes = new List<CollectionChange>();
            string Summary() => $"Reset={changes.Count(c => c == CollectionChange.Reset)} Removed={changes.Count(c => c == CollectionChange.ItemRemoved)} Inserted={changes.Count(c => c == CollectionChange.ItemInserted)}";
            void Place(int count)
            {
                RunOnUIThread.Execute(() =>
                {
                    rows = new ObservableCollection<EngineRow>(Enumerable.Range(0, count).Select(i => new EngineRow(i, $"r{i}", i, "X")));
                    var cvs = new CollectionViewSource { Source = rows, IsLiveSortingRequested = true };
                    cvs.SortDescriptions.Add(new SortDescription("Score", CollectionViewSortDirection.Ascending));
                    view = cvs.View;
                    changes.Clear();
                    view.VectorChanged += (sender, args) => changes.Add(args.CollectionChange);
                });
            }
            void Tick(Action edit, string expected, string context)
            {
                RunOnUIThread.Execute(() =>
                {
                    changes.Clear();
                    edit();
                });
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(expected, Summary(), context);
                    Verify.AreEqual(string.Join(" ", rows.Select((r, i) => (r, i)).OrderBy(p => p.r.Score).ThenBy(p => p.i).Select(p => p.r.Name)), EngineNames(view), $"{context}: sorted.");
                });
            }

            Place(10);
            Tick(() =>
            {
                foreach (var row in rows.Take(9))
                {
                    row.Score = 100 - row.Score;
                }
            }, "Reset=0 Removed=9 Inserted=9", "Nine of ten small rows changed: moves, no Reset.");

            Place(3000);
            Tick(() =>
            {
                foreach (var row in rows)
                {
                    row.Score += 1000;
                }
            }, "Reset=0 Removed=0 Inserted=0", "Every key changed but the order did not: nothing is raised.");
            Tick(() =>
            {
                foreach (var row in rows)
                {
                    row.Score += 1000;
                }
                foreach (var index in new[] { 3, 500, 1200, 2000, 2999 })
                {
                    rows[index].Score = -index;
                }
            }, "Reset=0 Removed=5 Inserted=5", "Five rows moved among 3000 changed keys: five moves.");
            var random = new Random(5);
            Tick(() =>
            {
                foreach (var row in rows)
                {
                    row.Score = random.Next(1_000_000);
                }
            }, "Reset=1 Removed=0 Inserted=0", "A shuffle of 3000 rows: one Reset.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a live restore that re-sorts all rows at once keeps an earlier row marked when app code (a Filter) changes its key after the restore read it: as for any change made during a restore, the next live change places it.")]
        public void VerifyMassLiveRestoreKeepsChangesMadeWhileItRuns()
        {
            ObservableCollection<EngineRow> rows = null;
            ICollectionView view = null;
            var isArmed = false;
            RunOnUIThread.Execute(() =>
            {
                rows = new ObservableCollection<EngineRow>(Enumerable.Range(0, 3000).Select(i => new EngineRow(i, $"r{i}", i, "X")));
                var cvs = new CollectionViewSource { Source = rows, IsLiveSortingRequested = true, IsLiveFilteringRequested = true };
                cvs.LiveFilteringProperties.Add("Score");
                cvs.SortDescriptions.Add(new SortDescription("Score", CollectionViewSortDirection.Ascending));
                view = cvs.View;
                var first = rows[0];
                var last = rows[rows.Count - 1];
                ((ICollectionViewShaping)view).Filter = item =>
                {
                    if (isArmed && item == last)
                    {
                        isArmed = false;
                        first.Score = -1;
                    }
                    return true;
                };

                // Reverses the order; r0 is read first and re-keyed by the Filter when r2999 is read.
                isArmed = true;
                foreach (var row in rows)
                {
                    row.Score = rows.Count - row.Id;
                }
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(isArmed, "Precondition: the Filter changed r0 during the restore.");
                rows[1500].Score = 100000;
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(string.Join(" ", rows.OrderBy(row => row.Score).Select(row => row.Name)), EngineNames(view), "The view is sorted by the current keys.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies how live shaping follows an INotifyPropertyChanged row: a change of another property moves nothing, a change with no property name is a change of every live property, a change of a live property moves its row, and a dotted live path follows the nested object.")]
        public void VerifyLivePropertiesFollowPropertyChangedByName()
        {
            ObservableCollection<NotifyingRow> rows = null;
            ICollectionView view = null;
            string Names() => string.Join(" ", view.Cast<NotifyingRow>().Select(r => r.Name));
            void Step(Action edit, string expected, string context)
            {
                RunOnUIThread.Execute(edit);
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() => Verify.AreEqual(expected, Names(), context));
            }

            RunOnUIThread.Execute(() =>
            {
                rows = new ObservableCollection<NotifyingRow> { new NotifyingRow("a", 1), new NotifyingRow("b", 2), new NotifyingRow("c", 3) };
                var cvs = new CollectionViewSource { Source = rows, IsLiveSortingRequested = true, IsLiveFilteringRequested = true };
                cvs.SortDescriptions.Add(new SortDescription(nameof(NotifyingRow.Score), CollectionViewSortDirection.Ascending));
                cvs.LiveFilteringProperties.Add("Child.Score");
                view = cvs.View;
                ((ICollectionViewShaping)view).Filter = item => ((NotifyingRow)item).Child.Score >= 0;
                Verify.AreEqual("a b c", Names(), "Precondition: sorted by Score.");
            });

            Step(() =>
            {
                rows[0].SetScoreSilently(10);
                rows[0].Raise(nameof(NotifyingRow.Name));
            }, "a b c", "A change of a property that is not live moves nothing.");
            Step(() => rows[0].Raise(null), "b c a", "A change with no property name is a change of Score.");
            Step(() => rows[0].Score = 0, "a b c", "A change of Score moves the row.");
            Step(() => rows[1].Child.Score = -1, "a c", "A change of Child.Score refilters the row.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a live tick on a large TableView that changes every key but moves few rows reaches the rows as moves, not a Reset, and keeps the selection.")]
        public void VerifyLargeLiveTickKeepsTableViewRows()
        {
            var list = new ObservableCollection<LiveRow>(Enumerable.Range(1, 2000).Select(i => new LiveRow { Id = i, Name = $"R{i:0000}", Score = i, Team = "X" }));
            CollectionViewSource cvs = null;
            var tableView = PlaceLive(list, s => s.IsLiveSortingRequested = true, out cvs);
            RunOnUIThread.Execute(() => tableView.Select(2));
            SettleLayout(tableView);

            var actions = new List<string>();
            RunOnUIThread.Execute(() =>
            {
                GetRowsRepeater(tableView).ItemsSourceView.CollectionChanged += (sender, args) => actions.Add(args.Action.ToString());
                foreach (var row in list)
                {
                    row.Score += 10_000;
                }
                list[2].Score = 50_000;
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(actions.Contains("Reset"), $"No Reset ({string.Join(",", actions)}).");
                Verify.AreEqual("R0003", (tableView.SelectedItem as LiveRow)?.Name ?? "(none)", "Selection follows the moved row.");
                Verify.AreEqual(list.Count - 1, tableView.SelectedIndex, "It moved to the end.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies keyboard focus stays on a row's item when live sorting moves the row (Remove + Insert) and when a large tick re-sorts the rows with one Reset.")]
        public void VerifyLiveMoveKeepsKeyboardFocusOnTheItem()
        {
            foreach (var count in new[] { 30, 3000 })
            {
                var list = new ObservableCollection<LiveRow>(Enumerable.Range(1, count).Select(i => new LiveRow { Id = i, Name = $"R{i:0000}", Score = i, Team = "X" }));
                var tableView = PlaceLive(list, s => s.IsLiveSortingRequested = true, out _);
                LiveRow focusedItem = null;
                RunOnUIThread.Execute(() =>
                {
                    focusedItem = list[2];
                    Verify.IsTrue(GetRowForItem(tableView, focusedItem).Focus(FocusState.Keyboard), "Precondition: the row takes focus.");
                });
                SettleLayout(tableView);

                var actions = new List<string>();
                RunOnUIThread.Execute(() =>
                {
                    GetRowsRepeater(tableView).ItemsSourceView.CollectionChanged += (sender, args) => actions.Add(args.Action.ToString());
                    if (count == 30)
                    {
                        focusedItem.Score = 25;
                    }
                    else
                    {
                        foreach (var row in list)
                        {
                            row.Score = (row.Id * 7919) % count;
                        }
                        focusedItem.Score = 5;
                    }
                });
                SettleLayout(tableView);

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment($"{count} rows: {string.Join(",", actions.Distinct())}");
                    Verify.AreEqual(count == 3000, actions.Contains("Reset"), "Precondition: a move for a small tick, one Reset for a large one.");
                    DependencyObject node = Microsoft.UI.Xaml.Input.FocusManager.GetFocusedElement(tableView.XamlRoot) as DependencyObject;
                    while (node != null && !(node is TableViewRow))
                    {
                        node = Microsoft.UI.Xaml.Media.VisualTreeHelper.GetParent(node);
                    }
                    Verify.IsNotNull(node, $"{count} rows: focus is on a row.");
                    Verify.AreSame(focusedItem, ((TableViewRow)node).DataContext, $"{count} rows: focus followed the item to its new row.");
                });
            }
        }

        private static object FocusedRowItem(TableView tableView)
        {
            var node = Microsoft.UI.Xaml.Input.FocusManager.GetFocusedElement(tableView.XamlRoot) as DependencyObject;
            while (node != null && !(node is TableViewRow))
            {
                node = Microsoft.UI.Xaml.Media.VisualTreeHelper.GetParent(node);
            }
            return (node as TableViewRow)?.DataContext;
        }

        [TestMethod]
        [TestProperty("Description", "Verifies focus follows its item when rows moved above it first shifted its row: the focused row is found where it is, not where focus last landed.")]
        public void VerifyFocusFollowsItemAfterRowsMovedAboveIt()
        {
            var list = new ObservableCollection<LiveRow>(Enumerable.Range(1, 30).Select(i => new LiveRow { Id = i, Name = $"R{i:0000}", Score = i, Team = "X" }));
            var tableView = PlaceLive(list, s => s.IsLiveSortingRequested = true, out _);
            var focusedItem = list[5];
            RunOnUIThread.Execute(() => Verify.IsTrue(GetRowForItem(tableView, focusedItem).Focus(FocusState.Keyboard), "Precondition: the row takes focus."));
            SettleLayout(tableView);

            RunOnUIThread.Execute(() => list[20].Score = 0);
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => Verify.AreSame(focusedItem, FocusedRowItem(tableView), "Precondition: a move above the row keeps focus on it."));

            RunOnUIThread.Execute(() => focusedItem.Score = 25);
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => Verify.AreSame(focusedItem, FocusedRowItem(tableView), "Focus followed the item to its new row."));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies an app that focuses another row after a live move, while focus is still on its way to the moved item, keeps that focus, also when an element in the rows marks LosingFocus handled.")]
        [TestProperty("data:LosingFocus", "{Unhandled, Handled}")]
        public void VerifyAppFocusDuringLiveMoveLandingIsKept()
        {
            var markHandled = ((string)TestContext.DataRow["LosingFocus"]).Trim() == "Handled";
            var list = new ObservableCollection<LiveRow>(Enumerable.Range(1, 30).Select(i => new LiveRow { Id = i, Name = $"R{i:0000}", Score = i, Team = "X" }));
            var tableView = PlaceLive(list, s => s.IsLiveSortingRequested = true, out _);
            var movedItem = list[2];
            // Not a neighbor of the moved row: ItemsRepeater moves focus to one when it clears that row, and focusing the
            // row that already has focus is no move at all.
            var appItem = list[5];
            RunOnUIThread.Execute(() => Verify.IsTrue(GetRowForItem(tableView, movedItem).Focus(FocusState.Keyboard), "Precondition: the row takes focus."));
            SettleLayout(tableView);

            var appFocused = false;
            var handledLosingFocus = false;
            object focusedBeforeApp = null;
            RunOnUIThread.Execute(() =>
            {
                var queued = false;
                var appFocusing = false;
                // Below the table: a handled LosingFocus does not reach the table's ordinary handlers.
                GetRowsRepeater(tableView).LosingFocus += (sender, args) =>
                {
                    if (markHandled && appFocusing)
                    {
                        args.Handled = true;
                        handledLosingFocus = true;
                    }
                };
                GetRowsRepeater(tableView).ItemsSourceView.CollectionChanged += (sender, args) =>
                {
                    if (!queued && args.Action.ToString() == "Add")
                    {
                        queued = true;
                        // Queued after the table's own end-of-turn work, so it runs once focus is on its way to the item.
                        tableView.DispatcherQueue.TryEnqueue(() =>
                        {
                            focusedBeforeApp = FocusedRowItem(tableView);
                            appFocusing = true;
                            appFocused = GetRowForItem(tableView, appItem).Focus(FocusState.Programmatic);
                            appFocusing = false;
                            tableView.UpdateLayout();
                        });
                    }
                };
                movedItem.Score = 25;
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(appFocused, "Precondition: the app focused its row.");
                Verify.AreNotSame(appItem, focusedBeforeApp, "Precondition: the app moved focus.");
                Verify.AreEqual(markHandled, handledLosingFocus, "Precondition: LosingFocus was marked handled only when asked.");
                Verify.AreSame(appItem, FocusedRowItem(tableView), "The app's focus stays.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies Deselect(SelectedIndex), called while live sorting moves the selected row (after its removal, before its insertion), clears the selection: the row is not selected again when it comes back.")]
        public void VerifyDeselectDuringLiveMoveClearsTheSelection()
        {
            var list = new ObservableCollection<LiveRow>(Enumerable.Range(1, 30).Select(i => new LiveRow { Id = i, Name = $"R{i:0000}", Score = i, Team = "X" }));
            var tableView = PlaceLive(list, s => s.IsLiveSortingRequested = true, out _);
            var movedItem = list[2];
            RunOnUIThread.Execute(() => tableView.Select(2));
            SettleLayout(tableView);

            var deselectedIndex = -2;
            RunOnUIThread.Execute(() =>
            {
                Verify.AreSame(movedItem, tableView.SelectedItem, "Precondition: the row is selected.");
                GetRowsRepeater(tableView).ItemsSourceView.CollectionChanged += (sender, args) =>
                {
                    if (deselectedIndex == -2 && args.Action.ToString() == "Remove")
                    {
                        deselectedIndex = tableView.SelectedIndex;
                        tableView.Deselect(deselectedIndex);
                    }
                };
                movedItem.Score = 25;
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(2, deselectedIndex, "Precondition: SelectedIndex still named the moving row when it was deselected.");
                Verify.AreEqual(-1, tableView.SelectedIndex, "The row is not selected again.");
                Verify.IsNull(tableView.SelectedItem, "No item is selected.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies removing another row at the index the focused row had before an insert above it neither moves focus nor scrolls back to it.")]
        public void VerifyUnrelatedRemoveDoesNotScrollBackToFocus()
        {
            var list = new ObservableCollection<LiveRow>(Enumerable.Range(1, 300).Select(i => new LiveRow { Id = i, Name = $"R{i:0000}", Score = i, Team = "X" }));
            var tableView = PlaceLive(list, s => { }, out _);
            var focusedItem = list[10];
            RunOnUIThread.Execute(() => Verify.IsTrue(GetRowForItem(tableView, focusedItem).Focus(FocusState.Keyboard), "Precondition: the row takes focus."));
            SettleLayout(tableView);

            RunOnUIThread.Execute(() => list.Insert(0, new LiveRow { Id = 1000, Name = "R1000", Score = 0, Team = "X" }));
            SettleLayout(tableView);
            ScrollBodyTo(tableView, ScrollAxis.Vertical, 3000.0);

            double offset = 0;
            RunOnUIThread.Execute(() =>
            {
                offset = GetBodyScroller(tableView).VerticalOffset;
                list.Remove(list.Single(row => row.Score == 10));
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                // A row removed above the viewport shifts the content by its height; a scroll back to the focused row would
                // move the viewport thousands of pixels.
                var after = GetBodyScroller(tableView).VerticalOffset;
                Verify.IsTrue(Math.Abs(offset - after) <= 100.0, $"The viewport stays where the user scrolled it ({offset} -> {after}).");
                Verify.AreSame(focusedItem, FocusedRowItem(tableView), "Focus stays on the original item.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies an app that moves focus to another row right after the view raises a Reset keeps that focus: the focused item is not followed over it.")]
        public void VerifyAppFocusAfterResetIsKept()
        {
            var list = new ObservableCollection<LiveRow>(Enumerable.Range(1, 30).Select(i => new LiveRow { Id = i, Name = $"R{i:0000}", Score = i, Team = "X" }));
            var tableView = PlaceLive(list, s => { }, out var cvs);
            RunOnUIThread.Execute(() => Verify.IsTrue(GetRowForItem(tableView, list[3]).Focus(FocusState.Keyboard), "Precondition: the row takes focus."));
            SettleLayout(tableView);

            LiveRow first = null;
            RunOnUIThread.Execute(() =>
            {
                cvs.SortDescriptions.Clear();
                cvs.SortDescriptions.Add(new SortDescription("Score", CollectionViewSortDirection.Descending));
                tableView.UpdateLayout();
                first = (LiveRow)cvs.View[0];
                var row = GetRowForItem(tableView, first) ?? (TableViewRow)GetRowsRepeater(tableView).GetOrCreateElement(0);
                tableView.UpdateLayout();
                Verify.IsTrue(GetRowCell(row, 0).Focus(FocusState.Keyboard) || row.Focus(FocusState.Keyboard), "Precondition: the app focuses row 0.");
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() => Verify.AreSame(first, FocusedRowItem(tableView), "The app's focus stays."));
        }

        [TestMethod]
        [TestProperty("Description", "Records where keyboard focus goes in a ListView when live sorting moves the focused item: ListView keeps focus inside the list (on the container that takes the removed one's place), it does not follow the item.")]
        public void VerifyListViewLiveMoveKeepsFocusInList()
        {
            ListView listView = null;
            ObservableCollection<LiveRow> list = null;
            RunOnUIThread.Execute(() =>
            {
                list = new ObservableCollection<LiveRow>(Enumerable.Range(1, 30).Select(i => new LiveRow { Id = i, Name = $"R{i:0000}", Score = i }));
                var cvs = new CollectionViewSource { Source = list, IsLiveSortingRequested = true };
                cvs.SortDescriptions.Add(new SortDescription("Score", CollectionViewSortDirection.Ascending));
                listView = new ListView { ItemsSource = cvs.View, DisplayMemberPath = "Name", Width = 300, Height = 400 };
                LoadContent(listView);
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() => Verify.IsTrue(((Control)listView.ContainerFromIndex(2)).Focus(FocusState.Keyboard), "Precondition: the item takes focus."));
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() => list[2].Score = 25);
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                var focused = Microsoft.UI.Xaml.Input.FocusManager.GetFocusedElement(listView.XamlRoot) as DependencyObject;
                var container = focused as ListViewItem;
                Log.Comment($"Focus after the move: {(container == null ? focused?.GetType().Name ?? "(none)" : ((LiveRow)listView.ItemFromContainer(container)).Name)}; the moved item is at {listView.Items.IndexOf(list[2])}.");
                Verify.IsNotNull(focused, "Focus stays in the window.");
                Content = null;
            });
        }

        #endregion

        #region Live shaping on/off, stale views, unsupported rules, threads

        [TestMethod]
        [TestProperty("Description", "Verifies turning live sorting on catches up an edit made while it was off and raises PropertyChanged(IsLiveSorting), and raises no Reset when nothing was stale.")]
        public void VerifyTurningLiveOnCatchesUpAndNotifies()
        {
            RunOnUIThread.Execute(() =>
            {
                var rows = MakeEngineRows();
                var cvs = new CollectionViewSource { Source = rows };
                cvs.SortDescriptions.Add(new SortDescription("Score", CollectionViewSortDirection.Ascending));
                var view = cvs.View;
                var changes = new List<CollectionChange>();
                var properties = new List<string>();
                view.VectorChanged += (sender, args) => changes.Add(args.CollectionChange);
                ((INotifyPropertyChanged)view).PropertyChanged += (sender, args) => properties.Add(args.PropertyName);

                cvs.IsLiveSortingRequested = true;
                Verify.AreEqual(0, changes.Count, "Nothing was stale, so turning live sorting on changes nothing.");
                Verify.IsTrue(properties.Contains("IsLiveSorting"), "PropertyChanged(IsLiveSorting) is raised.");

                cvs.IsLiveSortingRequested = false;
                var stale = EngineNames(view);
                rows.First().Score = 1000;
                Verify.AreEqual(stale, EngineNames(view), "Precondition: with live sorting off the edit does not move the row.");

                properties.Clear();
                ((ICollectionViewLiveShaping)view).IsLiveSorting = true;
                Verify.AreNotEqual(stale, EngineNames(view), "Turning live sorting on re-sorts the edit made while it was off.");
                Verify.AreEqual(string.Join(" ", rows.OrderBy(r => r.Score).Select(r => r.Name)), EngineNames(view));
                Verify.AreEqual("IsLiveSorting", string.Join(",", properties.Where(p => p.StartsWith("IsLive"))));
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies turning live sorting on observes the rows before its recompute reads them: a Filter that edits a row already read marks it, and the next dispatcher turn places it.")]
        public void VerifyTurningLiveOnObservesEditsDuringItsRecompute()
        {
            ICollectionView view = null;
            ObservableCollection<EngineRow> rows = null;
            var isArmed = false;
            RunOnUIThread.Execute(() =>
            {
                rows = MakeEngineRows();
                var cvs = new CollectionViewSource { Source = rows };
                cvs.SortDescriptions.Add(new SortDescription("Score", CollectionViewSortDirection.Ascending));
                view = cvs.View;
                var ada = rows[1];
                var bo = rows[3];
                ((ICollectionViewShaping)view).Filter = item =>
                {
                    if (isArmed && item == bo)
                    {
                        isArmed = false;
                        ada.Score = 50;
                    }
                    return true;
                };

                isArmed = true;
                ((ICollectionViewLiveShaping)view).IsLiveSorting = true;
                Verify.IsFalse(isArmed, "Precondition: the Filter edited Ada after the recompute read her.");
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Lin Eve Kai Bo Ada", EngineNames(view), "The edit is placed.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies Refresh() with live sorting on observes a row replaced without a change notification before it reads it: a Filter that edits that row after it was read marks it, and the next dispatcher turn places it.")]
        public void VerifyRefreshObservesSilentlyReplacedRowBeforeReadingIt()
        {
            ICollectionView view = null;
            var isArmed = false;
            RunOnUIThread.Execute(() =>
            {
                var rows = new ResettableEngineRows();
                foreach (var row in MakeEngineRows())
                {
                    rows.Add(row);
                }
                var cvs = new CollectionViewSource { Source = rows, IsLiveSortingRequested = true };
                cvs.SortDescriptions.Add(new SortDescription("Score", CollectionViewSortDirection.Ascending));
                view = cvs.View;
                var bo = rows[3];
                var max = new EngineRow(6, "Max", 15, "X");
                ((ICollectionViewShaping)view).Filter = item =>
                {
                    if (isArmed && item == bo)
                    {
                        isArmed = false;
                        max.Score = 60;
                    }
                    return true;
                };

                rows.ReplaceSilently(1, max);
                isArmed = true;
                ((ICollectionViewShaping)view).Refresh();
                Verify.IsFalse(isArmed, "Precondition: the Filter edited Max after the refresh read him.");
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Lin Eve Kai Bo Max", EngineNames(view), "The edit is placed.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a View the CollectionViewSource replaced keeps its own rules and its source: changing them does not reach the new View.")]
        public void VerifyReplacedViewDoesNotForwardToNewView()
        {
            RunOnUIThread.Execute(() =>
            {
                var first = MakeEngineRows();
                var cvs = new CollectionViewSource { Source = first };
                cvs.SortDescriptions.Add(new SortDescription("Score", CollectionViewSortDirection.Descending));
                var oldView = cvs.View;

                cvs.Source = MakeEngineRows();
                var newView = cvs.View;
                Verify.AreNotSame(oldView, newView, "Precondition: a new Source gives a new View.");

                var oldShaping = (ICollectionViewShaping)oldView;
                Verify.AreEqual(1, oldShaping.SortDescriptions.Count, "The old View keeps its rules.");
                oldShaping.SortDescriptions.Clear();
                Verify.AreEqual(1, cvs.SortDescriptions.Count, "Clearing them does not reach the CollectionViewSource.");
                Verify.AreEqual(1, ((ICollectionViewShaping)newView).SortDescriptions.Count, "Nor the new View.");
                Verify.AreEqual(string.Join(" ", first.Select(r => r.Name)), EngineNames(oldView), "The old View shows its source unsorted.");

                first.Add(new EngineRow(80, "Late", 3, "Y"));
                Verify.AreEqual(first.Count, oldView.Count, "The old View still follows its source.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a rule on a CollectionViewSource whose View cannot shape (IsSourceGrouped) throws, as WPF's CannotSortView does, instead of being ignored.")]
        public void VerifyRuleOnSourceGroupedViewThrows()
        {
            RunOnUIThread.Execute(() =>
            {
                var cvs = new CollectionViewSource
                {
                    IsSourceGrouped = true,
                    Source = new List<List<object>> { new List<object> { "a", "b" } },
                };

                Verify.AreEqual("InvalidOperationException", ThrownTypeName(() => cvs.SortDescriptions.Add(new SortDescription("Length", CollectionViewSortDirection.Ascending))),
                    "A sort the view cannot apply throws.");
                cvs.SortDescriptions.Clear();
                Verify.AreEqual("InvalidOperationException", ThrownTypeName(() => cvs.Filter += (sender, args) => { }),
                    "A filter the view cannot apply throws.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a CollectionViewSource over an ICollectionViewFactory copies its sort, group, CustomSort, Culture and Filter event into the factory's view through ICollectionViewShaping, under one DeferRefresh, as WPF's ApplyPropertiesToView does.")]
        public void VerifyFactoryViewReceivesRules()
        {
            RunOnUIThread.Execute(() =>
            {
                var factory = new AppShapingViewFactory(new object[] { "bb", "a", "ccc", "dddd" });
                var view = factory.ShapingView;
                view.CanGroupValue = true;
                var cvs = new CollectionViewSource { Culture = "fr-FR" };
                cvs.SortDescriptions.Add(new SortDescription("Length", CollectionViewSortDirection.Descending));
                cvs.GroupDescriptions.Add(new PropertyGroupDescription("Length"));
                cvs.Filter += (sender, args) => args.Accepted = ((string)args.Item).Length > 1;
                cvs.Source = factory;

                Verify.AreSame(view, cvs.View, "The View is the one the factory created.");
                Verify.AreEqual(1, view.DeferredRefreshCount, "The rules were copied under one DeferRefresh.");
                Verify.AreEqual(1, view.SortDescriptions.Count, "The sort reached the view.");
                Verify.AreEqual("Length", view.SortDescriptions[0].PropertyName, "It is the CollectionViewSource's sort.");
                Verify.AreEqual(CollectionViewSortDirection.Descending, view.SortDescriptions[0].Direction, "With its direction.");
                Verify.AreEqual(1, view.GroupDescriptions.Count, "The group reached the view.");
                Verify.AreEqual("Length", ((PropertyGroupDescription)view.GroupDescriptions[0]).PropertyName, "It is the CollectionViewSource's group.");
                Verify.AreEqual("fr-FR", view.Culture, "The Culture reached the view.");
                Verify.IsNotNull(view.Filter, "The Filter event reached the view as its Filter.");
                Verify.AreEqual("dddd ccc bb", string.Join(" ", view), "The view filters through the event and sorts by the copied sort.");

                cvs.CustomSort = (left, right) => string.CompareOrdinal((string)left, (string)right);
                Verify.IsNotNull(view.CustomSort, "The CustomSort reached the view.");
                Verify.AreEqual(0, view.SortDescriptions.Count, "It replaced the sort there too.");
                cvs.CustomSort = null;
                Verify.IsNull(view.CustomSort, "Clearing it clears the one copied into the view.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies IsSourceGrouped does not apply to an ICollectionViewFactory source, as its View is the factory's view either way: a factory's view that implements ICollectionViewShaping gets the rules.")]
        public void VerifySourceGroupedFactoryViewReceivesRules()
        {
            RunOnUIThread.Execute(() =>
            {
                var factory = new AppShapingViewFactory(new object[] { "bb", "a", "ccc" });
                var view = factory.ShapingView;
                var cvs = new CollectionViewSource { IsSourceGrouped = true };
                cvs.SortDescriptions.Add(new SortDescription("Length", CollectionViewSortDirection.Descending));
                Verify.AreEqual("no exception", ThrownTypeName(() => cvs.Source = factory), "A sort set before the Source is accepted.");

                Verify.AreSame(view, cvs.View, "The View is the one the factory created.");
                Verify.AreEqual("ccc bb a", string.Join(" ", view), "The view sorts by the copied sort.");
                cvs.Filter += (sender, args) => args.Accepted = ((string)args.Item).Length > 1;
                Verify.AreEqual("ccc bb", string.Join(" ", view), "A filter added later reaches the view.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a rule a factory's view cannot apply (CanSort, CanGroup or CanFilter false) throws, as WPF's CannotSortView, CannotGroupView and CannotFilterView do, that the view's other rules still apply, and that a view not published for such a rule is published once the rule is removed.")]
        public void VerifyFactoryViewCannotShapeThrows()
        {
            RunOnUIThread.Execute(() =>
            {
                var items = new object[] { "bb", "a", "ccc" };

                var cannotSort = new AppShapingViewFactory(items);
                cannotSort.ShapingView.CanSortValue = false;
                var cvs = new CollectionViewSource { Source = cannotSort };
                Verify.AreEqual("InvalidOperationException", ThrownTypeName(() => cvs.SortDescriptions.Add(new SortDescription("Length", CollectionViewSortDirection.Ascending))),
                    "A sort the view cannot apply throws.");
                Verify.AreEqual(0, cannotSort.ShapingView.SortDescriptions.Count, "Nothing reached the view.");
                cvs.SortDescriptions.Clear();
                Verify.AreEqual("InvalidOperationException", ThrownTypeName(() => cvs.CustomSort = (left, right) => 0),
                    "A CustomSort needs CanSort too.");
                Verify.IsNull(cannotSort.ShapingView.CustomSort, "It did not reach the view.");
                cvs.CustomSort = null;
                cvs.Filter += (sender, args) => args.Accepted = ((string)args.Item).Length > 1;
                Verify.AreEqual(2, cannotSort.ShapingView.Count, "A filter the view can apply still applies.");

                var cannotGroup = new AppShapingViewFactory(items);
                Verify.IsFalse(cannotGroup.ShapingView.CanGroup, "Precondition: the view cannot group.");
                cvs = new CollectionViewSource { Source = cannotGroup };
                Verify.AreEqual("InvalidOperationException", ThrownTypeName(() => cvs.GroupDescriptions.Add(new PropertyGroupDescription("Length"))),
                    "A group the view cannot apply throws.");
                Verify.AreEqual(0, cannotGroup.ShapingView.GroupDescriptions.Count, "Nothing reached the view.");

                var cannotFilter = new AppShapingViewFactory(items);
                cannotFilter.ShapingView.CanFilterValue = false;
                cvs = new CollectionViewSource { Source = cannotFilter };
                Verify.AreEqual("InvalidOperationException", ThrownTypeName(() => cvs.Filter += (sender, args) => { }),
                    "A filter the view cannot apply throws.");
                Verify.IsNull(cannotFilter.ShapingView.Filter, "Nothing reached the view.");

                var sortFirst = new AppShapingViewFactory(items);
                sortFirst.ShapingView.CanSortValue = false;
                cvs = new CollectionViewSource();
                cvs.SortDescriptions.Add(new SortDescription("Length", CollectionViewSortDirection.Ascending));
                Verify.AreEqual("InvalidOperationException", ThrownTypeName(() => cvs.Source = sortFirst),
                    "A sort set before the Source throws when the view cannot apply it.");
                Verify.IsNull(cvs.View, "It was not published.");
                Verify.AreEqual(0, sortFirst.ShapingView.SortDescriptions.Count, "No sort reached it.");
                Verify.IsTrue(ThrownMessage(() => cvs.SortDescriptions.Add(new SortDescription("Name", CollectionViewSortDirection.Ascending))).Contains("CanSort"),
                    "Another rule change asks the factory for its view again, which still cannot sort.");
                Verify.IsNull(cvs.View, "It is still not published.");
                cvs.SortDescriptions.Clear();
                Verify.AreSame(sortFirst.View, cvs.View, "Removing the sort it cannot apply publishes the factory's view.");
                Verify.AreEqual("no exception", ThrownTypeName(() => cvs.Filter += (sender, args) => args.Accepted = ((string)args.Item).Length > 1),
                    "A filter the factory's view can apply is accepted.");
                Verify.IsNotNull(sortFirst.ShapingView.Filter, "The filter reached it.");
                Verify.AreEqual(2, sortFirst.ShapingView.Count, "It filters.");

                // View keeps the previous Source's view while the factory's is not published (as in WPF).
                var replacing = new AppShapingViewFactory(items);
                replacing.ShapingView.CanSortValue = false;
                cvs = new CollectionViewSource { Source = MakeEngineRows() };
                cvs.SortDescriptions.Add(new SortDescription("Score", CollectionViewSortDirection.Ascending));
                var listView = cvs.View;
                Verify.IsTrue(ThrownMessage(() => cvs.Source = replacing).Contains("CanSort"), "The factory's view cannot sort.");
                Verify.AreSame(listView, cvs.View, "View is unchanged.");
                Verify.IsTrue(ThrownMessage(() => cvs.SortDescriptions.Add(new SortDescription("Name", CollectionViewSortDirection.Ascending))).Contains("CanSort"),
                    "A rule change reports what the factory's view cannot do.");
                cvs.SortDescriptions.Clear();
                Verify.AreSame(replacing.View, cvs.View, "Removing the sort it cannot apply publishes the factory's view.");
                var valid = new AppShapingViewFactory(items);
                cvs.Source = valid;
                Verify.AreSame(valid.View, cvs.View, "A valid factory's view is published.");
            });
        }

        private static string ThrownMessage(Action action)
        {
            try
            {
                action();
                return "no exception";
            }
            catch (Exception ex)
            {
                return ex.Message;
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a factory's view with its own sort, wrapped by a CollectionViewSource without rules, takes the CollectionViewSource's empty sort, as WPF's ApplyPropertiesToView does.")]
        public void VerifyFactoryViewStartsFromEmptyRules()
        {
            RunOnUIThread.Execute(() =>
            {
                var factory = new AppShapingViewFactory(new object[] { "bb", "a", "ccc" });
                var view = factory.ShapingView;
                view.SortDescriptions.Add(new SortDescription("Length", CollectionViewSortDirection.Ascending));
                Verify.AreEqual("a bb ccc", string.Join(" ", view), "Precondition: the view sorts itself.");

                var cvs = new CollectionViewSource { Source = factory };
                Verify.AreSame(view, cvs.View, "The View is the one the factory created.");
                Verify.AreEqual(0, view.SortDescriptions.Count, "Its own sort was replaced.");
                Verify.AreEqual("bb a ccc", string.Join(" ", view), "It no longer sorts.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a rule on a CollectionViewSource over an ICollectionViewFactory whose view does not implement ICollectionViewShaping throws, whether it is set before or after the Source.")]
        public void VerifyFactoryViewWithoutShapingInterfaceThrows()
        {
            RunOnUIThread.Execute(() =>
            {
                var items = new object[] { "bb", "a", "ccc" };
                var plainView = new CollectionViewSource { Source = Iterate(items) }.View;
                Verify.IsFalse(plainView is ICollectionViewShaping, "Precondition: the factory's view cannot shape.");
                var factory = new AppShapingViewFactory(plainView);

                var cvs = new CollectionViewSource { Source = factory };
                Verify.AreSame(plainView, cvs.View, "Without rules, the factory's view is the View.");
                Verify.AreEqual("InvalidOperationException", ThrownTypeName(() => cvs.SortDescriptions.Add(new SortDescription("Length", CollectionViewSortDirection.Ascending))),
                    "A sort set after the Source throws.");
                cvs.SortDescriptions.Clear();
                Verify.AreEqual("InvalidOperationException", ThrownTypeName(() => cvs.Filter += (sender, args) => { }),
                    "A filter set after the Source throws.");

                cvs = new CollectionViewSource();
                cvs.GroupDescriptions.Add(new PropertyGroupDescription("Length"));
                Verify.AreEqual("InvalidOperationException", ThrownTypeName(() => cvs.Source = factory),
                    "A group set before the Source throws.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies later rule changes on the CollectionViewSource reach a factory's view, and wait for the CollectionViewSource's DeferRefresh.")]
        public void VerifyFactoryViewForwardsLaterRuleChanges()
        {
            RunOnUIThread.Execute(() =>
            {
                var factory = new AppShapingViewFactory(new object[] { "bb", "a", "ccc" });
                var view = factory.ShapingView;
                view.CanGroupValue = true;
                var cvs = new CollectionViewSource { Source = factory };

                cvs.SortDescriptions.Add(new SortDescription("Length", CollectionViewSortDirection.Descending));
                Verify.AreEqual(1, view.SortDescriptions.Count, "A sort added later reaches the view.");
                Verify.AreEqual("ccc bb a", string.Join(" ", view), "The view sorts by it.");

                cvs.GroupDescriptions.Add(new PropertyGroupDescription("Length"));
                Verify.AreEqual(1, view.GroupDescriptions.Count, "A group added later reaches the view.");
                Verify.AreEqual(1, view.SortDescriptions.Count, "The sort stays.");

                FilterEventHandler handler = (sender, args) => args.Accepted = ((string)args.Item).Length > 1;
                cvs.Filter += handler;
                Verify.AreEqual("ccc bb", string.Join(" ", view), "A Filter handler added later filters the view.");
                cvs.Filter -= handler;
                Verify.IsNull(view.Filter, "Removing the last handler clears the Filter set on the view.");
                Verify.AreEqual(3, view.Count, "The view no longer filters.");

                cvs.Culture = "de-DE";
                Verify.AreEqual("de-DE", view.Culture, "A Culture set later reaches the view.");

                using (cvs.DeferRefresh())
                {
                    cvs.SortDescriptions.Clear();
                    Verify.AreEqual(1, view.SortDescriptions.Count, "A change under DeferRefresh waits.");
                }
                Verify.AreEqual(0, view.SortDescriptions.Count, "It reaches the view when the deferral closes.");

                cvs.SortDescriptions.Add(new SortDescription("Length", CollectionViewSortDirection.Ascending));
                view.DeferRefreshException = new ArgumentException("The app's view rejects the change.");
                Verify.AreEqual("ArgumentException", ThrownTypeName(() => cvs.GroupDescriptions.Clear()), "The view's failure is reported.");
                view.DeferRefreshException = null;
                var resets = 0;
                view.VectorChanged += (sender, args) => resets++;
                cvs.Refresh();
                Verify.AreEqual(0, view.GroupDescriptions.Count, "Refresh copies the rule the failed copy left pending.");
                Verify.AreEqual(1, resets, "The copy recomputes the view once; Refresh does not recompute it again.");
                Verify.AreEqual("a bb ccc", string.Join(" ", view), "The sort stays.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies rules changed on a factory's view do not flow back to the CollectionViewSource, and, as in WPF, a later change of any kind on the CollectionViewSource copies every rule over them; an unset Culture leaves the view's own.")]
        public void VerifyFactoryViewEditsDoNotFlowBack()
        {
            RunOnUIThread.Execute(() =>
            {
                var factory = new AppShapingViewFactory(new object[] { "bb", "a", "ccc" });
                var view = factory.ShapingView;
                view.CanGroupValue = true;
                var cvs = new CollectionViewSource();
                cvs.SortDescriptions.Add(new SortDescription("Length", CollectionViewSortDirection.Descending));
                cvs.Source = factory;

                view.SortDescriptions.Clear();
                view.GroupDescriptions.Add(new PropertyGroupDescription("Length"));
                view.Culture = "de-DE";
                Verify.AreEqual(1, cvs.SortDescriptions.Count, "The CollectionViewSource keeps its sort.");
                Verify.AreEqual(0, cvs.GroupDescriptions.Count, "A group added to the view is not added to the CollectionViewSource.");
                Verify.AreEqual(string.Empty, cvs.Culture, "Nor its Culture.");

                cvs.Filter += (sender, args) => args.Accepted = ((string)args.Item).Length > 1;
                Verify.AreEqual(1, view.SortDescriptions.Count, "A filter change copies the CollectionViewSource's sort over the view's edit.");
                Verify.AreEqual(0, view.GroupDescriptions.Count, "And its groups.");
                Verify.AreEqual("de-DE", view.Culture, "An unset Culture leaves the view's own.");
                Verify.AreEqual("ccc bb", string.Join(" ", view), "The view sorts and filters by the CollectionViewSource's rules.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies live shaping reaches a factory's view through ICollectionViewLiveShaping only where its CanChangeLive* is true, and is skipped without error elsewhere and for a view without that interface, as in WPF.")]
        public void VerifyFactoryViewLiveShapingAppliedWhenSupported()
        {
            RunOnUIThread.Execute(() =>
            {
                var items = new object[] { "bb", "a", "ccc" };
                var view = new AppLiveShapingView(items, canChangeLiveSorting: true, canChangeLiveFiltering: false, canChangeLiveGrouping: true);
                var cvs = new CollectionViewSource { IsLiveSortingRequested = true, IsLiveFilteringRequested = true };
                cvs.LiveSortingProperties.Add("Length");
                cvs.LiveFilteringProperties.Add("Length");
                cvs.LiveGroupingProperties.Add("Length");
                cvs.Source = new AppShapingViewFactory(view);

                Verify.AreEqual(true, view.IsLiveSorting, "Live sorting reached the view.");
                Verify.AreEqual("Length", string.Join(" ", view.LiveSortingProperties), "With its properties.");
                Verify.IsNull(view.IsLiveFiltering, "Live filtering, which the view cannot change, was skipped.");
                Verify.AreEqual(0, view.LiveFilteringProperties.Count, "With its properties.");
                Verify.AreEqual(false, view.IsLiveGrouping, "Live grouping, not requested, was turned off.");
                Verify.AreEqual(0, view.LiveGroupingProperties.Count, "Its properties are copied only when requested.");

                cvs.LiveSortingProperties.Add("Chars");
                Verify.AreEqual("Length Chars", string.Join(" ", view.LiveSortingProperties), "A property added later reaches the view.");
                cvs.IsLiveSortingRequested = false;
                Verify.AreEqual(false, view.IsLiveSorting, "Turning it off later reaches the view.");
                Verify.AreEqual(0, view.LiveSortingProperties.Count, "And clears its properties.");

                var plain = new AppShapingViewFactory(items);
                cvs = new CollectionViewSource { IsLiveSortingRequested = true };
                Verify.AreEqual("no exception", ThrownTypeName(() => cvs.Source = plain),
                    "A view without ICollectionViewLiveShaping is used without live shaping.");
                Verify.AreSame(plain.View, cvs.View, "It is the View.");
                var deferredRefreshCount = plain.ShapingView.DeferredRefreshCount;
                cvs.IsLiveSortingRequested = false;
                Verify.AreEqual(deferredRefreshCount, plain.ShapingView.DeferredRefreshCount, "A live change it cannot take does not defer and recompute it.");

                var fixedLive = new AppLiveShapingView(items, canChangeLiveSorting: false, canChangeLiveFiltering: false, canChangeLiveGrouping: false);
                cvs = new CollectionViewSource { Source = new AppShapingViewFactory(fixedLive) };
                deferredRefreshCount = fixedLive.DeferredRefreshCount;
                cvs.IsLiveSortingRequested = true;
                Verify.AreEqual(deferredRefreshCount, fixedLive.DeferredRefreshCount, "Nor for a view whose CanChangeLive* are all false.");
                Verify.IsNull(fixedLive.IsLiveSorting, "Which is left alone.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a factory's view the CollectionViewSource replaced keeps its rules, including the Filter set on it, which keeps raising the CollectionViewSource's current Filter handlers as WPF's FilterWrapper does; copies into the new view leave it alone.")]
        public void VerifyReplacedFactoryViewKeepsForwardedFilter()
        {
            RunOnUIThread.Execute(() =>
            {
                var items = new object[] { "bb", "a", "ccc" };
                var first = new AppShapingViewFactory(items);
                var second = new AppShapingViewFactory(items);
                var cvs = new CollectionViewSource();
                cvs.SortDescriptions.Add(new SortDescription("Length", CollectionViewSortDirection.Descending));
                cvs.Filter += (sender, args) => args.Accepted = ((string)args.Item).Length > 1;
                cvs.Source = first;
                var forwardedFilter = first.ShapingView.Filter;
                Verify.IsNotNull(forwardedFilter, "Precondition: the first view filters through the event.");

                cvs.Source = second;
                Verify.IsNotNull(first.ShapingView.Filter, "The replaced view keeps the Filter set on it, as in WPF.");
                Verify.AreEqual("ccc bb", string.Join(" ", first.ShapingView), "It still filters and sorts.");
                Verify.AreEqual(1, first.ShapingView.SortDescriptions.Count, "It keeps its sort.");
                Verify.IsNotNull(second.ShapingView.Filter, "The new view filters through the event.");
                Verify.AreEqual("ccc bb", string.Join(" ", second.ShapingView), "And sorts.");

                var firstDeferrals = first.ShapingView.DeferredRefreshCount;
                cvs.Filter += (sender, args) => args.Accepted = args.Accepted && (string)args.Item != "ccc";
                // C# handlers after the first don't reach the native event, so the view is refreshed.
                second.ShapingView.Refresh();
                Verify.AreEqual("bb", string.Join(" ", second.ShapingView), "A handler added later filters the new view.");
                Verify.AreEqual(firstDeferrals, first.ShapingView.DeferredRefreshCount, "The copy leaves the replaced view alone.");
                Verify.IsNotNull(first.ShapingView.Filter, "Which keeps its Filter.");
                first.ShapingView.Refresh();
                Verify.AreEqual("bb", string.Join(" ", first.ShapingView), "Refreshed, it filters through the current handlers.");

                CollectionViewFilter ownFilter = item => true;
                second.ShapingView.Filter = ownFilter;
                cvs.Source = first;
                Verify.IsNotNull(second.ShapingView.Filter, "A Filter the app set on the view is kept.");
                Verify.AreEqual(3, second.ShapingView.Count, "It is the app's.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the Filter set on a factory's view refers to the CollectionViewSource weakly: the view does not keep it alive, and once it is gone the Filter accepts every item.")]
        public void VerifyFactoryViewFilterWrapperDoesNotLeakCvs()
        {
            var tracked = new Dictionary<string, WeakReference>();
            AppShapingView view = null;
            RunOnUIThread.Execute(() =>
            {
                view = CreateFactoryViewWithFilterEvent(tracked);
                Verify.AreEqual(2, view.Count, "Precondition: the view filters through the event.");
            });

            TableViewLifetimeTestHelpers.AssertCollected(tracked);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNotNull(view.Filter, "The view keeps its Filter.");
                view.Refresh();
                Verify.AreEqual(3, view.Count, "Without the CollectionViewSource, it accepts every item.");
            });
        }

        [MethodImpl(MethodImplOptions.NoInlining)]
        private static AppShapingView CreateFactoryViewWithFilterEvent(Dictionary<string, WeakReference> tracked)
        {
            var factory = new AppShapingViewFactory(new object[] { "bb", "a", "ccc" });
            var cvs = new CollectionViewSource();
            cvs.Filter += (sender, args) => args.Accepted = ((string)args.Item).Length > 1;
            cvs.Source = factory;
            tracked["CollectionViewSource"] = new WeakReference(cvs);
            return factory.ShapingView;
        }

        private static IEnumerable<object> Iterate(IEnumerable<object> items)
        {
            foreach (var item in items)
            {
                yield return item;
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a live property change raised off the UI thread is an error, as it is for {Binding}, not a change the view silently misses.")]
        public void VerifyOffThreadLiveChangeThrows()
        {
            ObservableCollection<EngineRow> rows = null;
            ICollectionView view = null;
            RunOnUIThread.Execute(() =>
            {
                rows = MakeEngineRows();
                var cvs = new CollectionViewSource { Source = rows, IsLiveSortingRequested = true };
                cvs.SortDescriptions.Add(new SortDescription("Score", CollectionViewSortDirection.Ascending));
                view = cvs.View;
            });

            Exception thrown = null;
            Task.Run(() =>
            {
                try
                {
                    rows[0].Score = 5000;
                }
                catch (Exception ex)
                {
                    thrown = ex;
                }
            }).Wait();

            Verify.IsNotNull(thrown, "A PropertyChanged off the view's thread throws.");
            Log.Comment($"Off-thread change: {thrown?.GetType().Name} 0x{thrown?.HResult:X8}");

            RunOnUIThread.Execute(() => rows[1].Score = 6000);
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() => Verify.AreEqual(rows[1].Name, ((EngineRow)view[view.Count - 1]).Name, "Live sorting still works on the UI thread."));
        }

        #endregion

        [TestMethod]
        [TestProperty("Description", "Verifies a source insert made while a live sort edit waits for its restore is applied as an insert, not a Reset, and the restore then settles the order a fresh view shows.")]
        public void VerifySourceChangeWhileLiveSortPendingIsIncremental()
        {
            ObservableCollection<EngineRow> rows = null;
            ICollectionView view = null;
            var changes = new List<CollectionChange>();
            RunOnUIThread.Execute(() =>
            {
                rows = MakeEngineRows();
                var cvs = new CollectionViewSource { Source = rows, IsLiveSortingRequested = true };
                cvs.SortDescriptions.Add(new SortDescription("Score", CollectionViewSortDirection.Ascending));
                view = cvs.View;
                view.VectorChanged += (sender, args) => changes.Add(args.CollectionChange);

                rows[0].Score = 5;
                rows.Insert(2, new EngineRow(50, "New", 25, "X"));
                Verify.AreEqual("ItemInserted", string.Join(",", changes), "The insert is applied at once, as an insert.");
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(changes.Contains(CollectionChange.Reset), "No Reset.");
                Verify.AreEqual(string.Join(" ", rows.Select((r, i) => (r, i)).OrderBy(p => p.r.Score).ThenBy(p => p.i).Select(p => p.r.Name)), EngineNames(view),
                    "The restore placed the edited row.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a row inserted into an expanded tree reaches the rows as an insert, not a Reset, and the tree shows it under its parent.")]
        public void VerifyTreeInsertIsSplicedIntoRows()
        {
            var list = MakeNestedLiveTree();
            CollectionViewSource cvs = null;
            var tableView = PlaceLive(list, s => { }, out cvs, ChildrenPath);
            RunOnUIThread.Execute(() => tableView.ExpandAllRows());
            SettleLayout(tableView);
            Verify.AreEqual("Dee1- Eli2 Ann1- Cat2 Bob2", TreeLabelsOf(tableView), "Precondition: siblings by Score.");

            var actions = new List<string>();
            RunOnUIThread.Execute(() =>
            {
                GetRowsRepeater(tableView).ItemsSourceView.CollectionChanged += (sender, args) => actions.Add(args.Action.ToString());
                Named(list, "Ann").Children.Add(new LiveRow { Id = 6, Name = "Fay", Score = 20, Team = "X" });
            });
            SettleLayout(tableView);

            Verify.AreEqual("Add", string.Join(",", actions), "One row inserted, no Reset.");
            Verify.AreEqual("Dee1- Eli2 Ann1- Cat2 Fay2 Bob2", TreeLabelsOf(tableView), "Fay is among Ann's children by Score.");

            actions.Clear();
            RunOnUIThread.Execute(() => Named(list, "Dee").Children.Remove(Named(list, "Eli")));
            SettleLayout(tableView);
            Verify.AreEqual("Remove", string.Join(",", actions), "One row removed, no Reset.");
            Verify.AreEqual("Dee1 Ann1- Cat2 Fay2 Bob2", TreeLabelsOf(tableView), "Dee lost its only child.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies nested inserts, subtree removals, object replacements, explicit child-list reparentings, sibling moves and expansion leave rows and sibling metadata equal to a full rebuild.")]
        public void VerifyIncrementalTreeMatchesRebuildFuzz()
        {
            var random = new Random(2026);
            var nextId = 1;
            LiveRow NewRow()
            {
                var id = nextId++;
                return new LiveRow { Id = id, Name = $"N{id}", Score = random.Next(20), Team = "X" };
            }

            var list = new ObservableCollection<LiveRow>();
            for (var i = 0; i < 14; i++)
            {
                var existing = DescendantsAndSelf(list).ToList();
                var target = existing.Count == 0 || random.Next(3) == 0
                    ? list : existing[random.Next(existing.Count)].Children;
                target.Add(NewRow());
            }
            CollectionViewSource cvs = null;
            var tableView = PlaceLive(list, s => { }, out cvs, ChildrenPath);
            RunOnUIThread.Execute(() => tableView.ExpandAllRows());
            SettleLayout(tableView);

            string Rows()
            {
                string labels = null;
                RunOnUIThread.Execute(() => labels = TreeLabels(tableView) + " | " + PositionLabels(tableView));
                return labels;
            }

            for (var step = 0; step < 160; step++)
            {
                var op = "";
                RunOnUIThread.Execute(() =>
                {
                    var all = DescendantsAndSelf(list).ToList();
                    var owners = new[] { list }.Concat(all.Select(row => row.Children)).ToList();
                    var populated = owners.Where(items => items.Count != 0).ToList();
                    var roll = random.Next(100);
                    if (all.Count < 6 || (roll < 30 && all.Count < 24))
                    {
                        var row = NewRow();
                        var target = owners[random.Next(owners.Count)];
                        var at = random.Next(target.Count + 1);
                        target.Insert(at, row);
                        op = $"nested insert {row.Name}@{at}";
                    }
                    else if (roll < 55)
                    {
                        var target = populated[random.Next(populated.Count)];
                        var at = random.Next(target.Count);
                        op = $"remove subtree {target[at].Name}";
                        target.RemoveAt(at);
                    }
                    else if (roll < 70)
                    {
                        var target = populated[random.Next(populated.Count)];
                        var at = random.Next(target.Count);
                        var old = target[at];
                        target[at] = new LiveRow { Id = old.Id, Name = old.Name, Score = random.Next(20), Team = "X", Children = old.Children };
                        op = $"replace object {old.Name}, retaining its child collection";
                    }
                    else if (roll < 80)
                    {
                        var row = all[random.Next(all.Count)];
                        var subtree = new HashSet<LiveRow>(DescendantsAndSelf(new[] { row }));
                        var source = populated.Single(items => items.Contains(row));
                        // A destination outside this subtree cannot create a cycle or a repeated identity.
                        var destinations = new[] { list }.Concat(all.Where(item => !subtree.Contains(item)).Select(item => item.Children))
                            .Where(items => !ReferenceEquals(items, source)).ToList();
                        if (destinations.Count != 0)
                        {
                            var target = destinations[random.Next(destinations.Count)];
                            using (cvs.DeferRefresh())
                            {
                                source.Remove(row);
                                target.Insert(random.Next(target.Count + 1), row);
                            }
                            op = $"move subtree {row.Name} to another child list";
                        }
                    }
                    else if (roll < 90)
                    {
                        var target = populated[random.Next(populated.Count)];
                        var from = random.Next(target.Count);
                        var to = random.Next(target.Count);
                        target.Move(from, to);
                        op = $"sibling move {from}->{to}";
                    }
                    else
                    {
                        var rows = GetProjectedElements(tableView).OfType<TableViewRow>().Where(r => r.IsExpandable).ToList();
                        if (rows.Count > 0)
                        {
                            var row = rows[random.Next(rows.Count)];
                            var expand = !row.IsExpanded;
                            ToggleTreeRow(tableView, NameOf(row.DataContext), expand);
                            op = $"{(expand ? "expand" : "collapse")} {NameOf(row.DataContext)}";
                        }
                    }
                });
                SettleLayout(tableView);
                var incremental = Rows();

                RunOnUIThread.Execute(() => ((ICollectionViewShaping)cvs.View).Refresh());
                SettleLayout(tableView);
                var rebuilt = Rows();
                if (rebuilt != incremental)
                {
                    Verify.Fail($"step {step} ({op}): the rows differ from a rebuild.\n  rebuilt     {rebuilt}\n  incremental {incremental}");
                }
            }
        }

        #region TableView over a live view

        [TestMethod]
        [TestProperty("Description", "Verifies a sort key edit on a live CollectionViewSource view moves the TableView row, several edits in one turn settle into one order, and an unrelated edit moves nothing.")]
        public void VerifyLiveSortMovesTableViewRows()
        {
            var list = MakeLiveFlat();
            CollectionViewSource cvs = null;
            var tableView = PlaceLive(list, s => s.IsLiveSortingRequested = true, out cvs);
            Verify.AreEqual("A B C D", TreeLabelsOf(tableView), "Precondition: sorted by Score.");

            Verify.AreEqual("B C D A", After(tableView, () => Named(list, "A").Score = 50), "A sort key edit moves the row.");
            Verify.AreEqual("C D B A", After(tableView, () =>
            {
                Named(list, "B").Score = 45;
                Named(list, "C").Score = 1;
            }), "Edits in one turn settle into one order.");
            Verify.AreEqual("C D2 B A", After(tableView, () => Named(list, "D").Name = "D2"), "Renaming does not reorder a Score sort.");
            Verify.AreEqual("E C D2 B A", After(tableView, () =>
            {
                Named(list, "A").Score = 60;
                list.Add(new LiveRow { Id = 5, Name = "E", Score = 0, Team = "X" });
            }), "An edit and an Add in one turn settle into the sorted order.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies selection stays on the TableView row a live sort moved.")]
        public void VerifyLiveSortKeepsTableViewSelection()
        {
            var list = MakeLiveFlat();
            CollectionViewSource cvs = null;
            var tableView = PlaceLive(list, s => s.IsLiveSortingRequested = true, out cvs);
            RunOnUIThread.Execute(() => tableView.Select(0));
            SettleLayout(tableView);

            After(tableView, () => Named(list, "A").Score = 50);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("A", (tableView.SelectedItem as LiveRow)?.Name ?? "(none)", "Selection follows the moved item.");
                Verify.AreEqual(3, tableView.SelectedIndex, "SelectedIndex reports its new position.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies turning live sorting off stops tracking edits, and turning it on again catches up the edit made meanwhile.")]
        public void VerifyLiveSortOffThenOnInTableView()
        {
            var list = MakeLiveFlat();
            CollectionViewSource cvs = null;
            var tableView = PlaceLive(list, s => s.IsLiveSortingRequested = true, out cvs);

            RunOnUIThread.Execute(() => cvs.IsLiveSortingRequested = false);
            Verify.AreEqual("A B C D", After(tableView, () => Named(list, "A").Score = 50), "Edits made with live sorting off do not move rows.");
            Verify.AreEqual("B C D A", After(tableView, () => cvs.IsLiveSortingRequested = true), "Turning it on catches up the edit.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies live filtering removes and restores TableView rows as the filtered property changes, and an added item is tracked while a removed one is not.")]
        public void VerifyLiveFilterInTableView()
        {
            var list = MakeLiveFlat();
            CollectionViewSource cvs = null;
            var tableView = PlaceLive(list, s =>
            {
                s.IsLiveFilteringRequested = true;
                s.LiveFilteringProperties.Add("Score");
                ((ICollectionViewShaping)s.View).Filter = item => ((LiveRow)item).Score < 35;
            }, out cvs);
            Verify.AreEqual("A B C", TreeLabelsOf(tableView), "Precondition: D is filtered out.");

            Verify.AreEqual("A C", After(tableView, () => Named(list, "B").Score = 36), "B leaves the filter.");
            Verify.AreEqual("A B C", After(tableView, () => Named(list, "B").Score = 20), "B joins it again.");

            var added = new LiveRow { Id = 5, Name = "E", Score = 99, Team = "X" };
            Verify.AreEqual("A B C", After(tableView, () => list.Add(added)), "Precondition: E is filtered out.");
            Verify.AreEqual("A B C E", After(tableView, () => added.Score = 33), "An added item is tracked.");

            var removed = Named(list, "A");
            Verify.AreEqual("B C E", After(tableView, () => list.Remove(removed)), "Precondition: A is removed.");
            Verify.AreEqual("B C E", After(tableView, () => removed.Score = 1), "A removed item is no longer tracked.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a Select made after a live filter or move removed the selected row, before its restore ran, wins: the restore neither clears it nor re-selects the old item.")]
        public void VerifySelectDuringLiveRestoreIsKept()
        {
            var list = MakeLiveFlat();
            var tableView = PlaceLive(list, s =>
            {
                s.IsLiveFilteringRequested = true;
                s.LiveFilteringProperties.Add("Score");
                s.IsLiveSortingRequested = true;
                ((ICollectionViewShaping)s.View).Filter = item => ((LiveRow)item).Score < 100;
            }, out _);

            var events = new List<string>();
            var selectOnRemove = -1;
            RunOnUIThread.Execute(() =>
            {
                tableView.Select(1);
                Verify.AreEqual("B", NameOf(tableView.SelectedItem), "Precondition: B is selected.");
                tableView.SelectionChanged += (s, e) =>
                    events.Add($"-{string.Join(",", e.RemovedItems.Select(NameOf))}+{string.Join(",", e.AddedItems.Select(NameOf))}");
                // Subscribed after the table, so it runs once the table has armed its restore for the removed row.
                GetRowsRepeater(tableView).ItemsSourceView.CollectionChanged += (sender, args) =>
                {
                    if (args.Action.ToString() == "Remove" && selectOnRemove >= 0)
                    {
                        var index = selectOnRemove;
                        selectOnRemove = -1;
                        tableView.Select(index);
                    }
                };

                selectOnRemove = 1;
                Named(list, "B").Score = 200;
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("A C D", TreeLabels(tableView), "Precondition: B left the filter.");
                Verify.AreEqual("C", NameOf(tableView.SelectedItem), "The app's selection after B left the filter is kept.");
                Verify.AreEqual(1, tableView.SelectedIndex);
                Verify.AreEqual("-B+C", string.Join(" ", events), "One SelectionChanged, from B to C.");

                events.Clear();
                selectOnRemove = 0;
                Named(list, "C").Score = 50;
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("A D C", TreeLabels(tableView), "Precondition: C moved to the end.");
                Verify.AreEqual("A", NameOf(tableView.SelectedItem), "The app's selection made during the move is kept.");
                Verify.AreEqual(0, tableView.SelectedIndex);
                Verify.AreEqual("-C+A", string.Join(" ", events), "One SelectionChanged, from C to A.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a live group key edit moves the TableView row to its group, creating it, and removes the group it emptied.")]
        public void VerifyLiveGroupingInTableView()
        {
            var list = MakeLiveFlat();
            CollectionViewSource cvs = null;
            var tableView = PlaceLive(list, s =>
            {
                s.GroupDescriptions.Add(new PropertyGroupDescription("Team"));
                s.IsLiveGroupingRequested = true;
            }, out cvs);
            Verify.AreEqual("[X] A C [Y] B D", TreeLabelsOf(tableView), "Precondition: grouped by Team.");

            Verify.AreEqual("[X] A C [Y] B [Z] D", After(tableView, () => Named(list, "D").Team = "Z"), "D moves to a new group.");
            Verify.AreEqual("[X] A B C [Z] D", After(tableView, () => Named(list, "B").Team = "X"), "B joins X and Y goes.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a live sort on a tree moves a root with its expanded subtree within its siblings.")]
        public void VerifyLiveSortMovesTreeSubtree()
        {
            var list = MakeNestedLiveTree();
            CollectionViewSource cvs = null;
            var tableView = PlaceLive(list, s => s.IsLiveSortingRequested = true, out cvs, ChildrenPath);
            RunOnUIThread.Execute(() => tableView.ExpandAllRows());
            SettleLayout(tableView);
            Verify.AreEqual("Dee1- Eli2 Ann1- Cat2 Bob2", TreeLabelsOf(tableView), "Precondition: siblings by Score.");

            Verify.AreEqual("Ann1- Cat2 Bob2 Dee1- Eli2", After(tableView, () => Named(list, "Dee").Score = 70), "Dee moves after Ann with its child.");
            Verify.AreEqual("Ann1- Bob2 Cat2 Dee1- Eli2", After(tableView, () => Named(list, "Cat").Score = 40), "Cat moves within Ann's children.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a live tick that moves many rows of a tree rebuilds it at most once per dispatcher turn, not twice per moved row.")]
        public void VerifyTreeRebuildsOncePerLiveTick()
        {
            var list = new ObservableCollection<LiveRow>(Enumerable.Range(1, 20).Select(i => new LiveRow { Id = i, Name = $"R{i:00}", Score = i, Team = "X" }));
            CollectionViewSource cvs = null;
            LiveRow.ChildrenReads = 0;
            var tableView = PlaceLive(list, s => s.IsLiveSortingRequested = true, out cvs, ChildrenPath);
            Verify.IsTrue(LiveRow.ChildrenReads >= list.Count, "The child-path probe observes initial tree discovery.");

            LiveRow.ChildrenReads = 0;
            var labels = After(tableView, () =>
            {
                foreach (var row in list.Take(8))
                {
                    row.Score += 100;
                }
            });

            Verify.AreEqual(string.Join(" ", list.OrderBy(r => r.Score).Select(r => r.Name + "1")), labels, "The tree shows the new order.");
            Log.Comment($"Children reads for one tick moving 8 of {list.Count} rows: {LiveRow.ChildrenReads}");
            Verify.IsLessThanOrEqual(LiveRow.ChildrenReads, 4 * list.Count, "Nested input is rediscovered at most a couple of times for the tick, not twice per moved row.");
        }

        private TableView PlaceLive(ObservableCollection<LiveRow> list, Action<CollectionViewSource> configure, out CollectionViewSource source,
            string childrenPath = null)
        {
            TableView tableView = null;
            CollectionViewSource cvs = null;
            RunOnUIThread.Execute(() =>
            {
                EnsureTabularControlsResources();
                cvs = new CollectionViewSource { Source = list };
                cvs.SortDescriptions.Add(new SortDescription("Score", CollectionViewSortDirection.Ascending));
                configure(cvs);
                tableView = CreateTreeTable(cvs.View, childrenPath);
                tableView.Tag = cvs;
                LoadContent(tableView);
            });
            SettleLayout(tableView);
            source = cvs;
            return tableView;
        }

        private static string TreeLabelsOf(TableView tableView)
        {
            string labels = null;
            RunOnUIThread.Execute(() => labels = TreeLabels(tableView));
            return labels;
        }

        private static string After(TableView tableView, Action action)
        {
            RunOnUIThread.Execute(action);
            SettleLayout(tableView);
            return TreeLabelsOf(tableView);
        }

        #endregion

        #region Fixtures

        internal static ObservableCollection<EngineRow> MakeEngineRows() => new ObservableCollection<EngineRow>(new[]
        {
            new EngineRow(1, "Kai", 30, "X"),
            new EngineRow(2, "Ada", 10, "Y"),
            new EngineRow(3, "Lin", 20, "X"),
            new EngineRow(4, "Bo", 40, "Z"),
            new EngineRow(5, "Eve", 20, "Y"),
        });

        internal static string EngineNames(IEnumerable<object> items) => string.Join(" ", items.Select(item => ((EngineRow)item).Name));

        private static object GroupProperty(object group, string name)
            => ((ICustomPropertyProvider)group).GetCustomProperty(name).GetValue(group);

        // Runs action from the next change of view, once.
        private static void NotifyOnce(ICollectionView view, Action action)
        {
            var done = false;
            view.VectorChanged += (sender, args) =>
            {
                if (!done)
                {
                    done = true;
                    action();
                }
            };
        }

        // A view under random changes, and the same rules applied by a fresh view over a copy of its items.
        private sealed class EngineFixture
        {
            private static readonly string[] s_names = { "Ada", "Bo", "Cy", "Dee", "Eve" };
            private static readonly string[] s_teams = { "X", "Y", "Z", "W" };
            private readonly Random m_random;
            private readonly int m_levels;
            private readonly bool m_isLive;
            private readonly ObservableCollection<EngineRow> m_rows = new ObservableCollection<EngineRow>();
            private readonly CollectionViewSource m_cvs;
            private int m_nextId = 1;
            private int m_threshold = 3;
            private bool m_descending;
            private bool m_secondKey = true;

            public EngineFixture(Random random, int levels, bool isLive)
            {
                m_random = random;
                m_levels = levels;
                m_isLive = isLive;
                for (var i = 0; i < 30; i++)
                {
                    m_rows.Add(NewRow());
                }

                m_cvs = new CollectionViewSource { Source = m_rows };
                ApplyRules(m_cvs);
                if (isLive)
                {
                    m_cvs.IsLiveSortingRequested = true;
                    m_cvs.IsLiveFilteringRequested = true;
                    m_cvs.IsLiveGroupingRequested = true;
                    m_cvs.LiveFilteringProperties.Add("Score");
                }

                // A rule change on the CollectionViewSource replaces the view's Filter, so it is set after each.
                SetViewFilter(m_cvs);
                Verify.IsNotNull(m_cvs.View);
            }

            public string ApplyRandomOperation(bool allowPropertyEdits)
            {
                var roll = m_random.Next(100);
                if (allowPropertyEdits && roll < 45 && m_rows.Count > 0)
                {
                    var row = m_rows[m_random.Next(m_rows.Count)];
                    switch (m_random.Next(4))
                    {
                        case 0: row.Score = m_random.Next(10); return $"edit {row.Id}.Score={row.Score}";
                        case 1: row.Team = s_teams[m_random.Next(s_teams.Length)]; return $"edit {row.Id}.Team={row.Team}";
                        case 2: row.Bucket = m_random.Next(3); return $"edit {row.Id}.Bucket={row.Bucket}";
                        default: row.Name = s_names[m_random.Next(s_names.Length)]; return $"edit {row.Id}.Name={row.Name}";
                    }
                }

                roll = m_random.Next(100);
                if (roll < 30 || m_rows.Count == 0)
                {
                    var index = m_random.Next(m_rows.Count + 1);
                    var row = NewRow();
                    m_rows.Insert(index, row);
                    return $"insert {row.Id}@{index}";
                }
                if (roll < 50)
                {
                    var index = m_random.Next(m_rows.Count);
                    m_rows.RemoveAt(index);
                    return $"remove @{index}";
                }
                if (roll < 65)
                {
                    var index = m_random.Next(m_rows.Count);
                    var row = NewRow();
                    m_rows[index] = row;
                    return $"replace @{index} by {row.Id}";
                }
                if (roll < 75)
                {
                    var from = m_random.Next(m_rows.Count);
                    var to = m_random.Next(m_rows.Count);
                    m_rows.Move(from, to);
                    return $"move {from}->{to}";
                }
                if (roll < 77)
                {
                    m_rows.Clear();
                    for (var i = 0; i < 10; i++)
                    {
                        m_rows.Add(NewRow());
                    }
                    return "clear";
                }
                if (roll < 85)
                {
                    m_descending = !m_descending;
                    m_cvs.SortDescriptions[0] = new SortDescription("Score", m_descending ? CollectionViewSortDirection.Descending : CollectionViewSortDirection.Ascending);
                    SetViewFilter(m_cvs);
                    return "flip sort";
                }
                if (roll < 90)
                {
                    m_threshold = m_random.Next(6);
                    SetViewFilter(m_cvs);
                    return $"filter >= {m_threshold}";
                }
                if (roll < 94)
                {
                    m_secondKey = !m_secondKey;
                    using (m_cvs.DeferRefresh())
                    {
                        m_cvs.SortDescriptions.Clear();
                        AddSortDescriptions(m_cvs);
                    }
                    SetViewFilter(m_cvs);
                    return $"second key {m_secondKey}";
                }
                ((ICollectionViewShaping)m_cvs.View).Refresh();
                return "refresh";
            }

            // The oracle: one view per rule set over a copy of the items, recomputed from scratch by a Reset each time.
            private readonly ResettableEngineRows m_freshRows = new ResettableEngineRows();
            private CollectionViewSource m_fresh;
            private string m_freshRules;

            public bool Matches(out string expected, out string actual)
            {
                var rules = $"{m_descending}|{m_secondKey}|{m_threshold}";
                if (m_fresh == null || m_freshRules != rules)
                {
                    m_fresh = new CollectionViewSource { Source = m_freshRows };
                    ApplyRules(m_fresh);
                    m_freshRules = rules;
                }
                m_freshRows.ReplaceAll(m_rows);
                expected = Describe(m_fresh.View);
                actual = Describe(m_cvs.View);
                return expected == actual;
            }

            public void VerifyMatchesFresh(string context, bool isNewOracle = false)
            {
                if (!Matches(out var expected, out var actual))
                {
                    Verify.Fail($"{context}: the view differs from a fresh view.\n  expected {expected}\n  actual   {actual}");
                }
                if (isNewOracle)
                {
                    // Oracles that share nothing with the long-lived one: a new view over a copy, and LINQ.
                    var fresh = new CollectionViewSource { Source = m_rows.ToList() };
                    ApplyRules(fresh);
                    Verify.AreEqual(Describe(fresh.View), Describe(m_cvs.View), $"{context}: the view equals a new view over a copy.");
                    Verify.AreEqual(ExpectedIdsByLinq(), string.Join(" ", m_cvs.View.Select(item => ((EngineRow)item).Id)), $"{context}: the items are in the order LINQ gives.");
                }
            }

            private string ExpectedIdsByLinq()
            {
                var culture = StringComparer.CurrentCulture;
                var sourceIndex = m_rows.Select((row, i) => (row, i)).ToDictionary(pair => pair.row, pair => pair.i);
                var visible = m_rows.Where(row => row.Score >= m_threshold).ToList();
                var teamCounts = visible.GroupBy(row => row.Team).ToDictionary(group => group.Key, group => group.Count());
                IOrderedEnumerable<EngineRow> ordered;
                if (m_levels >= 1)
                {
                    ordered = m_levels == 3
                        ? visible.OrderByDescending(row => teamCounts[row.Team]).ThenBy(row => row.Team, culture)
                        : visible.OrderBy(row => row.Team, culture);
                    if (m_levels >= 2)
                    {
                        ordered = ordered.ThenByDescending(row => row.Bucket);
                    }
                    ordered = m_descending ? ordered.ThenByDescending(row => row.Score) : ordered.ThenBy(row => row.Score);
                }
                else
                {
                    ordered = m_descending ? visible.OrderByDescending(row => row.Score) : visible.OrderBy(row => row.Score);
                }
                if (m_secondKey)
                {
                    ordered = ordered.ThenBy(row => row.Name, culture);
                }
                return string.Join(" ", ordered.ThenBy(row => sourceIndex[row]).Select(row => row.Id));
            }

            private void ApplyRules(CollectionViewSource cvs)
            {
                AddSortDescriptions(cvs);
                if (m_levels >= 1)
                {
                    // Levels 3: two levels, the teams ordered by their item count (which changes with the items).
                    var team = new PropertyGroupDescription("Team");
                    if (m_levels == 3)
                    {
                        team.SortDescriptions.Add(new SortDescription("ItemCount", CollectionViewSortDirection.Descending));
                    }
                    team.SortDescriptions.Add(new SortDescription("Name", CollectionViewSortDirection.Ascending));
                    cvs.GroupDescriptions.Add(team);
                }
                if (m_levels >= 2)
                {
                    var bucket = new PropertyGroupDescription("Bucket");
                    bucket.SortDescriptions.Add(new SortDescription("Name", CollectionViewSortDirection.Descending));
                    cvs.GroupDescriptions.Add(bucket);
                }
                SetViewFilter(cvs);
            }

            private void SetViewFilter(CollectionViewSource cvs) => ((ICollectionViewShaping)cvs.View).Filter = MakeFilter(m_threshold);

            private void AddSortDescriptions(CollectionViewSource cvs)
            {
                cvs.SortDescriptions.Add(new SortDescription("Score", m_descending ? CollectionViewSortDirection.Descending : CollectionViewSortDirection.Ascending));
                if (m_secondKey)
                {
                    cvs.SortDescriptions.Add(new SortDescription("Name", CollectionViewSortDirection.Ascending));
                }
            }

            private static CollectionViewFilter MakeFilter(int threshold) => item => ((EngineRow)item).Score >= threshold;

            private EngineRow NewRow()
            {
                var id = m_nextId++;
                return new EngineRow(id, s_names[m_random.Next(s_names.Length)], m_random.Next(10), s_teams[m_random.Next(s_teams.Length)])
                {
                    Bucket = m_random.Next(3),
                };
            }
        }

        // The items and the group tree of a view (keys, counts, items by Id).
        private static string Describe(ICollectionView view)
        {
            var items = string.Join(",", view.Select(item => ((EngineRow)item).Id));
            if (view.CollectionGroups == null)
            {
                return items;
            }

            return items + " | " + string.Join(" ", view.CollectionGroups.Select(entry => DescribeGroup(((ICollectionViewGroup)entry).Group)));
        }

        private static string DescribeGroup(object group)
        {
            var viewGroup = (ICollectionViewGroup)group;
            var key = GroupProperty(group, "Key");
            var count = (int)GroupProperty(group, "ItemCount");
            var children = viewGroup.GroupItems;
            if (children.Count > 0 && children[0] is ICollectionViewGroup)
            {
                return $"{key}#{count}{{{string.Join(" ", children.Select(DescribeGroup))}}}";
            }
            return $"{key}#{count}[{string.Join(",", children.Select(item => ((EngineRow)item).Id))}]";
        }

        #endregion
    }

    internal sealed class EngineRow : INotifyPropertyChanged
    {
        private string _name;
        private int _score;
        private string _team;
        private int _bucket;

        public EngineRow(int id, string name, int score, string team)
        {
            Id = id;
            _name = name;
            _score = score;
            _team = team;
        }

        public int Id { get; }
        public string Name { get => _name; set => Set(ref _name, value); }
        public int Score { get => _score; set => Set(ref _score, value); }
        public string Team { get => _team; set => Set(ref _team, value); }
        public int Bucket { get => _bucket; set => Set(ref _bucket, value); }
        public long Big { get; set; }
        public ulong UBig { get; set; }
        public object Owner { get; set; }

        public event PropertyChangedEventHandler PropertyChanged;

        private void Set<T>(ref T field, T value, [CallerMemberName] string name = null)
        {
            if (EqualityComparer<T>.Default.Equals(field, value))
            {
                return;
            }

            field = value;
            PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(name));
        }
    }

    // Raises PropertyChanged as the test asks: for another property, or with no name.
    internal sealed class NotifyingRow : INotifyPropertyChanged
    {
        private int _score;

        public NotifyingRow(string name, int score)
        {
            Name = name;
            _score = score;
        }

        public string Name { get; }
        public int Score { get => _score; set { _score = value; Raise(nameof(Score)); } }
        public NotifyingChild Child { get; } = new NotifyingChild();

        public event PropertyChangedEventHandler PropertyChanged;

        public void SetScoreSilently(int score) => _score = score;

        public void Raise(string name) => PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(name));
    }

    internal sealed class NotifyingChild : INotifyPropertyChanged
    {
        private int _score;

        public int Score { get => _score; set { _score = value; PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(nameof(Score))); } }

        public event PropertyChangedEventHandler PropertyChanged;
    }

    // Holds its rows and the CollectionViewSource over them, as a view model would.
    internal sealed class EngineOwner
    {
        public ObservableCollection<EngineRow> Rows { get; set; }
        public CollectionViewSource Source { get; set; }
        public ICollectionView View { get; set; }

        public int CompareScores(object left, object right) => ((EngineRow)left).Score.CompareTo(((EngineRow)right).Score);

        // A group CustomSort compares two groups (as in WPF); a group's Name is a custom property.
        public int CompareNames(object left, object right) => string.CompareOrdinal(GroupName(left), GroupName(right));

        private static string GroupName(object group) => (string)((ICustomPropertyProvider)group).GetCustomProperty("Name").GetValue(group);
    }

    internal sealed class OwnerConverter : IValueConverter
    {
        public EngineOwner Owner { get; set; }

        public object Convert(object value, Type targetType, object parameter, string language) => value;

        public object ConvertBack(object value, Type targetType, object parameter, string language) => throw new NotSupportedException();
    }

    internal sealed class OwnerGroupDescription : GroupDescription
    {
        public EngineOwner Owner { get; set; }

        protected override object GroupNameFromItemCore(object item, int level, string culture) => ((EngineRow)item).Bucket;
    }

    internal sealed class TeamGroupDescription : GroupDescription
    {
        protected override object GroupNameFromItemCore(object item, int level, string culture) => ((EngineRow)item).Team;
    }

    internal sealed class IgnoreCaseTeamGroupDescription : GroupDescription
    {
        protected override object GroupNameFromItemCore(object item, int level, string culture) => ((EngineRow)item).Team;

        protected override bool NamesMatchCore(object groupName, object itemName) => string.Equals((string)groupName, (string)itemName, StringComparison.OrdinalIgnoreCase);
    }

    // Throws once, when armed.
    internal sealed class ThrowOnce
    {
        public bool IsArmed { get; set; }
        public int Count { get; private set; }

        public void Check()
        {
            if (IsArmed)
            {
                IsArmed = false;
                Count++;
                throw new InvalidOperationException("Thrown by the test.");
            }
        }
    }

    internal sealed class ThrowingConverter : IValueConverter
    {
        public ThrowOnce Thrower { get; set; }

        public object Convert(object value, Type targetType, object parameter, string language)
        {
            Thrower.Check();
            return value;
        }

        public object ConvertBack(object value, Type targetType, object parameter, string language) => throw new NotSupportedException();
    }

    internal sealed class ThrowingGroupDescription : GroupDescription
    {
        public ThrowOnce Thrower { get; set; }
        public bool ThrowsInNamesMatch { get; set; }

        protected override object GroupNameFromItemCore(object item, int level, string culture)
        {
            if (!ThrowsInNamesMatch)
            {
                Thrower.Check();
            }
            return ((EngineRow)item).Team;
        }

        protected override bool NamesMatchCore(object groupName, object itemName)
        {
            if (ThrowsInNamesMatch)
            {
                Thrower.Check();
            }
            return string.Equals(groupName as string, itemName as string, StringComparison.Ordinal);
        }
    }

    internal sealed class ResettableEngineRows : ObservableCollection<EngineRow>
    {
        // Replaces a row without raising a change, as a collection that does not report every change would.
        public void ReplaceSilently(int index, EngineRow row) => Items[index] = row;

        public void ReplaceAll(IEnumerable<EngineRow> rows)
        {
            Items.Clear();
            foreach (var row in rows)
            {
                Items.Add(row);
            }
            OnCollectionChanged(new global::System.Collections.Specialized.NotifyCollectionChangedEventArgs(global::System.Collections.Specialized.NotifyCollectionChangedAction.Reset));
        }
    }

    // Loads arrive as one Reset, as from an AddRange-style collection.
    internal sealed partial class ResetIncrementalEngineRows : ObservableCollection<EngineRow>, ISupportIncrementalLoading
    {
        private int m_nextId = 1000;

        public ResetIncrementalEngineRows(IEnumerable<EngineRow> rows) : base(rows)
        {
        }

        public bool CanLoad { get; set; } = true;

        public bool HasMoreItems => CanLoad;

        public IAsyncOperation<LoadMoreItemsResult> LoadMoreItemsAsync(uint count)
        {
            for (uint i = 0; i < count; i++)
            {
                var id = m_nextId++;
                Items.Add(new EngineRow(id, $"L{id}", 100 + (int)i, "X"));
            }
            OnCollectionChanged(new global::System.Collections.Specialized.NotifyCollectionChangedEventArgs(global::System.Collections.Specialized.NotifyCollectionChangedAction.Reset));
            return AsyncInfo.Run(_ => Task.FromResult(new LoadMoreItemsResult { Count = count }));
        }
    }

    internal sealed partial class IncrementalEngineRows : ObservableCollection<EngineRow>, ISupportIncrementalLoading
    {
        private int m_nextId = 1000;

        public IncrementalEngineRows(IEnumerable<EngineRow> rows) : base(rows)
        {
        }

        public bool CanLoad { get; set; } = true;
        public int LoadCount { get; private set; }

        public bool HasMoreItems => CanLoad;

        public IAsyncOperation<LoadMoreItemsResult> LoadMoreItemsAsync(uint count)
        {
            LoadCount++;
            for (uint i = 0; i < count; i++)
            {
                var id = m_nextId++;
                Add(new EngineRow(id, $"L{id}", 100 + (int)i, "X"));
            }

            return AsyncInfo.Run(_ => Task.FromResult(new LoadMoreItemsResult { Count = count }));
        }
    }

    // A source that creates its own view: by default an app view that sorts and filters itself (AppShapingView).
    // Enumerable, as a CollectionViewSource Source must be, through that view's items.
    internal sealed partial class AppShapingViewFactory : ICollectionViewFactory, IEnumerable<object>
    {
        public AppShapingViewFactory(IEnumerable<object> items)
            : this(new AppShapingView(items))
        {
        }

        public AppShapingViewFactory(ICollectionView view)
        {
            View = view;
        }

        public ICollectionView View { get; }

        public AppShapingView ShapingView => (AppShapingView)View;

        // Run once, by the next CreateView, before it returns.
        public Action CreatingView { get; set; }

        public ICollectionView CreateView()
        {
            var creatingView = CreatingView;
            CreatingView = null;
            creatingView?.Invoke();
            return View;
        }

        public IEnumerator<object> GetEnumerator() => View.GetEnumerator();

        global::System.Collections.IEnumerator global::System.Collections.IEnumerable.GetEnumerator() => GetEnumerator();
    }

    // An AppShapingView that also implements ICollectionViewLiveShaping, with fixed CanChangeLive* values. It records
    // the live settings it is given; it does not observe the items.
    internal sealed partial class AppLiveShapingView : AppShapingView, ICollectionViewLiveShaping
    {
        public AppLiveShapingView(IEnumerable<object> items, bool canChangeLiveSorting, bool canChangeLiveFiltering, bool canChangeLiveGrouping)
            : base(items)
        {
            CanChangeLiveSorting = canChangeLiveSorting;
            CanChangeLiveFiltering = canChangeLiveFiltering;
            CanChangeLiveGrouping = canChangeLiveGrouping;
        }

        public bool CanChangeLiveSorting { get; }
        public bool CanChangeLiveFiltering { get; }
        public bool CanChangeLiveGrouping { get; }
        public bool? IsLiveSorting { get; set; }
        public bool? IsLiveFiltering { get; set; }
        public bool? IsLiveGrouping { get; set; }
        public global::Windows.Foundation.Collections.IObservableVector<string> LiveSortingProperties { get; } = new AppObservableVector<string>();
        public global::Windows.Foundation.Collections.IObservableVector<string> LiveFilteringProperties { get; } = new AppObservableVector<string>();
        public global::Windows.Foundation.Collections.IObservableVector<string> LiveGroupingProperties { get; } = new AppObservableVector<string>();
    }

    // An AppShapingView that follows the GroupDescriptions it holds through INotifyPropertyChanged, as a WPF view does,
    // and recomputes when one changes. Each change is recorded as "Property=PropertyName".
    internal sealed partial class AppGroupFollowingView : AppShapingView
    {
        private readonly List<GroupDescription> m_followed = new List<GroupDescription>();

        public AppGroupFollowingView(IEnumerable<object> items)
            : base(items)
        {
            GroupDescriptions.VectorChanged += (sender, args) => Follow();
        }

        public List<string> Changes { get; } = new List<string>();

        private void Follow()
        {
            foreach (var description in m_followed)
            {
                description.PropertyChanged -= OnGroupDescriptionChanged;
            }
            m_followed.Clear();
            m_followed.AddRange(GroupDescriptions);
            foreach (var description in m_followed)
            {
                description.PropertyChanged += OnGroupDescriptionChanged;
            }
        }

        private void OnGroupDescriptionChanged(object sender, PropertyChangedEventArgs args)
        {
            Changes.Add(args.PropertyName + "=" + (sender as PropertyGroupDescription)?.PropertyName);
            Refresh();
        }
    }
}
