// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Microsoft.UI.Xaml.Controls.Tabular;
using Microsoft.UI.Xaml.Data;
using MUXControlsTestApp.Utilities;
using System;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.Linq;
using System.Runtime.CompilerServices;

using WEX.TestExecution;
using WEX.TestExecution.Markup;

using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.TableViewTestHelpers;
using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.TableViewShapingTestHelpers;
using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.TableViewBindingTestHelpers;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    // How TableView identifies, lays out and addresses the groups of a view: group identity, subgroups and the group
    // verbs on them.
    [TestClass]
    public class TableViewGroupShapesTests : TableViewApiTestBase
    {
        [TestMethod]
        [TestProperty("Description", "Verifies two groups whose double keys differ only past the sixth decimal place are separate groups: collapsing one leaves the other expanded.")]
        public void VerifyCloseDoubleGroupKeysAreSeparateGroups()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                var items = new ObservableCollection<RatedPerson>
                {
                    new RatedPerson("Asha", 0.1000001),
                    new RatedPerson("Diego", 0.1000002),
                };
                tableView = CreateBindingTable(MakeShapingView(items, groupPath: "Rating").View);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() => tableView.CollapseGroup(0.1000002));

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var projected = GetProjectedItems(tableView);
                Verify.AreEqual(2, projected.Count(item => !(item is RatedPerson)), "One header per key.");
                VerifySequence(new[] { "Asha" }, projected.OfType<RatedPerson>().Select(person => person.Name).ToList(),
                    "only the collapsed group's row is hidden");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the group of items whose group value is null has a null Key, on its header and in GroupCollapsed, and CollapseGroup(null) addresses it.")]
        public void VerifyNullGroupValueIsANullKey()
        {
            TableView tableView = null;
            var collapsed = new List<object>();

            RunOnUIThread.Execute(() =>
            {
                var items = new ObservableCollection<ShapedPerson>(MakeShapedPeople()) { new ShapedPerson("Kai", null, "Legal") };
                tableView = CreateBindingTable(MakeShapingView(items, groupPath: "Role").View);
                tableView.GroupCollapsed += (s, e) => collapsed.Add(e.GroupKey);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(4, GroupHeaderCount(tableView), "Precondition: one header per role and one for the null role.");
                Verify.IsNull(GetGroupInfo(tableView, 3).Key, "The null role's header has a null Key.");
                tableView.CollapseGroup(null);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(1, collapsed.Count, "CollapseGroup(null) collapsed one group.");
                Verify.IsNull(collapsed.FirstOrDefault(), "GroupCollapsed reports the null key.");
                Verify.IsFalse(GetProjectedItems(tableView).OfType<ShapedPerson>().Any(person => person.Name == "Kai"), "The null role's row is hidden.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies an app's bottom-level subgroup whose Group is its name (not the vector of its items) shows its GroupItems as rows, and follows a change to them.")]
        public void VerifyAppSubgroupWithNamedGroupShowsItsGroupItems()
        {
            TableView tableView = null;
            List<object> people = null;
            AppViewGroup designers = null;

            RunOnUIThread.Execute(() =>
            {
                people = MakeShapedPeople().Cast<object>().ToList();
                var all = new AppViewGroup { Group = "All" };
                foreach (var role in people.GroupBy(person => ((ShapedPerson)person).Role))
                {
                    var subgroup = AppViewGroup.WithItems(role.Key, role);
                    designers ??= subgroup;
                    all.GroupItems.Add(subgroup);
                }
                var groups = new AppObservableVector<object>();
                groups.Add(AppViewGroup.WithItems(all, people));
                tableView = CreateBindingTable(new AppCollectionView(people, groups));
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var projected = GetProjectedItems(tableView);
                var rows = projected.OfType<ShapedPerson>().Count();
                Verify.AreEqual(1 + 3, projected.Count - rows, "The top group and one subgroup per role.");
                Verify.AreEqual(people.Count, rows, "Every subgroup's items are shown.");
                designers.GroupItems.Add(new ShapedPerson("Zoe", "Designer", "Studio"));
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
                Verify.IsTrue(GetProjectedItems(tableView).OfType<ShapedPerson>().Any(person => person.Name == "Zoe"),
                    "An item added to the subgroup is shown."));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a group with no items but explicit subgroups (GroupNames) is expandable, so after CollapseAllGroups it can be expanded again to show its subgroup headers.")]
        public void VerifyGroupWithOnlyExplicitSubgroupsIsExpandable()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                var cvs = MakeShapingView(new ObservableCollection<ShapedPerson>(MakeShapedPeople()));
                var departments = new PropertyGroupDescription("DepartmentName");
                departments.GroupNames.Add("Legal");
                var roles = new PropertyGroupDescription("Role");
                roles.GroupNames.Add("Counsel");
                cvs.GroupDescriptions.Add(departments);
                cvs.GroupDescriptions.Add(roles);
                tableView = CreateBindingTable(cvs.View);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Legal", GetGroupInfo(tableView, 0).Key, "Precondition: the explicit group comes first.");
                Verify.AreEqual("Counsel", GetGroupInfo(tableView, 1).Key, "Precondition: its explicit subgroup follows it.");
                Verify.AreEqual(0, GetGroupInfo(tableView, 0).ItemCount, "Precondition: the explicit group has no items.");
                tableView.CollapseAllGroups();
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(GetGroupInfo(tableView, 0).IsExpandable, "A group with subgroup headers is expandable.");
                tableView.ExpandGroup("Legal");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(GetGroupInfo(tableView, 0).IsExpanded, "The group expanded.");
                Verify.AreEqual("Counsel", GetGroupInfo(tableView, 1).Key, "Its subgroup header is shown again.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies CollapseGroup and ExpandGroup address a subgroup of a multi-level view whose key no other subgroup has, and leave a key that names several subgroups alone.")]
        public void VerifyExpandAndCollapseGroupAddressAUniqueSubgroup()
        {
            TableView tableView = null;
            ObservableCollection<ShapedPerson> items = null;

            RunOnUIThread.Execute(() =>
            {
                items = new ObservableCollection<ShapedPerson>(MakeShapedPeople());
                var cvs = MakeShapingView(items, groupPath: "DepartmentName");
                cvs.GroupDescriptions.Add(new PropertyGroupDescription("Role"));
                tableView = CreateBindingTable(cvs.View);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() => tableView.CollapseGroup("Engineer"));

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyProjection(tableView,
                    new List<string> { "#Studio(2)", "#Designer(2)", "Asha", "Ines", "#Platform(3)", "#Engineer(3)", "#Research(1)", "#Architect(1)", "Mei" },
                    "the only Engineer subgroup collapsed");
                tableView.ExpandGroup("Engineer");
                items.Add(new ShapedPerson("Zoe", "Designer", "Platform"));
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(4, GetProjectedItems(tableView).OfType<ShapedPerson>().Count(person => person.DepartmentName == "Platform"), "The Engineer subgroup expanded again.");
                // Designer is now a subgroup of Studio and of Platform.
                tableView.CollapseGroup("Designer");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
                Verify.AreEqual(items.Count, GetProjectedItems(tableView).OfType<ShapedPerson>().Count(), "An ambiguous subgroup key collapses nothing."));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies an app's ICollectionView whose group getter replaces CollectionGroups (raising PropertyChanged) while TableView first reads the groups shows the new groups.")]
        public void VerifyGroupsReplacedDuringTheFirstReadAreShown()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                var people = MakeShapedPeople().Cast<object>().ToList();
                var departments = new AppObservableVector<object>();
                AppCollectionView view = null;
                var swapped = false;
                foreach (var department in people.GroupBy(person => ((ShapedPerson)person).DepartmentName))
                {
                    var group = new HookedAppViewGroup(department.Key, department);
                    group.OnGroupItemsRead = () =>
                    {
                        if (swapped)
                        {
                            return;
                        }
                        swapped = true;
                        var roles = new AppObservableVector<object>();
                        foreach (var role in people.GroupBy(person => ((ShapedPerson)person).Role))
                        {
                            roles.Add(AppViewGroup.WithItems(role.Key, role));
                        }
                        view.ReplaceGroups(roles);
                    };
                    departments.Add(group);
                }
                view = new AppCollectionView(people, departments);
                tableView = CreateBindingTable(view);
                LoadContent(tableView);
                Verify.IsTrue(swapped, "Precondition: the groups were replaced while they were read.");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
                VerifySequence(new[] { "Designer", "Engineer", "Architect" }, GroupKeys(tableView), "the rows show the replacement groups"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies an ItemsSource set by the new view's group getter while TableView adopts that view wins: the rows show the source set last.")]
        public void VerifyItemsSourceSetWhileAdoptingAViewWins()
        {
            TableView tableView = null;
            var replacement = new ObservableCollection<ShapedPerson> { new ShapedPerson("Zoe", "Designer", "Studio") };

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateBindingTable(new ObservableCollection<ShapedPerson>(MakeShapedPeople()));
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var people = MakeShapedPeople().Cast<object>().ToList();
                var reentered = false;
                var group = new HookedAppViewGroup("All", people);
                group.OnGroupItemsRead = () =>
                {
                    if (!reentered)
                    {
                        reentered = true;
                        tableView.ItemsSource = replacement;
                    }
                };
                var groups = new AppObservableVector<object>();
                groups.Add(group);
                tableView.ItemsSource = new AppCollectionView(people, groups);
                Verify.IsTrue(reentered, "Precondition: ItemsSource was set while the view was adopted.");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreSame(replacement, tableView.ItemsSource, "The source set last stays the ItemsSource.");
                VerifyRowItems(tableView, replacement.ToList(), "the rows are the source set last");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a CollapseAllGroups posted from a GroupExpanding handler does not override an expand requested after it, by ExpandGroup or by UI Automation.")]
        [TestProperty("data:Trigger", "{ExpandGroup, Automation}")]
        public void VerifyPostedBulkCollapseDoesNotOverrideALaterExpand()
        {
            var trigger = ((string)TestContext.DataRow["Trigger"]).Trim();
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateBindingTable(MakeShapingView(MakeShapedPeople(), groupPath: "Role").View);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                tableView.CollapseGroup("Designer");
                tableView.CollapseGroup("Engineer");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var engineer = GetExpandCollapseProvider(tableView, 1);
                var posted = false;
                tableView.GroupExpanding += (s, e) =>
                {
                    if (!posted && (string)e.GroupKey == "Designer")
                    {
                        posted = true;
                        // Posted: a bulk request from a GroupExpanding handler waits for the request that raised it.
                        tableView.CollapseAllGroups();
                    }
                };
                tableView.ExpandGroup("Designer");
                Verify.IsTrue(posted, "Precondition: the bulk collapse was requested from the handler.");

                if (trigger == "ExpandGroup")
                {
                    tableView.ExpandGroup("Engineer");
                }
                else
                {
                    engineer.Expand();
                }
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(GetGroupInfo(tableView, 0).IsExpanded, $"{trigger}: the bulk collapse applied to Designer.");
                Verify.IsTrue(GetGroupInfo(tableView, 1).IsExpanded, $"{trigger}: Engineer, expanded after the bulk request, stays expanded.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies an owner (a page) holding a TableView over a CollectionViewSource view whose Filter captures the owner is collected after the table is unloaded: the table's references to the view are visible to the GC.")]
        public void VerifyViewFilterCapturingItsOwnerDoesNotKeepItAlive()
        {
            var tracked = new Dictionary<string, WeakReference>();

            RunOnUIThread.Execute(() => CreateAndLoadFilteringOwner(tracked));

            TableViewLifetimeTestHelpers.SettleAfterLoad();

            RunOnUIThread.Execute(() => Content = null);

            TableViewLifetimeTestHelpers.AssertCollected(tracked);
        }

        [MethodImpl(MethodImplOptions.NoInlining)]
        private void CreateAndLoadFilteringOwner(Dictionary<string, WeakReference> tracked)
        {
            var owner = new FilteringOwner();
            owner.Source = new CollectionViewSource { Source = new ObservableCollection<ShapedPerson>(MakeShapedPeople()) };
            ((ICollectionViewShaping)owner.Source.View).Filter = item => owner.Accepts(item);
            owner.Table = CreateBindingTable(owner.Source.View);
            LoadContent(owner.Table);
            owner.Table.UpdateLayout();
            Verify.AreEqual(6, GetProjectedItems(owner.Table).Count, "Precondition: the filtered view's rows are shown.");

            tracked["Owner"] = new WeakReference(owner);
            tracked["TableView"] = new WeakReference(owner.Table);
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a loaded TableView over a CollectionViewSource view whose Filter captures its owner keeps filtering and following the view after collections: the tracked references are walked while the owner is alive.")]
        public void VerifyViewFilterCapturingItsOwnerKeepsWorkingWhileOwnerIsAlive()
        {
            FilteringOwner owner = null;
            ObservableCollection<ShapedPerson> people = null;

            RunOnUIThread.Execute(() =>
            {
                people = new ObservableCollection<ShapedPerson>(MakeShapedPeople());
                owner = new FilteringOwner { Source = new CollectionViewSource { Source = people } };
                SetCapturingFilter(owner);
                owner.Table = CreateBindingTable(owner.Source.View);
                LoadContent(owner.Table);
            });

            TableViewLifetimeTestHelpers.SettleAfterLoad();
            TableViewLifetimeTestHelpers.CollectGarbage();

            RunOnUIThread.Execute(() =>
            {
                people.Add(new ShapedPerson("Zoe", "Architect", "Platform"));
                people.Add(null);
                owner.Table.UpdateLayout();
                Verify.AreEqual(7, GetProjectedItems(owner.Table).Count, "The Filter still runs and the table follows the view.");
            });
        }

        [MethodImpl(MethodImplOptions.NoInlining)]
        private static void SetCapturingFilter(FilteringOwner owner)
        {
            ((ICollectionViewShaping)owner.Source.View).Filter = item => owner.Accepts(item);
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a bottom-level group (ICollectionViewGroup2.IsBottomLevel) whose items are themselves ICollectionViewGroups shows them as data rows, not as subgroup headers.")]
        public void VerifyBottomLevelGroupItemsThatAreGroupsAreRows()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                var rows = new List<object> { new GroupLikeRow("Asha"), new GroupLikeRow("Diego"), new GroupLikeRow("Mei") };
                var bottom = new BottomLevelAppViewGroup("All");
                foreach (var row in rows)
                {
                    bottom.GroupItems.Add(row);
                }
                var groups = new AppObservableVector<object>();
                groups.Add(AppViewGroup.WithItems(bottom, rows));
                tableView = CreateBindingTable(new AppCollectionView(rows, groups));
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var projected = GetProjectedItems(tableView);
                var rows = projected.OfType<GroupLikeRow>().Count();
                Verify.AreEqual(1, projected.Count - rows, "Only the group's own header is shown.");
                Verify.AreEqual(3, rows, "Each item is a data row.");
            });
        }
    }

    // A data item that is also an ICollectionViewGroup.
    internal sealed partial class GroupLikeRow : ICollectionViewGroup
    {
        public GroupLikeRow(string name)
        {
            Name = name;
        }

        public string Name { get; }
        public string Role => "Row";
        public object Group => Name;
        public global::Windows.Foundation.Collections.IObservableVector<object> GroupItems { get; } = new AppObservableVector<object>();
    }

    // An app's bottom-level group, as ICollectionViewGroup2 reports it.
    internal sealed partial class BottomLevelAppViewGroup : ICollectionViewGroup, ICollectionViewGroup2
    {
        public BottomLevelAppViewGroup(object group)
        {
            Group = group;
        }

        public object Group { get; }
        public global::Windows.Foundation.Collections.IObservableVector<object> GroupItems { get; } = new AppObservableVector<object>();
        public int ItemCount => GroupItems.Count;
        public bool IsBottomLevel => true;
    }

    // A page-like owner: it holds the table and the view, and the view's Filter calls back into it.
    internal sealed class FilteringOwner
    {
        public CollectionViewSource Source { get; set; }
        public TableView Table { get; set; }
        public bool Accepts(object item) => item != null;
    }

    internal sealed class RatedPerson
    {
        public RatedPerson(string name, double rating)
        {
            Name = name;
            Rating = rating;
        }

        public string Name { get; }
        public string Role => "Rated";
        public double Rating { get; }
    }
}
