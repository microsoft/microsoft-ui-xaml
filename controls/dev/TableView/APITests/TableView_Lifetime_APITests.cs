// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation.Provider;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Tabular;
using Microsoft.UI.Xaml.Data;
using MUXControlsTestApp.Utilities;
using System;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.Collections.Specialized;
using System.ComponentModel;
using System.Linq;
using System.Runtime.CompilerServices;

using WEX.Logging.Interop;
using WEX.TestExecution;
using WEX.TestExecution.Markup;

using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.TableViewTestHelpers;
using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.TableViewRowTestHelpers;
using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.TableViewLifetimeTestHelpers;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    // Each test keeps the would-be rooter (source, items, peers) alive; dropping both would prove nothing.
    [TestClass]
    public class TableViewLifetimeTests : TableViewApiTestBase
    {
        [TestMethod]
        [TestProperty("Description", "Verifies rebuilt text headers avoid self-referencing padding bindings and are collected while their TableView remains loaded.")]
        public void VerifyRebuiltTextHeadersAreCollected()
        {
            TableView tableView = null;
            var tracked = new Dictionary<string, WeakReference>();

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableView(MakeManyItems(40), headers: new[] { "Name", "Role" }, width: 400, height: 300);
                LoadContent(tableView);
            });
            SettleAfterLoad();

            RunOnUIThread.Execute(() =>
            {
                var headers = FindVisualChildrenByType<TableViewColumnHeader>(tableView);
                Verify.AreEqual(2, headers.Count);
                foreach (var header in headers)
                {
                    Verify.IsNotNull(header.Content as TextBlock);
                    var presenter = header.FindVisualChildByName("PART_ContentPresenter");
                    Verify.IsNotNull(presenter);
                    var name = $"Header {tracked.Count / 2}";
                    tracked[name] = new WeakReference(header);
                    tracked[name + " presenter"] = new WeakReference(presenter);
                }
                tableView.Density = TableViewDensity.Compact;
                tableView.UpdateLayout();
                foreach (var header in headers)
                {
                    Verify.IsNull(header.Content, "Rebuilding must release the old generated header content.");
                    var presenter = (ContentPresenter)header.FindVisualChildByName("PART_ContentPresenter");
                    var binding = presenter.GetBindingExpression(ContentPresenter.PaddingProperty);
                    Verify.IsNotNull(binding, "Releasing generated content must restore the padding binding.");
                    Verify.IsNull(binding.ParentBinding.Source,
                        "A restored padding binding must not strongly root its owning header through Source.");
                }
            });
            SettleAfterLoad();

            AssertCollected(tracked);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(tableView.IsLoaded, "The table must outlive the released headers.");
                Verify.AreEqual(2, FindVisualChildrenByType<TableViewColumnHeader>(tableView).Count);
            });
            GC.KeepAlive(tableView);
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a TableView is collected after it is unloaded, while the items source it was bound to stays alive.")]
        public void VerifyTableViewIsCollectedWhileItsItemsSourceOutlivesIt()
        {
            var items = new ObservableCollection<Person>(MakeManyItems(40));
            var tracked = new Dictionary<string, WeakReference>();

            RunOnUIThread.Execute(() => CreateAndLoadTable(items, tracked));

            SettleAfterLoad();

            RunOnUIThread.Execute(() => Content = null);

            AssertCollected(tracked);

            Verify.AreEqual(40, items.Count, "The items source must still be alive after the table was collected.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a TableView bound through a shaped source with live sort-key tracking is still collected after unload.")]
        public void VerifyTableViewIsCollectedAfterShapedSourceWithLiveTracking()
        {
            var items = new ObservableCollection<NotifyingPerson>(
                Enumerable.Range(0, 40).Select(i => new NotifyingPerson { Name = $"Person {i}", Role = $"Role {i % 5}" }));

            var tracked = new Dictionary<string, WeakReference>();

            RunOnUIThread.Execute(() => CreateAndLoadShapedTable(items, tracked));

            SettleAfterLoad();

            RunOnUIThread.Execute(() => Content = null);

            AssertCollected(tracked);

            // Raised on the UI thread so a surviving handler shows up as a leak, not a cross-thread error.
            RunOnUIThread.Execute(() => items[0].Role = "Changed");

            IdleSynchronizer.Wait();
            Verify.AreEqual(40, items.Count, "The items must still be alive after the table was collected.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies rebuilding cells on recycled rows releases the old item's PropertyChanged binding subscriptions.")]
        public void VerifyRecycledCellsReleaseDataItemBindingSubscriptions()
        {
            var allItems = Enumerable.Range(0, 100)
                .Select(i => new NotifyingPerson { Name = $"Person {i}", Role = $"Role {i % 5}" })
                .ToList();
            var items = new ObservableCollection<NotifyingPerson>(allItems);
            TableView tableView = null;
            int baselineSubscriptions = 0;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableView(items, headers: new[] { "Name", "Role" }, width: 400, height: 240);
                tableView.Columns[1].DisplayMemberBinding =
                    new Binding { Source = allItems[0], Path = new PropertyPath("Role") };
                tableView.Columns[0].CellToolTipBinding =
                    new Binding { Source = allItems[0], Path = new PropertyPath("Name") };
                LoadContent(tableView);
            });
            SettleAfterLoad();

            RunOnUIThread.Execute(() =>
            {
                foreach (var row in GetRealizedRows(tableView))
                {
                    GetCellPeer(row, 0);
                }

                baselineSubscriptions = allItems.Sum(item => item.PropertyChangedSubscriberCount);
                Verify.IsGreaterThan(baselineSubscriptions, 0, "Realized bindings must subscribe to their source items.");
            });

            foreach (var cycle in Enumerable.Range(0, 3))
            {
                RunOnUIThread.Execute(() =>
                {
                    while (items.Count > 1)
                    {
                        items.RemoveAt(items.Count - 1);
                    }
                    tableView.UpdateLayout();
                });
                SettleAfterLoad();

                RunOnUIThread.Execute(() =>
                {
                    foreach (var item in allItems.Skip(1))
                    {
                        items.Add(item);
                    }
                    tableView.UpdateLayout();
                });
                SettleAfterLoad();
            }

            CollectGarbage();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(
                    baselineSubscriptions,
                    allItems.Sum(item => item.PropertyChangedSubscriberCount),
                    "Repeatedly filtering and restoring the source must not retain discarded cell bindings.");
            });
            GC.KeepAlive(tableView);
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a TableViewSource whose shaping delegates capture the source is collected after its TableView unloads (GitHub #12474).")]
        [TestProperty("data:Shaping", "{GroupBy, GroupByWithIdentity, Sort, Filter, ParentBy}")]
        public void VerifyShapedSourceIsCollectedWhenItsDelegatesCaptureIt()
        {
            var shaping = ((string)TestContext.DataRow["Shaping"]).Trim();
            var items = new ObservableCollection<Person>(MakeManyItems(40));
            var tracked = new Dictionary<string, WeakReference>();

            RunOnUIThread.Execute(() => CreateAndLoadSelfCapturingShapedTable(items, shaping, tracked));

            SettleAfterLoad();

            RunOnUIThread.Execute(() => Content = null);

            AssertCollected(tracked);

            Verify.AreEqual(40, items.Count, "The items must still be alive after the source was collected.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a cleared or replaced shaping delegate is released while its TableViewSource stays alive.")]
        [TestProperty("data:Change", "{ClearGroupBy, ReplaceGroupBy, ClearFilter, ReplaceFilter, ClearSort, RemoveSort}")]
        public void VerifyClearedOrReplacedDelegateIsReleasedWhileTheSourceLives()
        {
            var change = ((string)TestContext.DataRow["Change"]).Trim();
            var items = new ObservableCollection<Person>(MakeManyItems(40));
            var tracked = new Dictionary<string, WeakReference>();
            TableViewSource source = null;
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                source = TableViewSource.From(items);
                tableView = CreateTableView(source, headers: new[] { "Name", "Role" }, width: 400, height: 300);
                LoadContent(tableView);
                tracked["Delegate"] = DeclareThenClearOrReplace(source, change);
                tableView.UpdateLayout();
            });

            SettleAfterLoad();

            AssertCollected(tracked);

            // The replacement delegates must still shape a new item after the GC.
            RunOnUIThread.Execute(() =>
            {
                items.Add(new Person { Name = "Person 40", Role = "Excluded" });
                items.Add(new Person { Name = "Person 41", Role = "Role 41" });
            });
            SettleAfterLoad();

            RunOnUIThread.Execute(() =>
            {
                var projected = GetProjectedItems(tableView);
                switch (change)
                {
                    case "ReplaceGroupBy":
                        Verify.AreEqual(42 * 2, projected.Count, "Grouped by Name, every item must head its own group.");
                        Verify.AreEqual(42, projected.OfType<Person>().Count(), "Every item, including the new one, must project once.");
                        break;
                    case "ReplaceFilter":
                        Verify.AreEqual(41, projected.Count, "The replacement predicate must exclude the new Excluded item.");
                        Verify.IsFalse(projected.OfType<Person>().Any(p => p.Role == "Excluded"), "The Excluded item must be filtered out.");
                        break;
                    default:
                        Verify.AreEqual(42, projected.Count, "With the shaping cleared, every item must project as a plain row.");
                        break;
                }
            });
            GC.KeepAlive(source);
            GC.KeepAlive(tableView);
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a TableViewSource whose shaping delegates capture it keeps shaping across GCs, and after an unload and a reload into a new TableView.")]
        [TestProperty("data:Shaping", "{GroupBy, GroupByWithIdentity, Sort, Filter, ParentBy}")]
        public void VerifyShapedSourceKeepsShapingAcrossUnloadReloadAndCollection()
        {
            var shaping = ((string)TestContext.DataRow["Shaping"]).Trim();
            var grouped = shaping.StartsWith("GroupBy");
            var items = new ObservableCollection<Person>(
                new[] { "A", "B", "A", "B", "C", "A" }.Select((role, i) => new Person { Name = $"Person {i}", Role = role }));
            // GroupBy: 3 headers and 6 rows. Filter drops C; ParentBy nests C, collapsed, under Person 0.
            var shapedCount = grouped ? 6 + 3 : shaping == "Sort" ? 6 : 5;
            var firstTable = new Dictionary<string, WeakReference>();
            TableViewSource source = null;
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                source = CreateSelfCapturingShapedSource(items, shaping);
                firstTable["TableView"] = LoadInNewTable(source);
            });
            SettleAfterLoad();

            RunOnUIThread.Execute(() => Content = null);
            AssertCollected(firstTable);

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableView(source, headers: new[] { "Name", "Role" }, width: 400, height: 600);
                LoadContent(tableView);
            });
            SettleAfterLoad();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(shapedCount, GetProjectedCount(tableView), "A reloaded source must still be shaped.");
                // From here only the loaded table keeps the source and its delegates alive.
                source = null;
            });

            CollectGarbage();

            RunOnUIThread.Execute(() =>
            {
                items.Add(new Person { Name = "Person 6", Role = "D" });
                // Filtered out, or a collapsed child of Person 0 under ParentBy.
                items.Add(new Person { Name = "Person 7", Role = "C" });
            });
            SettleAfterLoad();

            RunOnUIThread.Execute(() =>
            {
                switch (shaping)
                {
                    case "Sort":
                        Verify.AreEqual(shapedCount + 2, GetProjectedCount(tableView), "Both new items must project.");
                        Verify.AreEqual("D", ((Person)GetProjectedItem(tableView, 0)).Role, "The key selector must still sort the new D item first, descending.");
                        break;
                    case "Filter":
                    case "ParentBy":
                        Verify.AreEqual(shapedCount + 1, GetProjectedCount(tableView), "Only the new D item may project as a new row.");
                        Verify.IsFalse(GetProjectedItems(tableView).OfType<Person>().Any(p => p.Name == "Person 7"), "The delegates must still keep Person 7 out of the projection.");
                        break;
                    default:
                        Verify.AreEqual(shapedCount + 2 + 1, GetProjectedCount(tableView), "The key selector must still bucket the new items: one into C, one into a new group D.");
                        var keys = GetProjectedElements(tableView).OfType<TableViewGroupHeader>().Select(h => (h.Content as TableViewGroupInfo)?.Key as string).ToList();
                        Verify.IsTrue(keys.Contains("D"), $"The new item must start group D; groups: {string.Join(", ", keys)}.");
                        break;
                }
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a collection change that reaches a shaped source after the GC collected its delegates, but before the source's posted delete runs, does not throw into the app's collection call.")]
        [TestProperty("data:Shaping", "{GroupBy, GroupByWithIdentity, ParentBy}")]
        public void VerifyCollectionChangeOnCollectedSourceDoesNotThrow()
        {
            var shaping = ((string)TestContext.DataRow["Shaping"]).Trim();
            var items = new ObservableCollection<Person>(MakeManyItems(40));
            var tracked = new Dictionary<string, WeakReference>();

            RunOnUIThread.Execute(() => CreateAndLoadSelfCapturingShapedTable(items, shaping, tracked));
            SettleAfterLoad();
            RunOnUIThread.Execute(() => Content = null);
            SettleAfterLoad();

            var collected = false;
            Exception thrown = null;
            RunOnUIThread.Execute(() =>
            {
                // Collected on the UI thread, so the delete the finalizer posts here cannot run before the Add.
                for (var attempt = 0; attempt < 5 && !collected; attempt++)
                {
                    GC.Collect();
                    GC.WaitForPendingFinalizers();
                    GC.Collect();
                    collected = !tracked["KeySelector"].IsAlive;
                }

                if (collected)
                {
                    try
                    {
                        items.Add(new Person { Name = "Person 40", Role = "Role 40" });
                    }
                    catch (Exception e)
                    {
                        thrown = e;
                    }
                }
            });

            Verify.IsTrue(collected, "Precondition: the key selector was collected while the source was still subscribed.");
            Verify.IsNull(thrown, $"A collection change must not throw into the app once the source is obsolete: {thrown}");
            Verify.AreEqual(41, items.Count, "The app's Add must complete.");
            AssertCollected(tracked);
        }

        // Scenario: an unloaded TableView with a selected row is collected; its release runs on the finalizer thread, so its
        // delete is queued on the UI thread. Before the delete runs, the app removes the selected row, inserts one and resets.
        // Expected: the changes complete and the released table does not handle them (no SelectionChanged).
        // A failure means: the table's subscriptions still call into it, and it reads tracker_refs naming collected objects
        // (under PageHeap, an access violation or a tracker_ref assert).
        [TestMethod]
        [TestProperty("Description", "Verifies source changes that reach an unloaded TableView released on the finalizer thread, before its queued delete runs, do not call into it.")]
        [TestProperty("data:Source", "{Items, Sorted}")]
        public void VerifySourceChangesSkipATableViewReleasedOffThread()
        {
            var sorted = ((string)TestContext.DataRow["Source"]).Trim() == "Sorted";
            var items = new ObservableCollection<Person>(MakeManyItems(40));
            var tracked = new Dictionary<string, WeakReference>();
            var selectionChanges = new int[1];

            RunOnUIThread.Execute(() => CreateAndLoadSelectedTable(items, sorted, tracked, selectionChanges));
            SettleAfterLoad();
            RunOnUIThread.Execute(() => Content = null);
            SettleAfterLoad();

            var collected = false;
            var raisedBefore = 0;
            Exception thrown = null;
            RunOnUIThread.Execute(() =>
            {
                raisedBefore = selectionChanges[0];
                // Collected on the UI thread, so the delete the finalizer posts here cannot run before the changes.
                for (var attempt = 0; attempt < 5 && !collected; attempt++)
                {
                    GC.Collect();
                    GC.WaitForPendingFinalizers();
                    GC.Collect();
                    // The second collect can queue interop finalizers that still hold the table.
                    GC.WaitForPendingFinalizers();
                    collected = !tracked["TableView"].IsAlive;
                }

                if (collected)
                {
                    try
                    {
                        items.RemoveAt(0);
                        items.Insert(0, new Person { Name = "Person 40", Role = "Role 40" });
                        items.Clear();
                    }
                    catch (Exception e)
                    {
                        thrown = e;
                    }
                }
            });
            SettleAfterLoad();

            Verify.IsTrue(collected, "Precondition: the TableView was collected while it was still subscribed to the source.");
            Verify.IsNull(thrown, $"A source change must not reach a released TableView: {thrown}");
            Verify.AreEqual(raisedBefore, selectionChanges[0], "A released TableView must not raise SelectionChanged for later source changes.");
            Verify.AreEqual(0, items.Count, "The app's changes must complete.");
        }

        [MethodImpl(MethodImplOptions.NoInlining)]
        private void CreateAndLoadSelectedTable(ObservableCollection<Person> items, bool sorted, Dictionary<string, WeakReference> tracked, int[] selectionChanges)
        {
            object itemsSource = items;
            if (sorted)
            {
                var source = TableViewSource.From(items);
                source.Sort("Name", SortDirection.Ascending);
                itemsSource = source;
            }

            var tableView = CreateTableView(itemsSource, headers: new[] { "Name", "Role" }, width: 400, height: 300);
            tableView.SelectionChanged += (s, e) => selectionChanges[0]++;
            LoadContent(tableView);
            tableView.UpdateLayout();
            tableView.Select(0);
            Verify.AreEqual(0, tableView.SelectedIndex, "Precondition: row 0 is selected.");

            tracked["TableView"] = new WeakReference(tableView);
        }
        // Scenario: a loaded TableView with a selected row is unloaded and collected.
        // Expected: once the delete its release queued has run, nothing of the table listens to the source anymore.
        // A failure means: the native table (with its rows' ItemsSourceView) leaked, e.g. through a reference it holds to
        // itself that the GC cannot see; the projection's WeakReference alone cannot show that.
        [TestMethod]
        [TestProperty("Description", "Verifies an unloaded TableView, once collected, is deleted: nothing of it still listens to its items source.")]
        [TestProperty("data:Source", "{Items, Sorted}")]
        public void VerifyCollectedTableViewIsDeleted()
        {
            var sorted = ((string)TestContext.DataRow["Source"]).Trim() == "Sorted";
            var items = new SubscriberCountingCollection(MakeManyItems(40));
            var tracked = new Dictionary<string, WeakReference>();
            var selectionChanges = new int[1];

            RunOnUIThread.Execute(() => CreateAndLoadSelectedTable(items, sorted, tracked, selectionChanges));
            SettleAfterLoad();
            RunOnUIThread.Execute(() => Verify.IsGreaterThan(items.Subscribers, 0, "Precondition: the loaded table listens to its source."));

            RunOnUIThread.Execute(() => Content = null);
            AssertCollected(tracked);

            var subscribers = -1;
            for (var attempt = 0; attempt < 5 && subscribers != 0; attempt++)
            {
                CollectGarbage(passes: 1);
                RunOnUIThread.Execute(() => subscribers = items.Subscribers);
            }
            Verify.AreEqual(0, subscribers, "The collected table was deleted and stopped listening to its source.");
        }

        // Scenario: a loaded TableView with a selected row is removed from the tree while the app keeps it, the GC runs,
        // and the app puts the table back and inserts an item that is shown first.
        // Expected: the table follows the source: the new item is shown in the first row and the selection moves with
        // its item.
        // A failure means: the table took itself for released while it was only detached, and ignored its source.
        [TestMethod]
        [TestProperty("Description", "Verifies a TableView kept by the app across removal from the tree and a collection, then put back, still follows its source.")]
        [TestProperty("data:Source", "{Items, Sorted}")]
        public void VerifyTableViewReattachedAfterCollectionFollowsItsSource()
        {
            var sorted = ((string)TestContext.DataRow["Source"]).Trim() == "Sorted";
            var items = new ObservableCollection<Person>(MakeManyItems(40));
            var tracked = new Dictionary<string, WeakReference>();
            var selectionChanges = new int[1];
            TableView tableView = null;
            object selected = null;

            RunOnUIThread.Execute(() =>
            {
                CreateAndLoadSelectedTable(items, sorted, tracked, selectionChanges);
                tableView = (TableView)Content;
                selected = tableView.SelectedItem;
            });
            SettleAfterLoad();

            RunOnUIThread.Execute(() => Content = null);
            SettleAfterLoad();
            CollectGarbage();
            Verify.IsTrue(tracked["TableView"].IsAlive, "Precondition: the app keeps the table.");

            RunOnUIThread.Execute(() => LoadContent(tableView));
            SettleAfterLoad();

            var added = new Person { Name = "A new person", Role = "Role" };
            RunOnUIThread.Execute(() => items.Insert(0, added));
            SettleAfterLoad();

            RunOnUIThread.Execute(() =>
            {
                tableView.UpdateLayout();
                Verify.AreSame(selected, tableView.SelectedItem, "The selection stays on its item.");
                Verify.AreEqual(1, tableView.SelectedIndex, "SelectedIndex moved with the item.");
                var first = GetRowsRepeater(tableView).TryGetElement(0) as FrameworkElement;
                Verify.IsNotNull(first, "The first row is realized.");
                Verify.AreSame(added, first.DataContext, "The first row shows the inserted item.");
            });
        }

        private sealed class SubscriberCountingCollection : ObservableCollection<Person>
        {
            public SubscriberCountingCollection(IEnumerable<Person> items) : base(items) { }

            // Handlers added to the collection; the table's parts remove theirs when they are deleted.
            public int Subscribers { get; private set; }

            public override event NotifyCollectionChangedEventHandler CollectionChanged
            {
                add { Subscribers++; base.CollectionChanged += value; }
                remove { Subscribers--; base.CollectionChanged -= value; }
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies realizing automation peers for a TableView does not keep the control alive after unload.")]
        public void VerifyAutomationPeersDoNotKeepTheTableAlive()
        {
            var items = new ObservableCollection<Person>(MakeManyItems(40));
            var tracked = new Dictionary<string, WeakReference>();

            RunOnUIThread.Execute(() => CreateLoadAndWalkPeers(items, tracked));

            SettleAfterLoad();

            RunOnUIThread.Execute(() => Content = null);

            AssertCollected(tracked);

            Verify.AreEqual(40, items.Count, "The items source must still be alive after the table was collected.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a grouped TableView, its group headers and their group elements are collected after unload, once scrolling and a collapse have rebound the headers (#12443).")]
        public void VerifyGroupHeaderPeersDoNotKeepTheTableAlive()
        {
            var items = Enumerable.Range(0, 80).Select(i => new Person { Name = $"Person {i}", Role = $"G{i / 10}" }).ToList();
            TableViewSource source = null;
            var tracked = new Dictionary<string, WeakReference>();

            RunOnUIThread.Execute(() =>
            {
                source = TableViewSource.From(items);
                source.GroupBy(item => (object)((Person)item).Role);
                CreateAndLoadTable(source, tracked);
            });
            SettleAfterLoad();

            foreach (var step in new object[] { "Collapse", "Expand", 100000.0, 0.0 })
            {
                RunOnUIThread.Execute(() => WalkAndDriveGroupHeaders(tracked, step));
                SettleAfterLoad();
            }

            RunOnUIThread.Execute(() => Content = null);

            AssertCollected(tracked);

            Verify.IsTrue(tracked.Keys.Any(key => key.StartsWith("Group element")), "Precondition: group elements were tracked.");
            Verify.AreEqual(80, items.Count, "The items must still be alive after the table was collected.");
            GC.KeepAlive(source);
        }

        [MethodImpl(MethodImplOptions.NoInlining)]
        private static void WalkAndDriveGroupHeaders(Dictionary<string, WeakReference> tracked, object step)
        {
            var tableView = (TableView)tracked["TableView"].Target;
            AutomationPeer first = null;
            foreach (var header in GetProjectedElements(tableView, false).OfType<TableViewGroupHeader>())
            {
                var own = FrameworkElementAutomationPeer.CreatePeerForElement(header);
                var peer = own.EventsSource ?? own;
                peer.GetName();
                first ??= peer;
                tracked[$"Header {tracked.Count}"] = new WeakReference(header);
                tracked[$"Group element {tracked.Count}"] = new WeakReference(peer);
            }

            if (step is double offset)
            {
                GetBodyScroller(tableView).ChangeView(null, offset, null, true);
                return;
            }
            var provider = (IExpandCollapseProvider)first.GetPattern(PatternInterface.ExpandCollapse);
            if ((string)step == "Collapse") { provider.Collapse(); } else { provider.Expand(); }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies releasing a TableView whose rows were recycled into the template pools does not fail-fast, for both an unloaded table and one in a closed secondary window.")]
        public void VerifyReleasingTableViewWithRecycledRowsDoesNotCrash()
        {
            foreach (var inSecondaryWindow in new[] { false, true })
            {
                var tracked = new Dictionary<string, WeakReference>();
                TableView tableView = null;
                Window window = null;

                try
                {
                    RunOnUIThread.Execute(() =>
                    {
                        EnsureTabularControlsResources();
                        tableView = CreateTableView(MakeManyItems(40), headers: new[] { "Name", "Role" }, width: 400, height: 300);
                        tracked["TableView"] = new WeakReference(tableView);
                        if (inSecondaryWindow)
                        {
                            window = new Window() { Content = tableView };
                            window.Activate();
                        }
                        else
                        {
                            LoadContent(tableView);
                        }
                    });
                    SettleAfterLoad();

                    // Swapping the source recycles the realized rows into the template's pool.
                    RunOnUIThread.Execute(() =>
                    {
                        Verify.IsGreaterThan(GetRealizedRows(tableView).Count, 0, "Rows must be realized before the source swap.");
                        tableView.ItemsSource = MakeManyItems(40);
                        tableView.UpdateLayout();
                    });
                    SettleAfterLoad();

                    RunOnUIThread.Execute(() =>
                    {
                        Verify.IsTrue(RowTemplateIsPooled(tableView), "The row template must carry a RecyclePool so Detach has a pool edge to break.");

                        tableView = null;
                        if (inSecondaryWindow)
                        {
                            window.Close();
                            window = null;
                        }
                        else
                        {
                            Content = null;
                        }
                    });

                    AssertCollected(tracked);
                }
                finally
                {
                    RunOnUIThread.Execute(() =>
                    {
                        window?.Close();
                        MUXControlsTestApp.App.CurrentWindow.Activate();
                    });
                }

                Log.Comment($"Released a TableView with pooled row templates (secondary window: {inSecondaryWindow}) without crashing.");
            }
        }

        // NoInlining so the selector and template do not linger in a stack slot past the call.
        [MethodImpl(MethodImplOptions.NoInlining)]
        private static bool RowTemplateIsPooled(TableView tableView)
        {
            var repeater = (Microsoft.UI.Xaml.Controls.ItemsRepeater)tableView.FindVisualChildByName("PART_RowsRepeater");
            var selector = (Microsoft.UI.Xaml.Controls.DataTemplateSelector)repeater.ItemTemplate;
            var rowTemplate = selector.SelectTemplate(((IList<Person>)tableView.ItemsSource)[0]);
            return rowTemplate != null && Microsoft.UI.Xaml.Controls.RecyclePool.GetPoolInstance(rowTemplate) != null;
        }
        [MethodImpl(MethodImplOptions.NoInlining)]
        private void CreateAndLoadTable(object itemsSource, Dictionary<string, WeakReference> tracked)
        {
            var tableView = CreateTableView(itemsSource, headers: new[] { "Name", "Role" }, width: 400, height: 300);
            LoadContent(tableView);

            tracked["TableView"] = new WeakReference(tableView);
        }

        [MethodImpl(MethodImplOptions.NoInlining)]
        private void CreateAndLoadShapedTable(object itemsSource, Dictionary<string, WeakReference> tracked)
        {
            var source = TableViewSource.From(itemsSource);
            source.Sort("Name", SortDirection.Ascending);

            var tableView = CreateTableView(source, headers: new[] { "Name", "Role" }, width: 400, height: 300);
            LoadContent(tableView);

            tracked["TableView"] = new WeakReference(tableView);
            tracked["TableViewSource"] = new WeakReference(source);
        }

        // Each delegate captures the source, as an app closure that also uses the source does.
        [MethodImpl(MethodImplOptions.NoInlining)]
        private void CreateAndLoadSelfCapturingShapedTable(object itemsSource, string shaping, Dictionary<string, WeakReference> tracked)
        {
            TableViewSource source = null;
            source = TableViewSource.From(itemsSource);
            var key = new TableViewKeySelector(item => source == null ? null : ((Person)item).Role);
            switch (shaping)
            {
                case "GroupBy": source.GroupBy(key); break;
                case "GroupByWithIdentity":
                    var identity = new TableViewIdentitySelector(k => source == null ? null : (string)k);
                    tracked["IdentitySelector"] = new WeakReference(identity);
                    source.GroupBy(key, identity);
                    break;
                case "Sort": source.Sort(key, SortDirection.Descending); break;
                case "Filter":
                    var predicate = new TableViewPredicate(item => source != null);
                    tracked["Predicate"] = new WeakReference(predicate);
                    source.Filter(predicate);
                    break;
                case "ParentBy":
                    var parentKey = new TableViewKeySelector(item => source == null ? "" : null);
                    tracked["ParentKeySelector"] = new WeakReference(parentKey);
                    source.ParentBy(key, parentKey);
                    break;
            }

            var tableView = CreateTableView(source, headers: new[] { "Name", "Role" }, width: 400, height: 300);
            LoadContent(tableView);
            tableView.UpdateLayout();
            Verify.IsGreaterThan(GetRealizedRows(tableView).Count, 0, "The shaped source must project rows.");

            tracked["TableView"] = new WeakReference(tableView);
            tracked["TableViewSource"] = new WeakReference(source);
            if (shaping != "Filter")
            {
                tracked["KeySelector"] = new WeakReference(key);
            }
        }

        // Captures 'change' so the compiler does not cache the delegates in static fields.
        [MethodImpl(MethodImplOptions.NoInlining)]
        private static WeakReference DeclareThenClearOrReplace(TableViewSource source, string change)
        {
            var key = new TableViewKeySelector(item => change == null ? null : ((Person)item).Role);
            var predicate = new TableViewPredicate(item => change != null);
            switch (change)
            {
                case "ClearGroupBy": source.GroupBy(key).ClearGroupBy(); break;
                case "ReplaceGroupBy": source.GroupBy(key).GroupBy(item => change == null ? null : ((Person)item).Name); break;
                case "ClearFilter": source.Filter(predicate).ClearFilter(); return new WeakReference(predicate);
                case "ReplaceFilter": source.Filter(predicate).Filter(item => change != null && ((Person)item).Role != "Excluded"); return new WeakReference(predicate);
                case "ClearSort": source.Sort(key, SortDirection.Ascending).ClearSort(); break;
                case "RemoveSort": source.Sort(key, SortDirection.Ascending).Sort(key, SortDirection.None); break;
            }

            return new WeakReference(key);
        }

        [MethodImpl(MethodImplOptions.NoInlining)]
        private static TableViewSource CreateSelfCapturingShapedSource(object itemsSource, string shaping)
        {
            TableViewSource source = null;
            source = TableViewSource.From(itemsSource);
            TableViewKeySelector role = item => source == null ? null : ((Person)item).Role;
            switch (shaping)
            {
                case "GroupBy": source.GroupBy(role); break;
                case "GroupByWithIdentity": source.GroupBy(role, k => source == null ? null : (string)k); break;
                case "Sort": source.Sort(role, SortDirection.Descending); break;
                case "Filter": source.Filter(item => source != null && ((Person)item).Role != "C"); break;
                case "ParentBy":
                    source.ParentBy(
                        item => source == null ? null : ((Person)item).Name,
                        item => source == null || ((Person)item).Role != "C" ? null : "Person 0");
                    break;
            }

            return source;
        }

        // Scenario: with a handler on the shown rows view (kept referenced), a live tick is posted and the GC then runs on
        // the UI thread, so any rows view whose last reference goes on the finalizer thread has its delete queued behind
        // the tick that changes its rows.
        // Expected: the tick reaches the handler through the shown view, which is still the view the table shows and
        // holds every row, sorted.
        // A failure means: the tick reached the handler through a rows view the table had replaced (main minted one per
        // tick, revived it from its queued delete and then freed it), or the shown view went stale.
        [TestMethod]
        [TestProperty("Description", "Verifies collecting garbage while a live-shaping tick is queued keeps the shown rows view, which raises the tick to its handler and holds the rows sorted.")]
        public void VerifyCollectingDuringLiveTicksKeepsRowsViewsUsable()
        {
            var items = new ObservableCollection<NotifyingPerson>(
                Enumerable.Range(0, 20).Select(i => new NotifyingPerson { Name = $"Person {i}", Role = $"Role {i:D2}" }));
            TableView tableView = null;
            TableViewSource source = null;
            ItemsSourceView subscribed = null;
            object sender = null;
            global::System.Collections.Specialized.NotifyCollectionChangedEventHandler handler = (s, e) => sender = s;

            RunOnUIThread.Execute(() =>
            {
                source = TableViewSource.From(items).Sort(item => ((NotifyingPerson)item).Role, SortDirection.Ascending);
                source.IsLiveShaping = true;
                tableView = CreateTableView(source, headers: new[] { "Name", "Role" }, width: 400, height: 300);
                LoadContent(tableView);
            });
            SettleAfterLoad();

            RunOnUIThread.Execute(() =>
            {
                subscribed = GetRowsRepeater(tableView).ItemsSourceView;
                subscribed.CollectionChanged += handler;
                items[0].Role = "Role 99";
            });
            SettleAfterLoad();

            RunOnUIThread.Execute(() =>
            {
                sender = null;
                items[1].Role = "Role 98";
                for (var pass = 0; pass < 5; pass++)
                {
                    GC.Collect();
                    GC.WaitForPendingFinalizers();
                }
            });
            SettleAfterLoad();

            RunOnUIThread.Execute(() =>
            {
                var view = GetRowsRepeater(tableView).ItemsSourceView;
                Verify.IsTrue(IsSameNativeObject(subscribed, view), "The table still shows the subscribed rows view.");
                Verify.AreEqual(items.Count, view.Count, "The shown rows view holds every row.");
                for (var i = 1; i < view.Count; i++)
                {
                    Verify.IsLessThanOrEqual(
                        string.CompareOrdinal(((NotifyingPerson)view.GetAt(i - 1)).Role, ((NotifyingPerson)view.GetAt(i)).Role), 0,
                        "The rows are sorted by Role.");
                }

                Verify.IsNotNull(sender, "The tick reached the handler.");
                Verify.IsTrue(IsSameNativeObject(sender, view), "The tick came from the shown rows view.");

                subscribed.CollectionChanged -= handler;
            });

            sender = null;
            subscribed = null;
            CollectGarbage();
            GC.KeepAlive(source);
        }

        // A handler's sender can be projected as a plain IInspectable, so compare the native identities.
        private static bool IsSameNativeObject(object first, object second)
        {
            var iidUnknown = new Guid("00000000-0000-0000-C000-000000000046");
            using (var firstUnknown = ((global::WinRT.IWinRTObject)first).NativeObject.As(iidUnknown))
            using (var secondUnknown = ((global::WinRT.IWinRTObject)second).NativeObject.As(iidUnknown))
            {
                return firstUnknown.ThisPtr == secondUnknown.ThisPtr;
            }
        }
        [MethodImpl(MethodImplOptions.NoInlining)]
        private WeakReference LoadInNewTable(TableViewSource source)
        {
            var tableView = CreateTableView(source, headers: new[] { "Name", "Role" }, width: 400, height: 600);
            LoadContent(tableView);
            return new WeakReference(tableView);
        }

        [MethodImpl(MethodImplOptions.NoInlining)]
        private void CreateLoadAndWalkPeers(object itemsSource, Dictionary<string, WeakReference> tracked)
        {
            var tableView = CreateTableView(itemsSource, headers: new[] { "Name", "Role" }, width: 400, height: 300);
            LoadContent(tableView);

            foreach (var row in GetRealizedRows(tableView))
            {
                var rowPeer = GetRowPeer(row);
                rowPeer?.GetName();
                GetCellPeer(rowPeer, 0)?.GetName();
            }

            tracked["TableView"] = new WeakReference(tableView);
        }
    }

    // Isolated, not ApiTestBase: after XAML shuts down on a second thread the shared Setup/Cleanup would hang.
    [TestClass]
    public class TableViewShutdownTests
    {
        // Holds the control past ShutdownAllPeers, like an app view model would.
        private static TableView s_keepAlive;
        private static DataTemplate s_rowTemplate;

        [TestMethod]
        [TestProperty("IsolationLevel", "Method")]
        [TestProperty("Description", "Verifies releasing a TableView whose row templates are pooled, after XAML shut down on its thread, does not fail-fast.")]
        public void VerifyTableViewReleasedAfterXamlShutdownOnItsThreadDoesNotCrash()
        {
            Exception failure = null;
            Exception clearPoolFailure = null;
            bool templatesPooled = false;

            var thread = new global::System.Threading.Thread(() =>
            {
                try
                {
                    var controller = Microsoft.UI.Dispatching.DispatcherQueueController.CreateOnCurrentThread();
                    var xaml = Microsoft.UI.Xaml.Hosting.WindowsXamlManager.InitializeForCurrentThread();

                    templatesPooled = ShowTableViewAndRunUntilExit(controller.DispatcherQueue);

                    GC.Collect();
                    GC.WaitForPendingFinalizers();
                    GC.Collect();

                    // Window stays open, so shutdown runs while s_keepAlive still holds the TableView.
                    controller.ShutdownQueue();
                    xaml.Dispose();

                    // The state from the crash stack: clearing the template's pool, as main's Detach did, now throws.
                    var rowTemplate = s_rowTemplate;
                    s_rowTemplate = null;
                    try
                    {
                        Microsoft.UI.Xaml.Controls.RecyclePool.SetPoolInstance(rowTemplate, null);
                    }
                    catch (Exception ex)
                    {
                        clearPoolFailure = ex;
                    }

                    // Drop the test's references after shutdown. In-process this does not reach Detach's throwing
                    // call (it passes without the fix too), so it only checks that releasing the control does not crash.
                    var tableView = s_keepAlive;
                    s_keepAlive = null;
                    ((WinRT.IWinRTObject)tableView).NativeObject.Dispose();
                    ((WinRT.IWinRTObject)rowTemplate).NativeObject.Dispose();
                }
                catch (Exception ex)
                {
                    failure = ex;
                }
            });
            thread.SetApartmentState(global::System.Threading.ApartmentState.STA);
            thread.Start();

            Verify.IsTrue(thread.Join(TimeSpan.FromSeconds(60)), "The secondary UI thread should finish shutting down XAML.");
            Verify.IsNull(failure, $"Secondary UI thread failed: {failure}");
            Verify.IsTrue(templatesPooled, "The row template must carry a RecyclePool so Detach has a pool edge to break.");
            Verify.IsNotNull(clearPoolFailure, "Precondition: after XAML shutdown, clearing the row template's pool must throw; that is the state Detach has to tolerate.");
            Log.Comment($"Clearing the pool after shutdown threw {clearPoolFailure?.GetType().Name} 0x{clearPoolFailure?.HResult:X8}: {clearPoolFailure?.Message}");
            Verify.AreEqual(unchecked((int)0x8000FFFF), clearPoolFailure?.HResult ?? 0, "Precondition: clearing the pool must fail with E_UNEXPECTED, the shutdown failure.");

            Log.Comment("Releasing the TableView after XAML shutdown completed without crashing.");
        }

        [MethodImpl(MethodImplOptions.NoInlining)]
        private static bool ShowTableViewAndRunUntilExit(Microsoft.UI.Dispatching.DispatcherQueue dispatcher)
        {
            bool templatesPooled = false;
            var items = MakeManyItems(30);
            var tableView = CreateTableView(items, headers: new[] { "Name", "Role" });
            var window = new Window() { Content = tableView };
            s_keepAlive = tableView;

            tableView.Loaded += (sender, args) =>
            {
                tableView.UpdateLayout();

                // Swap the source so realized rows are recycled into the template's pool.
                var replacement = MakeManyItems(30);
                tableView.ItemsSource = replacement;
                tableView.UpdateLayout();

                dispatcher.TryEnqueue(Microsoft.UI.Dispatching.DispatcherQueuePriority.Low, () =>
                {
                    try
                    {
                        var repeater = (Microsoft.UI.Xaml.Controls.ItemsRepeater)tableView.FindVisualChildByName("PART_RowsRepeater");
                        var selector = (Microsoft.UI.Xaml.Controls.DataTemplateSelector)repeater.ItemTemplate;
                        var rowTemplate = selector.SelectTemplate(replacement[0]);
                        templatesPooled = rowTemplate != null && Microsoft.UI.Xaml.Controls.RecyclePool.GetPoolInstance(rowTemplate) != null;
                        s_rowTemplate = rowTemplate;
                        Log.Comment($"Realized rows: {GetRealizedRows(tableView).Count}; row template pooled: {templatesPooled}.");
                    }
                    finally
                    {
                        dispatcher.EnqueueEventLoopExit();
                    }
                });
            };

            window.Activate();
            dispatcher.RunEventLoop();
            return templatesPooled;
        }
    }

    internal sealed class NotifyingPerson : INotifyPropertyChanged
    {
        private string _name;
        private string _role;
        private PropertyChangedEventHandler _propertyChanged;

        public event PropertyChangedEventHandler PropertyChanged
        {
            add
            {
                _propertyChanged += value;
                PropertyChangedSubscriberCount++;
            }
            remove
            {
                _propertyChanged -= value;
                PropertyChangedSubscriberCount--;
            }
        }

        public int PropertyChangedSubscriberCount { get; private set; }

        public string Name
        {
            get => _name;
            set { _name = value; Raise(nameof(Name)); }
        }

        public string Role
        {
            get => _role;
            set { _role = value; Raise(nameof(Role)); }
        }

        private void Raise(string property) => _propertyChanged?.Invoke(this, new PropertyChangedEventArgs(property));
    }

    internal static class TableViewLifetimeTestHelpers
    {
        internal static void SettleAfterLoad()
        {
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() => { });

            IdleSynchronizer.Wait();
        }

        // Retried because a rooted object never becomes collectable, so retrying cannot hide a leak.
        private const int CollectionAttempts = 5;

        internal static void CollectGarbage(int passes = CollectionAttempts)
        {
            for (var pass = 0; pass < passes; pass++)
            {
                IdleSynchronizer.Wait();
                GC.Collect();
                GC.WaitForPendingFinalizers();
                GC.Collect();
            }

            IdleSynchronizer.Wait();
        }

        internal static void AssertCollected(Dictionary<string, WeakReference> tracked)
        {
            Verify.IsGreaterThan(tracked.Count, 0, "The fixture must have tracked at least one object.");

            var alive = new List<string>();

            for (var attempt = 1; attempt <= CollectionAttempts; attempt++)
            {
                CollectGarbage(passes: 1);

                alive = tracked.Where(pair => pair.Value.IsAlive).Select(pair => pair.Key).ToList();

                if (alive.Count == 0)
                {
                    Log.Comment($"All tracked objects collected after {attempt} attempt(s).");
                    return;
                }

                Log.Comment($"Attempt {attempt}: still alive - {string.Join(", ", alive)}.");
            }

            Verify.Fail(
                $"These objects were still alive after {CollectionAttempts} collection attempts: {string.Join(", ", alive)}. " +
                "Something that outlived the control is still holding it - most likely a subscription or peer cache that is not released on unload.");
        }
    }
}
