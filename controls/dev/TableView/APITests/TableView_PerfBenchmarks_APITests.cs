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
using System.Diagnostics;
using System.Linq;
using System.Runtime.CompilerServices;

using WEX.Logging.Interop;
using WEX.TestExecution;
using WEX.TestExecution.Markup;

using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.TableViewTestHelpers;
using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.TableViewTreeTestHelpers;

using SortDescription = Microsoft.UI.Xaml.Data.SortDescription;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    // Timings of the CollectionViewSource shaping engine and TableView's tree over it. Not part of a normal run:
    // te.exe ... /select:"@Name='*CollectionViewPerfBenchmarks*'" /runIgnoredTests. Each result is logged as
    // "BENCH|<scenario>|<items>|<milliseconds>".
    [TestClass]
    [TestProperty("Ignore", "True")]
    public class CollectionViewPerfBenchmarks : TableViewApiTestBase
    {
        private static readonly int[] s_sizes = { 10_000, 100_000 };

        [TestMethod]
        [TestProperty("Description", "Times the first sort and a Refresh of a filtered, sorted view.")]
        public void BenchSortAndRefresh()
        {
            foreach (var n in s_sizes)
            {
                RunOnUIThread.Execute(() =>
                {
                    var rows = MakeRows(n, seed: 1);
                    var cvs = new CollectionViewSource { Source = rows };
                    cvs.SortDescriptions.Add(new SortDescription(nameof(BenchRow.Name), CollectionViewSortDirection.Ascending));
                    var view = cvs.View;
                    Verify.AreEqual(n, view.Count);
                    Report("SortString.Refresh", n, Median(() => ((ICollectionViewShaping)view).Refresh()));

                    var intSorted = new CollectionViewSource { Source = rows };
                    intSorted.SortDescriptions.Add(new SortDescription(nameof(BenchRow.Score), CollectionViewSortDirection.Ascending));
                    intSorted.SortDescriptions.Add(new SortDescription(nameof(BenchRow.Id), CollectionViewSortDirection.Descending));
                    var intView = intSorted.View;
                    Report("SortInt2.Refresh", n, Median(() => ((ICollectionViewShaping)intView).Refresh()));

                    var filtered = new CollectionViewSource { Source = rows };
                    filtered.SortDescriptions.Add(new SortDescription(nameof(BenchRow.Name), CollectionViewSortDirection.Ascending));
                    ((ICollectionViewShaping)filtered.View).Filter = item => ((BenchRow)item).Score % 2 == 0;
                    var filteredView = filtered.View;
                    Report("FilterSortString.Refresh", n, Median(() => ((ICollectionViewShaping)filteredView).Refresh()));
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "Times single source inserts and removes on a sorted flat view and a sorted view grouped into 100 groups.")]
        public void BenchIncrementalChanges()
        {
            const int changes = 200;
            foreach (var n in s_sizes)
            {
                foreach (var grouped in new[] { false, true })
                {
                    RunOnUIThread.Execute(() =>
                    {
                        var rows = MakeRows(n, seed: 2);
                        var cvs = new CollectionViewSource { Source = rows };
                        cvs.SortDescriptions.Add(new SortDescription(nameof(BenchRow.Name), CollectionViewSortDirection.Ascending));
                        if (grouped)
                        {
                            cvs.GroupDescriptions.Add(new PropertyGroupDescription(nameof(BenchRow.Team100)));
                        }
                        Verify.AreEqual(n, cvs.View.Count);

                        var random = new Random(3);
                        var name = grouped ? "Grouped100" : "Flat";
                        var insertMs = Time(() =>
                        {
                            for (var i = 0; i < changes; i++)
                            {
                                rows.Insert(random.Next(rows.Count + 1), NewRow(n + i, random));
                            }
                        });
                        Report($"{name}.InsertEach", n, insertMs / changes);

                        var removeMs = Time(() =>
                        {
                            for (var i = 0; i < changes; i++)
                            {
                                rows.RemoveAt(random.Next(rows.Count));
                            }
                        });
                        Report($"{name}.RemoveEach", n, removeMs / changes);

                        var replaceMs = Time(() =>
                        {
                            for (var i = 0; i < changes; i++)
                            {
                                rows[random.Next(rows.Count)] = NewRow(2 * n + i, random);
                            }
                        });
                        Report($"{name}.ReplaceEach", n, replaceMs / changes);
                        Verify.AreEqual(n, cvs.View.Count);
                    });
                }
            }
        }

        [TestMethod]
        [TestProperty("Description", "Times grouping a sorted view into 1000 groups, and into three levels.")]
        public void BenchGrouping()
        {
            foreach (var n in s_sizes)
            {
                RunOnUIThread.Execute(() =>
                {
                    var rows = MakeRows(n, seed: 4);
                    var cvs = new CollectionViewSource { Source = rows };
                    cvs.SortDescriptions.Add(new SortDescription(nameof(BenchRow.Name), CollectionViewSortDirection.Ascending));
                    var view = cvs.View;
                    Verify.AreEqual(n, view.Count);

                    Report("Group1k.Regroup", n, Time(() => cvs.GroupDescriptions.Add(new PropertyGroupDescription(nameof(BenchRow.Team1k)))));
                    Verify.AreEqual(1000, view.CollectionGroups.Count);
                    Report("Group1k.Refresh", n, Time(() => ((ICollectionViewShaping)view).Refresh()));

                    var ignoreCase = new PropertyGroupDescription(nameof(BenchRow.Team1k), null, CollectionViewStringComparison.CurrentCultureIgnoreCase);
                    Report("Group1kCultureIgnoreCase.Regroup", n, Time(() => cvs.GroupDescriptions[0] = ignoreCase));

                    cvs.GroupDescriptions.Clear();
                    Report("Group3Levels.Regroup", n, Time(() =>
                    {
                        using (cvs.DeferRefresh())
                        {
                            cvs.GroupDescriptions.Add(new PropertyGroupDescription(nameof(BenchRow.Team10)));
                            cvs.GroupDescriptions.Add(new PropertyGroupDescription(nameof(BenchRow.Bucket)));
                            cvs.GroupDescriptions.Add(new PropertyGroupDescription(nameof(BenchRow.Shard)));
                        }
                    }));
                    Verify.AreEqual(10, view.CollectionGroups.Count);
                    Verify.AreEqual(n, view.Count);
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "Times grouping into 1000 groups by an app GroupDescription subclass, with and without a NamesMatch override.")]
        public void BenchCustomGroupDescription()
        {
            foreach (var n in s_sizes)
            {
                RunOnUIThread.Execute(() =>
                {
                    var rows = MakeRows(n, seed: 8);
                    var cvs = new CollectionViewSource { Source = rows };
                    cvs.SortDescriptions.Add(new SortDescription(nameof(BenchRow.Name), CollectionViewSortDirection.Ascending));
                    var view = cvs.View;
                    Verify.AreEqual(n, view.Count);

                    Report("CustomGroup1k.Regroup", n, Time(() => cvs.GroupDescriptions.Add(new BenchTeamGroupDescription())));
                    Verify.AreEqual(1000, view.CollectionGroups.Count);
                    var replaceMs = Time(() =>
                    {
                        var random = new Random(9);
                        for (var i = 0; i < 200; i++)
                        {
                            rows[random.Next(rows.Count)] = NewRow(3 * n + i, random);
                        }
                    });
                    Report("CustomGroup1k.ReplaceEach", n, replaceMs / 200);

                    cvs.GroupDescriptions.Clear();
                    Report("CustomGroup1kNamesMatch.Regroup", n, Time(() => cvs.GroupDescriptions.Add(new BenchTeamNamesMatchGroupDescription())));
                    Verify.AreEqual(1000, view.CollectionGroups.Count);
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "Times a live sorting tick in which 1000 rows, or 90% of the rows, change their sort key.")]
        public void BenchLiveSortingTick()
        {
            foreach (var n in s_sizes)
            {
                foreach (var grouped in new[] { false, true })
                {
                    RunOnUIThread.Execute(() =>
                    {
                        var rows = MakeRows(n, seed: 5);
                        var cvs = new CollectionViewSource { Source = rows, IsLiveSortingRequested = true };
                        cvs.SortDescriptions.Add(new SortDescription(nameof(BenchRow.Score), CollectionViewSortDirection.Ascending));
                        if (grouped)
                        {
                            cvs.GroupDescriptions.Add(new PropertyGroupDescription(nameof(BenchRow.Team100)));
                        }
                        ICollectionView view = null;
                        var name = grouped ? "LiveGrouped100" : "LiveFlat";
                        // The first sort and one observer per row.
                        Report($"{name}.Create", n, Time(() => view = cvs.View));
                        var shaping = (ICollectionViewShaping)view;
                        Verify.AreEqual(n, view.Count);

                        Report($"{name}.Setup", n, Time(() => shaping.Refresh()));

                        var random = new Random(6);
                        var resets = 0;
                        var moves = 0;
                        view.VectorChanged += (sender, args) =>
                        {
                            if (args.CollectionChange == global::Windows.Foundation.Collections.CollectionChange.Reset)
                            {
                                resets++;
                            }
                            else if (args.CollectionChange == global::Windows.Foundation.Collections.CollectionChange.ItemInserted)
                            {
                                moves++;
                            }
                        };
                        foreach (var changed in new[] { 50, 255, 256, 1000, n * 9 / 10 })
                        {
                            resets = 0;
                            moves = 0;
                            var ms = Time(() =>
                            {
                                using (shaping.DeferRefresh())
                                {
                                    for (var i = 0; i < changed; i++)
                                    {
                                        rows[random.Next(rows.Count)].Score = random.Next(1_000_000);
                                    }
                                }
                            });
                            var tick = changed == n * 9 / 10 ? "Tick90pct" : (changed == 1000 ? "Tick1k" : $"Tick{changed}");
                            Report($"{name}.{tick}", n, ms);
                            Log.Comment($"BENCHCHANGES|{name}.{tick}|{n}|resets={resets}|moves={moves}");
                        }

                        var previous = int.MinValue;
                        if (!grouped)
                        {
                            foreach (BenchRow row in view)
                            {
                                Verify.IsTrue(row.Score >= previous, "The view is sorted after the ticks.");
                                previous = row.Score;
                            }
                        }
                    });
                }
            }
        }

        [TestMethod]
        [TestProperty("Description", "Times a sorted nested tree: expansion, child-list inserts/removals and explicit leaf moves between parents.")]
        public void BenchTree()
        {
            Log.Comment("Tree input is nested Children collections. The retired Tree.ReparentTurnEach key-replacement metric is replaced by Tree.MoveLeafBetweenParentsTurnEach (two child-list edits).");
            foreach (var n in s_sizes)
            {
                ObservableCollection<BenchRow> rows = null;
                TableView tableView = null;
                RunOnUIThread.Execute(() =>
                {
                    rows = MakeTreeRows(n);
                    var cvs = new CollectionViewSource { Source = rows };
                    cvs.SortDescriptions.Add(new SortDescription(nameof(BenchRow.Score), CollectionViewSortDirection.Ascending));
                    var ms = Time(() =>
                    {
                        tableView = CreateTreeTable(cvs.View, nameof(BenchRow.Children));
                        tableView.Tag = cvs;
                        LoadContent(tableView);
                    });
                    Report("Tree.Load", n, ms);
                    Verify.AreEqual(n, cvs.View.Count, "The view retains the complete nested preorder.");
                });
                SettleLayout(tableView);
                Verify.AreEqual(n / 10, CountProjected(tableView), "Only roots start projected.");

                RunOnUIThread.Execute(() => Report("Tree.ExpandAll", n, Time(() => tableView.ExpandAllRows())));
                SettleLayout(tableView);
                Verify.AreEqual(n, CountProjected(tableView), "Every nested row is expanded.");

                var total = 0.0;
                const int inserts = 5;
                for (var i = 0; i < inserts; i++)
                {
                    RunOnUIThread.Execute(() =>
                    {
                        var row = new BenchRow(n + 1 + i, "Inserted", i);
                        var children = rows[i].Children;
                        total += Time(() => children.Insert(children.Count / 2, row));
                    });
                    SettleLayout(tableView);
                }
                Report("Tree.InsertEach", n, total / inserts);

                total = 0.0;
                for (var i = 0; i < inserts; i++)
                {
                    RunOnUIThread.Execute(() =>
                    {
                        var children = rows[rows.Count - 1 - 2 * i].Children;
                        total += Time(() => children.RemoveAt(children.Count - 1));
                    });
                    SettleLayout(tableView);
                }
                Report("Tree.RemoveLeafEach", n, total / inserts);
                Verify.AreEqual(n, CountProjected(tableView), "Five inserts and five leaf removals preserve the row count.");

                // Through the end of the dispatcher turn, which holds any work the tree defers.
                Report("Tree.TurnBaseline", n, Enumerable.Range(0, inserts).Select(_ => TimeThroughTurn(() => { })).Average());
                total = 0.0;
                for (var i = 0; i < inserts; i++)
                {
                    var row = new BenchRow(n + 101 + i, "Inserted", i);
                    var children = rows[i].Children;
                    total += TimeThroughTurn(() => children.Insert(children.Count / 2, row));
                    SettleLayout(tableView);
                }
                Report("Tree.InsertTurnEach", n, total / inserts);

                total = 0.0;
                for (var i = 0; i < inserts; i++)
                {
                    var children = rows[rows.Count - 1 - 2 * i].Children;
                    total += TimeThroughTurn(() => children.RemoveAt(children.Count - 1));
                    SettleLayout(tableView);
                }
                Report("Tree.RemoveLeafTurnEach", n, total / inserts);
                Verify.AreEqual(n, CountProjected(tableView), "Turn-settled inserts and removals preserve the row count.");

                total = 0.0;
                for (var i = 0; i < inserts; i++)
                {
                    var from = rows[rows.Count - 1 - i].Children;
                    var to = rows[(rows.Count - 1 - i + 7 * (i + 1)) % rows.Count].Children;
                    var leaf = from[from.Count - 1];
                    total += TimeThroughTurn(() =>
                    {
                        from.Remove(leaf);
                        to.Add(leaf);
                    });
                    SettleLayout(tableView);
                }
                Report("Tree.MoveLeafBetweenParentsTurnEach", n, total / inserts);
                Verify.AreEqual(n, CountProjected(tableView), "Moving leaves does not replace or lose any row.");

                RunOnUIThread.Execute(() => Report("Tree.CollapseAll", n, Time(() => tableView.CollapseAllRows())));
                SettleLayout(tableView);
                RunOnUIThread.Execute(() => Content = null);
                IdleSynchronizer.Wait();
            }
        }

        // Preserves the main-branch comparison's shape and settlement boundary, not its retired key-reconstruction input:
        // n/10 roots with nine children each, three loads followed by five nested inserts.
        [TestMethod]
        [TestProperty("Description", "Times a settled tree load and a settled single insert, as the main-branch comparison does.")]
        public void BenchTreeCompare()
        {
            Log.Comment("Tree.LoadSettled now includes nested Children discovery rather than reconstruction from flat parent keys; historical key-based timings are not the same input contract.");
            foreach (var n in s_sizes)
            {
                var loads = new List<double>();
                ObservableCollection<BenchRow> rows = null;
                TableView tableView = null;
                for (var run = 0; run < 3; run++)
                {
                    rows = MakeTreeRows(n);
                    var source = rows;
                    loads.Add(TimeSettled(() =>
                    {
                        tableView = CreateTreeTable(source, nameof(BenchRow.Children));
                        LoadContent(tableView);
                    }));
                    SettleLayout(tableView);
                    Verify.AreEqual(n / 10, CountProjected(tableView), "Only the roots are projected.");
                    if (run < 2)
                    {
                        RunOnUIThread.Execute(() => Content = null);
                        IdleSynchronizer.Wait();
                    }
                }
                loads.Sort();
                Report("Tree.LoadSettled", n, loads[1]);

                RunOnUIThread.Execute(() => tableView.ExpandAllRows());
                SettleLayout(tableView);
                var inserts = new List<double>();
                for (var i = 0; i < 5; i++)
                {
                    var row = new BenchRow(n + 1 + i, "Inserted" + i, i);
                    var children = rows[n / 20 + i].Children;
                    inserts.Add(TimeSettled(() => children.Insert(children.Count / 2, row)));
                    SettleLayout(tableView);
                }
                inserts.Sort();
                Report("Tree.InsertOneSettled", n, inserts[2]);
                Verify.AreEqual(n + 5, CountProjected(tableView), "The inserted rows are projected.");
                RunOnUIThread.Execute(() => Content = null);
                IdleSynchronizer.Wait();
            }
        }

        [TestMethod]
        [TestProperty("Description", "Baseline for the per-row prepare cost of flat and grouped (not tree) rows: a settled load and twenty settled scroll steps that recycle every realized row.")]
        public void BenchFlatAndGroupedPrepare()
        {
            const int n = 10_000;
            foreach (var grouped in new[] { false, true })
            {
                var name = grouped ? "Grouped" : "Flat";
                TableView tableView = null;
                // Flat/grouped baselines must still contain all n rows in their original Id/source order.
                var rows = new ObservableCollection<BenchRow>(MakeTreeRows(n)
                    .SelectMany(root => new[] { root }.Concat(root.Children)).OrderBy(row => row.Id));
                Report($"{name}.LoadSettled", n, TimeSettled(() =>
                {
                    var cvs = new CollectionViewSource { Source = rows };
                    if (grouped)
                    {
                        cvs.GroupDescriptions.Add(new PropertyGroupDescription(nameof(BenchRow.Team100)));
                    }
                    tableView = CreateTreeTable(cvs.View);
                    LoadContent(tableView);
                }));
                SettleLayout(tableView);
                Verify.AreEqual(n + (grouped ? 100 : 0), CountProjected(tableView),
                    "The non-tree baseline still projects all rows and, when grouped, its 100 headers.");

                var steps = new List<double>();
                for (var step = 1; step <= 20; step++)
                {
                    var offset = step * 2000.0;
                    steps.Add(TimeSettled(() => GetBodyScroller(tableView).ChangeView(null, offset, null, true)));
                }
                steps.Sort();
                Report($"{name}.ScrollStepSettled", n, steps[steps.Count / 2]);
                RunOnUIThread.Execute(() => Content = null);
                IdleSynchronizer.Wait();
            }
        }

        private static int CountProjected(TableView tableView)
        {
            var count = 0;
            RunOnUIThread.Execute(() => count = GetProjectedCount(tableView));
            return count;
        }

        // From the UI-thread call until a low-priority dispatcher callback that has run a layout pass.
        private double TimeSettled(Action action)
        {
            var elapsed = 0.0;
            using (var done = new global::System.Threading.ManualResetEventSlim(false))
            {
                RunOnUIThread.Execute(() =>
                {
                    var queue = Microsoft.UI.Dispatching.DispatcherQueue.GetForCurrentThread();
                    var stopwatch = Stopwatch.StartNew();
                    action();
                    queue.TryEnqueue(Microsoft.UI.Dispatching.DispatcherQueuePriority.Low, () =>
                    {
                        Content?.UpdateLayout();
                        elapsed = stopwatch.Elapsed.TotalMilliseconds;
                        done.Set();
                    });
                });
                Verify.IsTrue(done.Wait(TimeSpan.FromSeconds(300)), "The work settled.");
            }
            return elapsed;
        }

        [TestMethod]
        [TestProperty("Description", "Times how long the UI thread takes to release views and groups the GC found unreachable: many small grouped views (over copies, or live over one shared source), and one view with many groups.")]
        public void BenchTeardown()
        {
            var baseline = DrainAfterCollect();
            Report("Teardown.Baseline", 0, baseline);
            foreach (var live in new[] { false, true })
            {
                // Created in one UI turn, so nothing created is released before the turn ends: the creation time grows
                // faster than the count, the drain does not.
                foreach (var views in live ? new[] { 25, 50, 100 } : new[] { 100, 400, 1600 })
                {
                    var created = 0.0;
                    RunOnUIThread.Execute(() => created = Time(() => CreateGroupedViews(views, 60, live)));
                    var drained = DrainAfterCollect();
                    var name = live ? "Teardown.LiveViewsOverOneSource" : "Teardown.ViewsOverCopies";
                    Report($"{name}.Create", views, created);
                    Report($"{name}.CreatePerView", views, created / views);
                    Report($"{name}.Drain", views, drained);
                    Report($"{name}.DrainPerView", views, (drained - baseline) / views);
                }
            }
            foreach (var views in new[] { 25, 100 })
            {
                var created = 0.0;
                for (var i = 0; i < views; i++)
                {
                    RunOnUIThread.Execute(() => created += Time(() => CreateGroupedViews(1, 60, live: true)));
                }
                Report("Teardown.LiveViewsOneTurnEach.CreatePerView", views, created / views);
                Report("Teardown.LiveViewsOneTurnEach.Drain", views, DrainAfterCollect());
            }
            foreach (var n in s_sizes)
            {
                RunOnUIThread.Execute(() => CreateGroupedViews(1, n, live: false, team: nameof(BenchRow.Team1k)));
                Report("Teardown.OneView1kGroups.Drain", n, DrainAfterCollect());
            }
        }

        [MethodImpl(MethodImplOptions.NoInlining)]
        private static void CreateGroupedViews(int views, int n, bool live, string team = nameof(BenchRow.Team10))
        {
            var rows = MakeRows(n, seed: 9);
            for (var i = 0; i < views; i++)
            {
                var cvs = new CollectionViewSource { Source = live ? (object)rows : rows.ToList() };
                cvs.SortDescriptions.Add(new SortDescription(nameof(BenchRow.Score), CollectionViewSortDirection.Ascending));
                cvs.GroupDescriptions.Add(new PropertyGroupDescription(team));
                cvs.GroupDescriptions.Add(new PropertyGroupDescription(nameof(BenchRow.Bucket)));
                var view = cvs.View;
                if (live)
                {
                    var liveShaping = (ICollectionViewLiveShaping)view;
                    liveShaping.IsLiveSorting = true;
                    liveShaping.IsLiveGrouping = true;
                }
                Verify.IsGreaterThan(view.CollectionGroups.Count, 0);
            }
        }

        // From the first GC until the UI thread is idle, retrying IdleSynchronizer's 10 s wait.
        private static double DrainAfterCollect()
        {
            var stopwatch = Stopwatch.StartNew();
            GC.Collect();
            GC.WaitForPendingFinalizers();
            GC.Collect();
            for (var attempt = 1; attempt <= 12; attempt++)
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
                Log.Comment($"idle wait {attempt} failed after {stopwatch.ElapsedMilliseconds} ms: {error}");
            }
            return stopwatch.Elapsed.TotalMilliseconds;
        }

        private static ObservableCollection<BenchRow> MakeRows(int n, int seed)
        {
            var random = new Random(seed);
            var rows = new List<BenchRow>(n);
            for (var i = 0; i < n; i++)
            {
                rows.Add(NewRow(i, random));
            }
            return new ObservableCollection<BenchRow>(rows);
        }

        private static BenchRow NewRow(int id, Random random)
        {
            var chars = new char[8];
            for (var c = 0; c < chars.Length; c++)
            {
                var letter = (char)('a' + random.Next(26));
                chars[c] = random.Next(4) == 0 ? char.ToUpperInvariant(letter) : letter;
            }
            return new BenchRow(id, new string(chars), random.Next(1_000_000));
        }

        // n/10 roots, each with nine children.
        private static ObservableCollection<BenchRow> MakeTreeRows(int n)
        {
            var rootCount = n / 10;
            var random = new Random(7);
            var roots = new ObservableCollection<BenchRow>();
            for (var i = 0; i < n; i++)
            {
                var row = new BenchRow(i + 1, $"R{i}", random.Next(1_000_000));
                if (i < rootCount)
                {
                    roots.Add(row);
                }
                else
                {
                    roots[i % rootCount].Children.Add(row);
                }
            }
            return roots;
        }

        private static double Time(Action action)
        {
            var stopwatch = Stopwatch.StartNew();
            action();
            return stopwatch.Elapsed.TotalMilliseconds;
        }

        private static double TimeThroughTurn(Action action)
        {
            var elapsed = 0.0;
            using (var done = new global::System.Threading.ManualResetEventSlim(false))
            {
                RunOnUIThread.Execute(() =>
                {
                    var queue = Microsoft.UI.Dispatching.DispatcherQueue.GetForCurrentThread();
                    var stopwatch = Stopwatch.StartNew();
                    action();
                    queue.TryEnqueue(() =>
                    {
                        elapsed = stopwatch.Elapsed.TotalMilliseconds;
                        done.Set();
                    });
                });
                Verify.IsTrue(done.Wait(TimeSpan.FromSeconds(60)), "The turn ended.");
            }
            return elapsed;
        }
        private static double Median(Action action)
        {
            var samples = Enumerable.Range(0, 3).Select(_ => Time(action)).OrderBy(ms => ms).ToList();
            return samples[1];
        }

        private static void Report(string scenario, int n, double ms)
        {
            Log.Comment($"BENCH|{scenario}|{n}|{ms:F3}");
        }
    }

    internal sealed class BenchTeamGroupDescription : GroupDescription
    {
        protected override object GroupNameFromItemCore(object item, int level, string culture) => ((BenchRow)item).Team1k;
    }

    internal sealed class BenchTeamNamesMatchGroupDescription : GroupDescription
    {
        protected override object GroupNameFromItemCore(object item, int level, string culture) => ((BenchRow)item).Team1k;

        protected override bool NamesMatchCore(object groupName, object itemName) => string.Equals((string)groupName, (string)itemName, StringComparison.Ordinal);
    }

    internal sealed class BenchRow : INotifyPropertyChanged
    {
        private int _score;

        public BenchRow(int id, string name, int score)
        {
            Id = id;
            Name = name;
            _score = score;
            Team100 = $"T{id % 100:D2}";
            Team1k = $"K{id % 1000:D3}";
            Team10 = $"G{id % 10}";
            Bucket = (id / 10) % 10;
            Shard = $"S{(id / 100) % 10}";
        }

        public int Id { get; }
        public string Name { get; }
        public ObservableCollection<BenchRow> Children { get; } = new ObservableCollection<BenchRow>();
        public string Team100 { get; }
        public string Team1k { get; }
        public string Team10 { get; }
        public int Bucket { get; }
        public string Shard { get; }
        public int Score { get => _score; set => Set(ref _score, value); }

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
}
