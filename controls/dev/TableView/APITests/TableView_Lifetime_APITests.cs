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
        [TestProperty("Description", "Verifies a TableView whose header sorted its internal view is still collected after unload.")]
        public void VerifyTableViewIsCollectedAfterHeaderSort()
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
        [TestProperty("Description", "Verifies the views a CollectionViewSource replaces when its Source changes, and their sources, are collected while the CollectionViewSource (with a sort rule and a Filter handler) and the header-sorted TableView bound to it stay alive.")]
        public void VerifyReplacedCollectionViewSourceViewsAreCollected()
        {
            CollectionViewSource cvs = null;
            TableView tableView = null;
            var tracked = new Dictionary<string, WeakReference>();

            RunOnUIThread.Execute(() =>
            {
                cvs = new CollectionViewSource { Source = MakeNotifyingPeople() };
                cvs.SortDescriptions.Add(new Microsoft.UI.Xaml.Data.SortDescription("Role", CollectionViewSortDirection.Ascending));
                cvs.Filter += (sender, args) => args.Accepted = true;
                tableView = CreateTableView(cvs.View, headers: new[] { "Name", "Role" }, width: 400, height: 300);
                tableView.SetBinding(TableView.ItemsSourceProperty, new Binding { Source = cvs });
                LoadContent(tableView);
            });
            SettleAfterLoad();

            RunOnUIThread.Execute(() => Verify.IsTrue(tableView.SortByColumn(tableView.Columns[0], SortDirection.Ascending), "Precondition: the Name column sorts."));
            SettleAfterLoad();

            for (var replacement = 0; replacement < 5; replacement++)
            {
                var name = $"Replacement {replacement}";
                RunOnUIThread.Execute(() => TrackViewAndReplaceSource(cvs, tracked, name));
                SettleAfterLoad();
            }

            AssertCollected(tracked);

            RunOnUIThread.Execute(() => Verify.AreSame(cvs.View, tableView.ItemsSource, "The table shows the current View."));
            GC.KeepAlive(cvs);
            GC.KeepAlive(tableView);
        }

        private static ObservableCollection<NotifyingPerson> MakeNotifyingPeople()
            => new ObservableCollection<NotifyingPerson>(
                Enumerable.Range(0, 20).Select(i => new NotifyingPerson { Name = $"Person {i}", Role = $"Role {i % 5}" }));

        [MethodImpl(MethodImplOptions.NoInlining)]
        private static void TrackViewAndReplaceSource(CollectionViewSource cvs, Dictionary<string, WeakReference> tracked, string name)
        {
            tracked[name + " view"] = new WeakReference(cvs.View);
            tracked[name + " source"] = new WeakReference(cvs.Source);
            cvs.Source = MakeNotifyingPeople();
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
        [TestProperty("Description", "Verifies source changes that reach an unloaded TableView released on the finalizer thread, before its queued delete runs, do not call into it.")]
        public void VerifySourceChangesSkipATableViewReleasedOffThread()
        {
            var items = new ObservableCollection<Person>(MakeManyItems(40));
            var tracked = new Dictionary<string, WeakReference>();
            var selectionChanges = new int[1];

            RunOnUIThread.Execute(() => CreateAndLoadSelectedTable(items, tracked, selectionChanges));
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
                    collected = !tracked["TableView"].IsAlive;
                }

                // The second collection queues more finalizers (CsWinRT's event source and object references hold the
                // table too); until they run, the table is still referenced, not released.
                GC.WaitForPendingFinalizers();

                if (collected)
                {
                    try
                    {
                        // Removes the selected row, inserts one, then resets.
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

            Verify.IsTrue(collected, "Precondition: the TableView was collected while its rows were still subscribed to the source.");
            Verify.IsNull(thrown, $"A source change must not reach a released TableView: {thrown}");
            Verify.AreEqual(raisedBefore, selectionChanges[0], "A released TableView must not raise SelectionChanged for later source changes.");
            Verify.AreEqual(0, items.Count, "The app's changes must complete.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a templated TableView's native object is deleted once its wrapper is collected: an app column it holds is released.")]
        public void VerifyCollectedTableViewIsDeleted()
        {
            var items = new SubscriberCountingCollection(MakeManyItems(40));
            var tracked = new Dictionary<string, WeakReference>();
            WeakReference column = null;

            RunOnUIThread.Execute(() => column = CreateAndLoadTableWithAppColumn(items, tracked));
            SettleAfterLoad();
            RunOnUIThread.Execute(() => Verify.IsGreaterThan(items.Subscribers, 0, "Precondition: the table listens to the source."));

            RunOnUIThread.Execute(() => Content = null);
            SettleAfterLoad();
            RunOnUIThread.Execute(() => Log.Comment($"Source subscribers after unload: {items.Subscribers}."));
            AssertCollected(tracked);

            // Only the table's columns collection holds the app's column (a plain COM reference), so it is collected only
            // once the table is deleted; the release reaching zero off the UI thread queues the delete there.
            for (var attempt = 0; attempt < 5 && column.IsAlive; attempt++)
            {
                CollectGarbage(passes: 1);
            }
            RunOnUIThread.Execute(() => Log.Comment($"Source subscribers after collection: {items.Subscribers}."));

            Verify.IsFalse(column.IsAlive, "A collected TableView must be deleted and release its columns.");
            Verify.AreEqual(0, items.Subscribers, "Nothing of the deleted table listens to the source.");
        }

        [MethodImpl(MethodImplOptions.NoInlining)]
        private WeakReference CreateAndLoadTableWithAppColumn(object itemsSource, Dictionary<string, WeakReference> tracked)
        {
            CreateAndLoadSelectedTable(itemsSource, tracked, new int[1]);
            var tableView = (TableView)Content;
            var column = new ProbeColumn { Header = "Probe" };
            tableView.Columns.Add(column);
            tableView.UpdateLayout();
            return new WeakReference(column);
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a TableView the app keeps across removal from the tree and a collection, then puts back, still follows its source.")]
        public void VerifyTableViewReattachedAfterCollectionFollowsItsSource()
        {
            var items = new ObservableCollection<Person>(MakeManyItems(40));
            var tracked = new Dictionary<string, WeakReference>();
            TableView tableView = null;
            object selected = null;

            RunOnUIThread.Execute(() =>
            {
                CreateAndLoadSelectedTable(items, tracked, new int[1]);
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

        [MethodImpl(MethodImplOptions.NoInlining)]
        private void CreateAndLoadSelectedTable(object itemsSource, Dictionary<string, WeakReference> tracked, int[] selectionChanges)
        {
            var tableView = CreateTableView(itemsSource, headers: new[] { "Name", "Role" }, width: 400, height: 300);
            tableView.SelectionChanged += (s, e) => selectionChanges[0]++;
            LoadContent(tableView);
            tableView.UpdateLayout();
            tableView.Select(0);
            Verify.AreEqual(0, tableView.SelectedIndex, "Precondition: row 0 is selected.");

            tracked["TableView"] = new WeakReference(tableView);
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
            Microsoft.UI.Xaml.Data.CollectionViewSource source = null;
            var tracked = new Dictionary<string, WeakReference>();

            RunOnUIThread.Execute(() =>
            {
                source = TableViewTreeTestHelpers.MakeShapingView(items, "Role");
                CreateAndLoadTable(source.View, tracked);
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
        [TestMethod]
        [TestProperty("Description", "Verifies a page holding a TableView over a hierarchical CollectionViewSource, whose items and CustomSort refer back to the page, is collected with its table, view and items once unloaded, with rows expanded and realized.")]
        public void VerifyHierarchicalTableWhoseItemsHoldThePageIsCollected()
        {
            var tracked = new Dictionary<string, WeakReference>();

            RunOnUIThread.Execute(() => CreateAndLoadHierarchicalPage(tracked));
            SettleAfterLoad();

            RunOnUIThread.Execute(() => Content = null);

            AssertCollected(tracked);
        }

        [TestMethod]
        [TestProperty("Description", "Verifies bounded collection during hierarchy edits, Children replacement and description detach/reattach releases retired observed collections while the view and source remain alive.")]
        public void VerifyHierarchyObserverChangesSurviveGarbageCollection()
        {
            CollectionViewSource cvs = null;
            ObservableCollection<LiveRow> roots = null;
            LiveRow root = null;
            ChildrenHierarchyDescription description = null;
            var tracked = new Dictionary<string, WeakReference>();
            var collectionsDuringNotification = 0;
            RunOnUIThread.Execute(() =>
            {
                root = new LiveRow { Name = "Root" };
                root.Children.Add(new LiveRow { Name = "Initial" });
                roots = new ObservableCollection<LiveRow> { root };
                description = new ChildrenHierarchyDescription { ChildrenPath = "Children" };
                cvs = new CollectionViewSource { Source = roots, HierarchyDescription = description };
                cvs.View.VectorChanged += (sender, args) =>
                {
                    collectionsDuringNotification++;
                    GC.Collect();
                };
            });

            for (var cycle = 0; cycle < 4; cycle++)
            {
                RunOnUIThread.Execute(() =>
                {
                    root.Children.Add(new LiveRow { Name = "Temporary" });
                    Verify.IsTrue(CollectionViewHierarchyTests.Flat(cvs.View).EndsWith(" Temporary"));
                    root.Children.RemoveAt(root.Children.Count - 1);
                    tracked[$"Retired Children {cycle}"] = new WeakReference(root.Children);
                    root.Children = new ObservableCollection<LiveRow>
                    {
                        new LiveRow { Name = $"Survivor{cycle}" }
                    };
                    Verify.AreEqual($"Root Survivor{cycle}", CollectionViewHierarchyTests.Flat(cvs.View));

                    cvs.HierarchyDescription = null;
                    root.Children.Add(new LiveRow { Name = "DetachedEdit" });
                    Verify.AreEqual("Root", CollectionViewHierarchyTests.Flat(cvs.View), "Detached child edits cannot change the flat roots.");
                    cvs.HierarchyDescription = description;
                    Verify.AreEqual($"Root Survivor{cycle} DetachedEdit", CollectionViewHierarchyTests.Flat(cvs.View));
                    root.Children.RemoveAt(1);
                    Verify.AreEqual($"Root Survivor{cycle}", CollectionViewHierarchyTests.Flat(cvs.View), "Reattached observers process child edits.");
                });
                CollectGarbage(passes: 1);
            }

            AssertCollected(tracked);
            RunOnUIThread.Execute(() =>
            {
                Verify.IsGreaterThan(collectionsDuringNotification, 4, "Collection ran inside native change publication callbacks.");
                Verify.AreEqual("Root Survivor3", CollectionViewHierarchyTests.Flat(cvs.View));
            });
            GC.KeepAlive(cvs);
            GC.KeepAlive(roots);
        }

        // A page (Grid) whose items and the CollectionViewSource's CustomSort refer to it; every tree row is expanded and
        // shown, so the table holds the items, nodes and Children lists of its tree rows and has stamped realized rows.
        [MethodImpl(MethodImplOptions.NoInlining)]
        private void CreateAndLoadHierarchicalPage(Dictionary<string, WeakReference> tracked)
        {
            var page = new Grid();
            var items = new ObservableCollection<PageBoundNode>();
            for (var i = 1; i <= 30; i++)
            {
                var node = new PageBoundNode { Id = i, Name = $"N{i}", Page = page };
                if (i <= 3)
                {
                    items.Add(node);
                }
                else
                {
                    items[i % 3].Children.Add(node);
                }
            }

            var cvs = new CollectionViewSource
            {
                Source = items,
                HierarchyDescription = new ChildrenHierarchyDescription { ChildrenPath = "Children" },
            };
            cvs.CustomSort = (left, right) => page == null ? 0 : ((PageBoundNode)left).Id.CompareTo(((PageBoundNode)right).Id);

            var tableView = CreateTableView(cvs.View, headers: new[] { "Name" }, width: 400, height: 300);
            page.Children.Add(tableView);
            LoadContent(page);
            tableView.ExpandAllRows();
            tableView.UpdateLayout();
            Verify.IsGreaterThan(GetRealizedRows(tableView).Count, 3, "Precondition: tree rows are realized.");
            Verify.IsTrue(Microsoft.UI.Private.Controls.TableViewTestHooks.IsTreeRow(GetRealizedRows(tableView)[0]), "Precondition: the rows are tree rows.");

            tracked["Page"] = new WeakReference(page);
            tracked["TableView"] = new WeakReference(tableView);
            tracked["View"] = new WeakReference(cvs.View);
            tracked["Item"] = new WeakReference(items[0]);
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
            var tableView = CreateTableView(itemsSource, headers: new[] { "Name", "Role" }, width: 400, height: 300);
            LoadContent(tableView);
            tableView.UpdateLayout();
            // A header sort writes a SortDescription to the view the table wraps the collection in.
            Verify.IsTrue(tableView.SortByColumn(tableView.Columns[0], SortDirection.Ascending), "Precondition: the Name column sorts.");

            tracked["TableView"] = new WeakReference(tableView);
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

    // Counts the handlers subscribed to CollectionChanged: native ones leave only when their owner is deleted.
    internal sealed class SubscriberCountingCollection : ObservableCollection<Person>
    {
        public SubscriberCountingCollection(IEnumerable<Person> items) : base(items) { }

        public int Subscribers { get; private set; }

        public override event NotifyCollectionChangedEventHandler CollectionChanged
        {
            add { base.CollectionChanged += value; Subscribers++; }
            remove { base.CollectionChanged -= value; Subscribers--; }
        }
    }

    // A tree item that refers to the page holding its table, as a view model's item can.
    internal sealed class PageBoundNode
    {
        public int Id { get; set; }
        public int? ParentId { get; set; }
        public ObservableCollection<PageBoundNode> Children { get; } = new ObservableCollection<PageBoundNode>();
        public string Name { get; set; } = "";
        public object Page { get; set; }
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
