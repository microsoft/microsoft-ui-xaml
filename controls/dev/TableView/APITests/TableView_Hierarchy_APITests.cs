// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Provider;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Tabular;
using Microsoft.UI.Xaml.Data;
using MUXControlsTestApp.Utilities;
using System;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.Collections.Specialized;
using System.Linq;
using System.Runtime.CompilerServices;
using Windows.Foundation;

using WEX.Logging.Interop;
using WEX.TestExecution;
using WEX.TestExecution.Markup;

using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.TableViewTestHelpers;
using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.TableViewTreeTestHelpers;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    // Hierarchical rows: a TableView over a view that builds a tree (CollectionViewSource.HierarchyDescription),
    // TableView.ExpandRow / CollapseRow / ExpandAllRows / CollapseAllRows and TableViewRow.Level / IsExpandable /
    // IsExpanded.
    //
    // Fixture (MakeTree, ChildrenHierarchyDescription.ChildrenPath = "Children"):
    //   Ada > { Ben > { Dan }, Cy }, Eve > { Fay }, Gus.
    // Projections are asserted as TreeLabels strings; see TableView_Hierarchy_APITests_Common.cs.
    [TestClass]
    public class TableViewHierarchyTests : TableViewApiTestBase
    {
        private const string Roots = "Ada1+ Eve1+ Gus1";
        private const string AdaBenExpanded = "Ada1- Ben2- Dan3 Cy2 Eve1+ Gus1";
        private const string FullTree = "Ada1- Ben2- Dan3 Cy2 Eve1- Fay2 Gus1";
        private const string Flat = "Ada Eve Gus";

        // A test that failed before its own reset must not leave rows raising forced UI Automation events for the next.
        [TestCleanup]
        public void ResetAutomationHooks()
        {
            RunOnUIThread.Execute(() => Microsoft.UI.Private.Controls.TableViewTestHooks.SetAutomationListenerForced(false));
        }

        #region 3.1 Projection basics

        [TestMethod]
        public void VerifyCollapseHiddenFilterContext()
        {
            var list = MakeTree();
            ICollectionView view = null;
            RunOnUIThread.Execute(() =>
            {
                var cvs = MakeTreeSource(list);
                ((ICollectionViewShaping)cvs.View).Filter = item => NameOf(item) == "Dan";
                view = cvs.View;
            });
            var tableView = Place(view);
            Toggle(tableView, "Ada", false);
            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, "Ada1+", "Ben is a hidden context node.");
                tableView.CollapseRow(Named(list, "Ben"));
                tableView.ExpandRow(Named(list, "Ada"));
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => VerifyTree(tableView, "Ada1- Ben2+", "Hidden Ben honors its explicit collapse."));
        }

        [TestMethod]
        public void VerifyLaterBulkExpansionSupersedesCollapse()
        {
            var list = MakeTree();
            var tableView = Place(list);
            RunOnUIThread.Execute(() => tableView.ExpandAllRows());
            SettleLayout(tableView);
            var requested = false;
            RunOnUIThread.Execute(() =>
            {
                tableView.Select(tableView.IndexOf(Named(list, "Dan")));
                Verify.AreSame(Named(list, "Dan"), tableView.SelectedItem, "Collapsing will migrate descendant selection.");
                tableView.SelectionChanged += (sender, args) =>
                {
                    if (!requested)
                    {
                        requested = true;
                        tableView.ExpandAllRows();
                    }
                };
                tableView.CollapseRow(Named(list, "Ada"));
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(requested, "Selection migration made the later bulk request.");
                VerifyTree(tableView, FullTree, "The later bulk request supersedes the old collapse.");
            });
        }

        [TestMethod]
        public void VerifyLiveFilteringKeepsExpansionIntent()
        {
            var parent = new LiveRow { Name = "Parent", Score = 1 };
            var child = new LiveRow { Name = "Child", Score = 1 };
            var leaf = new LiveRow { Name = "Leaf", Score = 1 };
            child.Children.Add(leaf);
            parent.Children.Add(child);
            ICollectionView view = null;
            RunOnUIThread.Execute(() =>
            {
                var cvs = MakeTreeSource(new ObservableCollection<LiveRow> { parent });
                cvs.IsLiveFilteringRequested = true;
                cvs.LiveFilteringProperties.Add("Score");
                view = cvs.View;
                ((ICollectionViewShaping)view).Filter = item => ((LiveRow)item).Score > 0;
            });
            var tableView = Place(view);
            RunOnUIThread.Execute(() =>
            {
                tableView.ExpandRow(parent);
                tableView.ExpandRow(child);
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(3, GetProjectedCount(tableView), "The child is initially expanded.");
                leaf.Score = 0;
                child.Score = 0;
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => Verify.AreEqual(1, GetProjectedCount(tableView), "The child has actually been filtered out."));
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                child.Score = 1;
                leaf.Score = 1;
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(tableView.IndexOf(child) >= 0, "The same child object was readmitted.");
                Verify.AreEqual(3, GetProjectedCount(tableView), "Readmission preserves its earlier expanded intent.");
            });
        }

        [TestMethod]
        public void VerifyLiveSortedDescendantKeepsSelection()
        {
            var parent = new LiveRow { Name = "Parent" };
            var child = new LiveRow { Name = "Child", Score = 1 };
            var other = new LiveRow { Name = "Other", Score = 2 };
            parent.Children.Add(child);
            parent.Children.Add(other);
            ICollectionView view = null;
            RunOnUIThread.Execute(() =>
            {
                var cvs = MakeTreeSource(new ObservableCollection<LiveRow> { parent });
                cvs.SortDescriptions.Add(new Microsoft.UI.Xaml.Data.SortDescription("Score", CollectionViewSortDirection.Ascending));
                cvs.IsLiveSortingRequested = true;
                cvs.LiveSortingProperties.Add("Score");
                view = cvs.View;
            });
            var tableView = Place(view);
            RunOnUIThread.Execute(() => tableView.ExpandRow(parent));
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(tableView.IndexOf(child) < tableView.IndexOf(other), "The child starts before its sibling.");
                tableView.Select(tableView.IndexOf(child));
                Verify.AreSame(child, tableView.SelectedItem, "The descendant is selected before it moves.");
                child.Score = 3;
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(tableView.IndexOf(child) > tableView.IndexOf(other), "Live sorting actually moved the child.");
                Verify.AreSame(child, tableView.SelectedItem, "The same source descendant remains selected.");
            });
        }

        [TestMethod]
        public void VerifyDeferredBulkDoesNotExpandReplacementSource()
        {
            var list = MakeTree();
            var tableView = PlaceWithLayoutAction(list, out var column);
            RunOnUIThread.Execute(() =>
            {
                var requested = false;
                column.OnNextMeasure = () =>
                {
                    requested = true;
                    tableView.ExpandAllRows();
                };
                tableView.ExpandRow(Named(list, "Ada"));
                tableView.UpdateLayout();
                Verify.IsTrue(requested, "The bulk request was actually made during cell measure.");
                var replacement = MakeTreeSource(list);
                tableView.Tag = replacement;
                tableView.ItemsSource = replacement.View;
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => VerifyTree(tableView, Roots, "The old deferred bulk request must not expand the replacement source."));
        }

        [TestMethod]
        public void VerifyCollapsedAncestorRescuesGridCellFocus()
        {
            var list = MakeTree();
            var tableView = Place(list);
            RunOnUIThread.Execute(() =>
            {
                tableView.SelectionMode = TableViewSelectionMode.None;
                tableView.ExpandAllRows();
            });
            SettleLayout(tableView);
            global::Windows.Foundation.IAsyncOperation<Microsoft.UI.Xaml.Input.FocusMovementResult> focus = null;
            Grid cell = null;
            RunOnUIThread.Execute(() =>
            {
                cell = GetRowCell(FindTreeRow(tableView, "Dan"), 0);
                Verify.IsFalse((object)cell is Control, "The cell is a Grid, not a Control.");
                cell.IsTabStop = true;
                focus = Microsoft.UI.Xaml.Input.FocusManager.TryFocusAsync(cell, FocusState.Keyboard);
            });
            var focusResult = focus.AsTask().GetAwaiter().GetResult();
            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(focusResult.Succeeded, "The normal Grid cell obtained keyboard focus.");
                Verify.AreSame(cell, Microsoft.UI.Xaml.Input.FocusManager.GetFocusedElement(tableView.XamlRoot), "The cell really holds focus.");
                tableView.CollapseRow(Named(list, "Ben"));
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => Verify.AreEqual("Ben", NameOf(FocusedTreeRowItem(tableView)), "Focus must move to the collapsed ancestor, not a neighbouring row."));
        }

        [TestMethod]
        public void VerifyQueuedFocusRestoreAfterRowClearingKeepsHeaderFocus()
        {
            var parent = new TreeEmployee { Name = "Parent" };
            for (var i = 0; i < 80; i++)
            {
                parent.Children.Add(new TreeEmployee { Name = $"Child{i:D2}" });
            }
            var tableView = PlaceWithLayoutAction(new ObservableCollection<TreeEmployee> { parent }, out var column);
            TableViewColumnHeader header = null;
            RunOnUIThread.Execute(() =>
            {
                var oldRow = FindTreeRow(tableView, "Parent");
                header = FindVisualChildrenByType<TableViewColumnHeader>(tableView).First();
                Verify.IsTrue(oldRow.Focus(FocusState.Keyboard), "The parent row holds focus before the rebuild.");
                var cleared = false;
                var appFocusedHeader = false;
                var repeater = GetRowsRepeater(tableView);
                TypedEventHandler<ItemsRepeater, ItemsRepeaterElementClearingEventArgs> onClearing = (sender, args) =>
                {
                    if (ReferenceEquals(args.Element, oldRow))
                    {
                        cleared = true;
                    }
                };
                repeater.ElementClearing += onClearing;
                try
                {
                    column.OnNextMeasure = () =>
                    {
                        Verify.IsTrue(cleared, "The old focused container was cleared before the app's focus move.");
                        Verify.IsTrue(header.Focus(FocusState.Programmatic), "The app takes header focus during cell measure, before LayoutUpdated restores focus.");
                        Verify.AreSame(header, Microsoft.UI.Xaml.Input.FocusManager.GetFocusedElement(tableView.XamlRoot));
                        appFocusedHeader = true;
                    };
                    tableView.ExpandRow(parent);
                    tableView.UpdateLayout();
                    Verify.IsTrue(cleared, "The large expansion actually cleared the old focused container.");
                    Verify.IsTrue(appFocusedHeader, "Layout executed the app's focus move.");
                }
                finally
                {
                    repeater.ElementClearing -= onClearing;
                }
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(81, GetProjectedCount(tableView), "Expansion completed.");
                Verify.AreSame(header, Microsoft.UI.Xaml.Input.FocusManager.GetFocusedElement(tableView.XamlRoot),
                    "A queued restore must not override app focus even after its old row was cleared.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the first projection of a table over a hierarchical view shows only roots, collapsed.")]
        public void VerifyChildrenPathProjectsRootsCollapsed()
        {
            var tableView = Place(MakeTree());

            RunOnUIThread.Execute(() => VerifyTree(tableView, Roots, "first projection"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies Source contains just roots and expanding projects every nested item.")]
        public void VerifyNestedSourceProjectsEveryItem()
        {
            var tableView = Place(MakeTree());

            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, Roots, "source roots");
                tableView.ExpandAllRows();
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, FullTree, "expanded: every row is projected");
                Verify.AreEqual(7, GetProjectedCount(tableView), "No row may be dropped.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies null Children is a valid leaf.")]
        public void VerifyNullChildrenIsLeaf()
        {
            var roots = MakeTree();
            roots[2].Children = null;
            var tableView = Place(roots);

            RunOnUIThread.Execute(() => VerifyTree(tableView, Roots, "Gus has null Children"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies setting and clearing CollectionViewSource.HierarchyDescription on a loaded table switches its rows between flat and tree over the same view.")]
        public void VerifyHierarchyDescriptionTogglesOnTheSameView()
        {
            CollectionViewSource cvs = null;
            TableView tableView = null;
            RunOnUIThread.Execute(() =>
            {
                EnsureTabularControlsResources();
                cvs = new CollectionViewSource { Source = MakeTree() };
                tableView = CreateTreeTable(cvs.View);
                LoadContent(tableView);
            });
            SettleLayout(tableView);
            object view = null;
            RunOnUIThread.Execute(() =>
            {
                view = cvs.View;
                VerifyTree(tableView, Flat, "no description");
                Verify.IsNull(((ICollectionViewHierarchy)view).CollectionNodes, "A flat view has no nodes.");
                cvs.HierarchyDescription = new ChildrenHierarchyDescription { ChildrenPath = ChildrenPath };
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                Verify.AreSame(view, cvs.View, "The view stays.");
                VerifyTree(tableView, Roots, "description set after ItemsSource");
                cvs.HierarchyDescription = null;
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => VerifyTree(tableView, Flat, "description cleared"));
        }
        [TestMethod]
        [TestProperty("Description", "Verifies TableViewRow Level, IsExpandable and IsExpanded reflect node state after ExpandAllRows.")]
        public void VerifyLevelAndExpandableDPs()
        {
            var tableView = Place(MakeTree());

            RunOnUIThread.Execute(() => tableView.ExpandAllRows());
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var ada = FindTreeRow(tableView, "Ada");
                Verify.AreEqual(0, ada.Level, "Ada is a root: Level is the 0-based depth.");
                Verify.IsTrue(ada.IsExpandable, "Ada has children.");
                Verify.IsTrue(ada.IsExpanded, "Ada is expanded after ExpandAllRows.");

                var dan = FindTreeRow(tableView, "Dan");
                Verify.AreEqual(2, dan.Level, "Dan is a grandchild.");
                Verify.AreEqual(3, GetRowPeer(dan).GetLevel(), "UIA reports Level + 1, as for TreeViewItem.");
                Verify.IsFalse(dan.IsExpandable, "Dan is a leaf.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies ExpandAllRows and CollapseAllRows touch every node.")]
        public void VerifyExpandAllCollapseAll()
        {
            var tableView = Place(MakeTree());

            RunOnUIThread.Execute(() => tableView.ExpandAllRows());
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, FullTree, "after ExpandAllRows");
                tableView.CollapseAllRows();
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => VerifyTree(tableView, Roots, "after CollapseAllRows"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the rows keep following the view after CollapseAllRows: a framework view's new child of a collapsed root, a leaf root's first child and a change in a list that was expanded; and an app's node without INotifyPropertyChanged whose first child arrives.")]
        public void VerifyCollapseAllKeepsFollowingTheView()
        {
            var list = MakeTree();
            var tableView = Place(list);
            RunOnUIThread.Execute(() => tableView.ExpandAllRows());
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, FullTree, "expanded");
                tableView.CollapseAllRows();
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, Roots, "collapsed");
                Named(list, "Ada").Children.Add(new TreeEmployee { Id = 8, Name = "Hal" });
                Named(list, "Gus").Children.Add(new TreeEmployee { Id = 9, Name = "Ivy" });
                Named(list, "Eve").Children.Clear();
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, "Ada1+ Eve1 Gus1+", "a new child, a leaf root's first child, an expanded list's last child gone");
                tableView.ExpandRow(list[0]);
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => VerifyTree(tableView, "Ada1- Ben2+ Cy2 Hal2 Eve1 Gus1+", "Ada's children, Ben collapsed"));

            PlainHierarchyView view = null;
            PlainNode a = null;
            PlainNode b = null;
            TableView plainTable = null;
            RunOnUIThread.Execute(() =>
            {
                Content = null;
                view = new PlainHierarchyView();
                a = view.Add(null, "A");
                view.Add(a, "A0");
                b = view.Add(null, "B");
                plainTable = CreateTreeTable(view);
                LoadContent(plainTable);
            });
            SettleLayout(plainTable);
            RunOnUIThread.Execute(() =>
            {
                plainTable.ExpandRow(a.Item);
            });
            SettleLayout(plainTable);
            RunOnUIThread.Execute(() =>
            {
                VerifyTree(plainTable, "A1- A02 B1", "app view expanded");
                plainTable.CollapseAllRows();
            });
            SettleLayout(plainTable);
            RunOnUIThread.Execute(() =>
            {
                VerifyTree(plainTable, "A1+ B1", "app view collapsed");
                view.Add(b, "B0");
            });
            SettleLayout(plainTable);
            RunOnUIThread.Execute(() =>
            {
                VerifyTree(plainTable, "A1+ B1+", "B's first child after CollapseAllRows");
                view.RemoveLastChild(a);
            });
            SettleLayout(plainTable);
            RunOnUIThread.Execute(() => VerifyTree(plainTable, "A1 B1+", "the expanded app node's last child gone after CollapseAllRows"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies expansion intent is per node: collapsing and re-expanding a parent keeps its descendants' state.")]
        public void VerifyNestedReexpandKeepsState()
        {
            var tableView = Place(MakeTree());

            Toggle(tableView, "Ada", true);
            Toggle(tableView, "Ben", true);
            Toggle(tableView, "Ada", false);
            Toggle(tableView, "Ada", true);
            RunOnUIThread.Execute(() => VerifyTree(tableView, AdaBenExpanded, "Ben stays expanded under a re-expanded Ada"));

            Toggle(tableView, "Ben", false);
            Toggle(tableView, "Ada", false);
            Toggle(tableView, "Ada", true);
            RunOnUIThread.Execute(() => VerifyTree(tableView, "Ada1- Ben2+ Cy2 Eve1+ Gus1", "Ben stays collapsed under a re-expanded Ada"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies clearing the view's HierarchyDescription restores the flat projection in source order at Level 0.")]
        public void VerifyClearingHierarchyDescriptionReturnsFlat()
        {
            var tableView = Place(MakeTree());

            Toggle(tableView, "Ada", true);
            RunOnUIThread.Execute(() => TreeSourceOf(tableView).HierarchyDescription = null);
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, Flat, "after clearing the HierarchyDescription");
                foreach (var row in GetProjectedElements(tableView).OfType<TableViewRow>())
                {
                    Verify.AreEqual(0, row.Level, $"Row {NameOf(row.DataContext)} is not in a hierarchy.");
                }
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies clearing the relation drops every reference the hierarchy held to the items.")]
        public void VerifyClearingHierarchyDescriptionReleasesRows()
        {
            TableView tableView = null;
            ObservableCollection<TreeEmployee> list = null;
            List<WeakReference> weak = null;
            RunOnUIThread.Execute(() => RetractAndEmpty(out tableView, out list, out weak));

            // The table applies source changes on a later dispatcher turn.
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                GC.Collect();
                GC.WaitForPendingFinalizers();
                GC.Collect();

                var alive = string.Join(" ", weak.Where(w => w.IsAlive).Select(w => ((TreeEmployee)w.Target)?.Name));
                Verify.AreEqual(0, weak.Count(w => w.IsAlive), $"No item may stay alive after clearing the relation and the list. Alive: [{alive}]");
                GC.KeepAlive(tableView);
                GC.KeepAlive(list);
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies two TableViews over one collection keep independent trees.")]
        public void VerifyTwoRelationsOneSource()
        {
            TableView managerTable = null;
            TableView mentorTable = null;

            RunOnUIThread.Execute(() =>
            {
                EnsureTabularControlsResources();
                var list = MakeTree();
                managerTable = CreateTreeTable(list, ChildrenPath);
                mentorTable = CreateTreeTable(list, "AlternateChildren");
                managerTable.Width = 200;
                mentorTable.Width = 200;

                // Side by side, so both tables are in the viewport and realize their rows.
                var panel = new Grid();
                panel.ColumnDefinitions.Add(new ColumnDefinition());
                panel.ColumnDefinitions.Add(new ColumnDefinition());
                Grid.SetColumn(mentorTable, 1);
                panel.Children.Add(managerTable);
                panel.Children.Add(mentorTable);
                LoadContent(panel);
            });
            SettleLayout(managerTable);
            SettleLayout(mentorTable);

            RunOnUIThread.Execute(() => VerifyTree(mentorTable, Roots, "alternate tree"));

            Toggle(mentorTable, "Ada", true);
            Toggle(mentorTable, "Eve", true);

            RunOnUIThread.Execute(() =>
            {
                VerifyTree(mentorTable, "Ada1- Fay2 Eve1- Ben2+ Cy2 Gus1", "alternate tree expanded");
                VerifyTree(managerTable, Roots, "manager tree is unaffected by the mentor tree");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies changing a child path or replacing the description preserves expansion for surviving objects.")]
        public void VerifyNewDescriptionKeepsIntentByObject()
        {
            var tableView = Place(MakeTree());

            Toggle(tableView, "Ada", true);
            RunOnUIThread.Execute(() => TreeSourceOf(tableView).HierarchyDescription = new ChildrenHierarchyDescription { ChildrenPath = ChildrenPath });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, "Ada1- Ben2+ Cy2 Eve1+ Gus1", "a new description of the same relation");
                ((ChildrenHierarchyDescription)TreeSourceOf(tableView).HierarchyDescription).ChildrenPath = "AlternateChildren";
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => VerifyTree(tableView, "Ada1- Fay2 Eve1+ Gus1", "ChildrenPath changed"));
        }
        #endregion

        #region 3.2 Child paths and identity

        [TestMethod]
        [TestProperty("Description", "Verifies a dotted ChildrenPath reads the actual nested collections.")]
        public void VerifyDottedChildrenPath()
        {
            var tableView = Place(MakeTree(), "Branch.Children");
            RunOnUIThread.Execute(() => VerifyTree(tableView, Roots, "dotted child path"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies an equal-Id replacement starts collapsed instead of inheriting the removed object's expansion.")]
        public void VerifyReplacementDoesNotInheritExpansion()
        {
            ObservableCollection<TreeEmployee> list = null;
            RunOnUIThread.Execute(() => list = MakeTree());
            var tableView = Place(list);

            Toggle(tableView, "Ada", true);
            RunOnUIThread.Execute(() => list[0] = new TreeEmployee { Id = 1, Name = "Ada", Dept = "Eng", Children = list[0].Children });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() => VerifyTree(tableView, Roots, "replacement is a new identity, despite the equal Id"));
        }

        #endregion

        #region 3.3 Independent item identities

        [TestMethod]
        [TestProperty("Description", "Verifies equal Id fields do not affect parentage defined by child collections.")]
        public void VerifyEqualIdsDoNotDefineParentage()
        {
            ObservableCollection<TreeEmployee> list = null;
            string thrown = null;
            RunOnUIThread.Execute(() => list = MakeTree());
            var tableView = Place(list);
            RunOnUIThread.Execute(() => thrown = ThrownTypeName(() => Named(list, "Eve").Children.Add(new TreeEmployee { Id = 1, Name = "Zed", Dept = "Ops" })));
            SettleLayout(tableView);
            Toggle(tableView, "Ada", true);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("no exception", thrown, "Equal scalar fields are allowed.");
                VerifyTree(tableView, "Ada1- Ben2+ Cy2 Eve1+ Gus1", "Zed belongs to Eve's collapsed child collection");
            });
        }

        #endregion
        #region 3.4 Composition with sort, filter and group

        [TestMethod]
        [TestProperty("Description", "Verifies a header sort orders each sibling set and children stay under their parent.")]
        public void VerifySortWithinSiblings()
        {
            var tableView = Place(MakeTree());

            Toggle(tableView, "Ada", true);
            RunOnUIThread.Execute(() => tableView.SortByColumn(tableView.Columns[0], SortDirection.Descending));
            SettleLayout(tableView);

            RunOnUIThread.Execute(() => VerifyTree(tableView, "Gus1 Eve1+ Ada1- Cy2 Ben2+", "Name descending"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a header sort keeps expansion intent.")]
        public void VerifySortKeepsExpansion()
        {
            var tableView = Place(MakeTree());

            Toggle(tableView, "Ada", true);
            Toggle(tableView, "Ben", true);
            RunOnUIThread.Execute(() => tableView.SortByColumn(tableView.Columns[0], SortDirection.Ascending));
            SettleLayout(tableView);

            RunOnUIThread.Execute(() => VerifyTree(tableView, AdaBenExpanded, "after sort"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies explicit expansion for surviving objects survives Refresh, sibling sorting and a temporary filter context overlay.")]
        public void VerifyExplicitExpansionSurvivesRefreshSortAndFilter()
        {
            var tableView = Place(MakeTree());
            Toggle(tableView, "Ada", true);
            Toggle(tableView, "Ben", true);
            RunOnUIThread.Execute(() => ((ICollectionViewShaping)TreeSourceOf(tableView).View).Refresh());
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, AdaBenExpanded, "same-object Refresh");
                TreeSourceOf(tableView).SortDescriptions.Add(
                    new Microsoft.UI.Xaml.Data.SortDescription("Name", CollectionViewSortDirection.Descending));
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, "Gus1 Eve1+ Ada1- Cy2 Ben2- Dan3", "same-object sibling sorting");
                ((ICollectionViewShaping)TreeSourceOf(tableView).View).Filter = item => NameOf(item) == "Dan";
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, "Ada1- Ben2- Dan3", "temporary ancestor context");
                ((ICollectionViewShaping)TreeSourceOf(tableView).View).Filter = null;
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => VerifyTree(tableView, "Gus1 Eve1+ Ada1- Cy2 Ben2- Dan3", "explicit expansion survives the overlay"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a header sort on a tree over a CollectionViewSource of a plain list orders each sibling set, leaves the list's order alone, and places a later child by its key.")]
        public void VerifyHeaderSortKeepsListOrder()
        {
            ObservableCollection<TreeEmployee> list = null;
            RunOnUIThread.Execute(() => list = MakeTree());
            var tableView = Place(list);

            Toggle(tableView, "Ada", true);
            RunOnUIThread.Execute(() => Verify.IsTrue(tableView.SortByColumn(tableView.Columns[0], SortDirection.Descending), "Name descending sorts."));
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, "Gus1 Eve1+ Ada1- Cy2 Ben2+", "Name descending");
                Verify.AreEqual("Ada Eve Gus", string.Join(" ", list.Select(e => e.Name)), "The root list keeps its order.");
                Verify.AreEqual("Ben Cy", string.Join(" ", list[0].Children.Select(e => e.Name)), "The child list keeps its order.");
                Named(list, "Ada").Children.Add(new TreeEmployee { Id = 8, Name = "Bo", Dept = "Eng" });
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() => VerifyTree(tableView, "Gus1 Eve1+ Ada1- Cy2 Bo2 Ben2+", "a new child lands at its sorted place"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a header sort on a tree over a CollectionViewSource View writes the view's SortDescriptions and orders each sibling set.")]
        public void VerifyHeaderSortOnCollectionViewTreeSortsTheView()
        {
            Microsoft.UI.Xaml.Data.CollectionViewSource cvs = null;
            RunOnUIThread.Execute(() => cvs = MakeShapingView(MakeTree()));
            object view = null;
            RunOnUIThread.Execute(() => view = cvs.View);
            var tableView = Place(view);

            Toggle(tableView, "Ada", true);
            RunOnUIThread.Execute(() => Verify.IsTrue(tableView.SortByColumn(tableView.Columns[0], SortDirection.Descending), "Name descending sorts."));
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var shaping = (ICollectionViewShaping)view;
                Verify.AreEqual(1, shaping.SortDescriptions.Count, "The sort is the view's.");
                Verify.AreEqual("Name", shaping.SortDescriptions[0].PropertyName);
                Verify.AreEqual(0, cvs.SortDescriptions.Count, "The header sort is the view's, not the CollectionViewSource's.");
                VerifyTree(tableView, "Gus1 Eve1+ Ada1- Cy2 Ben2+", "Name descending");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a CollectionViewSource sort orders each sibling set, since siblings follow the view's order.")]
        public void VerifyCollectionViewSortOrdersSiblings()
        {
            object view = null;
            RunOnUIThread.Execute(() => view = MakeShapingView(MakeTree(), sortPath: "Name", direction: CollectionViewSortDirection.Descending).View);
            var tableView = Place(view);

            Toggle(tableView, "Ada", true);
            RunOnUIThread.Execute(() => VerifyTree(tableView, "Gus1 Eve1+ Ada1- Cy2 Ben2+", "view sorted by Name descending"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a filter keeps the matches and their ancestors (as context rows, expanded so the matches show), and a filtered-out parent does not orphan its children.")]
        public void VerifyFilterKeepsAncestorsAsContext()
        {
            object view = null;
            RunOnUIThread.Execute(() =>
            {
                var cvs = MakeShapingView(MakeTree());
                ((ICollectionViewShaping)cvs.View).Filter = o => ((TreeEmployee)o).Name == "Dan" || ((TreeEmployee)o).Name == "Gus";
                view = cvs.View;
            });
            var tableView = Place(view);

            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, "Ada1- Ben2- Dan3 Gus1", "Dan and Gus match; Ada and Ben are context");
                Verify.AreEqual("Ada* Ben* Dan Gus", NodeLabels(view), "The view's nodes.");
                Verify.AreEqual(4, ((IList<object>)view).Count, "The view's list holds the context rows.");
            });

            Toggle(tableView, "Ben", false);
            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, "Ada1- Ben2+ Gus1", "a context row collapses");
                ((ICollectionViewShaping)view).Filter = null;
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => VerifyTree(tableView, Roots, "without a filter, collapsed baseline"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies CollapseAllRows also collapses context nodes hidden under an already-collapsed ancestor, while a later filter recompute starts context rows expanded again.")]
        public void VerifyCollapseAllIncludesHiddenFilterContext()
        {
            var list = MakeTree();
            ICollectionView view = null;
            RunOnUIThread.Execute(() =>
            {
                view = MakeTreeSource(list).View;
                ((ICollectionViewShaping)view).Filter = o => ((TreeEmployee)o).Name == "Dan";
            });
            var tableView = Place(view);
            Toggle(tableView, "Ada", false);

            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, "Ada1+", "Ben is hidden under Ada");
                tableView.CollapseAllRows();
                tableView.ExpandRow(Named(list, "Ada"));
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, "Ada1- Ben2+", "Ben stays collapsed after the bulk collapse");
                tableView.ExpandRow(Named(list, "Ben"));
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, "Ada1- Ben2- Dan3", "a later per-row expand overrides the context baseline");
                tableView.CollapseAllRows();
                ((ICollectionViewShaping)view).Refresh();
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => VerifyTree(tableView, "Ada1- Ben2- Dan3", "a recompute resets the filter overlay"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a collapsed parent replaced by an item of the same key that fails the view's filter, while its children still match, becomes a context row and expands so the matches show, as a rebuild shows it.")]
        public void VerifyReplacedParentThatBecomesContextShowsItsMatches()
        {
            ObservableCollection<TreeEmployee> list = null;
            object view = null;
            RunOnUIThread.Execute(() =>
            {
                list = MakeTree();
                var cvs = MakeShapingView(list);
                ((ICollectionViewShaping)cvs.View).Filter = o => ((TreeEmployee)o).Dept != "Hidden";
                view = cvs.View;
            });
            var tableView = Place(view);

            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, Roots, "everything matches, collapsed");
                var ada = Named(list, "Ada");
                list[list.IndexOf(ada)] = new TreeEmployee { Id = ada.Id, Name = "Ada2", Dept = "Hidden", Children = ada.Children };
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, "Ada21- Ben2+ Cy2 Eve1+ Gus1", "Ada2 is kept as context for Ben and Cy, and expanded to show them");
                Verify.AreEqual("Ada2* Ben Dan Cy Eve Fay Gus", NodeLabels(view), "Precondition: the view keeps Ada2 as context.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a view cannot group and build a hierarchy at once: adding the second rule throws, whichever comes first.")]
        public void VerifyGroupingWithHierarchyThrows()
        {
            RunOnUIThread.Execute(() =>
            {
                var cvs = MakeTreeSource(MakeTree());
                var view = cvs.View;
                Verify.AreEqual("InvalidOperationException", ThrownTypeName(() => cvs.GroupDescriptions.Add(new PropertyGroupDescription("Dept"))),
                    "Grouping a hierarchical view throws.");

                var grouped = MakeShapingView(MakeTree(), "Dept");
                var groupedView = grouped.View;
                Verify.AreEqual("InvalidOperationException", ThrownTypeName(() => ((ICollectionViewHierarchy)groupedView).HierarchyDescription = new ChildrenHierarchyDescription { ChildrenPath = ChildrenPath }),
                    "A hierarchy on a grouping view throws.");
                Verify.IsNull(((ICollectionViewHierarchy)groupedView).CollectionNodes, "The grouped view stays flat.");
            });
        }
        #endregion

        #region 3.5 Source collection changes

        [TestMethod]
        [TestProperty("Description", "Verifies an incremental add of a root lands at its source position, collapsed.")]
        public void VerifyAddRoot()
        {
            ObservableCollection<TreeEmployee> list = null;
            RunOnUIThread.Execute(() => list = MakeTree());
            var tableView = Place(list);

            RunOnUIThread.Execute(() => list.Add(new TreeEmployee { Id = 8, Name = "Hal", Dept = "Ops" }));
            SettleLayout(tableView);

            RunOnUIThread.Execute(() => VerifyTree(tableView, Roots + " Hal1", "after adding root Hal"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies adding a child under a leaf makes the leaf expandable.")]
        public void VerifyAddChildUnderLeaf()
        {
            ObservableCollection<TreeEmployee> list = null;
            RunOnUIThread.Execute(() => list = MakeTree());
            var tableView = Place(list);

            RunOnUIThread.Execute(() => Named(list, "Gus").Children.Add(new TreeEmployee { Id = 9, Name = "Ivy", Dept = "Ops" }));
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => VerifyTree(tableView, "Ada1+ Eve1+ Gus1+", "Gus gained a child"));

            Toggle(tableView, "Gus", true);
            RunOnUIThread.Execute(() => VerifyTree(tableView, "Ada1+ Eve1+ Gus1- Ivy2", "Gus expanded"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies shown rows follow HasChildren below the roots: a leaf meant to be expanded shows its first child at once, and an expanded or a collapsed parent that loses its last child becomes a leaf.")]
        public void VerifyNestedRowsFollowHasChildren()
        {
            ObservableCollection<TreeEmployee> list = null;
            RunOnUIThread.Execute(() => list = MakeTree());
            var tableView = Place(list);
            RunOnUIThread.Execute(() => tableView.ExpandAllRows());
            SettleLayout(tableView);

            RunOnUIThread.Execute(() => Named(list, "Cy").Children.Add(new TreeEmployee { Id = 9, Name = "Ivy", Dept = "Eng" }));
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => VerifyTree(tableView, "Ada1- Ben2- Dan3 Cy2- Ivy3 Eve1- Fay2 Gus1", "Cy shows its first child"));

            RunOnUIThread.Execute(() => Named(list, "Ben").Children.Clear());
            SettleLayout(tableView);
            Toggle(tableView, "Eve", false);
            RunOnUIThread.Execute(() => Named(list, "Eve").Children.Clear());
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => VerifyTree(tableView, "Ada1- Ben2 Cy2- Ivy3 Eve1 Gus1", "Ben and Eve lost their last child"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies removing a parent removes its entire nested subtree.")]
        public void VerifyRemoveParentRemovesSubtree()
        {
            ObservableCollection<TreeEmployee> list = null;
            RunOnUIThread.Execute(() => list = MakeTree());
            var tableView = Place(list);

            Toggle(tableView, "Ada", true);
            RunOnUIThread.Execute(() => list.RemoveAt(0));
            SettleLayout(tableView);

            RunOnUIThread.Execute(() => VerifyTree(tableView, "Eve1+ Gus1", "Ada and all her descendants leave"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies moving a child to another actual Children list updates parentage.")]
        public void VerifyChildListEditReparents()
        {
            ObservableCollection<TreeEmployee> list = null;
            RunOnUIThread.Execute(() => list = MakeTree());
            var tableView = Place(list);

            Toggle(tableView, "Ada", true);
            RunOnUIThread.Execute(() =>
            {
                var cy = Named(list, "Cy");
                Named(list, "Ada").Children.Remove(cy);
                Named(list, "Eve").Children.Insert(0, cy);
            });
            SettleLayout(tableView);
            Toggle(tableView, "Eve", true);

            RunOnUIThread.Execute(() => VerifyTree(tableView, "Ada1- Ben2+ Eve1- Cy2 Fay2 Gus1", "Cy moved under Eve"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a same-object subtree moved under a collapsed parent during deferred refresh keeps expansion.")]
        public void VerifySameObjectReparentUnderCollapsedParentKeepsExpansion()
        {
            ObservableCollection<TreeEmployee> list = null;
            RunOnUIThread.Execute(() => list = MakeTree());
            var tableView = Place(list);
            Toggle(tableView, "Ada", true);
            Toggle(tableView, "Ben", true);

            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, AdaBenExpanded, "precondition");
                var ben = Named(list, "Ben");
                using (TreeSourceOf(tableView).DeferRefresh())
                {
                    Named(list, "Ada").Children.Remove(ben);
                    Named(list, "Eve").Children.Insert(0, ben);
                }
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => VerifyTree(tableView, "Ada1- Cy2 Eve1+ Gus1", "Ben moved under Eve, which is collapsed"));

            Toggle(tableView, "Eve", true);
            RunOnUIThread.Execute(() => VerifyTree(tableView, "Ada1- Cy2 Eve1- Ben2- Dan3 Fay2 Gus1", "Ben is still expanded"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a Replace with the same object (a refresh) updates its row in place, for a leaf and for an expanded parent, without rebuilding the tree.")]
        public void VerifySameObjectReplaceRefreshesRowInPlace()
        {
            ObservableCollection<TreeEmployee> list = null;
            RunOnUIThread.Execute(() => list = MakeTree());
            var tableView = Place(list);

            Toggle(tableView, "Ada", true);
            var actions = new List<string>();
            RunOnUIThread.Execute(() =>
            {
                GetRowsRepeater(tableView).ItemsSourceView.CollectionChanged += (s, e) => actions.Add(e.Action.ToString());
                list[0] = list[0];
                Named(list, "Ada").Children[1] = Named(list, "Ada").Children[1];
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Replace,Replace", string.Join(",", actions), "Each row is refreshed in place.");
                VerifyTree(tableView, "Ada1- Ben2+ Cy2 Eve1+ Gus1", "after refreshing Ada and Cy");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a same-object Replace during load reads the replaced Children collection, without live shaping.")]
        public void VerifySameObjectReplaceInLoadTurnReadsNewChildren()
        {
            ObservableCollection<TreeEmployee> list = null;
            TableView tableView = null;
            RunOnUIThread.Execute(() =>
            {
                EnsureTabularControlsResources();
                list = MakeTree();
                tableView = CreateTreeTable(list, ChildrenPath);
                list[2].Children = new ObservableCollection<TreeEmployee> { new TreeEmployee { Name = "Hal" } };
                list[2] = list[2];
                LoadContent(tableView);
            });
            SettleLayout(tableView);
            Toggle(tableView, "Gus", true);

            RunOnUIThread.Execute(() => VerifyTree(tableView, "Ada1+ Eve1+ Gus1- Hal2", "Gus acquired a child in the load turn"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies unsorted siblings follow source order after a Move.")]
        public void VerifyMoveKeepsSiblingOrderBySource()
        {
            ObservableCollection<TreeEmployee> list = null;
            RunOnUIThread.Execute(() => list = MakeTree());
            var tableView = Place(list);

            RunOnUIThread.Execute(() => list.Move(2, 0));
            SettleLayout(tableView);

            RunOnUIThread.Execute(() => VerifyTree(tableView, "Gus1 Ada1+ Eve1+", "after moving Gus first"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a collection Reset keeps expansion intent for surviving objects.")]
        public void VerifyResetKeepsIntent()
        {
            ResettableCollection<TreeEmployee> list = null;
            RunOnUIThread.Execute(() => list = new ResettableCollection<TreeEmployee>(MakeTree()));
            var tableView = Place(list);

            Toggle(tableView, "Ada", true);
            RunOnUIThread.Execute(() => list.ReplaceAll(list.ToList()));
            SettleLayout(tableView);

            RunOnUIThread.Execute(() => VerifyTree(tableView, "Ada1- Ben2+ Cy2 Eve1+ Gus1", "after Reset"));
        }

        #endregion

        #region 3.6 Selection and focus across reshapes

        [TestMethod]
        [TestProperty("Description", "Verifies collapsing an ancestor of the selected row selects the collapsed row instead, with one SelectionChanged (WPF TreeView parity), and re-expanding keeps it there.")]
        public void VerifyCollapseMovesSelectionToCollapsedRow()
        {
            var tableView = Place(MakeTree());

            Toggle(tableView, "Ada", true);
            Toggle(tableView, "Ben", true);

            var changes = 0;
            RunOnUIThread.Execute(() =>
            {
                tableView.SelectionChanged += (s, e) => changes++;
                var elements = GetProjectedElements(tableView);
                var danIndex = elements.FindIndex(el => el is TableViewRow r && NameOf(r.DataContext) == "Dan");
                tableView.Select(danIndex);
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Dan", SelectedName(tableView), "Dan is selected.");
                Verify.AreEqual(1, changes, "One SelectionChanged for the select.");
            });

            Toggle(tableView, "Ada", false);
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Ada", SelectedName(tableView), "Collapsing Ada hides Dan, so Ada is selected.");
                Verify.AreEqual(2, changes, "One SelectionChanged, from Dan to Ada.");
                tableView.ExpandAllRows();
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => tableView.SortByColumn(tableView.Columns[0], SortDirection.Ascending));
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Ada", SelectedName(tableView), "Re-expanding and reshaping keep the selection on Ada.");
                Verify.AreEqual(2, changes, "No further SelectionChanged.");
            });
        }

        #endregion

        #region 3.7 Re-entrancy and robustness

        [TestMethod]
        [TestProperty("Description", "Verifies clearing the HierarchyDescription from a handler of an incremental add does not crash and ends flat.")]
        public void VerifyReentrantClearParentDuringAdd()
        {
            ObservableCollection<TreeEmployee> list = null;
            RunOnUIThread.Execute(() => list = MakeTree());
            var tableView = Place(list);

            var fired = false;
            string thrown = null;
            RunOnUIThread.Execute(() =>
                thrown = OnFirstPresentedChange(tableView, () =>
                {
                    fired = true;
                    TreeSourceOf(tableView).HierarchyDescription = null;
                }, () => list.Add(new TreeEmployee { Id = 8, Name = "Hal", Dept = "Ops" })));
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(fired, "The presented change fired (add).");
                Verify.IsNull(thrown, "The add must not throw.");
                VerifyTree(tableView, Flat + " Hal", "HierarchyDescription cleared during an add");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a rows repeater handler (ElementClearing, ElementIndexChanged) that clears and declares the relation again while a collapse removes a node's visible descendants (three rows) ends the collapse safely: nothing is thrown, and the rows are the new relation's collapsed roots.")]
        public void VerifyRelationRedeclaredFromRepeaterHandlerDuringCollapse()
        {
            var tableView = Place(MakeTree());
            RunOnUIThread.Execute(() => tableView.ExpandAllRows());
            SettleLayout(tableView);

            var armed = false;
            var fired = 0;
            UnhandledErrors unhandled = null;
            try
            {
                RunOnUIThread.Execute(() =>
                {
                    VerifyTree(tableView, FullTree, "precondition: every row expanded");
                    unhandled = new UnhandledErrors();
                    Action redeclare = () =>
                    {
                        if (!armed)
                        {
                            return;
                        }
                        armed = false;
                        fired++;
                        TreeSourceOf(tableView).HierarchyDescription = null;
                        TreeSourceOf(tableView).HierarchyDescription = new ChildrenHierarchyDescription { ChildrenPath = ChildrenPath };
                    };
                    var repeater = GetRowsRepeater(tableView);
                    repeater.ElementClearing += (s, e) => redeclare();
                    repeater.ElementIndexChanged += (s, e) => redeclare();
                    armed = true;
                    // Ada's visible descendants (Ben, Dan, Cy) leave one row at a time; the first notification re-declares.
                    ToggleTreeRow(tableView, "Ada", false);
                });
                SettleLayout(tableView);

                RunOnUIThread.Execute(() =>
                {
                    unhandled.Dispose();
                    Verify.AreEqual(1, fired, "A repeater handler re-declared the relation during the collapse.");
                    Verify.AreEqual(0, unhandled.Messages.Count, $"Nothing is thrown: {string.Join(" | ", unhandled.Messages)}");
                    VerifyTree(tableView, "Ada1+ Eve1- Fay2 Gus1", "a relation declared again keeps expansion by surviving object");
                    Verify.AreEqual(4, GetProjectedCount(tableView), "Each row is projected once.");
                });
            }
            finally
            {
                // Detached even when a Verify above failed, so the handler cannot hide a later test's exceptions.
                RunOnUIThread.Execute(() => unhandled?.Dispose());
            }
            Toggle(tableView, "Ada", true);
            RunOnUIThread.Execute(() => VerifyTree(tableView, "Ada1- Ben2- Dan3 Cy2 Eve1- Fay2 Gus1", "the new tree expands"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a rows repeater handler that clears the relation while a Replace removes the old row ends the Replace before it inserts the new row into the released tree: nothing is thrown, and the rows end flat with the new row.")]
        public void VerifyRelationClearedFromRepeaterHandlerDuringReplace()
        {
            ObservableCollection<TreeEmployee> list = null;
            RunOnUIThread.Execute(() => list = MakeTree());
            var tableView = Place(list);
            RunOnUIThread.Execute(() => tableView.ExpandAllRows());
            SettleLayout(tableView);

            var armed = false;
            var fired = 0;
            string thrown = null;
            UnhandledErrors unhandled = null;
            try
            {
                RunOnUIThread.Execute(() =>
                {
                    VerifyTree(tableView, FullTree, "precondition: every row expanded");
                    unhandled = new UnhandledErrors();
                    Action clear = () =>
                    {
                        if (!armed)
                        {
                            return;
                        }
                        armed = false;
                        fired++;
                        TreeSourceOf(tableView).HierarchyDescription = null;
                    };
                    var repeater = GetRowsRepeater(tableView);
                    repeater.ElementClearing += (s, e) => clear();
                    repeater.ElementIndexChanged += (s, e) => clear();
                    armed = true;
                    // Replacing a visible root exercises reentrant teardown, even with its own subtree.
                    thrown = ThrownTypeName(() => list[1] = new TreeEmployee { Id = 8, Name = "Dov", Dept = "Eng" });
                });
                SettleLayout(tableView);

                RunOnUIThread.Execute(() =>
                {
                    unhandled.Dispose();
                    Verify.AreEqual(1, fired, "A repeater handler cleared the relation during the Replace.");
                    Verify.AreEqual("no exception", thrown, "The Replace does not throw.");
                    Verify.AreEqual(0, unhandled.Messages.Count, $"Nothing is thrown later: {string.Join(" | ", unhandled.Messages)}");
                    VerifyTree(tableView, "Ada Dov Gus", "the relation cleared during the Replace: roots only");
                });
            }
            finally
            {
                // Detached even when a Verify above failed, so the handler cannot hide a later test's exceptions.
                RunOnUIThread.Execute(() => unhandled?.Dispose());
            }
        }

        #endregion

        #region 3.8 Chevron and template

        [TestMethod]
        [TestProperty("Description", "Verifies the chevron gutter is clipped to the lead cell at every level and is not hit-testable past it.")]
        public void VerifyChevronClippedToLeadCell()
        {
            var tableView = PlaceNarrowLeadColumn();

            RunOnUIThread.Execute(() =>
            {
                foreach (var name in new[] { "Ada", "Ben", "Dan", "Cy" })
                {
                    Verify.AreEqual("ok", CheckChevronClip(tableView, name), $"Chevron clip for {name}.");
                }

                // Dan's indent exceeds the 30px lead column, so his chevron is fully clipped.
                Verify.IsTrue(FindTreeRow(tableView, "Dan").IsExpandable, "Precondition: Dan is expandable.");
                Verify.IsFalse(GetChevron(tableView, "Dan").IsHitTestVisible, "Dan's chevron is past the lead cell.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the chevron clip tracks the lead column being hidden, shown and widened.")]
        public void VerifyChevronClipTracksColumns()
        {
            var tableView = PlaceNarrowLeadColumn();

            RunOnUIThread.Execute(() =>
            {
                foreach (var column in tableView.Columns)
                {
                    column.Visibility = Visibility.Collapsed;
                }
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                var ada = GetChevron(tableView, "Ada");
                Verify.IsNotNull(ada.Clip, "Hidden: the chevron is clipped.");
                Verify.AreEqual(0.0, ada.Clip.Rect.Width, "Hidden: the clip has zero width.");
                Verify.IsFalse(ada.IsHitTestVisible, "Hidden: the chevron is not hit-testable.");
                tableView.Columns[0].Visibility = Visibility.Visible;
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("ok", CheckChevronClip(tableView, "Ada"), "Shown: chevron clip for Ada.");
                tableView.Columns[0].Width = new GridLength(200);
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("ok", CheckChevronClip(tableView, "Dan"), "Widened: chevron clip for Dan.");
                Verify.AreEqual("ok", CheckChevronClip(tableView, "Ben"), "Widened: chevron clip for Ben.");
                Verify.IsTrue(GetChevron(tableView, "Dan").IsHitTestVisible, "Widened: Dan's chevron is hit-testable.");
                Verify.AreEqual("ok", CheckChevronClip(tableView, "Hal"), "Widened: chevron clip for Hal.");
                Verify.IsFalse(GetChevron(tableView, "Hal").IsHitTestVisible, "Widened: leaf Hal's gutter stays non-hit-testable.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a right-click on a leaf row's chevron gutter opens the lead cell menu, while an expandable row's gutter keeps the row menu, across leaf/expandable changes and recycling.")]
        public void VerifyLeafGutterRequestOpensCellMenu()
        {
            var list = MakeNestedLiveTree();
            var recorder = new MenuRecorder();
            TableView tableView = null;
            RunOnUIThread.Execute(() =>
            {
                EnsureTabularControlsResources();
                tableView = CreateTreeTable(list, ChildrenPath);
                tableView.Columns[0].CellContextFlyout = recorder.Create("CellMenu");
                tableView.Resources[typeof(TableViewRow)] = new Style(typeof(TableViewRow))
                {
                    Setters = { new Setter(UIElement.ContextFlyoutProperty, recorder.Create("RowMenu")) },
                };
                LoadContent(tableView);
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => tableView.ExpandAllRows());
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => VerifyTree(tableView, "Ann1- Bob2 Cat2 Dee1- Eli2", "expanded"));

            VerifyGutterRequest(tableView, recorder, "Ann", expandable: true, "expandable root");
            VerifyGutterRequest(tableView, recorder, "Bob", expandable: false, "leaf child");

            // Bob gains a child: leaf -> expandable on the same container.
            var fin = new LiveRow { Id = 6, Name = "Fin", Score = 1, Team = "X", ParentId = 2 };
            RunOnUIThread.Execute(() => Named(list, "Bob").Children.Add(fin));
            SettleLayout(tableView);
            VerifyGutterRequest(tableView, recorder, "Bob", expandable: true, "Bob after gaining Fin");
            VerifyGutterRequest(tableView, recorder, "Fin", expandable: false, "new leaf grandchild");

            // And back: expandable -> leaf.
            RunOnUIThread.Execute(() => Named(list, "Bob").Children.Remove(fin));
            SettleLayout(tableView);
            VerifyGutterRequest(tableView, recorder, "Bob", expandable: false, "Bob after losing Fin");

            // Scroll a taller tree so containers are recycled; one that hosted an expandable row must
            // now host a leaf, and its gutter must follow. Roots have zero to two children at random:
            // with exactly one child each, rows alternate expandable/leaf, and when the realized row
            // count is even a container that leaves the top is reused for a row of the same kind.
            RunOnUIThread.Execute(() =>
            {
                var random = new Random(12654);
                for (var i = 0; i < 40; i++)
                {
                    var root = new LiveRow { Id = 100 + i, Name = $"R{i}", Score = 100 + i, Team = "Z" };
                    list.Add(root);
                    for (var j = random.Next(3); j > 0; j--)
                    {
                        root.Children.Add(new LiveRow { Id = 1000 + i * 10 + j, Name = $"C{i}.{j}", Score = j, Team = "Z" });
                    }
                }
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => tableView.ExpandAllRows());
            SettleLayout(tableView);

            var wasExpandable = new Dictionary<TableViewRow, object>();
            RunOnUIThread.Execute(() =>
            {
                foreach (var row in GetRealizedRows(tableView).Where(r => r.IsExpandable))
                {
                    wasExpandable[row] = row.DataContext;
                }
            });

            string reusedName = null;
            TableViewRow reused = null;
            double scrollable = 0;
            RunOnUIThread.Execute(() => scrollable = GetBodyScroller(tableView).ScrollableHeight);
            for (var offset = 400.0; offset < scrollable && reusedName == null; offset += 400.0)
            {
                ScrollBodyTo(tableView, ScrollAxis.Vertical, offset);
                RunOnUIThread.Execute(() =>
                {
                    var viewport = GetBodyScroller(tableView);
                    var bounds = viewport.TransformToVisual(null).TransformBounds(new Rect(0, 0, viewport.ActualWidth, viewport.ActualHeight));
                    foreach (var pair in wasExpandable)
                    {
                        var row = pair.Key;
                        var item = row.DataContext;
                        if (item == null || ReferenceEquals(item, pair.Value) || row.IsExpandable ||
                            !ReferenceEquals(GetRowForItem(tableView, item), row))
                        {
                            continue;
                        }

                        var rowBounds = row.TransformToVisual(null).TransformBounds(new Rect(0, 0, row.ActualWidth, row.ActualHeight));
                        if (rowBounds.Top >= bounds.Top && rowBounds.Bottom <= bounds.Bottom)
                        {
                            reusedName = NameOf(item);
                            reused = row;
                            break;
                        }
                    }
                });
            }

            Verify.IsNotNull(reusedName, "Precondition: a container that hosted an expandable row must be reused for a visible leaf.");
            VerifyGutterRequest(tableView, recorder, reusedName, expandable: false, "container recycled from expandable to leaf", reused);
        }

        [TestMethod]
        [TestProperty("Description", "Verifies section-only alignment leaves ParentBy first-cell and chevron indentation unchanged at all three levels, with or without sections and in LTR/RTL.")]
        public void VerifySectionAlignmentDoesNotChangeParentByIndentation()
        {
            CollectionViewSource source = null;
            ICollectionView view = null;
            RunOnUIThread.Execute(() =>
            {
                source = MakeShapingView(MakeTree());
                view = source.View;
            });
            var table = Place(view);
            foreach (var grouped in new[] { false })
            foreach (var flow in new[] { FlowDirection.LeftToRight, FlowDirection.RightToLeft })
            foreach (var density in new[] { TableViewDensity.Comfortable, TableViewDensity.Standard, TableViewDensity.Compact })
            {
                RunOnUIThread.Execute(() =>
                {
                    table.FlowDirection = flow;
                    table.Density = density;
                    source.GroupDescriptions.Clear();
                    if (grouped) { source.GroupDescriptions.Add(new PropertyGroupDescription("Dept")); }
                    table.ExpandAllRows();
                });
                SettleLayout(table);
                RunOnUIThread.Execute(() =>
                {
                    foreach (var name in new[] { "Ada", "Ben", "Dan" })
                    {
                        var row = FindTreeRow(table, name);
                        var indent = (grouped ? 16.0 : 0.0) + row.Level * 16.0;
                        Verify.AreEqual(indent + 24.0, GetRowCell(row, 0).Padding.Left,
                            $"ParentBy cell reservation stays unchanged: {name}, {grouped}, {flow}, {density}.");
                        Verify.AreEqual(indent, GetChevron(table, name).Margin.Left,
                            "ParentBy chevrons retain their existing indentation.");
                    }
                });
            }
        }

        #endregion

        #region 3.9 ExpandRow and shared views

        [TestMethod]
        [TestProperty("Description", "Verifies ExpandRow expands the item's row and its ancestors, CollapseRow collapses only that row, and an item the view does not show is ignored.")]
        public void VerifyExpandRowExpandsAncestors()
        {
            ObservableCollection<TreeEmployee> list = null;
            RunOnUIThread.Execute(() => list = MakeTree());
            var tableView = Place(list);

            RunOnUIThread.Execute(() => tableView.ExpandRow(Named(list, "Ben")));
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, AdaBenExpanded, "ExpandRow(Ben) expands Ada too");
                tableView.CollapseRow(Named(list, "Ada"));
                tableView.ExpandRow(new TreeEmployee { Id = 42, Name = "Nobody" });
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => VerifyTree(tableView, Roots, "CollapseRow(Ada); an unknown item is ignored"));
            Toggle(tableView, "Ada", true);
            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, AdaBenExpanded, "Ben's expansion survived Ada's collapse");
                Verify.AreEqual(2, tableView.IndexOf(Named(list, "Dan")), "IndexOf is the displayed row.");
                tableView.CollapseRow(Named(list, "Ben"));
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => Verify.AreEqual(-1, tableView.IndexOf(Named(list, "Dan")), "A row inside a collapsed node has no index."));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies two TableViews over one hierarchical view keep their own expansion, and a ListView over it shows every node depth first.")]
        public void VerifyOneViewManyControls()
        {
            TableView first = null;
            TableView second = null;
            ListView listView = null;
            RunOnUIThread.Execute(() =>
            {
                EnsureTabularControlsResources();
                var view = MakeTreeSource(MakeTree()).View;
                first = CreateTreeTable(view);
                second = CreateTreeTable(view);
                listView = new ListView { ItemsSource = view, DisplayMemberPath = "Name", Width = 150 };
                first.Width = 200;
                second.Width = 200;
                var panel = new StackPanel { Orientation = Orientation.Horizontal };
                panel.Children.Add(first);
                panel.Children.Add(second);
                panel.Children.Add(listView);
                LoadContent(panel);
            });
            SettleLayout(first);
            SettleLayout(second);

            Toggle(first, "Ada", true);
            RunOnUIThread.Execute(() =>
            {
                VerifyTree(first, "Ada1- Ben2+ Cy2 Eve1+ Gus1", "first table");
                VerifyTree(second, Roots, "second table keeps its own expansion");
                Verify.AreEqual("Ada Ben Dan Cy Eve Fay Gus", string.Join(" ", listView.Items.Select(NameOf)), "ListView shows the depth-first list.");
            });
        }

        #endregion

        #region 3.10 Identity, lifetime and chrome

        [TestMethod]
        [TestProperty("Description", "Verifies an equal-Id object sorted first cannot take another object's expansion or selected identity through Refresh.")]
        public void VerifyEqualIdSortedFirstKeepsObjectIdentity()
        {
            ObservableCollection<TreeEmployee> list = null;
            RunOnUIThread.Execute(() =>
            {
                list = MakeTree();
                list.Add(new TreeEmployee { Id = 1, Name = "Zed", Dept = "Ops" });
            });
            var tableView = Place(list);
            RunOnUIThread.Execute(() => tableView.SortByColumn(tableView.Columns[0], SortDirection.Descending));
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => tableView.ExpandRow(Named(list, "Ada")));
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, "Zed1 Gus1 Eve1+ Ada1- Cy2 Ben2+", "Ada expands although Zed, sorted first, has her key");
                var elements = GetProjectedElements(tableView);
                tableView.Select(elements.FindIndex(el => el is TableViewRow r && NameOf(r.DataContext) == "Ada"));
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => ((ICollectionViewShaping)TreeSourceOf(tableView).View).Refresh());
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Ada", SelectedName(tableView), "The selection comes back to Ada, not to Zed.");
                VerifyTree(tableView, "Zed1 Gus1 Eve1+ Ada1- Cy2 Ben2+", "after Refresh");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies repeated root replacements show the latest object despite equal scalar fields.")]
        public void VerifyRowFollowsEachReplacement()
        {
            ObservableCollection<TreeEmployee> list = null;
            RunOnUIThread.Execute(() => list = MakeTree());
            var tableView = Place(list);

            RunOnUIThread.Execute(() =>
            {
                list[2] = new TreeEmployee { Id = 7, Name = "Hal" };
                list[2] = new TreeEmployee { Id = 7, Name = "Ivy" };
                list[2] = new TreeEmployee { Id = 7, Name = "Jo" };
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() => VerifyTree(tableView, "Ada1+ Eve1+ Jo1", "the keyless row shows the last replacement"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies floating-point keys that print alike (1e-7 and 2e-7) stay distinct rows: expanding one does not address the other.")]
        public void VerifyCloseFloatingPointKeysStayDistinct()
        {
            PlainHierarchyView view = null;
            PlainNode b = null;
            RunOnUIThread.Execute(() =>
            {
                view = new PlainHierarchyView();
                view.Add(null, "A", 1e-7, customKey: true);
                b = view.Add(null, "B", 2e-7, customKey: true);
                view.Add(b, "C", 3e-7, customKey: true);
            });
            var tableView = Place(view, childrenPath: null);
            RunOnUIThread.Execute(() => tableView.ExpandRow(b.Item));
            SettleLayout(tableView);

            RunOnUIThread.Execute(() => VerifyTree(tableView, "A1 B1- C2", "B expands; A is a separate leaf"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the table lets go of an app's hierarchical view when its ItemsSource changes: the view's VectorChanged handlers do not accumulate across swaps and are all removed once the table no longer shows it.")]
        public void VerifyTableLetsGoOfViewOnSourceChange()
        {
            CountingHierarchyView view = null;
            TableView tableView = null;
            var attached = 0;
            RunOnUIThread.Execute(() =>
            {
                EnsureTabularControlsResources();
                view = new CountingHierarchyView(MakeTreeSource(MakeTree()).View);
                tableView = CreateTreeTable(view);
                LoadContent(tableView);
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, Roots, "the app's view is a tree");
                attached = view.VectorChangedHandlers;
                Verify.IsTrue(attached > 0, "The table follows the view's flat list.");
            });

            for (var i = 0; i < 5; i++)
            {
                RunOnUIThread.Execute(() => tableView.ItemsSource = new List<TreeEmployee>());
                SettleLayout(tableView);
                RunOnUIThread.Execute(() => tableView.ItemsSource = view);
                SettleLayout(tableView);
            }

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(attached, view.VectorChangedHandlers, "Re-attaching the view five times leaves one table's handlers.");
                tableView.ItemsSource = null;
            });
            SettleLayout(tableView);
            WaitForRelease(() => view.VectorChangedHandlers == 0);
            RunOnUIThread.Execute(() => Verify.AreEqual(0, view.VectorChangedHandlers, "No handler stays on the view once the table lets go of it."));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies leaving the tree releases the items the tree rows held, while the table stays alive.")]
        public void VerifyLeavingTreeReleasesTreeRowItems()
        {
            TableView tableView = null;
            ObservableCollection<TreeEmployee> list = null;
            List<WeakReference> weak = null;
            RunOnUIThread.Execute(() =>
            {
                EnsureTabularControlsResources();
                ShowExpandedTree(out tableView, out list, out weak);
                LoadContent(tableView);
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                tableView.ExpandAllRows();
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, FullTree, "precondition");
                TreeSourceOf(tableView).HierarchyDescription = null;
                ReplaceWithStrangers(list);
            });
            SettleLayout(tableView);
            WaitForRelease(() => weak.All(w => !w.IsAlive));
            RunOnUIThread.Execute(() =>
            {
                var alive = string.Join(" ", weak.Where(w => w.IsAlive).Select(w => ((TreeEmployee)w.Target)?.Name));
                Verify.AreEqual(0, weak.Count(w => w.IsAlive), $"No old item stays alive. Alive: [{alive}]");
                GC.KeepAlive(tableView);
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies flat rows never load the chevron gutter, and rows load it once the same table shows a tree.")]
        public void VerifyFlatRowsLoadNoChevron()
        {
            CollectionViewSource cvs = null;
            TableView tableView = null;
            RunOnUIThread.Execute(() =>
            {
                EnsureTabularControlsResources();
                cvs = new CollectionViewSource { Source = MakeTree() };
                tableView = CreateTreeTable(cvs.View);
                LoadContent(tableView);
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, Flat, "flat");
                foreach (var row in GetProjectedElements(tableView).OfType<TableViewRow>())
                {
                    Verify.IsNull(row.FindVisualChildByName("PART_RowExpanderGutter"), $"Flat row {NameOf(row.DataContext)} has no chevron gutter.");
                }
                cvs.HierarchyDescription = new ChildrenHierarchyDescription { ChildrenPath = ChildrenPath };
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, Roots, "tree");
                Verify.IsNotNull(FindTreeRow(tableView, "Ada").FindVisualChildByName("PART_RowExpanderGutter"), "A tree row loads the gutter.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the row peer's ExpandCollapse pattern fails with UIA_E_INVALIDOPERATION on a leaf and UIA_E_ELEMENTNOTENABLED when the table is disabled, and changes nothing.")]
        public void VerifyExpandCollapseFailsOnLeafAndDisabledRow()
        {
            const int UIA_E_ELEMENTNOTENABLED = unchecked((int)0x80040200);
            const int UIA_E_INVALIDOPERATION = unchecked((int)0x80131509);
            var tableView = Place(MakeTree());
            RunOnUIThread.Execute(() => tableView.ExpandAllRows());
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var gus = GetRowExpandCollapse(FindTreeRow(tableView, "Gus"));
                Verify.AreEqual(UIA_E_INVALIDOPERATION, ThrownHResult(() => gus.Expand()), "Expand on a leaf.");
                Verify.AreEqual(UIA_E_INVALIDOPERATION, ThrownHResult(() => gus.Collapse()), "Collapse on a leaf.");
                tableView.IsEnabled = false;
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                var ada = GetRowExpandCollapse(FindTreeRow(tableView, "Ada"));
                Verify.AreEqual(UIA_E_ELEMENTNOTENABLED, ThrownHResult(() => ada.Collapse()), "Collapse on a disabled row.");
                Verify.AreEqual(UIA_E_ELEMENTNOTENABLED, ThrownHResult(() => ada.Expand()), "Expand on a disabled row.");
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => VerifyTree(tableView, FullTree, "nothing changed"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies rows under nested groups raise no Level, PositionInSet, SizeOfSet or ExpandCollapseState change while the body scrolls (containers recycle) and while a group collapses, with a UI Automation listener.")]
        public void VerifyGroupedRowsRaiseNoAutomationPropertyChanges()
        {
            TableView tableView = null;
            RunOnUIThread.Execute(() =>
            {
                EnsureTabularControlsResources();
                var people = Enumerable.Range(0, 120)
                    .Select(i => new ShapedPerson($"P{i:D3}", $"R{i % 3}", $"D{i % 4}"))
                    .ToList();
                var cvs = MakeShapingView(people, "DepartmentName");
                cvs.GroupDescriptions.Add(new PropertyGroupDescription("Role"));
                tableView = CreateTableView(cvs.View, headers: new[] { "Name", "Role" }, width: 500, height: 200);
                LoadContent(tableView);
            });
            SettleLayout(tableView);

            var raised = CountRowAutomationPropertyChanges(tableView, () =>
            {
                foreach (var offset in new[] { 300.0, 900.0, 0.0 })
                {
                    ScrollBodyTo(tableView, ScrollAxis.Vertical, offset);
                    RunOnUIThread.Execute(() => ReadRowAutomationProperties(tableView));
                }
                RunOnUIThread.Execute(() => tableView.CollapseGroup("D0"));
                SettleLayout(tableView);
            });
            Verify.AreEqual(string.Empty, raised, "Grouped rows' set metadata and state do not change when they recycle or move.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies tree rows raise no Level, PositionInSet, SizeOfSet or ExpandCollapseState change while the body scrolls and containers recycle to other items, with a UI Automation listener.")]
        public void VerifyRecycledTreeRowsRaiseNoAutomationPropertyChanges()
        {
            var list = new ObservableCollection<TreeEmployee>();
            for (var i = 0; i < 60; i++)
            {
                var root = new TreeEmployee { Id = 1000 + i, Name = $"R{i:D2}" };
                root.Children.Add(new TreeEmployee { Id = 2000 + i, Name = $"C{i:D2}" });
                list.Add(root);
            }
            TableView tableView = null;
            RunOnUIThread.Execute(() =>
            {
                EnsureTabularControlsResources();
                tableView = CreateTreeTable(list, ChildrenPath);
                tableView.Height = 200;
                LoadContent(tableView);
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => tableView.ExpandAllRows());
            SettleLayout(tableView);

            var raised = CountRowAutomationPropertyChanges(tableView, () =>
            {
                foreach (var offset in new[] { 400.0, 1200.0, 0.0 })
                {
                    ScrollBodyTo(tableView, ScrollAxis.Vertical, offset);
                    RunOnUIThread.Execute(() => ReadRowAutomationProperties(tableView));
                }
            });
            Verify.AreEqual(string.Empty, raised, "A recycled container moving to another item is not a change of that item.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies expanding through the row peer a node with more children than one splice takes (the table splices them in and raises one Reset) raises ExpandCollapseState once for that item, after the rows settle.")]
        public void VerifyLongExpandByResetRaisesExpandCollapseState()
        {
            var list = new ObservableCollection<TreeEmployee> { new TreeEmployee { Id = 1, Name = "Big" } };
            for (var i = 0; i < 70; i++)
            {
                list[0].Children.Add(new TreeEmployee { Id = 100 + i, Name = $"K{i:D2}" });
            }
            var tableView = Place(list);
            var big = list[0];
            var raised = CountRowAutomationPropertyChanges(tableView, () =>
            {
                RunOnUIThread.Execute(() =>
                {
                    var row = FindTreeRow(tableView, "Big");
                    Verify.AreEqual(ExpandCollapseState.Collapsed, GetRowExpandCollapse(row).ExpandCollapseState, "Collapsed at first (and reported).");
                    GetRowExpandCollapse(row).Expand();
                });
                SettleLayout(tableView);
            }, onlyItem: big);
            Verify.AreEqual("ExpandCollapseState", raised, "One state change for the expanded item.");
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(71, GetProjectedCount(tableView), "Big and its 70 children.");
                var bigRow = (TableViewRow)GetRowsRepeater(tableView).TryGetElement(0);
                Verify.AreEqual(ExpandCollapseState.Expanded, GetRowExpandCollapse(bigRow).ExpandCollapseState, "Expanded.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies expanding and collapsing a node with more children than one splice takes (rows spliced in place, one Reset) keeps the toggled row focused and the selection, raises ExpandCollapseState once each time, and that a row inside the spliced block, and later its collapse, follow HasChildren.")]
        public void VerifyLongSpliceKeepsFocusAndSelection()
        {
            var list = new ObservableCollection<TreeEmployee> { new TreeEmployee { Id = 1, Name = "Big" } };
            for (var i = 0; i < 70; i++)
            {
                list[0].Children.Add(new TreeEmployee { Id = 100 + i, Name = $"K{i:D2}" });
            }
            list.Add(new TreeEmployee { Id = 2, Name = "Other" });
            var tableView = Place(list);
            var big = list[0];
            var other = list[list.Count - 1];
            RunOnUIThread.Execute(() =>
            {
                tableView.Select(1);
                Verify.AreSame(other, tableView.SelectedItem, "Precondition: Other is selected.");
                Verify.IsTrue(FindTreeRow(tableView, "Big").Focus(FocusState.Keyboard), "Precondition: Big's row takes focus.");
            });
            SettleLayout(tableView);

            foreach (var expand in new[] { true, false })
            {
                var context = expand ? "expanded" : "collapsed";
                var raised = CountRowAutomationPropertyChanges(tableView, () =>
                {
                    RunOnUIThread.Execute(() =>
                    {
                        // By index: with Big expanded, not every row is realized.
                        var provider = GetRowExpandCollapse((TableViewRow)GetRowsRepeater(tableView).TryGetElement(0));
                        if (expand)
                        {
                            provider.Expand();
                        }
                        else
                        {
                            provider.Collapse();
                        }
                    });
                    SettleLayout(tableView);
                }, onlyItem: big);
                Verify.AreEqual("ExpandCollapseState", raised, $"One state change for Big ({context}).");
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(expand ? 72 : 2, GetProjectedCount(tableView), $"Rows ({context}).");
                    Verify.AreSame(other, tableView.SelectedItem, $"The selection stays ({context}).");
                    Verify.AreSame(big, FocusedTreeRowItem(tableView), $"Big's row keeps focus ({context}).");
                });

                RunOnUIThread.Execute(() => Named(list, "K05").Children.Add(new TreeEmployee { Id = expand ? 900 : 901, Name = expand ? "Ivy" : "Joe" }));
                SettleLayout(tableView);
                RunOnUIThread.Execute(() =>
                {
                    if (expand)
                    {
                        var k05 = (TableViewRow)GetRowsRepeater(tableView).TryGetElement(6);
                        Verify.AreEqual("K05", NameOf(k05.DataContext), "Row 6 is K05.");
                        Verify.IsTrue(k05.IsExpandable, "K05, inside the spliced block, gained a child.");
                    }
                    else
                    {
                        VerifyTree(tableView, "Big1+ Other1", "a child under a hidden row changes no row");
                    }
                });
            }
        }

        private static object FocusedTreeRowItem(TableView tableView)
        {
            var node = Microsoft.UI.Xaml.Input.FocusManager.GetFocusedElement(tableView.XamlRoot) as DependencyObject;
            while (node != null && !(node is TableViewRow))
            {
                node = Microsoft.UI.Xaml.Media.VisualTreeHelper.GetParent(node);
            }
            return (node as TableViewRow)?.DataContext;
        }

        [TestMethod]
        [TestProperty("Description", "Verifies custom ICollectionViewNode keys of every scalar type and object keys address rows consistently through expansion, replacement and collapse; custom views still own their keys.")]
        public void VerifyKeyTypesAddressRowsAlike()
        {
            var keyObject = new object();
            var otherObject = new object();
            // Keys are supplied by the custom view, never interpreted as parent links.
            var cases = new (string Type, object Parent, object Other)[]
            {
                ("Int32", -5, 7),
                ("Int64", -5000000000L, 7L),
                ("Int16", (short)-3, (short)3),
                ("UInt8", (byte)200, (byte)1),
                ("UInt16", (ushort)60000, (ushort)1),
                ("UInt32", 4000000000u, 1u),
                ("UInt64", ulong.MaxValue, 1ul),
                ("Char16", 'x', 'y'),
                ("Boolean", true, false),
                ("Double", -0.0, 2e-7),
                ("Double close", 1e-7, 2e-7),
                ("Single", -0.0f, 1.5f),
                ("Single NaNs", BitConverter.Int32BitsToSingle(0x7FA00000), BitConverter.Int32BitsToSingle(0x7FC00000)),
                ("Guid", new Guid("6f2a1c3e-0b4d-4e5f-8a9b-0c1d2e3f4a5b"), Guid.Empty),
                ("DateTime", new DateTimeOffset(2020, 1, 2, 3, 4, 5, TimeSpan.Zero), DateTimeOffset.MinValue.ToUniversalTime()),
                ("TimeSpan", TimeSpan.FromMinutes(-3), TimeSpan.FromSeconds(1)),
                ("String", "p", "q"),
                // The row key's inline text holds 48 characters ("18:" and the string): 45 fit, 46 and more do not.
                ("String 45", new string('s', 45), new string('s', 44) + "t"),
                ("String 46", new string('s', 46), new string('s', 45) + "t"),
                ("String 48", new string('s', 48), new string('s', 47) + "t"),
                ("String 60", new string('s', 60), new string('s', 45)),
                ("String NUL", "k\0a", "k"),
                ("Object", keyObject, otherObject),
            };

            foreach (var keyCase in cases)
            {
                PlainHierarchyView view = null;
                PlainNode p = null;
                PlainNode q = null;
                RunOnUIThread.Execute(() =>
                {
                    view = new PlainHierarchyView();
                    p = view.Add(null, "P", keyCase.Parent, customKey: true);
                    q = view.Add(null, "Q", keyCase.Other, customKey: true);
                    view.Add(p, "C", new object(), customKey: true);
                });
                var tableView = Place(view, childrenPath: null);
                var context = keyCase.Type;
                RunOnUIThread.Execute(() =>
                {
                    VerifyTree(tableView, "P1+ Q1", $"{context}: the custom view puts C under P");
                    tableView.ExpandRow(p.Item);
                });
                SettleLayout(tableView);
                RunOnUIThread.Execute(() =>
                {
                    VerifyTree(tableView, "P1- C2 Q1", $"{context}: ExpandRow finds P's row");
                    view.Replace(q, "Q2");
                    view.Replace(p, "P2");
                });
                SettleLayout(tableView);
                RunOnUIThread.Execute(() =>
                {
                    VerifyTree(tableView, "P21- C2 Q21", $"{context}: a Replace with the same keys updates the rows in place");
                    tableView.CollapseRow(p.Item);
                });
                SettleLayout(tableView);
                RunOnUIThread.Execute(() =>
                {
                    VerifyTree(tableView, "P21+ Q21", $"{context}: CollapseRow finds P's row");
                    Content = null;
                });
            }

            // No key (null, an empty string) and a duplicate key: the rows are keyed by their items.
            PlainHierarchyView keyless = null;
            PlainNode duplicate = null;
            PlainNode none = null;
            PlainNode empty = null;
            RunOnUIThread.Execute(() =>
            {
                keyless = new PlainHierarchyView();
                keyless.Add(null, "A", 1, customKey: true);
                duplicate = keyless.Add(null, "Dup", 1, customKey: true);
                none = keyless.Add(null, "None", null, customKey: true);
                empty = keyless.Add(null, "Empty", "", customKey: true);
            });
            var keylessTable = Place(keyless, childrenPath: null);
            RunOnUIThread.Execute(() =>
            {
                VerifyTree(keylessTable, "A1 Dup1 None1 Empty1", "keyless and duplicate rows");
                keyless.Replace(duplicate, "Dup2");
                keyless.Replace(none, "None2");
                keyless.Replace(empty, "Empty2");
            });
            SettleLayout(keylessTable);
            RunOnUIThread.Execute(() => VerifyTree(keylessTable, "A1 Dup21 None21 Empty21", "a Replace of a row keyed by its item updates it"));
        }
        [TestMethod]
        [TestProperty("Description", "Verifies a subtree expansion of an expanded root whose many collapsed children are shown (the table rebuilds its rows) raises ExpandCollapseState once for each child a container shows.")]
        public void VerifySubtreeExpandRaisesExpandCollapseStateForShownChildren()
        {
            var list = new ObservableCollection<TreeEmployee> { new TreeEmployee { Id = 1, Name = "Top" } };
            for (var i = 0; i < 70; i++)
            {
                var child = new TreeEmployee { Id = 100 + i, Name = $"K{i:D2}" };
                child.Children.Add(new TreeEmployee { Id = 1000 + i, Name = $"G{i:D2}" });
                list[0].Children.Add(child);
            }
            var tableView = Place(list);
            RunOnUIThread.Execute(() => tableView.ExpandRow(list[0]));
            SettleLayout(tableView);

            var log = new List<string>();
            CountRowAutomationPropertyChanges(tableView, () =>
            {
                RunOnUIThread.Execute(() =>
                {
                    var top = (TableViewRow)GetRowsRepeater(tableView).TryGetElement(0);
                    Microsoft.UI.Private.Controls.TableViewTestHooks.ExpandRowSubtree(tableView, top);
                });
                SettleLayout(tableView);
            }, log, withItem: true);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(141, GetProjectedCount(tableView), "Top, its children and their children.");
                var repeater = GetRowsRepeater(tableView);
                var shownChildren = GetRealizedRows(tableView)
                    .Where(r => repeater.GetElementIndex(r) >= 0 && r.Level == 1)
                    .Select(r => NameOf(r.DataContext))
                    .OrderBy(n => n)
                    .ToList();
                Verify.IsTrue(shownChildren.Count > 0, "Some children are shown.");
                var events = log.Where(e => e.EndsWith(":ExpandCollapseState")).ToList();
                foreach (var name in shownChildren)
                {
                    Verify.AreEqual(1, events.Count(e => e == $"{name}:ExpandCollapseState"), $"{name} expanded once. Events: [{string.Join(",", events)}]");
                }
                Verify.AreEqual(0, events.Count(e => e.StartsWith("Top:") || e.StartsWith("G")), $"Top stayed expanded and grandchildren are leaves. Events: [{string.Join(",", events)}]");
                Verify.AreEqual(events.Count, events.Distinct().Count(), $"No row twice. Events: [{string.Join(",", events)}]");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies ExpandAllRows and CollapseAllRows (the table rebuilds its rows) raise ExpandCollapseState once for each expandable row a client read that stays shown, as a single row's expansion does.")]
        public void VerifyBulkExpansionRaisesExpandCollapseStateForShownRows()
        {
            var tableView = Place(MakeTree());
            foreach (var expand in new[] { true, false })
            {
                var context = expand ? "ExpandAllRows" : "CollapseAllRows";
                var log = new List<string>();
                CountRowAutomationPropertyChanges(tableView, () =>
                {
                    RunOnUIThread.Execute(() =>
                    {
                        if (expand)
                        {
                            tableView.ExpandAllRows();
                        }
                        else
                        {
                            tableView.CollapseAllRows();
                        }
                    });
                    SettleLayout(tableView);
                }, log, withItem: true);

                RunOnUIThread.Execute(() =>
                {
                    VerifyTree(tableView, expand ? FullTree : Roots, context);
                    var events = log.Where(e => e.EndsWith(":ExpandCollapseState")).ToList();
                    foreach (var name in new[] { "Ada", "Eve" })
                    {
                        Verify.AreEqual(1, events.Count(e => e == $"{name}:ExpandCollapseState"), $"{context}: {name} raised once. Events: [{string.Join(",", events)}]");
                    }
                    Verify.AreEqual(events.Count, events.Distinct().Count(), $"{context}: no row twice. Events: [{string.Join(",", events)}]");
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies ExpandRow and CollapseRow on a row no container shows raise no ExpandCollapseState when the row is later scrolled into view.")]
        public void VerifyOffScreenToggleRaisesNoEventWhenShown()
        {
            var list = new ObservableCollection<TreeEmployee>();
            for (var i = 0; i < 60; i++)
            {
                var root = new TreeEmployee { Id = 1000 + i, Name = $"R{i:D2}" };
                root.Children.Add(new TreeEmployee { Id = 2000 + i, Name = $"C{i:D2}" });
                list.Add(root);
            }
            TableView tableView = null;
            RunOnUIThread.Execute(() =>
            {
                EnsureTabularControlsResources();
                tableView = CreateTreeTable(list, ChildrenPath);
                tableView.Height = 200;
                LoadContent(tableView);
            });
            SettleLayout(tableView);
            var expanded = list[50];
            var collapsed = list[48];
            RunOnUIThread.Execute(() => tableView.ExpandRow(collapsed));
            SettleLayout(tableView);

            var raised = CountRowAutomationPropertyChanges(tableView, () =>
            {
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsFalse(GetRealizedRows(tableView).Any(r => ReferenceEquals(r.DataContext, expanded) || ReferenceEquals(r.DataContext, collapsed)), "Precondition: neither row is shown.");
                    tableView.ExpandRow(expanded);
                    tableView.CollapseRow(collapsed);
                });
                SettleLayout(tableView);
                ScrollBodyTo(tableView, ScrollAxis.Vertical, 1500);
                RunOnUIThread.Execute(() => Verify.IsTrue(GetRealizedRows(tableView).Any(r => GetRowsRepeater(tableView).GetElementIndex(r) >= 0 && ReferenceEquals(r.DataContext, expanded)), "Precondition: R50 is shown now."));
            }, withItem: true);
            Verify.AreEqual(0, raised.Split(',').Count(e => e.EndsWith(":ExpandCollapseState") && (e.StartsWith("R50") || e.StartsWith("R48"))), $"No client read either row before. Events: [{raised}]");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies setting ItemsSource to null releases every item an expanded tree showed, while the table stays alive: no recycled row keeps the item it last showed.")]
        public void VerifyClearingItemsSourceReleasesTreeItems()
        {
            TableView tableView = null;
            ObservableCollection<TreeEmployee> list = null;
            List<WeakReference> weak = null;
            RunOnUIThread.Execute(() =>
            {
                EnsureTabularControlsResources();
                ShowExpandedTree(out tableView, out list, out weak);
                LoadContent(tableView);
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => tableView.ExpandAllRows());
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, FullTree, "precondition");
                tableView.ItemsSource = null;
                // The fixture keeps its CollectionViewSource in Tag.
                tableView.Tag = null;
                list = null;
            });
            SettleLayout(tableView);
            WaitForRelease(() => weak.All(w => !w.IsAlive));
            RunOnUIThread.Execute(() =>
            {
                var alive = string.Join(" ", weak.Where(w => w.IsAlive).Select(w => ((TreeEmployee)w.Target)?.Name));
                Verify.AreEqual(0, weak.Count(w => w.IsAlive), $"No item stays alive. Alive: [{alive}]");
                GC.KeepAlive(tableView);
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies an app's nodes without INotifyPropertyChanged: a collapsed row follows its node's Children for its chevron, also after a collapse and after a rebuild.")]
        public void VerifyNodesWithoutPropertyChangedFollowChildren()
        {
            PlainHierarchyView view = null;
            PlainNode a = null;
            PlainNode b = null;
            TableView tableView = null;
            RunOnUIThread.Execute(() =>
            {
                EnsureTabularControlsResources();
                view = new PlainHierarchyView();
                a = view.Add(null, "A");
                view.Add(a, "A0");
                b = view.Add(null, "B");
                tableView = CreateTreeTable(view);
                LoadContent(tableView);
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, "A1+ B1", "precondition");
                view.Add(b, "B0");
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, "A1+ B1+", "B's first child");
                tableView.ExpandRow(b.Item);
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, "A1+ B1- B02", "expanded");
                tableView.CollapseRow(b.Item);
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, "A1+ B1+", "collapsed again");
                view.RemoveLastChild(b);
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, "A1+ B1", "B's last child left");
                for (var i = 1; i <= 70; i++)
                {
                    view.Add(a, $"A{i}");
                }
                tableView.ExpandRow(a.Item);
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(73, GetProjectedCount(tableView), "A's 71 children are more than one splice: the rows were rebuilt.");
                tableView.CollapseRow(a.Item);
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, "A1+ B1", "collapsed after the rebuild");
                view.Add(b, "B1");
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, "A1+ B1+", "B's chevron after the rebuild");
                view.RemoveLastChild(b);
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => VerifyTree(tableView, "A1+ B1", "and gone again"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies flat and grouped tables never restamp tree state on their rows: not on load, scroll, source changes, a group toggle or a Reset.")]
        public void VerifyFlatAndGroupedTablesNeverRestampTreeState()
        {
            foreach (var grouped in new[] { false, true })
            {
                var context = grouped ? "grouped" : "flat";
                ObservableCollection<TreeEmployee> list = null;
                TableView tableView = null;
                uint before = 0;
                RunOnUIThread.Execute(() =>
                {
                    EnsureTabularControlsResources();
                    before = Microsoft.UI.Private.Controls.TableViewTestHooks.GetRowHierarchyRestampCount();
                    list = new ObservableCollection<TreeEmployee>(Enumerable.Range(0, 120).Select(i => new TreeEmployee { Id = i + 1, Name = $"N{i:D3}", Dept = $"D{i % 3}" }));
                    var cvs = new CollectionViewSource { Source = list };
                    if (grouped)
                    {
                        cvs.GroupDescriptions.Add(new PropertyGroupDescription("Dept"));
                    }
                    tableView = CreateTreeTable(cvs.View);
                    tableView.Height = 200;
                    LoadContent(tableView);
                });
                SettleLayout(tableView);
                ScrollBodyTo(tableView, ScrollAxis.Vertical, 1000);
                ScrollBodyTo(tableView, ScrollAxis.Vertical, 0);
                RunOnUIThread.Execute(() =>
                {
                    list.Insert(0, new TreeEmployee { Id = 500, Name = "New", Dept = "D0" });
                    list.RemoveAt(5);
                    list[3] = new TreeEmployee { Id = 501, Name = "Swap", Dept = "D1" };
                    if (grouped)
                    {
                        tableView.CollapseGroup("D0");
                    }
                });
                SettleLayout(tableView);
                RunOnUIThread.Execute(() => list.Clear());
                SettleLayout(tableView);
                RunOnUIThread.Execute(() => Verify.AreEqual(before, Microsoft.UI.Private.Controls.TableViewTestHooks.GetRowHierarchyRestampCount(), $"No restamp ({context})."));
            }
        }

        #endregion

        #region Helpers

        // Runs act with a UI Automation listener forced on and returns the property changes rows raised, as "Name" or,
        // with onlyItem, only those of rows showing that item.
        private static string CountRowAutomationPropertyChanges(TableView tableView, Action act, List<string> log = null, object onlyItem = null, bool withItem = false)
        {
            log ??= new List<string>();
            EventHandler<object> handler = (sender, args) =>
            {
                var row = sender as TableViewRow;
                if (onlyItem == null || (row != null && ReferenceEquals(row.DataContext, onlyItem)))
                {
                    log.Add(withItem ? $"{NameOf(row?.DataContext)}:{args}" : $"{args}");
                }
            };
            try
            {
                RunOnUIThread.Execute(() =>
                {
                    Microsoft.UI.Private.Controls.TableViewTestHooks.SetAutomationListenerForced(true);
                    Microsoft.UI.Private.Controls.TableViewTestHooks.RowAutomationPropertyChanged += handler;
                    ReadRowAutomationProperties(tableView);
                });
                act();
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    Microsoft.UI.Private.Controls.TableViewTestHooks.RowAutomationPropertyChanged -= handler;
                    Microsoft.UI.Private.Controls.TableViewTestHooks.SetAutomationListenerForced(false);
                });
            }
            return string.Join(",", log);
        }

        // Makes each realized row's peer and reads what a client caches, so a later change of it would be raised.
        private static void ReadRowAutomationProperties(TableView tableView)
        {
            foreach (var row in GetRealizedRows(tableView))
            {
                var peer = GetRowPeer(row);
                peer.GetLevel();
                peer.GetPositionInSet();
                peer.GetSizeOfSet();
                if (row.IsExpandable)
                {
                    _ = ((IExpandCollapseProvider)peer).ExpandCollapseState;
                }
            }
        }

        #region 3.20 Deferred requests, focus and selection

        // A tree table with a second column whose cells run LayoutActionColumn.OnNextMeasure from inside their measure.
        private TableView PlaceWithLayoutAction(ObservableCollection<TreeEmployee> list, out LayoutActionColumn column)
        {
            var tableView = Place(list);
            LayoutActionColumn added = null;
            RunOnUIThread.Execute(() =>
            {
                added = new LayoutActionColumn { Header = "L", Width = new GridLength(40) };
                tableView.Columns.Add(added);
            });
            SettleLayout(tableView);
            column = added;
            return tableView;
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a CollapseRow posted from inside layout is dropped when ExpandAllRows is requested after it, so the later bulk intent wins.")]
        public void VerifyPostedCollapseRowLosesToLaterExpandAll()
        {
            var list = MakeTree();
            var tableView = PlaceWithLayoutAction(list, out var column);
            RunOnUIThread.Execute(() => tableView.ExpandRow(Named(list, "Ada")));
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var requested = false;
                column.OnNextMeasure = () =>
                {
                    requested = true;
                    tableView.CollapseRow(Named(list, "Ada"));
                };

                // Fay's row is realized and measured by this layout pass, where CollapseRow is posted, not applied.
                tableView.ExpandRow(Named(list, "Eve"));
                tableView.UpdateLayout();
                Verify.IsTrue(requested, "Precondition: CollapseRow was requested from inside a cell's measure.");
                VerifyTree(tableView, "Ada1- Ben2+ Cy2 Eve1- Fay2 Gus1", "the CollapseRow made inside layout is still posted");

                tableView.ExpandAllRows();
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() => VerifyTree(tableView, FullTree, "ExpandAllRows was requested after the posted CollapseRow"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies an ExpandRow posted from inside layout is dropped when ItemsSource is replaced before it runs, even by a source over the same items.")]
        public void VerifyPostedExpandRowIsDroppedAfterSourceSwap()
        {
            var list = MakeTree();
            var tableView = PlaceWithLayoutAction(list, out var column);

            RunOnUIThread.Execute(() =>
            {
                var requested = false;
                column.OnNextMeasure = () =>
                {
                    requested = true;
                    tableView.ExpandRow(Named(list, "Eve"));
                };

                tableView.ExpandRow(Named(list, "Ada"));
                tableView.UpdateLayout();
                Verify.IsTrue(requested, "Precondition: ExpandRow was requested from inside a cell's measure.");

                var other = MakeTreeSource(list);
                tableView.Tag = other;
                tableView.ItemsSource = other.View;
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() => VerifyTree(tableView, Roots, "the request was made for the replaced source"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies focus the app moves to another row right after ExpandRow on the focused row stays there: the restore after the expand does not pull it back, since the expanded row's container was never recycled.")]
        public void VerifyExpandThenFocusElsewhereKeepsAppFocus()
        {
            var list = MakeTree();
            var tableView = Place(list);
            Toggle(tableView, "Ada", true);

            RunOnUIThread.Execute(() =>
            {
                // Cy's container, found while every row is realized: the expand inserts rows the layout has not made yet.
                var cy = FindTreeRow(tableView, "Cy");
                Verify.IsTrue(FindTreeRow(tableView, "Ben").Focus(FocusState.Programmatic), "Precondition: Ben takes focus.");
                tableView.ExpandRow(Named(list, "Ben"));
                // Before the layout that follows the expand.
                Verify.IsTrue(cy.Focus(FocusState.Programmatic), "Precondition: Cy takes focus.");
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, AdaBenExpanded, "Ben expanded");
                Verify.AreEqual("Cy", NameOf(FocusedTreeRowItem(tableView)), "The app's later focus move must win.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies collapsing an ancestor of the keyboard-focused row, through CollapseRow, UI Automation or CollapseAllRows, moves focus to the row that stays shown (WPF TreeView parity).")]
        public void VerifyCollapseMovesFocusToCollapsedRow()
        {
            foreach (var how in new[] { "CollapseRow", "Automation", "CollapseAllRows" })
            {
                var list = MakeTree();
                var tableView = Place(list);
                RunOnUIThread.Execute(() => tableView.ExpandAllRows());
                SettleLayout(tableView);

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(FindTreeRow(tableView, "Dan").Focus(FocusState.Keyboard), $"{how}: precondition: Dan takes focus.");
                    switch (how)
                    {
                        case "CollapseRow": tableView.CollapseRow(Named(list, "Ben")); break;
                        case "Automation": ToggleTreeRow(tableView, "Ben", false); break;
                        default: tableView.CollapseAllRows(); break;
                    }
                });
                SettleLayout(tableView);

                var expected = how == "CollapseAllRows" ? "Ada" : "Ben";
                RunOnUIThread.Execute(() => Verify.AreEqual(expected, NameOf(FocusedTreeRowItem(tableView)), $"{how}: focus moves to the row that stays shown."));
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies CollapseAllRows with a selected grandchild selects its root, with one SelectionChanged.")]
        public void VerifyCollapseAllMovesSelectionToRoot()
        {
            var list = MakeTree();
            var tableView = Place(list);
            RunOnUIThread.Execute(() => tableView.ExpandAllRows());
            SettleLayout(tableView);

            var changes = 0;
            RunOnUIThread.Execute(() =>
            {
                tableView.Select(tableView.IndexOf(Named(list, "Dan")));
                tableView.SelectionChanged += (s, e) => changes++;
                tableView.CollapseAllRows();
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Ada", SelectedName(tableView), "Dan's root stays shown and is selected.");
                Verify.AreEqual(1, changes, "One SelectionChanged.");
                VerifyTree(tableView, Roots, "after CollapseAllRows");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a chevron collapse stays a collapse when its SelectionChanged handler collapses the same row before the gesture applies.")]
        public void VerifyChevronCollapseStaysCollapsedAfterReentrantCollapse()
        {
            var list = MakeTree();
            var tableView = Place(list);
            RunOnUIThread.Execute(() => tableView.ExpandAllRows());
            SettleLayout(tableView);

            var reentered = false;
            RunOnUIThread.Execute(() =>
            {
                tableView.Select(tableView.IndexOf(Named(list, "Dan")));
                tableView.SelectionChanged += (s, e) =>
                {
                    if (!reentered && SelectedName(tableView) == "Ada")
                    {
                        reentered = true;
                        tableView.CollapseRow(Named(list, "Ada"));
                    }
                };
                Verify.IsTrue(Microsoft.UI.Private.Controls.TableViewTestHooks.ClickRowExpander(FindTreeRow(tableView, "Ada"), true),
                    "The chevron requests a toggle.");
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(reentered, "SelectionChanged collapsed Ada before the outer request finished.");
                VerifyTree(tableView, "Ada1+ Eve1- Fay2 Gus1", "the outer request does not reopen Ada");
                Verify.AreEqual("Ada", SelectedName(tableView), "Selection stays on the collapsed row.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a Refresh that moves the selected row's key to another item keeps the selection on the selected object, not on the item that now has the key.")]
        public void VerifyRefreshKeepsSelectedObjectWhenKeysSwap()
        {
            var list = new ObservableCollection<TreeEmployee>
            {
                new TreeEmployee { Id = 1, Name = "A" },
                new TreeEmployee { Id = 2, Name = "B" },
                new TreeEmployee { Id = 3, Name = "C" },
            };
            var tableView = Place(list);

            RunOnUIThread.Execute(() => tableView.Select(tableView.IndexOf(list[0])));
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("A", SelectedName(tableView), "Precondition: A is selected.");
                list[0].Id = 6;
                list[2].Id = 1;
                ((ICollectionViewShaping)TreeSourceOf(tableView).View).Refresh();
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() => Verify.AreEqual("A", SelectedName(tableView), "A is still in the view, so it stays selected; C only took its old key."));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a reentrant SelectionChanged selection follows the surviving object across Reset, not the row first requested.")]
        public void VerifySelectionChangedHandlerSelectionKeepsItsOwnObject()
        {
            ResettableCollection<TreeEmployee> list = null;
            RunOnUIThread.Execute(() => list = new ResettableCollection<TreeEmployee>(MakeTree()));
            var tableView = Place(list);

            RunOnUIThread.Execute(() =>
            {
                var redirected = false;
                tableView.SelectionChanged += (s, e) =>
                {
                    if (!redirected && SelectedName(tableView) == "Ada")
                    {
                        redirected = true;
                        tableView.Select(tableView.IndexOf(Named(list, "Eve")));
                    }
                };
                tableView.Select(tableView.IndexOf(Named(list, "Ada")));
                Verify.IsTrue(redirected, "Precondition: the handler selected Eve while Ada was being selected.");
                Verify.AreEqual("Eve", SelectedName(tableView), "Precondition: Eve is selected.");
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var items = list.ToList();
                var eve = Named(items, "Eve");
                eve.Name = "Eve2";
                list.ReplaceAll(items);
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() => Verify.AreEqual("Eve2", SelectedName(tableView), "The selection follows the surviving Eve object, not Ada."));
        }

        private static bool PressKey(TableView tableView, string name, global::Windows.System.VirtualKey key,
            global::Windows.System.VirtualKeyModifiers modifiers = global::Windows.System.VirtualKeyModifiers.None)
            => Microsoft.UI.Private.Controls.TableViewTestHooks.PressTreeRowKey(FindTreeRow(tableView, name), key, modifiers);

        [TestMethod]
        [TestProperty("Description", "Verifies the tree keys on a row: Right expands a collapsed row and is left to the cell drill on an expanded one; Left collapses an expanded row, moves focus and selection to the parent of a collapsed one, and is consumed at a collapsed root.")]
        public void VerifyTreeRowArrowKeys()
        {
            var tableView = Place(MakeTree());

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(FindTreeRow(tableView, "Ada").Focus(FocusState.Keyboard), "Precondition: Ada takes focus.");
                Verify.IsTrue(PressKey(tableView, "Ada", global::Windows.System.VirtualKey.Right), "Right on a collapsed row is handled.");
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, "Ada1- Ben2+ Cy2 Eve1+ Gus1", "Right expanded Ada");
                Verify.IsFalse(PressKey(tableView, "Ada", global::Windows.System.VirtualKey.Right), "Right on an expanded row is left to the drill into its cells.");
                Verify.IsFalse(PressKey(tableView, "Gus", global::Windows.System.VirtualKey.Right), "Right on a leaf is left to the drill into its cells.");
                Verify.IsTrue(FindTreeRow(tableView, "Ben").Focus(FocusState.Keyboard), "Precondition: Ben takes focus.");
                Verify.IsTrue(PressKey(tableView, "Ben", global::Windows.System.VirtualKey.Left), "Left on a collapsed child is handled.");
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Ada", NameOf(FocusedTreeRowItem(tableView)), "Left on a collapsed child moves focus to its parent.");
                Verify.AreEqual("Ada", SelectedName(tableView), "Selection follows the keyboard to the parent.");
                Verify.IsTrue(PressKey(tableView, "Ada", global::Windows.System.VirtualKey.Left), "Left on an expanded row is handled.");
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, Roots, "Left collapsed Ada");
                Verify.IsTrue(PressKey(tableView, "Ada", global::Windows.System.VirtualKey.Left), "Left on a collapsed root is consumed.");
                Verify.IsFalse(PressKey(tableView, "Ada", global::Windows.System.VirtualKey.Left, global::Windows.System.VirtualKeyModifiers.Control),
                    "Ctrl chords belong to the app.");
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => VerifyTree(tableView, Roots, "nothing else changed"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies * expands the row's subtree from the numpad (Multiply) and from the main keyboard (Shift+8), and that 8 alone, Ctrl+* and * on a leaf do nothing.")]
        public void VerifyStarExpandsSubtreeFromBothKeyboards()
        {
            foreach (var shifted in new[] { false, true })
            {
                var tableView = Place(MakeTree());
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(FindTreeRow(tableView, "Ada").Focus(FocusState.Keyboard), "Precondition: Ada takes focus.");
                    Verify.IsFalse(PressKey(tableView, "Ada", global::Windows.System.VirtualKey.Number8), "8 alone is not *.");
                    Verify.IsFalse(PressKey(tableView, "Ada", global::Windows.System.VirtualKey.Multiply, global::Windows.System.VirtualKeyModifiers.Control), "Ctrl+* belongs to the app.");
                    Verify.IsFalse(PressKey(tableView, "Gus", global::Windows.System.VirtualKey.Multiply), "* on a leaf does nothing.");
                    Verify.IsTrue(shifted
                        ? PressKey(tableView, "Ada", global::Windows.System.VirtualKey.Number8, global::Windows.System.VirtualKeyModifiers.Shift)
                        : PressKey(tableView, "Ada", global::Windows.System.VirtualKey.Multiply), $"* is handled (shifted: {shifted}).");
                });
                SettleLayout(tableView);
                RunOnUIThread.Execute(() => VerifyTree(tableView, "Ada1- Ben2- Dan3 Cy2 Eve1+ Gus1", $"* expanded Ada's subtree only (shifted: {shifted})"));
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the tree arrows mirror in RTL: Left expands a collapsed row and Right collapses an expanded one.")]
        public void VerifyTreeRowArrowKeysMirrorInRtl()
        {
            var tableView = Place(MakeTree());
            RunOnUIThread.Execute(() =>
            {
                tableView.FlowDirection = FlowDirection.RightToLeft;
                Verify.IsTrue(FindTreeRow(tableView, "Ada").Focus(FocusState.Keyboard), "Precondition: Ada takes focus.");
                Verify.IsTrue(PressKey(tableView, "Ada", global::Windows.System.VirtualKey.Left), "Left is forward in RTL.");
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, "Ada1- Ben2+ Cy2 Eve1+ Gus1", "Left expanded Ada in RTL");
                Verify.IsTrue(PressKey(tableView, "Ada", global::Windows.System.VirtualKey.Right), "Right is backward in RTL.");
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => VerifyTree(tableView, Roots, "Right collapsed Ada in RTL"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a chevron click toggles the row without selecting it, a press that is cancelled (dragged off) does not toggle, and a leaf's chevron takes no press.")]
        public void VerifyChevronClickTogglesWithoutSelecting()
        {
            var tableView = Place(MakeTree());
            var changes = 0;
            RunOnUIThread.Execute(() =>
            {
                tableView.SelectionChanged += (s, e) => changes++;
                Verify.IsFalse(Microsoft.UI.Private.Controls.TableViewTestHooks.ClickRowExpander(FindTreeRow(tableView, "Ada"), false), "A cancelled press does not toggle.");
                Verify.IsFalse(Microsoft.UI.Private.Controls.TableViewTestHooks.ClickRowExpander(FindTreeRow(tableView, "Gus"), true), "A leaf's chevron takes no press.");
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, Roots, "no toggle yet");
                Verify.IsTrue(Microsoft.UI.Private.Controls.TableViewTestHooks.ClickRowExpander(FindTreeRow(tableView, "Ada"), true), "A click toggles.");
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, "Ada1- Ben2+ Cy2 Eve1+ Gus1", "the click expanded Ada");
                Verify.AreEqual("null", SelectedName(tableView), "The chevron does not select its row.");
                Verify.AreEqual(0, changes, "No SelectionChanged.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies only the pointer that pressed a chevron ends its press: another pointer leaving or releasing over the chevron neither drops the press nor toggles the row.")]
        public void VerifyChevronPressBelongsToItsPointer()
        {
            var tableView = Place(MakeTree());
            RunOnUIThread.Execute(() =>
            {
                var ada = FindTreeRow(tableView, "Ada");
                Verify.IsTrue(Microsoft.UI.Private.Controls.TableViewTestHooks.PressRowExpander(ada, 1), "Pointer 1 presses Ada's chevron.");
                Microsoft.UI.Private.Controls.TableViewTestHooks.ExitRowExpander(ada, 2);
                Verify.IsFalse(Microsoft.UI.Private.Controls.TableViewTestHooks.ReleaseRowExpander(ada, 2), "Pointer 2 did not press the chevron, so its release does not toggle.");
                Verify.IsTrue(Microsoft.UI.Private.Controls.TableViewTestHooks.ReleaseRowExpander(ada, 1), "Pointer 1's press survived the other pointer, so its release toggles.");
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() => VerifyTree(tableView, "Ada1- Ben2+ Cy2 Eve1+ Gus1", "the click expanded Ada once"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a chevron press does not carry over to the item a recycled row shows next: the row pressed leaves the view, and the release on whichever row now shows an expandable item toggles nothing.")]
        public void VerifyChevronPressDoesNotSurviveRecycling()
        {
            var list = MakeTree();
            RunOnUIThread.Execute(() => Named(list, "Ada").Children.Remove(Named(list, "Cy")));
            var tableView = Place(list);
            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(Microsoft.UI.Private.Controls.TableViewTestHooks.PressRowExpander(FindTreeRow(tableView, "Ada"), 1), "Pointer 1 presses Ada's chevron.");
                // Explicitly promote Ben as Ada leaves; a recycled row must not inherit Ada's press.
                var ben = Named(list, "Ben");
                list.RemoveAt(0);
                list.Insert(0, ben);
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, "Ben1+ Eve1+ Gus1", "Ada left; her child is a root");
                foreach (var row in GetRealizedRows(tableView))
                {
                    Verify.IsFalse(Microsoft.UI.Private.Controls.TableViewTestHooks.ReleaseRowExpander(row, 1), $"The release on {NameOf(row.DataContext)} was not pressed on it.");
                }
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() => VerifyTree(tableView, "Ben1+ Eve1+ Gus1", "nothing toggled"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies Left on a child selects its parent even when a focus handler inserts a row above it while focus moves.")]
        public void VerifyLeftToParentSelectsParentAfterFocusHandlerShiftsRows()
        {
            var list = MakeTree();
            var tableView = Place(list);
            Toggle(tableView, "Ada", true);

            RunOnUIThread.Execute(() =>
            {
                var ben = FindTreeRow(tableView, "Ben");
                Verify.IsTrue(ben.Focus(FocusState.Keyboard), "Precondition: Ben takes focus.");
                var inserted = false;
                ben.LosingFocus += (s, e) =>
                {
                    if (!inserted)
                    {
                        inserted = true;
                        list.Insert(0, new TreeEmployee { Id = 50, Name = "New" });
                    }
                };
                Verify.IsTrue(PressKey(tableView, "Ben", global::Windows.System.VirtualKey.Left), "Left on a collapsed child is handled.");
                Verify.IsTrue(inserted, "Precondition: the handler inserted a row above the parent.");
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() => Verify.AreEqual("Ada", SelectedName(tableView), "The parent is selected, not the row now at its old index."));
        }

        // An app's view (A > { A0 > { A00 } }, B) loaded into a table; setup runs on the UI thread before the table is made.
        private TableView PlacePlainView(out PlainHierarchyView view, out PlainNode a, out PlainNode a0, Action<PlainHierarchyView, PlainNode, PlainNode> setup = null)
        {
            TableView tableView = null;
            PlainHierarchyView madeView = null;
            PlainNode madeA = null;
            PlainNode madeA0 = null;
            RunOnUIThread.Execute(() =>
            {
                EnsureTabularControlsResources();
                madeView = new PlainHierarchyView();
                madeA = madeView.Add(null, "A");
                madeA0 = madeView.Add(madeA, "A0");
                madeView.Add(madeA0, "A00");
                madeView.Add(null, "B");
                setup?.Invoke(madeView, madeA, madeA0);
                tableView = CreateTreeTable(madeView);
                LoadContent(tableView);
            });
            SettleLayout(tableView);
            view = madeView;
            a = madeA;
            a0 = madeA0;
            return tableView;
        }

        [TestMethod]
        [TestProperty("Description", "Verifies an app's CollectionNodes that refuses its VectorChanged handler once shows the items flat instead of failing ItemsSource, and the tree once the view reports CollectionNodes again.")]
        public void VerifyCollectionNodesThatRefusesAHandlerShowsFlatThenRecovers()
        {
            var tableView = PlacePlainView(out var view, out _, out _, (v, a, a0) => v.Roots.ThrowOnSubscribe = 1);

            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, "A A0 A00 B", "the nodes could not be followed, so the items show flat");
                view.RaiseCollectionNodesChanged();
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() => VerifyTree(tableView, "A1+ B1", "the next CollectionNodes change attaches the tree"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies an app node whose Children getter throws while its row subscribes still shows the rows in step with their items, and the row follows its node after the retry.")]
        public void VerifyNodeThatThrowsWhileSubscribingKeepsRowsInStep()
        {
            var tableView = PlacePlainView(out var view, out var a, out _, (v, node, child) => node.ThrowOnChildrenReads = 1);

            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, "A1+ B1", "the rows are shown");
                tableView.ExpandRow(a.Item);
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, "A1- A02+ B1", "the row expands its own node");
                view.Add(a, "A1");
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() => VerifyTree(tableView, "A1- A02+ A12 B1", "the row follows its node's children"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a node getter that throws once during ExpandAllRows keeps the rows shown and applies the expansion on the retry, instead of blanking the table.")]
        public void VerifyTransientNodeReadFailureKeepsRowsAndRetries()
        {
            var tableView = PlacePlainView(out _, out var a, out _);

            RunOnUIThread.Execute(() =>
            {
                a.ThrowOnChildrenReads = 1;
                tableView.ExpandAllRows();
                Verify.AreEqual(2, GetProjectedCount(tableView), "The rows shown are kept while the read is retried.");
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() => VerifyTree(tableView, "A1- A02- A003 B1", "the retry applied ExpandAllRows"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies * on a row whose subtree walk throws part-way records no expansion, so no node opens on a later rebuild.")]
        public void VerifySubtreeExpandThatThrowsRecordsNoIntent()
        {
            var tableView = PlacePlainView(out var view, out var a, out var a0);

            RunOnUIThread.Execute(() =>
            {
                a0.ThrowOnChildrenReads = 1;
                Verify.IsTrue(FindTreeRow(tableView, "A").Focus(FocusState.Keyboard), "Precondition: A takes focus.");
                Verify.IsTrue(PressKey(tableView, "A", global::Windows.System.VirtualKey.Multiply), "* is handled.");
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, "A1+ B1", "the walk failed, so nothing expanded");
                view.Roots.RaiseReset();
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() => VerifyTree(tableView, "A1+ B1", "a later rebuild opens no node the failed walk reached"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies an item the app replaces (same key) from a node getter the rows' rebuild calls shows its new object, though the rebuild had already read the old one.")]
        public void VerifyItemReplacedDuringRebuildShowsNewObject()
        {
            var tableView = PlacePlainView(out var view, out var a, out _);

            RunOnUIThread.Execute(() =>
            {
                ((PlainNode)view.Roots[1]).OnNextChildrenRead = () => view.Replace(a, "Z");
                tableView.ExpandAllRows();
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() => VerifyTree(tableView, "Z1- A02- A003 B1", "A's row shows the object that replaced it"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a replaced node's Key getter can clear CollectionNodes without invalidating the row being updated or leaving stale rows.")]
        public void VerifyKeyGetterThatClearsRootsDuringReplaceKeepsRowsInStep()
        {
            var tableView = PlacePlainView(out var view, out var a, out _, (v, node, child) => node.IsKeyless = true);
            var cleared = false;
            RunOnUIThread.Execute(() =>
            {
                a.OnNextKeyRead = () =>
                {
                    cleared = true;
                    view.Roots.Clear();
                };
                view.Replace(a, "Z");
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(cleared, "The replacement read the app's Key getter.");
                Verify.AreEqual(0, GetProjectedCount(tableView), "The rows follow the cleared roots.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies replacing a keyless parent keeps its expansion through a rebuild and updates the parent identity used by keyboard navigation and collapse selection.")]
        public void VerifyKeylessParentReplacementKeepsExpansionAndParentLinks()
        {
            var tableView = PlacePlainView(out var view, out var a, out var a0, (v, node, child) => node.IsKeyless = true);
            RunOnUIThread.Execute(() => tableView.ExpandRow(a0.Item));
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => view.Replace(a, "Z"));
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, "Z1- A02- A003 B1", "the replacement keeps its shown subtree");
                tableView.CollapseRow(a0.Item);
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(FindTreeRow(tableView, "A0").Focus(FocusState.Keyboard), "A0 takes focus.");
                Verify.IsTrue(PressKey(tableView, "A0", global::Windows.System.VirtualKey.Left), "Left moves to the parent.");
                Verify.AreEqual("Z", SelectedName(tableView), "The replacement is A0's parent.");
                tableView.ExpandRow(a0.Item);
                view.Roots.RaiseReset();
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, "Z1- A02- A003 B1", "the replacement keeps its expansion intent through a rebuild");
                var grandchild = ((ICollectionViewNode)a0.Children[0]).Item;
                tableView.Select(tableView.IndexOf(grandchild));
                tableView.CollapseRow(a.Item);
                Verify.AreEqual("Z", SelectedName(tableView), "Collapsing the replacement selects it instead of its hidden descendant.");
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => VerifyTree(tableView, "Z1+ B1", "the replacement collapses"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies replacing a collapsed keyless parent preserves its explicit collapse when the default is expanded.")]
        public void VerifyKeylessParentReplacementKeepsCollapsedIntent()
        {
            var tableView = PlacePlainView(out var view, out var a, out _, (v, node, child) => node.IsKeyless = true);
            RunOnUIThread.Execute(() => tableView.ExpandAllRows());
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => tableView.CollapseRow(a.Item));
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                view.Replace(a, "Z");
                view.Roots.RaiseReset();
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => VerifyTree(tableView, "Z1+ B1", "the replacement retains the collapse exception"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a keyless context parent's replacement retains both expand and collapse exceptions when another branch rebuilds the rows without resetting the filter overlay.")]
        public void VerifyKeylessParentReplacementKeepsFilterContextIntent()
        {
            foreach (var expanded in new[] { false, true })
            {
                PlainNode b = null;
                var tableView = PlacePlainView(out var view, out var a, out _, (v, node, child) =>
                {
                    node.IsKeyless = true;
                    node.IsFilterContext = true;
                    b = (PlainNode)v.Roots[1];
                    v.Add(b, "B0");
                });
                RunOnUIThread.Execute(() =>
                {
                    if (expanded)
                    {
                        tableView.CollapseAllRows();
                        tableView.ExpandRow(a.Item);
                    }
                    else
                    {
                        tableView.ExpandAllRows();
                        tableView.CollapseRow(a.Item);
                    }
                    tableView.ExpandRow(b.Item);
                });
                SettleLayout(tableView);
                RunOnUIThread.Execute(() =>
                {
                    view.Replace(a, "Z");
                    b.ChildList.RaiseReset();
                });
                SettleLayout(tableView);
                RunOnUIThread.Execute(() => VerifyTree(tableView, expanded ? "Z1- A02+ B1- B02" : "Z1+ B1- B02",
                    "the replacement keeps its context exception through a row rebuild"));
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a node's HasChildren getter that removes another row while the table reads it (after PropertyChanged(HasChildren)) leaves the rows in step with the tree: the node's row gets its chevron and the removed row goes.")]
        public void VerifyHasChildrenGetterThatChangesTheTreeKeepsRowsInStep()
        {
            PlainHierarchyView view = null;
            PlainNode a = null;
            NotifyingPlainNode b = null;
            TableView tableView = null;
            RunOnUIThread.Execute(() =>
            {
                EnsureTabularControlsResources();
                view = new PlainHierarchyView(notifyingNodes: true);
                a = view.Add(null, "A");
                view.Add(a, "A0");
                b = (NotifyingPlainNode)view.Add(null, "B");
                tableView = CreateTreeTable(view);
                LoadContent(tableView);
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, "A1+ B1", "precondition");
                view.Add(b, "B0");
                // The row above B leaves while the table reads B's HasChildren.
                b.OnNextHasChildrenRead = () => view.RemoveRoot(a);
                b.RaiseHasChildrenChanged();
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() => VerifyTree(tableView, "B1+", "B has its chevron, and A's row is gone"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies TableViewRowIndentSize and TableViewRowExpanderSize overridden in the TableView's Resources set the chevron's indent and width and the lead cell's reservation alike, at every level.")]
        public void VerifyIndentAndExpanderSizeOverridesApplyToChevronAndLeadCell()
        {
            TableView tableView = null;
            RunOnUIThread.Execute(() =>
            {
                EnsureTabularControlsResources();
                tableView = CreateTreeTable(MakeTree(), ChildrenPath);
                tableView.Resources["TableViewRowIndentSize"] = 30.0;
                tableView.Resources["TableViewRowExpanderSize"] = 40.0;
                LoadContent(tableView);
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => tableView.ExpandAllRows());
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                foreach (var name in new[] { "Ada", "Ben", "Dan" })
                {
                    var row = FindTreeRow(tableView, name);
                    var chevron = GetChevron(tableView, name);
                    Verify.AreEqual(row.Level * 30.0, chevron.Margin.Left, $"{name}: the chevron is indented by Level * TableViewRowIndentSize.");
                    Verify.AreEqual(40.0, chevron.ActualWidth, $"{name}: the chevron is TableViewRowExpanderSize wide.");
                    Verify.AreEqual(row.Level * 30.0 + 40.0, GetRowCell(row, 0).Padding.Left,
                        $"{name}: the lead cell reserves the chevron's indent and width.");
                }
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies TableViewRowIndentSize and TableViewRowExpanderSize overridden only in the TableView's HighContrast theme dictionary apply under High Contrast, to the chevron and to the lead cell's reservation alike.")]
        public void VerifyHighContrastOnlyIndentAndExpanderSizeOverridesApply()
        {
            TableView tableView = null;
            try
            {
                RunOnUIThread.Execute(() =>
                {
                    EnsureTabularControlsResources();
                    Microsoft.UI.Private.Controls.TableViewTestHooks.SetHighContrastForced(true);
                    tableView = CreateTreeTable(MakeTree(), ChildrenPath);
                    tableView.Resources.ThemeDictionaries["HighContrast"] = new ResourceDictionary
                    {
                        ["TableViewRowIndentSize"] = 30.0,
                        ["TableViewRowExpanderSize"] = 40.0,
                    };
                    LoadContent(tableView);
                });
                SettleLayout(tableView);
                RunOnUIThread.Execute(() => tableView.ExpandAllRows());
                SettleLayout(tableView);

                RunOnUIThread.Execute(() =>
                {
                    foreach (var name in new[] { "Ada", "Ben" })
                    {
                        var row = FindTreeRow(tableView, name);
                        var chevron = GetChevron(tableView, name);
                        Verify.AreEqual(row.Level * 30.0, chevron.Margin.Left, $"{name}: the High Contrast indent applies.");
                        Verify.AreEqual(40.0, chevron.ActualWidth, $"{name}: the High Contrast chevron width applies.");
                        Verify.AreEqual(row.Level * 30.0 + 40.0, GetRowCell(row, 0).Padding.Left,
                            $"{name}: the lead cell reserves the High Contrast indent and width.");
                    }
                });
            }
            finally
            {
                RunOnUIThread.Execute(() => Microsoft.UI.Private.Controls.TableViewTestHooks.SetHighContrastForced(false));
            }
        }

        // The custom view owns opaque keys independently of the framework's children-path engine.
        [MethodImpl(MethodImplOptions.NoInlining)]
        private static PlainNode AddObjectKeyedPair(PlainHierarchyView view, PlainNode parent, string name)
        {
            var node = view.Add(parent, name, new object(), customKey: true);
            view.Add(node, name + "c", new object(), customKey: true);
            return node;
        }

        [MethodImpl(MethodImplOptions.NoInlining)]
        private static void RemoveObjectKeyedPair(PlainHierarchyView view, PlainNode parent)
        {
            view.RemoveSubtree((PlainNode)parent.ChildList[parent.ChildList.Count - 1]);
        }

        [TestMethod]
        [TestProperty("Description", "Verifies expansion recorded for a row keyed by an object, removed while hidden under a collapsed row, is not inherited by a new key object once the old one is gone, even one at the same address.")]
        public void VerifyObjectKeyIntentIsNotInheritedAfterTheKeyIsFreed()
        {
            PlainHierarchyView view = null;
            PlainNode root = null;
            RunOnUIThread.Execute(() =>
            {
                view = new PlainHierarchyView();
                root = view.Add(null, "A", new object(), customKey: true);
            });
            var tableView = Place(view, childrenPath: null);

            for (var attempt = 0; attempt < 20; attempt++)
            {
                RunOnUIThread.Execute(() => tableView.ExpandRow(AddObjectKeyedPair(view, root, "P").Item));
                SettleLayout(tableView);
                RunOnUIThread.Execute(() =>
                {
                    VerifyTree(tableView, "A1- P2- Pc3", $"attempt {attempt}: P is expanded");
                    tableView.CollapseRow(root.Item);
                });
                SettleLayout(tableView);

                // P leaves while hidden, so no row of it is removed.
                RunOnUIThread.Execute(() => RemoveObjectKeyedPair(view, root));
                SettleLayout(tableView);
                RunOnUIThread.Execute(() =>
                {
                    GC.Collect();
                    GC.WaitForPendingFinalizers();
                    GC.Collect();
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    AddObjectKeyedPair(view, root, "Q");
                    tableView.ExpandRow(root.Item);
                });
                SettleLayout(tableView);
                RunOnUIThread.Execute(() =>
                {
                    VerifyTree(tableView, "A1- Q2+", $"attempt {attempt}: a new key object starts collapsed");
                    tableView.CollapseRow(root.Item);
                    RemoveObjectKeyedPair(view, root);
                });
                SettleLayout(tableView);
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies ExpandRow and CollapseRow accept a node of the view's tree, naming its item.")]
        public void VerifyExpandRowAcceptsANode()
        {
            var tableView = Place(MakeTree());
            RunOnUIThread.Execute(() =>
            {
                var hierarchy = (ICollectionViewHierarchy)TreeSourceOf(tableView).View;
                tableView.ExpandRow(hierarchy.CollectionNodes[0]);
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyTree(tableView, "Ada1- Ben2+ Cy2 Eve1+ Gus1", "ExpandRow(node) expands the node's row");
                var hierarchy = (ICollectionViewHierarchy)TreeSourceOf(tableView).View;
                tableView.CollapseRow(hierarchy.CollectionNodes[0]);
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => VerifyTree(tableView, Roots, "CollapseRow(node) collapses it"));
        }

        #endregion

        // Collects until isReleased holds (bounded): a single GC pass can miss objects a pending finalizer or the
        // dispatcher still holds.
        private static void WaitForRelease(Func<bool> isReleased)
        {
            for (var attempt = 0; attempt < 20; attempt++)
            {
                var released = false;
                RunOnUIThread.Execute(() =>
                {
                    GC.Collect();
                    GC.WaitForPendingFinalizers();
                    GC.Collect();
                    released = isReleased();
                });
                if (released)
                {
                    return;
                }
                IdleSynchronizer.Wait();
            }
        }

        // A tree table over a fresh MakeTree, and weak references to its items. Not inlined, so no local here keeps an
        // item alive for the caller's GC.
        [MethodImpl(MethodImplOptions.NoInlining)]
        private static void ShowExpandedTree(out TableView tableView, out ObservableCollection<TreeEmployee> list, out List<WeakReference> weak)
        {
            list = MakeTree();
            weak = DescendantsAndSelf(list).Select(e => new WeakReference(e)).ToList();
            tableView = CreateTreeTable(list, ChildrenPath);
        }

        // As many new items as there were, so every realized row is prepared again for one of them.
        [MethodImpl(MethodImplOptions.NoInlining)]
        private static void ReplaceWithStrangers(ObservableCollection<TreeEmployee> list)
        {
            var count = list.Count;
            list.Clear();
            for (var i = 0; i < count; i++)
            {
                list.Add(new TreeEmployee { Id = 100 + i, Name = $"New{i}" });
            }
        }

        // Loads a tree table over items as the test content and settles it. Call off the UI thread.
        private TableView Place(object items, string childrenPath = ChildrenPath)
        {
            TableView tableView = null;
            RunOnUIThread.Execute(() =>
            {
                EnsureTabularControlsResources();
                tableView = CreateTreeTable(items, childrenPath);
                LoadContent(tableView);
            });
            SettleLayout(tableView);
            return tableView;
        }

        private static void Toggle(TableView tableView, string name, bool expand)
        {
            RunOnUIThread.Execute(() => ToggleTreeRow(tableView, name, expand));
            SettleLayout(tableView);
        }

        private static string SelectedName(TableView tableView)
            => tableView.SelectedItem == null ? "null" : NameOf(tableView.SelectedItem);

        // Runs act with a one-shot handler on the presented row view's CollectionChanged. Returns the
        // exception type name if act threw, else null.
        private static string OnFirstPresentedChange(TableView tableView, Action onFirst, Action act)
        {
            var view = GetRowsRepeater(tableView).ItemsSourceView;
            var fired = false;
            NotifyCollectionChangedEventHandler handler = (sender, args) =>
            {
                if (fired)
                {
                    return;
                }

                fired = true;
                onFirst();
            };

            view.CollectionChanged += handler;
            try
            {
                act();
                return null;
            }
            catch (Exception ex)
            {
                return ex.GetType().Name;
            }
            finally
            {
                view.CollectionChanged -= handler;
            }
        }

        // Declares a relation, retracts it, then empties the source. Not inlined, so no local here
        // keeps an item alive for the caller's GC.
        [MethodImpl(MethodImplOptions.NoInlining)]
        private static void RetractAndEmpty(out TableView tableView, out ObservableCollection<TreeEmployee> list, out List<WeakReference> weak)
        {
            list = MakeTree();
            weak = DescendantsAndSelf(list).Select(e => new WeakReference(e)).ToList();
            tableView = CreateTreeTable(list, ChildrenPath);
            TreeSourceOf(tableView).HierarchyDescription = null;
            list.Clear();
        }

        // A 30px Name lead column plus a star Dept column, fully expanded. Hal under Dan makes Dan an
        // expandable row whose chevron is clipped away.
        private TableView PlaceNarrowLeadColumn()
        {
            TableView tableView = null;
            RunOnUIThread.Execute(() =>
            {
                EnsureTabularControlsResources();
                var list = MakeTree();
                Named(list, "Dan").Children.Add(new TreeEmployee { Id = 8, Name = "Hal", Dept = "Eng", Score = 5 });
                tableView = CreateTreeTable(list, ChildrenPath);
                tableView.Columns[0].Width = new GridLength(30);
                tableView.Columns.Add(MakeTextTemplateColumn("Dept", "Dept", new GridLength(1, GridUnitType.Star)));
                LoadContent(tableView);
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => tableView.ExpandAllRows());
            SettleLayout(tableView);
            return tableView;
        }

        private static Border GetChevron(TableView tableView, string name)
        {
            var gutter = FindTreeRow(tableView, name).FindVisualChildByName("PART_RowExpanderGutter") as Border;
            Verify.IsNotNull(gutter, $"Row {name} should have PART_RowExpanderGutter.");
            return gutter;
        }

        // "ok" when the gutter clip is the lead column width past the gutter's indent and hit-testing
        // matches a non-empty clip on an expandable row.
        private static string CheckChevronClip(TableView tableView, string name)
        {
            var gutter = GetChevron(tableView, name);
            var expected = Math.Max(0.0, tableView.Columns[0].ActualWidth - gutter.Margin.Left);
            var clip = gutter.Clip;
            var hitTestable = expected > 0 && FindTreeRow(tableView, name).IsExpandable;
            var ok = clip != null && Math.Abs(clip.Rect.Width - expected) < 0.5 && gutter.IsHitTestVisible == hitTestable;
            return ok
                ? "ok"
                : $"{name} clip={(clip == null ? "null" : clip.Rect.Width.ToString())} expected={expected} hit={gutter.IsHitTestVisible}";
        }

        // Hit-tests the centre of the row's chevron gutter and raises a context request from the topmost
        // element there, as a right-click would. Leaf gutters must yield the lead cell menu.
        private static void VerifyGutterRequest(TableView tableView, MenuRecorder recorder, string name, bool expandable, string context, TableViewRow container = null)
        {
            RunOnUIThread.Execute(() =>
            {
                var row = container ?? FindTreeRow(tableView, name);
                var gutter = row.FindVisualChildByName("PART_RowExpanderGutter") as Border;
                Verify.IsNotNull(gutter, $"Row {name} should have PART_RowExpanderGutter.");
                Verify.AreEqual(expandable, row.IsExpandable, $"Precondition ({context}): {name}.IsExpandable.");
                Verify.AreEqual(expandable, gutter.IsHitTestVisible, $"{context}: {name}'s gutter hit-testability.");

                var centre = gutter.TransformToVisual(null).TransformPoint(new Point(gutter.ActualWidth / 2.0, gutter.ActualHeight / 2.0));
                var hit = Microsoft.UI.Xaml.Media.VisualTreeHelper.FindElementsInHostCoordinates(centre, row).OfType<FrameworkElement>().FirstOrDefault();
                Verify.IsNotNull(hit, $"{context}: something under {name}'s gutter must be hit-testable.");

                var peer = Microsoft.UI.Xaml.Automation.Peers.FrameworkElementAutomationPeer.CreatePeerForElement(hit)
                    ?? new Microsoft.UI.Xaml.Automation.Peers.FrameworkElementAutomationPeer(hit);
                Log.Comment($"{context}: {name} hit {hit.GetType().Name} '{hit.Name}'.");
                peer.ShowContextMenu();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(expandable ? "RowMenu" : "CellMenu", recorder.Describe(), $"{context}: menu opened from {name}'s gutter.");
                recorder.HideAll();
                recorder.Clear();
            });
            IdleSynchronizer.Wait();
        }

        #endregion
    }
}
