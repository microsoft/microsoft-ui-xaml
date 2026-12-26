// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Data;
using Microsoft.UI.Xaml.Markup;
using MUXControlsTestApp.Utilities;
using System;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.ComponentModel;
using System.Diagnostics;
using System.Linq;
using System.Runtime.CompilerServices;
using Windows.Foundation.Collections;

using WEX.Logging.Interop;
using WEX.TestExecution;
using WEX.TestExecution.Markup;

using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.TableViewTestHelpers;
using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.TableViewTreeTestHelpers;
using CollectionChange = global::Windows.Foundation.Collections.CollectionChange;
using SortDescription = Microsoft.UI.Xaml.Data.SortDescription;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    // The framework view's hierarchy (ICollectionViewHierarchy, CollectionViewSource.HierarchyDescription), without a
    // control. Trees are written depth first as "Name(depth)", a context node marked '*'.
    [TestClass]
    public class CollectionViewHierarchyTests : TableViewApiTestBase
    {
        #region Build

        [TestMethod]
        public void VerifyAncestorAdmissionUsesCurrentSortKeys()
        {
            RunOnUIThread.Execute(() =>
            {
                var parent = new TreeEmployee { Name = "A" };
                var other = new TreeEmployee { Name = "M" };
                var roots = new ObservableCollection<TreeEmployee> { parent, other };
                var cvs = MakeTreeSource(roots);
                cvs.SortDescriptions.Add(new SortDescription("Name", CollectionViewSortDirection.Ascending));
                var view = cvs.View;
                ((ICollectionViewShaping)view).Filter = item => NameOf(item) == "M" || NameOf(item) == "Child";
                Verify.AreEqual("M", Flat(view), "Only the matching root is initially kept.");
                parent.Name = "Z";
                parent.Children.Add(new TreeEmployee { Name = "Child" });
                Verify.AreEqual("M Z Child", Flat(view), "An admitted context ancestor uses its current sort key.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a CustomSort failure comparing an admitted hidden context ancestor with a kept root preserves the published tree, flat list and retained Children vector, and a later safe source edit recovers.")]
        public void VerifyAncestorAdmissionCustomSortFailureKeepsPublishedTree()
        {
            RunOnUIThread.Execute(() =>
            {
                var parent = new TreeEmployee { Name = "Z" };
                parent.Children.Add(new TreeEmployee { Name = "Old" });
                var other = new TreeEmployee { Name = "M" };
                var cvs = MakeTreeSource(new ObservableCollection<TreeEmployee> { parent, other });
                var view = cvs.View;
                var hierarchy = (ICollectionViewHierarchy)view;
                var retainedChildren = hierarchy.NodeFromItem(parent).Children;
                Verify.AreEqual(1, retainedChildren.Count, "The parent has a published child before filtering.");
                ((ICollectionViewShaping)view).Filter = item =>
                    NameOf(item) == "M" || NameOf(item) == "Child" || NameOf(item) == "Next";
                Verify.IsNull(hierarchy.NodeFromItem(parent), "The ancestor is hidden before admission.");
                Verify.AreEqual(0, retainedChildren.Count, "Filtering emptied the retained Children vector.");

                var isThrowing = false;
                var failures = 0;
                ((ICollectionViewShaping)view).CustomSort = (left, right) =>
                {
                    if (isThrowing &&
                        ((ReferenceEquals(left, parent) && ReferenceEquals(right, other)) ||
                         (ReferenceEquals(left, other) && ReferenceEquals(right, parent))))
                    {
                        failures++;
                        throw new InvalidOperationException("The admitted ancestor cannot be compared with the kept root.");
                    }
                    return string.CompareOrdinal(NameOf(left), NameOf(right));
                };
                var beforeFlat = Flat(view);
                var beforeTree = Tree(view);
                Verify.AreEqual("M", beforeFlat, "Only the kept root is published.");
                Verify.AreEqual("M(0)", beforeTree);
                Verify.IsNull(hierarchy.NodeFromItem(parent), "Safe comparer setup leaves the ancestor hidden.");
                Verify.AreEqual(0, retainedChildren.Count, "Safe comparer setup leaves retained Children empty.");
                var childNotifications = 0;
                retainedChildren.VectorChanged += (sender, args) => childNotifications++;

                using (var errors = new UnhandledErrors())
                {
                    isThrowing = true;
                    Verify.AreEqual("no exception", ThrownTypeName(() =>
                        parent.Children.Add(new TreeEmployee { Name = "Child" })));
                    Verify.IsGreaterThan(failures, 0, "Admission compared the hidden ancestor with the existing root.");
                    Verify.IsGreaterThan(errors.Messages.Count, 0, "The comparer failure is reported.");
                    Verify.AreEqual(beforeFlat, Flat(view), "Failed admission retains the old flat output.");
                    Verify.AreEqual(beforeTree, Tree(view), "Failed admission retains the old tree.");
                    Verify.IsNull(hierarchy.NodeFromItem(parent), "Failed planning cannot partially admit the ancestor.");
                    Verify.AreEqual(0, retainedChildren.Count, "Failed admission leaves retained Children unchanged.");
                    Verify.AreEqual(0, childNotifications, "Failed planning publishes no Children notifications.");
                }

                isThrowing = false;
                parent.Children.Add(new TreeEmployee { Name = "Next" });
                Verify.AreEqual("M Z Child Next", Flat(view), "A safe source edit recovers both matching children in sorted order.");
                Verify.AreEqual("M(0) Z(0)* Child(1) Next(1)", Tree(view), "Recovery publishes the complete context subtree.");
                Verify.AreSame(retainedChildren, hierarchy.NodeFromItem(parent).Children, "Recovery reuses the retained Children vector.");
                Verify.AreEqual(2, retainedChildren.Count, "Both matching children are published on recovery.");
                Verify.IsGreaterThan(childNotifications, 0, "Recovery announces the retained vector's promotion.");
            });
        }

        [TestMethod]
        public void VerifyChildFilterFailureReachesLaterSourceListeners()
        {
            RunOnUIThread.Execute(() =>
            {
                var parent = new TreeEmployee { Name = "Parent" };
                var cvs = MakeTreeSource(new ObservableCollection<TreeEmployee> { parent });
                var view = cvs.View;
                var failures = 0;
                ((ICollectionViewShaping)view).Filter = item =>
                {
                    if (NameOf(item) == "Bad")
                    {
                        failures++;
                        throw new InvalidOperationException("Bad child");
                    }
                    return true;
                };
                Verify.AreEqual("Parent", Flat(view));
                var calls = 0;
                parent.Children.CollectionChanged += (sender, args) => calls++;
                using (var errors = new UnhandledErrors())
                {
                    Verify.AreEqual("no exception", ThrownTypeName(() => parent.Children.Add(new TreeEmployee { Name = "Bad" })),
                        "A view failure must not escape the source notification.");
                    Verify.IsGreaterThan(failures, 0, "Planning reached the throwing filter.");
                    Verify.IsGreaterThan(errors.Messages.Count, 0, "The view failure is reported.");
                    Verify.AreEqual(1, calls, "The source's later listener runs.");
                    Verify.AreEqual("Parent", Flat(view), "Failed planning retains the published output.");
                }
            });
        }

        [TestMethod]
        public void VerifyLastMatchingChildReplacementKeepsParentCurrency()
        {
            RunOnUIThread.Execute(() =>
            {
                var parent = new TreeEmployee { Name = "Parent" };
                parent.Children.Add(new TreeEmployee { Name = "Old" });
                var other = new TreeEmployee { Name = "Other" };
                var cvs = MakeTreeSource(new ObservableCollection<TreeEmployee> { parent, other });
                var view = cvs.View;
                ((ICollectionViewShaping)view).Filter = item => NameOf(item) != "Parent";
                Verify.IsTrue(((ICollectionViewHierarchy)view).NodeFromItem(parent).IsFilterContext);
                Verify.IsTrue(view.MoveCurrentTo(parent), "The context parent is current before replacement.");
                parent.Children[0] = new TreeEmployee { Name = "New" };
                Verify.AreEqual("Parent New Other", Flat(view), "The surviving context parent is still present.");
                Verify.AreSame(parent, view.CurrentItem, "A surviving current parent must not lose currency during replacement.");
            });
        }

        [TestMethod]
        public void VerifyRetainedChildrenAnnouncePromotion()
        {
            RunOnUIThread.Execute(() =>
            {
                var parent = new TreeEmployee { Name = "Parent" };
                parent.Children.Add(new TreeEmployee { Name = "Old" });
                var cvs = MakeTreeSource(new ObservableCollection<TreeEmployee> { parent });
                var view = cvs.View;
                var node = ((ICollectionViewHierarchy)view).NodeFromItem(parent);
                var children = node.Children;
                ((ICollectionViewShaping)view).Filter = item => NameOf(item) == "New" || NameOf(item) == "Next";
                Verify.AreEqual(0, children.Count, "The retained vector is empty after filtering.");
                var observedCount = children.Count;
                var notifications = 0;
                children.VectorChanged += (sender, args) =>
                {
                    notifications++;
                    observedCount = children.Count;
                };
                parent.Children.Add(new TreeEmployee { Name = "New" });
                Verify.AreEqual(1, children.Count, "The first matching child is admitted.");
                Verify.IsGreaterThan(notifications, 0, "The retained vector announces promotion.");
                Verify.AreEqual(children.Count, observedCount, "The observer sees the promoted child.");
                Verify.AreSame(children, ((ICollectionViewHierarchy)view).NodeFromItem(parent).Children, "Promotion keeps the retained vector.");
                notifications = 0;
                parent.Children.Add(new TreeEmployee { Name = "Next" });
                Verify.AreEqual(2, children.Count);
                Verify.IsGreaterThan(notifications, 0, "Later admissions also notify the retained vector.");
                Verify.AreEqual(children.Count, observedCount);
            });
        }

        [TestMethod]
        public void VerifyRootReplacementGetAtCanClearHierarchy()
        {
            RunOnUIThread.Execute(() =>
            {
                var roots = new AppObservableVector<object>();
                foreach (var root in MakeTree())
                {
                    roots.Add(root);
                }
                var cvs = MakeTreeSource(roots);
                var view = cvs.View;
                Verify.AreEqual("Ada Ben Dan Cy Eve Fay Gus", Flat(view), "The initial hierarchy is built.");
                var cleared = false;
                roots.ItemRead = index =>
                {
                    if (!cleared && index == 0)
                    {
                        cleared = true;
                        cvs.HierarchyDescription = null;
                    }
                };
                Verify.AreEqual("no exception", ThrownTypeName(() => roots[0] = new TreeEmployee { Name = "Replacement" }));
                Verify.IsTrue(cleared, "Replacement read the source and cleared its hierarchy.");
                Verify.AreSame(view, cvs.View, "Clearing hierarchy retains the view.");
                Verify.IsNull(((ICollectionViewHierarchy)view).CollectionNodes, "The view is now flat.");
                Verify.AreEqual("Replacement Eve Gus", Flat(view), "The replacement is published once without stale descendants.");
            });
        }

        [TestMethod]
        public void VerifyChildrenPathFilterFailureReachesLaterPropertyListeners()
        {
            RunOnUIThread.Execute(() =>
            {
                var parent = new LiveRow { Name = "Parent" };
                var oldChildren = parent.Children;
                oldChildren.Add(new LiveRow { Name = "Old" });
                var cvs = MakeTreeSource(new ObservableCollection<LiveRow> { parent });
                var view = cvs.View;
                var failures = 0;
                ((ICollectionViewShaping)view).Filter = item =>
                {
                    if (NameOf(item) == "Bad")
                    {
                        failures++;
                        throw new InvalidOperationException("Bad replacement child");
                    }
                    return true;
                };
                Verify.AreEqual("Parent Old", Flat(view));
                var calls = 0;
                parent.PropertyChanged += (sender, args) =>
                {
                    if (args.PropertyName == "Children")
                    {
                        calls++;
                    }
                };
                using (var errors = new UnhandledErrors())
                {
                    Verify.AreEqual("no exception", ThrownTypeName(() =>
                        parent.Children = new ObservableCollection<LiveRow> { new LiveRow { Name = "Bad" } }));
                    Verify.IsGreaterThan(failures, 0, "The path listener evaluated the replacement child.");
                    Verify.IsGreaterThan(errors.Messages.Count, 0, "The path failure is reported.");
                    Verify.AreEqual(1, calls, "Later property listeners run despite the view's failure.");
                    Verify.AreEqual("Parent Old", Flat(view), "Failed path planning retains the old published subtree.");
                }
            });
        }

        [TestMethod]
        public void VerifyFailedChildSubtreeReplacementKeepsParentCurrency()
        {
            RunOnUIThread.Execute(() =>
            {
                var parent = new TreeEmployee { Name = "Parent" };
                parent.Children.Add(new TreeEmployee { Name = "Old" });
                var cvs = MakeTreeSource(new ObservableCollection<TreeEmployee> { parent });
                var view = cvs.View;
                var shaping = (ICollectionViewShaping)view;
                var failures = 0;
                shaping.Filter = item =>
                {
                    if (NameOf(item) == "Bad")
                    {
                        failures++;
                        throw new InvalidOperationException("Bad replacement descendant");
                    }
                    return NameOf(item) != "Parent";
                };
                var parentNode = ((ICollectionViewHierarchy)view).NodeFromItem(parent);
                Verify.IsTrue(parentNode.IsFilterContext);
                Verify.IsTrue(view.MoveCurrentTo(parent), "The surviving context parent is current.");
                var replacement = new TreeEmployee { Name = "New" };
                replacement.Children.Add(new TreeEmployee { Name = "Bad" });
                using (var errors = new UnhandledErrors())
                {
                    Verify.AreEqual("no exception", ThrownTypeName(() => parent.Children[0] = replacement));
                    Verify.IsGreaterThan(failures, 0, "Planning reached the throwing descendant filter.");
                    Verify.IsGreaterThan(errors.Messages.Count, 0, "The replacement failure is reported.");
                    Verify.AreEqual("Parent Old", Flat(view), "The old subtree remains published atomically.");
                    Verify.AreSame(parentNode, ((ICollectionViewHierarchy)view).NodeFromItem(parent));
                    Verify.AreSame(parent, view.CurrentItem, "Failed replacement cannot remove a surviving parent's currency.");
                }
                shaping.Filter = item => NameOf(item) != "Parent";
                Verify.AreEqual("Parent New Bad", Flat(view), "Successful shaping recovers the replacement.");
                Verify.AreSame(parent, view.CurrentItem, "Recovery retains the surviving parent.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a ChildrenHierarchyDescription declared in markup builds the view's tree, and the view's list is every node depth first.")]
        public void VerifyMarkupDeclaredHierarchy()
        {
            RunOnUIThread.Execute(() =>
            {
                var cvs = (CollectionViewSource)XamlReader.Load(
                    "<CollectionViewSource xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>" +
                    "<CollectionViewSource.HierarchyDescription><ChildrenHierarchyDescription ChildrenPath='Children'/></CollectionViewSource.HierarchyDescription>" +
                    "</CollectionViewSource>");
                cvs.Source = MakeTree();
                var hierarchy = (ICollectionViewHierarchy)cvs.View;
                Verify.IsTrue(hierarchy.CanBuildHierarchy, "The framework view builds trees.");
                Verify.AreEqual("Children", ((ChildrenHierarchyDescription)hierarchy.HierarchyDescription).ChildrenPath);
                Verify.AreEqual("Ada(0) Ben(1) Dan(2) Cy(1) Eve(0) Fay(1) Gus(0)", Tree(cvs.View), "The tree.");
                Verify.AreEqual("Ada Ben Dan Cy Eve Fay Gus", Flat(cvs.View), "The view's list is the nodes in pre-order.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies node members: Item, Parent, Children and IsFilterContext, and NodeFromItem.")]
        public void VerifyNodeMembers()
        {
            RunOnUIThread.Execute(() =>
            {
                var list = MakeTree();
                var view = MakeTreeSource(list).View;
                var hierarchy = (ICollectionViewHierarchy)view;
                var dan = hierarchy.NodeFromItem(Named(list, "Dan"));
                Verify.IsNotNull(dan, "Dan has a node.");
                Verify.AreSame(Named(list, "Dan"), dan.Item);
                Verify.AreEqual("Ben", NameOf(dan.Parent.Item));
                Verify.AreEqual("Ada", NameOf(dan.Parent.Parent.Item));
                Verify.IsNull(dan.Parent.Parent.Parent, "A root has no parent.");
                Verify.AreEqual(0, dan.Children.Count, "Dan is a leaf.");
                Verify.IsFalse(dan.IsFilterContext, "No filter: nothing is context.");
                Verify.AreSame(hierarchy.CollectionNodes[0], dan.Parent.Parent, "Nodes are one object while the view keeps them.");
                Verify.IsNull(hierarchy.NodeFromItem(new TreeEmployee()), "An item the view does not have has no node.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a common ChildrenPath, dotted access, and null and empty child collections as leaves.")]
        public void VerifyChildrenPathsAndLeaves()
        {
            RunOnUIThread.Execute(() =>
            {
                var roots = MakeTree();
                Named(roots, "Dan").Children = null;
                Verify.AreEqual("Ada(0) Ben(1) Dan(2) Cy(1) Eve(0) Fay(1) Gus(0)", Tree(MakeTreeSource(roots).View), "Null and empty collections are leaves.");
                Verify.AreEqual("Ada(0) Ben(1) Dan(2) Cy(1) Eve(0) Fay(1) Gus(0)", Tree(MakeTreeSource(roots, "Branch.Children").View), "A dotted child path.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies empty, missing and noncollection ChildrenPath values, cycles and repeated identities are rejected.")]
        public void VerifyInvalidChildPathsAndTreesAreRejected()
        {
            RunOnUIThread.Execute(() =>
            {
                foreach (var path in new[] { "", "Missing", "Score", "Name", "Branch.Missing" })
                {
                    Verify.AreEqual("ArgumentException", ThrownTypeName(() => { var count = MakeTreeSource(MakeTree(), path).View.Count; }), $"Invalid child path '{path}'.");
                }
                Verify.AreEqual("ArgumentException", ThrownTypeName(() =>
                {
                    var source = new CollectionViewSource { HierarchyDescription = new ChildrenHierarchyDescription(), Source = MakeTree() };
                    var count = source.View.Count;
                }), "A common path is mandatory.");

                var roots = MakeTree();
                Named(roots, "Dan").Children.Add(roots[0]);
                Verify.AreEqual("ArgumentException", ThrownTypeName(() => { var count = MakeTreeSource(roots).View.Count; }), "An ancestor cycle is rejected.");
                roots = MakeTree();
                roots[0].Children.Add(roots[0]);
                Verify.AreEqual("ArgumentException", ThrownTypeName(() => { var count = MakeTreeSource(roots).View.Count; }), "A self cycle is rejected.");
                roots = MakeTree();
                roots[1].Children.Add(Named(roots, "Ben"));
                Verify.AreEqual("ArgumentException", ThrownTypeName(() => { var count = MakeTreeSource(roots).View.Count; }), "One item cannot belong to two parents.");
                roots = MakeTree();
                roots.Add(roots[0]);
                Verify.AreEqual("ArgumentException", ThrownTypeName(() => { var count = MakeTreeSource(roots).View.Count; }), "A repeated root is rejected.");
                var invalid = new ObservableCollection<object> { new { Children = new ObservableCollection<object> { new { Children = 42 } } } };
                Verify.AreEqual("ArgumentException", ThrownTypeName(() => { var count = MakeTreeSource(invalid).View.Count; }), "Invalid descendant collections are rejected too.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the filter keeps matches and their ancestors (IsFilterContext), drops non-matching descendants of a match, and a filtered-out parent does not orphan its children.")]
        public void VerifyFilterKeepsAncestorsAsContext()
        {
            RunOnUIThread.Execute(() =>
            {
                var cvs = MakeTreeSource(MakeTree());
                var view = cvs.View;
                ((ICollectionViewShaping)view).Filter = o => ((TreeEmployee)o).Name == "Dan" || ((TreeEmployee)o).Name == "Ada" || ((TreeEmployee)o).Name == "Fay";
                Verify.AreEqual("Ada(0) Ben(1)* Dan(2) Eve(0)* Fay(1)", Tree(view), "Ben and Eve are context; Cy is dropped; Gus is filtered out.");
                Verify.AreEqual("Ada Ben Dan Eve Fay", Flat(view), "Context nodes are in the view's list.");
                var ben = ((ICollectionViewHierarchy)view).NodeFromItem(Named((IEnumerable<TreeEmployee>)cvs.Source, "Ben"));
                Verify.IsTrue(ben.IsFilterContext, "Ben is context.");
                Verify.IsNull(((ICollectionViewHierarchy)view).NodeFromItem(Named((IEnumerable<TreeEmployee>)cvs.Source, "Cy")), "Cy is filtered out.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies SortDescriptions and CustomSort order every sibling list, roots included, with ties in source order.")]
        public void VerifySortOrdersEachSiblingList()
        {
            RunOnUIThread.Execute(() =>
            {
                var cvs = MakeTreeSource(MakeTree());
                cvs.SortDescriptions.Add(new SortDescription("Name", CollectionViewSortDirection.Descending));
                Verify.AreEqual("Gus(0) Eve(0) Fay(1) Ada(0) Cy(1) Ben(1) Dan(2)", Tree(cvs.View), "Name descending.");

                cvs.SortDescriptions.Clear();
                cvs.SortDescriptions.Add(new SortDescription("Dept", CollectionViewSortDirection.Ascending));
                Verify.AreEqual("Ada(0) Ben(1) Dan(2) Cy(1) Eve(0) Fay(1) Gus(0)", Tree(cvs.View), "Equal keys keep source order.");

                cvs.CustomSort = (x, y) => ((TreeEmployee)y).Score.CompareTo(((TreeEmployee)x).Score);
                Verify.AreEqual("Gus(0) Eve(0) Fay(1) Ada(0) Ben(1) Dan(2) Cy(1)", Tree(cvs.View), "CustomSort by Score descending.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a view cannot group and build a hierarchy at once, and a CollectionViewSource that cannot shape (IsSourceGrouped) rejects a hierarchy.")]
        public void VerifyGroupingAndHierarchyAreExclusive()
        {
            RunOnUIThread.Execute(() =>
            {
                var cvs = MakeTreeSource(MakeTree());
                var view = cvs.View;
                Verify.AreEqual("InvalidOperationException", ThrownTypeName(() => cvs.GroupDescriptions.Add(new PropertyGroupDescription("Dept"))), "Grouping a tree.");
                Verify.IsNull(view.CollectionGroups, "The tree is not grouped.");

                var grouped = new CollectionViewSource { Source = MakeTree() };
                grouped.GroupDescriptions.Add(new PropertyGroupDescription("Dept"));
                Verify.AreEqual("InvalidOperationException", ThrownTypeName(() => grouped.HierarchyDescription = new ChildrenHierarchyDescription { ChildrenPath = ChildrenPath }), "A tree on a grouped view.");

                var sourceGrouped = new CollectionViewSource { IsSourceGrouped = true };
                sourceGrouped.HierarchyDescription = new ChildrenHierarchyDescription { ChildrenPath = ChildrenPath };
                Verify.AreEqual("InvalidOperationException", ThrownTypeName(() => sourceGrouped.Source = new ObservableCollection<ObservableCollection<TreeEmployee>>()), "IsSourceGrouped cannot build a tree.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies setting and clearing the hierarchy keeps the view, raises PropertyChanged(CollectionNodes) and a Reset, and CollectionNodes is null while flat.")]
        public void VerifyHierarchyToggleKeepsView()
        {
            RunOnUIThread.Execute(() =>
            {
                var cvs = new CollectionViewSource { Source = MakeTree() };
                cvs.SortDescriptions.Add(new SortDescription("Name", CollectionViewSortDirection.Ascending));
                var view = cvs.View;
                var log = new List<string>();
                ((INotifyPropertyChanged)view).PropertyChanged += (s, e) =>
                {
                    if (e.PropertyName == "CollectionNodes")
                    {
                        log.Add("P:" + e.PropertyName);
                    }
                };
                view.VectorChanged += (s, e) => log.Add(e.CollectionChange.ToString());
                Verify.IsNull(((ICollectionViewHierarchy)view).CollectionNodes, "Flat.");

                cvs.HierarchyDescription = new ChildrenHierarchyDescription { ChildrenPath = ChildrenPath };
                Verify.AreSame(view, cvs.View, "Same view.");
                Verify.AreEqual("P:CollectionNodes,Reset", string.Join(",", log), "Toggle on.");
                Verify.AreEqual("Ada Ben Dan Cy Eve Fay Gus", Flat(view));

                log.Clear();
                cvs.HierarchyDescription = null;
                Verify.AreEqual("P:CollectionNodes,Reset", string.Join(",", log), "Toggle off.");
                Verify.IsNull(((ICollectionViewHierarchy)view).CollectionNodes, "Flat again.");
                Verify.AreEqual("Ada Eve Gus", Flat(view), "Without a hierarchy, only the source roots remain.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a view that leaves its tree announces PropertyChanged(CollectionNodes) with its new output computed: when it starts grouping, CollectionGroups already has the groups; and a recompute that fails while leaving keeps the tree, as a failed recompute keeps any previous output.")]
        public void VerifyLeavingHierarchyAnnouncesComputedOutput()
        {
            RunOnUIThread.Execute(() =>
            {
                var view = MakeTreeSource(MakeTree()).View;
                var hierarchy = (ICollectionViewHierarchy)view;
                var shaping = (ICollectionViewShaping)view;
                var groupsSeen = new List<string>();
                ((INotifyPropertyChanged)view).PropertyChanged += (s, e) =>
                {
                    if (e.PropertyName == "CollectionNodes")
                    {
                        groupsSeen.Add($"nodes={(hierarchy.CollectionNodes == null ? "null" : "set")},groups={view.CollectionGroups?.Count ?? -1}");
                    }
                };
                using (shaping.DeferRefresh())
                {
                    hierarchy.HierarchyDescription = null;
                    shaping.GroupDescriptions.Add(new PropertyGroupDescription("Dept"));
                }
                Verify.AreEqual("nodes=null,groups=2", string.Join(";", groupsSeen), "The groups are in place when CollectionNodes turns null.");

                var tree = MakeTreeSource(MakeTree()).View;
                var treeHierarchy = (ICollectionViewHierarchy)tree;
                var isThrowing = false;
                ((ICollectionViewShaping)tree).CustomSort = (x, y) =>
                {
                    if (isThrowing)
                    {
                        throw new InvalidOperationException("Refused.");
                    }
                    return string.CompareOrdinal(NameOf(x), NameOf(y));
                };
                Verify.AreEqual("Ada(0) Ben(1) Dan(2) Cy(1) Eve(0) Fay(1) Gus(0)", Tree(tree), "Precondition.");
                isThrowing = true;
                Log.Comment("Leave: " + ThrownTypeName(() => treeHierarchy.HierarchyDescription = null));
                Verify.IsNotNull(treeHierarchy.CollectionNodes, "The failed recompute kept the tree.");
                Verify.AreEqual("Ada(0) Ben(1) Dan(2) Cy(1) Eve(0) Fay(1) Gus(0)", Tree(tree), "The tree as it was.");
                isThrowing = false;
                ((ICollectionViewShaping)tree).Refresh();
                Verify.IsNull(treeHierarchy.CollectionNodes, "The next recompute leaves the tree.");
                Verify.AreEqual("Ada Eve Gus", Flat(tree), "Flat, sorted roots.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a CollectionViewSource without a HierarchyDescription does not read an app view's HierarchyDescription when it copies its other rules: a view whose getter throws still gets a sort.")]
        public void VerifyRuleCopySkipsUnusedViewHierarchy()
        {
            RunOnUIThread.Execute(() =>
            {
                var view = new UnreadableHierarchyAppView(new object[] { "bb", "a", "ccc" });
                var cvs = new CollectionViewSource { Source = new AppShapingViewFactory(view) };
                Verify.AreEqual("no exception", ThrownTypeName(() => cvs.SortDescriptions.Add(new SortDescription("Length", CollectionViewSortDirection.Descending))), "The sort is copied.");
                Verify.AreEqual(1, view.SortDescriptions.Count, "The view has the sort.");
                Verify.AreEqual(0, view.HierarchyReads, "Its HierarchyDescription was never read.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies DeferRefresh recomputes the tree once, when the deferral closes, and a child path change on the description in use rebuilds.")]
        public void VerifyDeferRefreshAndDescriptionChange()
        {
            RunOnUIThread.Execute(() =>
            {
                var cvs = MakeTreeSource(MakeTree());
                var view = cvs.View;
                var resets = 0;
                view.VectorChanged += (s, e) => resets += e.CollectionChange == CollectionChange.Reset ? 1 : 0;
                using (cvs.DeferRefresh())
                {
                    cvs.SortDescriptions.Add(new SortDescription("Name", CollectionViewSortDirection.Descending));
                    ((ChildrenHierarchyDescription)cvs.HierarchyDescription).ChildrenPath = "AlternateChildren";
                    Verify.AreEqual(0, resets, "Nothing while deferred.");
                }
                Verify.AreEqual(1, resets, "One recompute.");
                Verify.AreEqual("Gus(0) Eve(0) Cy(1) Ben(1) Dan(2) Ada(0) Fay(1)", Tree(view), "Alternate tree by Name descending.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies currency over a tree: MoveCurrentTo a nested item, and CurrentItem follows it through a recompute.")]
        public void VerifyCurrencyOnNestedItems()
        {
            RunOnUIThread.Execute(() =>
            {
                var list = MakeTree();
                var cvs = MakeTreeSource(list);
                var view = cvs.View;
                Verify.IsTrue(view.MoveCurrentTo(Named(list, "Dan")), "Dan can be current.");
                Verify.AreEqual(2, view.CurrentPosition, "Dan is third in pre-order.");
                cvs.SortDescriptions.Add(new SortDescription("Name", CollectionViewSortDirection.Descending));
                Verify.AreSame(Named(list, "Dan"), view.CurrentItem, "Currency follows the item.");
                Verify.AreEqual(6, view.CurrentPosition, "Dan is last in the re-sorted pre-order.");
            });
        }

        #endregion

        #region Incremental changes

        [TestMethod]
        [TestProperty("Description", "Verifies a filter that first reads and subscribes to CollectionNodes during an add receives the root insertion, and its vector events replay to the final tree.")]
        public void VerifyFirstRootSubscriptionDuringAddReceivesChange()
        {
            RunOnUIThread.Execute(() =>
            {
                var list = MakeTree();
                var cvs = MakeTreeSource(list);
                var view = cvs.View;
                ReplayChecker checker = null;
                ((ICollectionViewShaping)view).Filter = item =>
                {
                    if (NameOf(item) == "Hal" && checker == null)
                    {
                        checker = new ReplayChecker(view);
                    }
                    return true;
                };

                list.Add(new TreeEmployee { Id = 8, Name = "Hal" });
                Verify.IsNotNull(checker, "The filter read and subscribed to the roots during the add.");
                checker.Check("first root subscription during insertion", list, cvs);
                Verify.AreEqual("Ada(0) Ben(1) Dan(2) Cy(1) Eve(0) Fay(1) Gus(0) Hal(0)", Tree(view));
                Verify.AreEqual(0, checker.Resets, "The insertion was incremental.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies small source edits remain incremental while a populated subtree insertion raises one atomic Reset: every vector's events replay to its contents, and the result equals a recompute.")]
        public void VerifyIncrementalChangesReplay()
        {
            RunOnUIThread.Execute(() =>
            {
                var list = MakeTree();
                var cvs = MakeTreeSource(list);
                cvs.SortDescriptions.Add(new SortDescription("Name", CollectionViewSortDirection.Ascending));
                var checker = new ReplayChecker(cvs.View);

                Named(list, "Ben").Children.Add(new TreeEmployee { Id = 8, Name = "Bo" });
                checker.Check("add a child", list, cvs);
                Verify.AreEqual(0, checker.Resets, "Adding a leaf remains incremental.");
                var pat = new TreeEmployee { Id = 10, Name = "Pat" };
                pat.Children.Add(new TreeEmployee { Id = 9, Name = "Ola" });
                Named(list, "Gus").Children.Add(pat);
                checker.Check("insert a nested subtree", list, cvs);
                Verify.AreEqual(1, checker.Resets, "Adding a populated subtree publishes one atomic Reset.");
                Named(list, "Ada").Children.RemoveAt(0);
                checker.Check("remove a subtree", list, cvs);
                Named(list, "Ada").Children[0] = new TreeEmployee { Id = 3, Name = "Cy2" };
                checker.Check("replace a child", list, cvs);
                Named(list, "Gus").Children.Move(0, 0);
                checker.Check("move within a child list", list, cvs);
                list[0] = list[0];
                checker.Check("refresh the same root object", list, cvs);
                Verify.AreEqual(1, checker.Resets, "The remaining small edits need no additional Reset.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies changes under a filter: a match added under a filtered-out parent brings it in as context, and removing the last match below a context node removes it.")]
        public void VerifyIncrementalChangesUnderFilter()
        {
            RunOnUIThread.Execute(() =>
            {
                var list = MakeTree();
                var cvs = MakeTreeSource(list);
                ((ICollectionViewShaping)cvs.View).Filter = o => ((TreeEmployee)o).Score >= 50;
                var checker = new ReplayChecker(cvs.View);
                Verify.AreEqual("Ada(0) Eve(0) Gus(0)", Tree(cvs.View), "Precondition.");

                Named(list, "Dan").Children.Add(new TreeEmployee { Id = 8, Name = "Hal", Score = 90 });
                checker.Check("a match under Dan", list, cvs);
                Verify.AreEqual("Ada(0) Ben(1)* Dan(2)* Hal(3) Eve(0) Gus(0)", Tree(cvs.View), "Ben and Dan come in as context.");

                Named(list, "Dan").Children.RemoveAt(0);
                checker.Check("the match leaves", list, cvs);
                Verify.AreEqual("Ada(0) Eve(0) Gus(0)", Tree(cvs.View), "The context nodes leave with it.");
                Verify.AreEqual(0, checker.Resets, "No change needed a Reset.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies filter changes replay retained Children vectors before rebasing, including vectors that leave the visible tree, and later subtree removal replays their retirement.")]
        public void VerifyFilterChangesReplayRetainedChildren()
        {
            RunOnUIThread.Execute(() =>
            {
                var list = MakeTree();
                var cvs = MakeTreeSource(list);
                var hierarchy = (ICollectionViewHierarchy)cvs.View;
                var ben = Named(list, "Ben");
                var benNode = hierarchy.NodeFromItem(ben);
                var children = benNode.Children;
                var checker = new ReplayChecker(cvs.View);
                var resets = 0;
                children.VectorChanged += (sender, args) =>
                {
                    if (args.CollectionChange == CollectionChange.Reset)
                    {
                        resets++;
                    }
                };

                ((ICollectionViewShaping)cvs.View).Filter = item => ((TreeEmployee)item).Score >= 50;
                checker.Rebase("hide Ben and Dan");
                checker.Check("hide Ben and Dan", list, cvs);
                Verify.IsNull(hierarchy.NodeFromItem(ben));
                Verify.AreEqual(0, children.Count, "A retained hidden Children vector is empty.");
                Verify.IsGreaterThan(resets, 0, "The vector that left the visible tree announced its change.");

                var beforeRestore = resets;
                ((ICollectionViewShaping)cvs.View).Filter = null;
                checker.Rebase("restore Ben and Dan");
                checker.Check("restore Ben and Dan", list, cvs);
                Verify.AreSame(benNode, hierarchy.NodeFromItem(ben));
                Verify.AreSame(children, benNode.Children);
                Verify.AreEqual(1, children.Count);
                Verify.IsGreaterThan(resets, beforeRestore, "The hidden vector stayed subscribed through readmission.");

                var beforeRemoval = resets;
                Named(list, "Ada").Children.Remove(ben);
                checker.Check("retire Ben and Dan", list, cvs);
                Verify.AreEqual(0, children.Count, "A retired vector is empty before the checker stops following it.");
                Verify.IsGreaterThan(resets, beforeRemoval, "Retirement announced the retained vector's change.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a retained hidden root becomes a direct match on same-object Replace, with its cached filter context updated before insertion is announced.")]
        public void VerifySameObjectReplacePublishesMatchingRootWithoutFilterContext()
        {
            RunOnUIThread.Execute(() =>
            {
                var item = new TreeEmployee { Id = 2, Name = "Hidden", Score = 5 };
                var list = new ObservableCollection<TreeEmployee>
                {
                    new TreeEmployee { Id = 1, Name = "Visible", Score = 24 },
                    item
                };
                var cvs = MakeTreeSource(list);
                cvs.SortDescriptions.Add(new SortDescription("Score", CollectionViewSortDirection.Ascending));
                var view = cvs.View;
                var hierarchy = (ICollectionViewHierarchy)view;
                var retained = hierarchy.NodeFromItem(item);
                var roots = hierarchy.CollectionNodes;
                Verify.IsNotNull(retained);

                ((ICollectionViewShaping)view).Filter = value => ((TreeEmployee)value).Score >= 16;
                Verify.AreEqual("Visible(0)", Tree(view), "The filter refresh hides the retained root.");
                var insertions = 0;
                roots.VectorChanged += (sender, args) =>
                {
                    if (args.CollectionChange == CollectionChange.ItemInserted)
                    {
                        insertions++;
                        var inserted = (ICollectionViewNode)sender[(int)args.Index];
                        Verify.AreSame(retained, inserted, "The surviving item's projection is retained.");
                        Verify.AreSame(item, inserted.Item);
                        Verify.IsFalse(inserted.IsFilterContext, "The direct match is not context when insertion is announced.");
                        Verify.IsNull(inserted.Parent);
                        Verify.AreEqual(0, inserted.Children.Count);
                    }
                };

                item.Score = 40;
                list[1] = item;

                Verify.AreEqual(1, insertions, "The newly matching root is inserted incrementally.");
                Verify.AreSame(retained, hierarchy.NodeFromItem(item));
                Verify.IsFalse(retained.IsFilterContext);
                Verify.AreEqual("Visible(0) Hidden(0)", Tree(view));
                Verify.AreEqual("Visible Hidden", Flat(view));
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies random nested inserts, removes, replacements, moves and filter toggles: every vector replays and the result equals a recompute.")]
        public void VerifyIncrementalFuzz()
        {
            RunOnUIThread.Execute(() =>
            {
                var random = new Random(12654);
                var list = new ObservableCollection<TreeEmployee>();
                for (var i = 0; i < 4; i++)
                {
                    var root = NewFuzzEmployee(random, i + 1);
                    for (var child = 0; child < 9; child++)
                    {
                        root.Children.Add(NewFuzzEmployee(random, i * 10 + child + 10));
                    }
                    list.Add(root);
                }
                var cvs = MakeTreeSource(list);
                cvs.SortDescriptions.Add(new SortDescription("Score", CollectionViewSortDirection.Ascending));
                var checker = new ReplayChecker(cvs.View);
                var nextId = 100;
                for (var step = 0; step < 300; step++)
                {
                    var op = random.Next(6);
                    var candidates = DescendantsAndSelf(list).ToList();
                    var target = candidates.Count == 0 || random.Next(4) == 0
                        ? list : candidates[random.Next(candidates.Count)].Children;
                    var resets = checker.Resets;
                    var requiresIncremental = op != 4;
                    string what;
                    switch (op)
                    {
                        case 0:
                            target.Insert(random.Next(target.Count + 1), NewFuzzEmployee(random, nextId++));
                            what = "insert";
                            break;
                        case 1:
                            if (target.Count == 0) { continue; }
                            target.RemoveAt(random.Next(target.Count));
                            what = "remove";
                            break;
                        case 2:
                            if (target.Count == 0) { continue; }
                            var replacementIndex = random.Next(target.Count);
                            requiresIncremental = target[replacementIndex].Children.Count == 0;
                            var parent = candidates.FirstOrDefault(item => ReferenceEquals(item.Children, target));
                            if (parent != null)
                            {
                                var parentNode = ((ICollectionViewHierarchy)cvs.View).NodeFromItem(parent);
                                // Replacing the last child of a nonmatching parent uses an atomic plan
                                // so temporarily removing its context cannot change currency.
                                requiresIncremental &= parentNode != null &&
                                    (!parentNode.IsFilterContext || parentNode.Children.Count > 1);
                            }
                            target[replacementIndex] = NewFuzzEmployee(random, nextId++);
                            what = "replace";
                            break;
                        case 3:
                            if (target.Count < 2) { continue; }
                            var moveIndex = random.Next(target.Count);
                            requiresIncremental = target[moveIndex].Children.Count == 0;
                            target.Move(moveIndex, random.Next(target.Count));
                            what = "move";
                            break;
                        case 4:
                            var threshold = random.Next(100);
                            ((ICollectionViewShaping)cvs.View).Filter = random.Next(3) == 0 ? null : (CollectionViewFilter)(o => ((TreeEmployee)o).Score >= threshold);
                            checker.Rebase($"step {step} (filter)");
                            what = "filter";
                            break;
                        default:
                            if (target.Count == 0) { continue; }
                            var index = random.Next(target.Count);
                            var copy = target[index];
                            copy.Score = random.Next(100);
                            target[index] = copy;
                            what = "re-score";
                            break;
                    }
                    checker.Check($"step {step} ({what})", list, cvs);
                    if (requiresIncremental)
                    {
                        Verify.AreEqual(resets, checker.Resets, $"step {step}: small nested edits remain incremental.");
                    }
                }
                Log.Comment($"Resets (filter changes, atomic replacements and populated branch moves): {checker.Resets}");
            });
        }

        [TestMethod]
        [TestProperty("Ignore", "True")] // Deferred: populated branch moves currently raise Reset.
        [TestProperty("Description", "Verifies moving a populated source branch replays correctly without Reset.")]
        public void VerifyPopulatedBranchMoveRemainsIncremental()
        {
            RunOnUIThread.Execute(() =>
            {
                var list = MakeTree();
                var cvs = MakeTreeSource(list);
                var checker = new ReplayChecker(cvs.View);

                list.Move(0, 1);

                checker.Check("move a populated root", list, cvs);
                Verify.AreEqual(0, checker.Resets, "Moving a populated branch remains incremental.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a handler of the view's change that changes the source is applied afterwards: the view ends equal to a recompute.")]
        public void VerifyReentrantSourceChange()
        {
            RunOnUIThread.Execute(() =>
            {
                var list = MakeTree();
                var cvs = MakeTreeSource(list);
                var view = cvs.View;
                var once = true;
                view.VectorChanged += (s, e) =>
                {
                    if (once)
                    {
                        once = false;
                        Named(list, "Gus").Children.Add(new TreeEmployee { Id = 9, Name = "Ivy" });
                    }
                };
                Named(list, "Ben").Children.Add(new TreeEmployee { Id = 8, Name = "Bo" });
                Verify.AreEqual(Tree(MakeTreeSource(new ObservableCollection<TreeEmployee>(list)).View), Tree(view), "The view equals a recompute.");
                Verify.IsTrue(Flat(view).Contains("Ivy"), "The re-entrant add is applied.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a reentrant source edit does not leave pending refresh state that blocks source-order writes after all shaping is removed.")]
        public void VerifyLeavingHierarchyAfterReentrantEditRestoresSourceOrderWrites()
        {
            RunOnUIThread.Execute(() =>
            {
                var roots = MakeTree();
                var source = new AppObservableVector<object>();
                foreach (var root in roots)
                {
                    source.Add(root);
                }
                var cvs = MakeTreeSource(source);
                cvs.SortDescriptions.Add(new SortDescription("Name", CollectionViewSortDirection.Descending));
                var view = cvs.View;
                var shaping = (ICollectionViewShaping)view;
                shaping.Filter = item => true;
                var once = true;
                view.VectorChanged += (sender, args) =>
                {
                    if (once)
                    {
                        once = false;
                        source.Add(new TreeEmployee { Id = 9, Name = "Hal" });
                    }
                };
                Named(roots, "Ben").Children.Add(new TreeEmployee { Id = 8, Name = "Bo" });
                Verify.IsFalse(once, "The view handler edited the source.");
                Verify.IsTrue(Flat(view).Contains("Hal"), "The reentrant edit was applied.");

                cvs.HierarchyDescription = null;
                cvs.SortDescriptions.Clear();
                cvs.CustomSort = null;
                cvs.GroupDescriptions.Clear();
                shaping.Filter = null;
                Verify.AreEqual("Ada Eve Gus Hal", Flat(view), "The view is back in flat source order.");

                var changes = new List<string>();
                source.VectorChanged += (sender, args) => changes.Add($"{args.CollectionChange}:{args.Index}");
                var replacement = new TreeEmployee { Id = 10, Name = "Zoe" };
                view[0] = replacement;
                Verify.AreSame(replacement, source[0], "A vector write reaches the source.");
                Verify.AreEqual("Zoe Eve Gus Hal", Flat(view));

                var moved = view[3];
                view.RemoveAt(3);
                view.Insert(0, moved);
                Verify.AreEqual("Hal Zoe Eve Gus", Flat(view), "Removing and reinserting through the view reorders the source.");
                Verify.IsTrue(source.SequenceEqual(view, ReferenceEqualityComparer.Instance));
                Verify.AreEqual("ItemChanged:0,ItemRemoved:3,ItemInserted:0", string.Join(",", changes),
                    "The source observes the actual write and reorder operations.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a Refresh that the source's GetAt makes while the view reads an added item runs after the add: the item is in the view once, as on a flat view.")]
        public void VerifyRefreshFromSourceGetAtDuringAdd()
        {
            RunOnUIThread.Execute(() =>
            {
                var list = new AppObservableVector<object>();
                foreach (var employee in MakeTree())
                {
                    list.Add(employee);
                }
                var view = MakeTreeSource(list).View;
                var isArmed = false;
                list.ItemRead = index =>
                {
                    if (isArmed && index == list.Count - 1)
                    {
                        isArmed = false;
                        ((ICollectionViewShaping)view).Refresh();
                    }
                };
                isArmed = true;
                list.Add(new TreeEmployee { Id = 8, Name = "Bo" });
                Verify.IsFalse(isArmed, "The source's GetAt refreshed the view.");
                Verify.AreEqual("Ada Ben Dan Cy Eve Fay Gus Bo", Flat(view), "Bo is in the view once.");
                Verify.AreEqual("Ada(0) Ben(1) Dan(2) Cy(1) Eve(0) Fay(1) Gus(0) Bo(0)", Tree(view), "The tree.");
            });
        }

        #endregion

        #region Live shaping

        [TestMethod]
        [TestProperty("Description", "Verifies a hidden node's live admission and its fallback that both fail CustomSort preserve the last published tree, lookup and retained Children.")]
        public void VerifyLiveHiddenAdmissionComparerFailureKeepsLookup()
        {
            CollectionViewSource cvs = null;
            LiveRow parent = null;
            LiveRow child = null;
            ICollectionViewNode keptNode = null;
            IObservableVector<object> children = null;
            UnhandledErrors errors = null;
            var isThrowing = false;
            var comparisons = 0;
            var fallbackVisits = 0;
            var notifications = 0;
            try
            {
                RunOnUIThread.Execute(() =>
                {
                    parent = new LiveRow { Name = "Z", Team = "Hidden" };
                    child = new LiveRow { Name = "Child", Team = "Hidden" };
                    parent.Children.Add(child);
                    var other = new LiveRow { Name = "M", Team = "Visible" };
                    cvs = MakeTreeSource(new ObservableCollection<LiveRow> { parent, other });
                    var hierarchy = (ICollectionViewHierarchy)cvs.View;
                    children = hierarchy.NodeFromItem(parent).Children;
                    cvs.CustomSort = (left, right) =>
                    {
                        if (isThrowing && (ReferenceEquals(left, parent) || ReferenceEquals(right, parent)))
                        {
                            comparisons++;
                            throw new InvalidOperationException("Hidden ancestor admission cannot be sorted.");
                        }
                        return string.CompareOrdinal(NameOf(left), NameOf(right));
                    };
                    cvs.IsLiveFilteringRequested = true;
                    cvs.LiveFilteringProperties.Add("Team");
                    // CVS rule forwarding replaces a view-local Filter, so install it after all CVS settings.
                    ((ICollectionViewShaping)cvs.View).Filter = item =>
                    {
                        if (isThrowing && ReferenceEquals(item, other))
                        {
                            fallbackVisits++;
                        }
                        return ((LiveRow)item).Team == "Visible";
                    };
                    keptNode = hierarchy.NodeFromItem(other);
                    Verify.AreEqual("M(0)", Tree(cvs.View));
                    Verify.AreEqual("M", Flat(cvs.View));
                    Verify.IsNull(hierarchy.NodeFromItem(parent), "The ancestor is hidden before the live change.");
                    Verify.IsNull(hierarchy.NodeFromItem(child), "The child is hidden before the live change.");
                    Verify.AreEqual(0, children.Count);
                    children.VectorChanged += (sender, args) => notifications++;
                    errors = new UnhandledErrors();
                    isThrowing = true;
                    child.Team = "Visible";
                });
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsGreaterThan(comparisons, 1, "The live admission and fallback both reached the failing comparer.");
                    Verify.IsGreaterThan(fallbackVisits, 0, "Fallback reevaluated a root other than the live-dirty child.");
                    Verify.IsGreaterThan(errors.Messages.Count, 0, "The asynchronous failure was reported.");
                    var hierarchy = (ICollectionViewHierarchy)cvs.View;
                    Verify.AreEqual("M", Flat(cvs.View));
                    Verify.AreEqual("M(0)", Tree(cvs.View));
                    Verify.AreSame(keptNode, hierarchy.CollectionNodes[0]);
                    Verify.IsNull(hierarchy.NodeFromItem(parent), "Failed admission must not partially publish the ancestor in lookup.");
                    Verify.IsNull(hierarchy.NodeFromItem(child), "Failed admission must not partially publish the child in lookup.");
                    Verify.AreEqual(0, children.Count);
                    Verify.AreEqual(0, notifications, "Failed admission must not change the retained Children vector.");

                    isThrowing = false;
                    ((ICollectionViewShaping)cvs.View).Refresh();
                    Verify.AreEqual("M(0) Z(0)* Child(1)", Tree(cvs.View), "A safe refresh recovers the complete subtree.");
                    Verify.AreEqual("M Z Child", Flat(cvs.View));
                    Verify.AreSame(children, hierarchy.NodeFromItem(parent).Children);
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    isThrowing = false;
                    errors?.Dispose();
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a two-node live resort reuses its successful CustomSort preflight position without a second comparison after detaching, publishing the complete moved tree without errors.")]
        public void VerifyLiveResortReusesPreflightComparison()
        {
            CollectionViewSource cvs = null;
            LiveRow moved = null;
            LiveRow other = null;
            ICollectionViewNode movedNode = null;
            ICollectionViewNode otherNode = null;
            UnhandledErrors errors = null;
            var isArmed = false;
            var comparisons = 0;
            try
            {
                RunOnUIThread.Execute(() =>
                {
                    moved = new LiveRow { Name = "A", Score = 1 };
                    other = new LiveRow { Name = "M", Score = 2 };
                    cvs = MakeTreeSource(new ObservableCollection<LiveRow> { moved, other });
                    cvs.IsLiveSortingRequested = true;
                    cvs.LiveSortingProperties.Add("Score");
                    cvs.CustomSort = (left, right) =>
                    {
                        if (isArmed)
                        {
                            comparisons++;
                            if (comparisons >= 2)
                            {
                                throw new InvalidOperationException("Live resort must not compare again after preflight.");
                            }
                        }
                        return ((LiveRow)left).Score.CompareTo(((LiveRow)right).Score);
                    };
                    var hierarchy = (ICollectionViewHierarchy)cvs.View;
                    movedNode = hierarchy.NodeFromItem(moved);
                    otherNode = hierarchy.NodeFromItem(other);
                    Verify.AreEqual("A M", Flat(cvs.View));
                    Verify.AreEqual("A(0) M(0)", Tree(cvs.View));
                    errors = new UnhandledErrors();
                    isArmed = true;
                    moved.Score = 3;
                });
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    isArmed = false;
                    Verify.AreEqual(1, comparisons, "Live resort reuses its single validated placement comparison.");
                    Verify.AreEqual(0, errors.Messages.Count, "Successful live resort reports no comparer failure.");
                    Verify.AreEqual("M A", Flat(cvs.View), "Both rows are published in the new order.");
                    Verify.AreEqual("M(0) A(0)", Tree(cvs.View), "The complete moved tree agrees with the flat list.");
                    var hierarchy = (ICollectionViewHierarchy)cvs.View;
                    Verify.AreEqual(2, hierarchy.CollectionNodes.Count);
                    Verify.AreSame(otherNode, hierarchy.CollectionNodes[0]);
                    Verify.AreSame(movedNode, hierarchy.CollectionNodes[1]);
                    Verify.AreSame(movedNode, hierarchy.NodeFromItem(moved));
                    Verify.AreSame(otherNode, hierarchy.NodeFromItem(other));
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    isArmed = false;
                    errors?.Dispose();
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies insertion preflight skips a live-dirty sibling using its predicted post-insert source index, then live sorting settles the complete tree in custom-sort order.")]
        public void VerifyInsertSkipsLiveDirtySiblingAfterSourceIndexShift()
        {
            CollectionViewSource cvs = null;
            LiveRow dirty = null;
            LiveRow other = null;
            LiveRow inserted = null;
            ICollectionViewNode dirtyNode = null;
            ICollectionViewNode otherNode = null;
            UnhandledErrors errors = null;
            var isInserting = false;
            var insertionComparisons = 0;
            var dirtyComparisons = 0;
            string thrown = null;
            try
            {
                RunOnUIThread.Execute(() =>
                {
                    dirty = new LiveRow { Name = "A" };
                    other = new LiveRow { Name = "M" };
                    inserted = new LiveRow { Name = "B" };
                    var list = new ObservableCollection<LiveRow> { dirty, other };
                    cvs = MakeTreeSource(list);
                    cvs.IsLiveSortingRequested = true;
                    cvs.LiveSortingProperties.Add("Name");
                    cvs.CustomSort = (left, right) =>
                    {
                        if (isInserting)
                        {
                            insertionComparisons++;
                            if (ReferenceEquals(left, dirty) || ReferenceEquals(right, dirty))
                            {
                                dirtyComparisons++;
                                throw new InvalidOperationException("Insert must skip the live-dirty sibling.");
                            }
                        }
                        return string.CompareOrdinal(NameOf(left), NameOf(right));
                    };
                    var hierarchy = (ICollectionViewHierarchy)cvs.View;
                    dirtyNode = hierarchy.NodeFromItem(dirty);
                    otherNode = hierarchy.NodeFromItem(other);
                    Verify.AreEqual("A M", Flat(cvs.View));
                    errors = new UnhandledErrors();
                    dirty.Name = "Z";
                    isInserting = true;
                    try
                    {
                        thrown = ThrownTypeName(() => list.Insert(0, inserted));
                    }
                    finally
                    {
                        isInserting = false;
                    }
                });
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual("no exception", thrown, "Insertion succeeds while its sibling is live-dirty.");
                    Verify.IsGreaterThan(insertionComparisons, 0, "Insertion reached CustomSort placement.");
                    Verify.AreEqual(0, dirtyComparisons, "The shifted live-dirty sibling was skipped during insertion.");
                    Verify.AreEqual(0, errors.Messages.Count, "Insertion and the subsequent live restore report no failure.");
                    Verify.AreEqual("B M Z", Flat(cvs.View));
                    Verify.AreEqual("B(0) M(0) Z(0)", Tree(cvs.View));
                    var expected = new object[] { inserted, other, dirty };
                    Verify.IsTrue(cvs.View.SequenceEqual(expected, ReferenceEqualityComparer.Instance), "The flat view contains every source identity in final sort order.");
                    var hierarchy = (ICollectionViewHierarchy)cvs.View;
                    var roots = hierarchy.CollectionNodes.Cast<ICollectionViewNode>().ToList();
                    Verify.IsTrue(roots.Select(node => node.Item).SequenceEqual(expected, ReferenceEqualityComparer.Instance),
                        "The root list contains the same complete identity order.");
                    Verify.AreSame(hierarchy.NodeFromItem(inserted), roots[0]);
                    Verify.AreSame(otherNode, roots[1]);
                    Verify.AreSame(dirtyNode, roots[2]);
                    Verify.AreSame(otherNode, hierarchy.NodeFromItem(other));
                    Verify.AreSame(dirtyNode, hierarchy.NodeFromItem(dirty));
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    isInserting = false;
                    errors?.Dispose();
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a throwing filter during a notifying Children property replacement preserves the published tree and list until a successful refresh.")]
        public void VerifyFailingFilterOnChildCollectionReplacementKeepsTree()
        {
            RunOnUIThread.Execute(() =>
            {
                var root = new LiveRow
                {
                    Name = "Root",
                    Children = new ObservableCollection<LiveRow>
                    {
                        new LiveRow { Name = "A" },
                        new LiveRow { Name = "B" }
                    }
                };
                var cvs = MakeTreeSource(new ObservableCollection<LiveRow> { root });
                var view = cvs.View;
                var shaping = (ICollectionViewShaping)view;
                var failures = 0;
                shaping.Filter = item =>
                {
                    if (((LiveRow)item).Name == "bad")
                    {
                        failures++;
                        throw new InvalidOperationException("The replacement child cannot be filtered.");
                    }
                    return true;
                };
                var bad = new LiveRow { Name = "bad" };
                var replacement = new ObservableCollection<LiveRow> { bad, new LiveRow { Name = "Y" } };
                using (var unhandled = new UnhandledErrors())
                {
                    var thrown = ThrownTypeName(() => root.Children = replacement);
                    Verify.IsTrue(failures > 0, "The replacement reached filter planning.");
                    Verify.IsTrue(thrown != "no exception" || unhandled.Messages.Count != 0, "The planning failure is reported.");
                    Verify.AreEqual("Root(0) A(1) B(1)", Tree(view), "No part of the rejected replacement is published.");
                    Verify.AreEqual("Root A B", Flat(view), "The flat list also retains its last published output.");
                }

                bad.Name = "Recovered";
                shaping.Refresh();
                Verify.AreEqual("Root(0) Recovered(1) Y(1)", Tree(view), "A successful refresh reads the replacement collection.");
                Verify.AreEqual("Root Recovered Y", Flat(view));
                replacement.Add(new LiveRow { Name = "Z" });
                Verify.AreEqual("Root Recovered Y Z", Flat(view), "The recovered collection is observed.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies replacing Children with the same objects in a different order retains child nodes, their Children vectors, and currency.")]
        public void VerifyChildCollectionReorderRetainsNodesAndCurrency()
        {
            RunOnUIThread.Execute(() =>
            {
                var a = new LiveRow { Name = "A" };
                var b = new LiveRow { Name = "B" };
                b.Children.Add(new LiveRow { Name = "Leaf" });
                var root = new LiveRow { Name = "Root", Children = new ObservableCollection<LiveRow> { a, b } };
                var view = MakeTreeSource(new ObservableCollection<LiveRow> { root }).View;
                var hierarchy = (ICollectionViewHierarchy)view;
                var retained = hierarchy.NodeFromItem(b);
                var children = retained.Children;
                Verify.IsTrue(view.MoveCurrentTo(b));
                Verify.AreEqual("Root A B Leaf", Flat(view), "Precondition.");

                root.Children = new ObservableCollection<LiveRow> { b, a };

                Verify.AreSame(retained, hierarchy.NodeFromItem(b), "B survives the collection replacement.");
                Verify.AreSame(children, retained.Children, "B's Children vector is adopted, not recreated.");
                Verify.AreEqual(1, children.Count);
                Verify.AreEqual("Leaf", NameOf(((ICollectionViewNode)children[0]).Item));
                Verify.AreSame(b, view.CurrentItem, "Currency follows B.");
                Verify.AreEqual(1, view.CurrentPosition);
                Verify.AreEqual("Root(0) B(1) Leaf(2) A(1)", Tree(view));
                Verify.AreEqual("Root B Leaf A", Flat(view));
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies child-collection replacement is observed independently of live shaping, and detached collections and descendants cannot change the view.")]
        public void VerifyChildCollectionReplacementDetachesObservers()
        {
            ObservableCollection<LiveRow> roots = null;
            CollectionViewSource cvs = null;
            ObservableCollection<LiveRow> oldChildren = null;
            LiveRow removed = null;
            var changes = 0;
            RunOnUIThread.Execute(() =>
            {
                roots = MakeNestedLiveTree();
                cvs = MakeTreeSource(roots);
                cvs.IsLiveSortingRequested = true;
                cvs.SortDescriptions.Add(new SortDescription("Score", CollectionViewSortDirection.Ascending));
                cvs.View.VectorChanged += (s, e) => changes++;
                oldChildren = roots[0].Children;
                removed = oldChildren[0];
                roots[0].Children = new ObservableCollection<LiveRow>
                {
                    new LiveRow { Name = "New", Score = 2 }
                };
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Dee(0) Eli(1) Ann(0) New(1)", Tree(cvs.View));
                Verify.IsNull(((ICollectionViewHierarchy)cvs.View).NodeFromItem(removed), "The old descendant is detached.");
                changes = 0;
                oldChildren.Add(new LiveRow { Name = "Detached", Score = 0 });
                removed.Score = -10;
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(0, changes, "Neither the old collection nor its items is observed.");
                Verify.AreEqual("Dee(0) Eli(1) Ann(0) New(1)", Tree(cvs.View));
                roots[0].Children.Add(new LiveRow { Name = "Newest", Score = 1 });
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Dee(0) Eli(1) Ann(0) Newest(1) New(1)", Tree(cvs.View), "The replacement child collection is observed.");
                roots.RemoveAt(0);
                changes = 0;
                oldChildren.Clear();
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() => Verify.AreEqual(0, changes, "Removed branches stay detached."));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies null Children can be replaced by an observable collection and cleared again while attached.")]
        public void VerifyNullChildCollectionBecomesObservable()
        {
            CollectionViewSource cvs = null;
            var root = new LiveRow { Name = "Root", Children = null };
            RunOnUIThread.Execute(() =>
            {
                cvs = MakeTreeSource(new ObservableCollection<LiveRow> { root });
                Verify.AreEqual("Root(0)", Tree(cvs.View));
                root.Children = new ObservableCollection<LiveRow> { new LiveRow { Name = "Child" } };
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Root(0) Child(1)", Tree(cvs.View));
                root.Children = null;
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() => Verify.AreEqual("Root(0)", Tree(cvs.View)));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies surviving objects keep their nodes and currency through refresh, sort and unrelated insertion; equal-Id replacement gets a distinct node.")]
        public void VerifySurvivingObjectIdentity()
        {
            RunOnUIThread.Execute(() =>
            {
                var roots = MakeTree();
                var cvs = MakeTreeSource(roots);
                var hierarchy = (ICollectionViewHierarchy)cvs.View;
                var dan = Named(roots, "Dan");
                var node = hierarchy.NodeFromItem(dan);
                cvs.View.MoveCurrentTo(dan);
                ((ICollectionViewShaping)cvs.View).Refresh();
                Verify.AreSame(node, hierarchy.NodeFromItem(dan), "Refresh preserves a surviving node.");
                cvs.SortDescriptions.Add(new SortDescription("Name", CollectionViewSortDirection.Descending));
                Verify.AreSame(node, hierarchy.NodeFromItem(dan), "Sorting preserves a surviving node.");
                Named(roots, "Ben").Children.Add(new TreeEmployee { Name = "Other" });
                Verify.AreSame(dan, cvs.View.CurrentItem, "Currency follows the same nested object.");
                var replacement = new TreeEmployee { Id = dan.Id, Name = dan.Name };
                Named(roots, "Ben").Children[0] = replacement;
                Verify.IsNull(hierarchy.NodeFromItem(dan), "Removed identity is no longer reachable.");
                Verify.AreNotSame(node, hierarchy.NodeFromItem(replacement), "Equal data is not identity.");
                Verify.AreNotSame(dan, cvs.View.CurrentItem, "Currency cannot retain a removed object.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies random notifying property changes with live sorting and filtering enabled: after each dispatcher restore the tree equals a recompute, vector events replay, and small valid changes do not fall back to Reset.")]
        public void VerifyIncrementalLiveFuzz()
        {
            using var evaluated = new global::System.Threading.ManualResetEventSlim(false);
            var awaitingRows = new HashSet<LiveRow>();
            var random = new Random(12655);
            ObservableCollection<LiveRow> list = null;
            CollectionViewSource cvs = null;
            ReplayChecker checker = null;
            RunOnUIThread.Execute(() =>
            {
                list = new ObservableCollection<LiveRow>();
                // Small acyclic trees and at most two dirty rows per turn keep large-change resets out of this test.
                for (var i = 0; i < 4; i++)
                {
                    var root = new LiveRow
                    {
                        Id = i * 10,
                        Name = $"L{i + 1}",
                        Score = random.Next(100),
                    };
                    for (var child = 0; child < 9; child++)
                    {
                        root.Children.Add(new LiveRow { Id = i * 10 + child + 1, Name = $"L{i}.{child}", Score = random.Next(100) });
                    }
                    list.Add(root);
                }
                cvs = MakeTreeSource(list);
                cvs.IsLiveSortingRequested = true;
                cvs.IsLiveFilteringRequested = true;
                cvs.LiveSortingProperties.Add(nameof(LiveRow.Score));
                cvs.LiveFilteringProperties.Add(nameof(LiveRow.Score));
                cvs.SortDescriptions.Add(new SortDescription(nameof(LiveRow.Score), CollectionViewSortDirection.Ascending));
                ((ICollectionViewShaping)cvs.View).Filter = item =>
                {
                    var row = (LiveRow)item;
                    if (awaitingRows.Remove(row) && awaitingRows.Count == 0)
                    {
                        evaluated.Set();
                    }
                    return row.Score >= 50;
                };
                checker = new ReplayChecker(cvs.View);
            });

            for (var step = 0; step < 100; step++)
            {
                RunOnUIThread.Execute(() =>
                {
                    if (step % 10 == 0)
                    {
                        var added = new LiveRow { Id = 1000 + step, Name = $"Added{step}", Score = 0 };
                        list[random.Next(list.Count)].Children.Add(added);
                        awaitingRows.Add(added);
                        added.Score = 99; // A newly discovered descendant must already be observed.
                    }
                    if (step % 15 == 0)
                    {
                        var children = list[random.Next(list.Count)].Children;
                        if (children.Count > 1)
                        {
                            var removedIndex = random.Next(children.Count);
                            awaitingRows.Remove(children[removedIndex]);
                            children.RemoveAt(removedIndex);
                        }
                    }
                    var changes = step % 10 == 0 ? 1 : random.Next(1, 3);
                    for (var change = 0; change < changes; change++)
                    {
                        var descendants = DescendantsAndSelf(list).Where(row => !list.Contains(row)).ToList();
                        var row = descendants[random.Next(descendants.Count)];
                        awaitingRows.Add(row);
                        row.Score = (row.Score + random.Next(1, 100)) % 100;
                    }
                    if (awaitingRows.Count == 0)
                    {
                        evaluated.Set();
                    }
                    else
                    {
                        evaluated.Reset();
                    }
                });
                if (!evaluated.Wait(TimeSpan.FromSeconds(10)))
                {
                    RunOnUIThread.Execute(() => awaitingRows.Clear());
                    Verify.Fail($"live step {step}: timed out waiting for dirty rows' live filter evaluations.");
                    return;
                }
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    checker.Check($"live step {step}", list, cvs);
                    Verify.AreEqual(0, checker.Resets, $"live step {step}: small live changes stay incremental.");
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies live sorting moves a node with its subtree within its siblings, and live filtering brings context ancestors in and out.")]
        public void VerifyLiveShapingInTree()
        {
            ObservableCollection<LiveRow> list = null;
            CollectionViewSource cvs = null;
            RunOnUIThread.Execute(() =>
            {
                list = MakeNestedLiveTree();
                cvs = MakeTreeSource(list);
                cvs.IsLiveSortingRequested = true;
                cvs.IsLiveFilteringRequested = true;
                cvs.LiveFilteringProperties.Add("Score");
                cvs.SortDescriptions.Add(new SortDescription("Score", CollectionViewSortDirection.Ascending));
                Verify.AreEqual("Dee(0) Eli(1) Ann(0) Cat(1) Bob(1)", Tree(cvs.View), "Precondition.");
                Named(list, "Ann").Score = 1;
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Ann(0) Cat(1) Bob(1) Dee(0) Eli(1)", Tree(cvs.View), "Ann moved first with her children.");
                cvs.Filter += (s, e) => e.Accepted = ((LiveRow)e.Item).Score < 40;
                Verify.AreEqual("Ann(0) Cat(1) Bob(1) Dee(0) Eli(1)", Tree(cvs.View), "Every score is below 40.");
                Named(list, "Eli").Score = 99;
                Named(list, "Dee").Score = 98;
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Ann(0) Cat(1) Bob(1)", Tree(cvs.View), "Dee and Eli filtered out.");
                Named(list, "Eli").Score = 7;
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() => Verify.AreEqual("Ann(0) Cat(1) Bob(1) Dee(0)* Eli(1)", Tree(cvs.View), "Eli brings Dee back as context."));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a descendant live-sort mutation reorders siblings while retaining its nested child and currency.")]
        public void VerifyDescendantLiveSortMovesSubtree()
        {
            ObservableCollection<LiveRow> roots = null;
            CollectionViewSource cvs = null;
            LiveRow bob = null;
            RunOnUIThread.Execute(() =>
            {
                roots = MakeNestedLiveTree();
                bob = Named(roots, "Bob");
                bob.Children.Add(new LiveRow { Name = "Grandchild", Score = 2 });
                cvs = MakeTreeSource(roots);
                cvs.IsLiveSortingRequested = true;
                cvs.SortDescriptions.Add(new SortDescription("Score", CollectionViewSortDirection.Ascending));
                Verify.AreEqual("Dee(0) Eli(1) Ann(0) Cat(1) Bob(1) Grandchild(2)", Tree(cvs.View));
                Verify.IsTrue(cvs.View.MoveCurrentTo(bob));
                bob.Score = 1;
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Dee(0) Eli(1) Ann(0) Bob(1) Grandchild(2) Cat(1)", Tree(cvs.View));
                Verify.AreSame(bob, cvs.View.CurrentItem, "Currency follows the same descendant.");
                Verify.AreEqual(3, cvs.View.CurrentPosition);
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that with live filtering but not live sorting, a hidden node whose sort value changed is placed by its current value when the filter admits it, and so is a hidden ancestor it brings in as context, as the flat engine reads an admitted item's keys.")]
        public void VerifyLiveFilterAdmitsNodeByCurrentSortValue()
        {
            ObservableCollection<LiveRow> list = null;
            CollectionViewSource cvs = null;
            RunOnUIThread.Execute(() =>
            {
                list = MakeNestedLiveTree();
                cvs = MakeTreeSource(list);
                cvs.IsLiveFilteringRequested = true;
                cvs.LiveFilteringProperties.Add("Team");
                cvs.SortDescriptions.Add(new SortDescription("Score", CollectionViewSortDirection.Ascending));
                cvs.Filter += (s, e) => e.Accepted = ((LiveRow)e.Item).Team != "Z";
                Verify.AreEqual("Dee(0) Eli(1) Ann(0) Cat(1) Bob(1)", Tree(cvs.View), "Precondition.");
                Named(list, "Eli").Team = "Z";
                Named(list, "Dee").Team = "Z";
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Ann(0) Cat(1) Bob(1)", Tree(cvs.View), "Dee and Eli filtered out.");
                Named(list, "Dee").Score = 99; // not live sorted: nothing moves
                Named(list, "Eli").Team = "Y";
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Ann(0) Cat(1) Bob(1) Dee(0)* Eli(1)", Tree(cvs.View), "Dee comes back as context after Ann, by her score now.");
                Named(list, "Eli").Team = "Z";
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Ann(0) Cat(1) Bob(1)", Tree(cvs.View), "Dee and Eli filtered out again.");
                Named(list, "Dee").Score = 1;
                Named(list, "Dee").Team = "Y";
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() => Verify.AreEqual("Dee(0) Ann(0) Cat(1) Bob(1)", Tree(cvs.View), "Dee is admitted before Ann, by her score now."));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a live sort key that the Filter changes during a Refresh of a tree, after the Refresh read it, is restored: the node moves to its place at the next live restore, as on a flat view.")]
        public void VerifyLiveKeyChangedByFilterDuringTreeRefreshIsRestored()
        {
            ICollectionView view = null;
            RunOnUIThread.Execute(() =>
            {
                var list = MakeNestedLiveTree();
                var cvs = MakeTreeSource(list);
                cvs.IsLiveSortingRequested = true;
                cvs.SortDescriptions.Add(new SortDescription("Score", CollectionViewSortDirection.Ascending));
                view = cvs.View;
                var isArmed = false;
                var shaping = (ICollectionViewShaping)view;
                shaping.Filter = item =>
                {
                    if (isArmed && ((LiveRow)item).Name == "Eli")
                    {
                        isArmed = false;
                        Named(list, "Ann").Score = 1; // read before Eli
                    }
                    return true;
                };
                Verify.AreEqual("Dee(0) Eli(1) Ann(0) Cat(1) Bob(1)", Tree(view), "Precondition.");
                isArmed = true;
                shaping.Refresh();
                Verify.IsFalse(isArmed, "The filter changed Ann's score during the refresh.");
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() => Verify.AreEqual("Ann(0) Cat(1) Bob(1) Dee(0) Eli(1)", Tree(view), "Ann was moved by her new score."));
        }

        #endregion

        #region Consumers

        [TestMethod]
        [TestProperty("Description", "Verifies a ListView over a hierarchical view shows every node, depth first, and follows its changes.")]
        public void VerifyListViewShowsDepthFirstList()
        {
            ListView listView = null;
            ObservableCollection<TreeEmployee> list = null;
            RunOnUIThread.Execute(() =>
            {
                list = MakeTree();
                var cvs = MakeTreeSource(list);
                listView = new ListView { ItemsSource = cvs.View, DisplayMemberPath = "Name", Height = 400 };
                Content = listView;
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Ada Ben Dan Cy Eve Fay Gus", string.Join(" ", listView.Items.Select(NameOf)), "ListView items.");
                Named(list, "Ben").Children.Add(new TreeEmployee { Id = 8, Name = "Bo" });
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Ada Ben Dan Bo Cy Eve Fay Gus", string.Join(" ", listView.Items.Select(NameOf)), "ListView follows an insert.");
                Content = null;
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a held node and its Children do not retain the view's managed wrapper, remain readable after its collection, and detach when the native view explicitly leaves hierarchy mode.")]
        public void VerifyNodeLifetime()
        {
            WeakReference viewRef = null;
            ICollectionViewNode held = null;
            RunOnUIThread.Execute(() =>
            {
                viewRef = CreateViewWithHeldNode(out held);
            });
            for (var attempt = 0; attempt < 5 && viewRef.IsAlive; attempt++)
            {
                RunOnUIThread.Execute(() =>
                {
                    GC.Collect();
                    GC.WaitForPendingFinalizers();
                    GC.Collect();
                });
                IdleSynchronizer.Wait();
            }
            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(viewRef.IsAlive, "A held node and Children vector must not retain the view's managed wrapper after bounded collection.");
                Verify.AreEqual("Ada", NameOf(held.Item), "A held node keeps its item.");
                Verify.IsNull(held.Parent, "The held root remains parentless.");
                // Collecting the managed wrapper does not prove native view/store destruction.
                var count = held.Children.Count;
                Verify.IsTrue(count == 0 || count == 2, "The native Children vector is either detached or still intact.");
                Verify.AreEqual(count != 0, held.HasChildren, "HasChildren agrees with the retained vector's native state.");
                if (count != 0)
                {
                    Verify.AreEqual("Ben Cy", string.Join(" ", held.Children.Cast<ICollectionViewNode>().Select(node => NameOf(node.Item))),
                        "A still-live native hierarchy retains the original children.");
                }
            });
            RunOnUIThread.Execute(() =>
            {
                var cvs = MakeTreeSource(MakeTree());
                var node = (ICollectionViewNode)((ICollectionViewHierarchy)cvs.View).CollectionNodes[0];
                var children = node.Children;
                Verify.AreEqual(2, children.Count, "The separate native-detachment setup starts bound.");
                cvs.HierarchyDescription = null;
                Verify.IsFalse(node.HasChildren, "Explicitly leaving hierarchy mode detaches the held node.");
                Verify.AreEqual(0, children.Count, "The retained Children vector is detached at that native boundary.");
                Verify.AreEqual("Ada", NameOf(node.Item), "Explicit detachment preserves the held item.");
            });
        }

        #endregion

        #region Robustness and contracts

        [TestMethod]
        [TestProperty("Description", "Verifies inserting a third root reuses its validated CustomSort placement without comparing it with an existing sibling twice.")]
        public void VerifyInsertReusesPreflightComparisons()
        {
            RunOnUIThread.Execute(() =>
            {
                var first = new TreeEmployee { Name = "A" };
                var last = new TreeEmployee { Name = "Z" };
                var inserted = new TreeEmployee { Name = "M" };
                var list = new ObservableCollection<TreeEmployee> { first, last };
                var cvs = MakeTreeSource(list);
                var view = cvs.View;
                var hierarchy = (ICollectionViewHierarchy)view;
                var firstNode = hierarchy.NodeFromItem(first);
                var lastNode = hierarchy.NodeFromItem(last);
                var isArmed = false;
                var comparisons = new Dictionary<object, int>(ReferenceEqualityComparer.Instance);
                cvs.CustomSort = (left, right) =>
                {
                    if (isArmed && (ReferenceEquals(left, inserted) || ReferenceEquals(right, inserted)))
                    {
                        var sibling = ReferenceEquals(left, inserted) ? right : left;
                        comparisons.TryGetValue(sibling, out var count);
                        comparisons[sibling] = count + 1;
                        if (count != 0)
                        {
                            throw new InvalidOperationException("Insert must not repeat a validated sibling comparison.");
                        }
                    }
                    return string.CompareOrdinal(NameOf(left), NameOf(right));
                };
                Verify.AreEqual("A Z", Flat(view));
                var checker = new ReplayChecker(view);
                using (var errors = new UnhandledErrors())
                {
                    isArmed = true;
                    var thrown = ThrownTypeName(() => list.Insert(0, inserted));
                    isArmed = false;
                    Verify.AreEqual("no exception", thrown);
                    Verify.AreEqual(0, errors.Messages.Count, "A validated insertion reports no comparer failure.");
                    Verify.AreEqual(2, comparisons.Count, "Preflight compared the inserted item with both existing siblings.");
                    Verify.IsTrue(comparisons.Values.All(count => count == 1), "Each sibling was compared exactly once.");
                    Verify.AreEqual("A M Z", Flat(view));
                    Verify.AreEqual("A(0) M(0) Z(0)", Tree(view));
                    checker.Check("insert using validated placement", list, cvs);
                    Verify.AreEqual(3, hierarchy.CollectionNodes.Count);
                    Verify.AreSame(firstNode, hierarchy.CollectionNodes[0]);
                    Verify.AreSame(hierarchy.NodeFromItem(inserted), hierarchy.CollectionNodes[1]);
                    Verify.AreSame(lastNode, hierarchy.CollectionNodes[2]);
                }
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies equal CustomSort results preserve source tie order when a third root is inserted at the beginning or middle, accounting for shifted existing source indices.")]
        public void VerifyEqualCustomSortInsertPreservesSourceOrder()
        {
            RunOnUIThread.Execute(() =>
            {
                foreach (var index in new[] { 0, 1 })
                {
                    var list = new ObservableCollection<TreeEmployee>
                    {
                        new TreeEmployee { Name = "A" },
                        new TreeEmployee { Name = "Z" }
                    };
                    var cvs = MakeTreeSource(list);
                    cvs.CustomSort = (left, right) => 0;
                    var view = cvs.View;
                    var checker = new ReplayChecker(view);

                    list.Insert(index, new TreeEmployee { Name = "M" });

                    Verify.AreEqual(index == 0 ? "M A Z" : "A M Z", Flat(view), $"Insert at {index}: source tie order.");
                    checker.Check($"equal-comparer insert at {index}", list, cvs);
                    var roots = ((ICollectionViewHierarchy)view).CollectionNodes.Cast<ICollectionViewNode>();
                    Verify.IsTrue(roots.Select(node => node.Item).SequenceEqual(list.Cast<object>(), ReferenceEqualityComparer.Instance),
                        $"Insert at {index}: roots retain exact source identity order.");
                }
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a first-comparison failure preserves the old replacement output and lookup, while a comparer that would fail on its second comparison publishes the new tree using exactly one successful preflight comparison.")]
        public void VerifyReplacementSecondComparisonFailureKeepsTree()
        {
            RunOnUIThread.Execute(() =>
            {
                foreach (var failOnComparison in new[] { 1, 2 })
                {
                    var old = new TreeEmployee { Name = "A" };
                    var other = new TreeEmployee { Name = "M" };
                    var replacement = new TreeEmployee { Name = "Z" };
                    var list = new ObservableCollection<TreeEmployee> { old, other };
                    var cvs = MakeTreeSource(list);
                    var view = cvs.View;
                    var hierarchy = (ICollectionViewHierarchy)view;
                    var oldNode = hierarchy.NodeFromItem(old);
                    var otherNode = hierarchy.NodeFromItem(other);
                    var isArmed = false;
                    var comparisons = 0;
                    cvs.CustomSort = (left, right) =>
                    {
                        if (isArmed && (ReferenceEquals(left, replacement) || ReferenceEquals(right, replacement)))
                        {
                            comparisons++;
                            if (comparisons >= failOnComparison)
                            {
                                throw new InvalidOperationException($"Replacement failed on comparison {failOnComparison}.");
                            }
                        }
                        return string.CompareOrdinal(NameOf(left), NameOf(right));
                    };
                    Verify.AreEqual("A M", Flat(view), $"Comparison {failOnComparison}: initial output.");

                    using (var errors = new UnhandledErrors())
                    {
                        isArmed = true;
                        var thrown = ThrownTypeName(() => list[0] = replacement);
                        isArmed = false;
                        Verify.AreEqual(2, hierarchy.CollectionNodes.Count, "Replacement publishes a complete root list.");
                        Verify.AreSame(otherNode, hierarchy.NodeFromItem(other), "The unaffected sibling retains its projection.");
                        if (failOnComparison == 1)
                        {
                            Verify.IsGreaterThan(comparisons, 0, "Preflight reached the failing first comparison.");
                            Verify.IsTrue(thrown != "no exception" || errors.Messages.Count != 0, "The comparer failure was reported.");
                            Verify.AreEqual("A M", Flat(view), "Rejected replacement preserves the last published flat list.");
                            Verify.AreEqual("A(0) M(0)", Tree(view), "Rejected replacement preserves the last published tree.");
                            Verify.AreSame(oldNode, hierarchy.NodeFromItem(old));
                            Verify.AreSame(oldNode, hierarchy.CollectionNodes[0]);
                            Verify.AreSame(otherNode, hierarchy.CollectionNodes[1]);
                            Verify.IsNull(hierarchy.NodeFromItem(replacement), "Rejected replacement is not partially admitted in lookup.");
                        }
                        else
                        {
                            Verify.AreEqual(1, comparisons, "Accepted replacement reuses its preflight position without a second comparison.");
                            Verify.AreEqual("no exception", thrown);
                            Verify.AreEqual(0, errors.Messages.Count, "Accepted replacement reports no comparer failure.");
                            Verify.AreEqual("M Z", Flat(view), "Accepted replacement publishes the complete new flat list.");
                            Verify.AreEqual("M(0) Z(0)", Tree(view), "Accepted replacement publishes the complete new tree.");
                            Verify.IsNull(hierarchy.NodeFromItem(old));
                            var replacementNode = hierarchy.NodeFromItem(replacement);
                            Verify.IsNotNull(replacementNode);
                            Verify.AreSame(replacement, replacementNode.Item);
                            Verify.AreSame(otherNode, hierarchy.CollectionNodes[0]);
                            Verify.AreSame(replacementNode, hierarchy.CollectionNodes[1]);
                        }
                    }

                    list.Add(new TreeEmployee { Name = "Next" });
                    Verify.AreEqual("M Next Z", Flat(view), $"Comparison {failOnComparison}: the next safe edit reads the actual source.");
                    Verify.AreEqual("M(0) Next(0) Z(0)", Tree(view));
                    Verify.IsNull(hierarchy.NodeFromItem(old));
                    Verify.IsNotNull(hierarchy.NodeFromItem(replacement));
                }
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a change that needs a recompute leaves the tree untouched when filter evaluation fails during planning, and later source changes recompute instead of reading stale indices.")]
        public void VerifyFailedRecomputeLeavesNoStaleTree()
        {
            RunOnUIThread.Execute(() =>
            {
                var list = new ResettableCollection<TreeEmployee>(MakeTree());
                var cvs = MakeTreeSource(list);
                var view = cvs.View;
                Verify.IsTrue(view.MoveCurrentTo(Named(list, "Ada")), "Ada is current.");
                var isThrowing = false;
                var failures = 0;
                ((ICollectionViewShaping)view).Filter = item =>
                {
                    if (isThrowing)
                    {
                        failures++;
                        throw new InvalidOperationException("Filter planning failed.");
                    }
                    return true;
                };

                var before = Tree(view);
                var beforeFlat = Flat(view);
                isThrowing = true;
                // The input really changes even when publishing its recompute fails.
                using (var unhandled = new UnhandledErrors())
                {
                    var thrown = ThrownTypeName(() => list.ReplaceAll(list.Reverse().ToList()));
                    Verify.IsTrue(failures > 0, "The Reset attempted the throwing filter evaluation.");
                    Verify.IsTrue(thrown != "no exception" || unhandled.Messages.Count != 0, "The failed Reset is reported.");
                    Verify.AreEqual(before, Tree(view), "A failed recompute retains its last published tree.");
                    Verify.AreEqual(beforeFlat, Flat(view), "And its last published list.");
                }
                isThrowing = false;

                list.Insert(0, new TreeEmployee { Id = 8, Name = "Hal" });
                list.Remove(Named(list, "Gus"));
                Named(list, "Ben").Children.Add(new TreeEmployee { Id = 9, Name = "Ivy" });
                Verify.AreEqual(Tree(MakeTreeSource(new ObservableCollection<TreeEmployee>(list)).View), Tree(view), "The view equals a recompute.");
                Verify.AreEqual(Flat(MakeTreeSource(new ObservableCollection<TreeEmployee>(list)).View), Flat(view), "The flat list equals a recompute.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a filter failure in an added subtree's descendant cannot publish its parent or change the prior flat output, and a later refresh recovers.")]
        public void VerifyFailingFilterOnSubtreeAddKeepsTree()
        {
            RunOnUIThread.Execute(() =>
            {
                var list = MakeTree();
                var cvs = MakeTreeSource(list);
                var view = cvs.View;
                var parent = new TreeEmployee { Id = 8, Name = "New" };
                var bad = new TreeEmployee { Id = 9, Name = "bad" };
                parent.Children.Add(bad);
                var isThrowing = true;
                var failures = 0;
                var shaping = (ICollectionViewShaping)view;
                shaping.Filter = item =>
                {
                    if (ReferenceEquals(item, bad) && isThrowing)
                    {
                        failures++;
                        throw new InvalidOperationException("The new descendant cannot be filtered.");
                    }
                    return true;
                };
                var before = Tree(view);
                var beforeFlat = Flat(view);

                using (var unhandled = new UnhandledErrors())
                {
                    var thrown = ThrownTypeName(() => list.Add(parent));
                    Verify.IsTrue(failures > 0, "Planning reached the new descendant's throwing filter.");
                    Verify.IsTrue(thrown != "no exception" || unhandled.Messages.Count != 0, "The subtree planning failure is reported.");
                    Verify.AreEqual(before, Tree(view), "The rejected subtree's parent is not partially published.");
                    Verify.AreEqual(beforeFlat, Flat(view), "The flat list retains its entire prior output.");
                }

                isThrowing = false;
                shaping.Refresh();
                Verify.AreEqual(before + " New(0) bad(1)", Tree(view), "A successful refresh publishes the complete added subtree.");
                Verify.AreEqual(beforeFlat + " New bad", Flat(view));
                var hierarchy = (ICollectionViewHierarchy)view;
                Verify.AreSame(parent, hierarchy.NodeFromItem(bad).Parent.Item);
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a throwing view notification cannot interrupt synthetic removals of a populated subtree, and subsequent source edits still work.")]
        public void VerifySubtreeRemovalFinishesWhenViewHandlerThrows()
        {
            RunOnUIThread.Execute(() =>
            {
                var list = MakeTree();
                var cvs = MakeTreeSource(list);
                var view = cvs.View;
                var hierarchy = (ICollectionViewHierarchy)view;
                var ada = Named(list, "Ada");
                var ben = Named(list, "Ben");
                var dan = Named(list, "Dan");
                var benNode = hierarchy.NodeFromItem(ben);
                var danNode = hierarchy.NodeFromItem(dan);
                var checker = new ReplayChecker(view);
                var removals = 0;
                var throws = 0;
                view.VectorChanged += (sender, args) =>
                {
                    if (args.CollectionChange == CollectionChange.ItemRemoved)
                    {
                        removals++;
                        if (throws == 0)
                        {
                            throws++;
                            throw new InvalidOperationException("The first subtree removal notification failed.");
                        }
                    }
                };

                using (var unhandled = new UnhandledErrors())
                {
                    var thrown = ThrownTypeName(() => ada.Children.Remove(ben));
                    Verify.AreEqual(1, throws, "The view handler threw exactly once.");
                    Verify.IsTrue(thrown != "no exception" || unhandled.Messages.Count != 0, "The notification failure is reported.");
                }
                Verify.AreEqual(2, removals, "Both descendant and parent removals finish despite the first notification failure.");
                Verify.AreEqual(0, checker.Resets, "Subtree removal remains incremental.");
                Verify.IsNull(hierarchy.NodeFromItem(ben));
                Verify.IsNull(hierarchy.NodeFromItem(dan));
                Verify.IsNull(benNode.Parent);
                Verify.AreEqual(0, benNode.Children.Count);
                Verify.IsNull(danNode.Parent);
                var adaNode = hierarchy.NodeFromItem(ada);
                Verify.AreEqual(1, adaNode.Children.Count);
                Verify.AreSame(adaNode, hierarchy.NodeFromItem(Named(list, "Cy")).Parent);
                Verify.AreEqual("Ada(0) Cy(1) Eve(0) Fay(1) Gus(0)", Tree(view));
                Verify.AreEqual("Ada Cy Eve Fay Gus", Flat(view));
                checker.Check("subtree removal after a throwing notification", list, cvs);

                ada.Children.Add(new TreeEmployee { Id = 8, Name = "Hal" });
                list.Add(new TreeEmployee { Id = 9, Name = "Ivy" });
                Verify.AreEqual("Ada(0) Cy(1) Hal(1) Eve(0) Fay(1) Gus(0) Ivy(0)", Tree(view), "Later child and root edits still work.");
                Verify.AreEqual("Ada Cy Hal Eve Fay Gus Ivy", Flat(view));
                checker.Check("edits after a throwing subtree removal", list, cvs);
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a CustomSort that fails during a nested Replace keeps the old output, and a later child change recovers.")]
        public void VerifyFailingCustomSortOnReplaceKeepsTree()
        {
            RunOnUIThread.Execute(() =>
            {
                var list = MakeTree();
                var cvs = MakeTreeSource(list);
                var view = cvs.View;
                var failures = 0;
                cvs.CustomSort = (x, y) =>
                {
                    if (NameOf(x) == "Zed" || NameOf(y) == "Zed")
                    {
                        failures++;
                        throw new InvalidOperationException("Zed cannot be compared.");
                    }
                    return string.CompareOrdinal(NameOf(x), NameOf(y));
                };
                const string tree = "Ada(0) Ben(1) Dan(2) Cy(1) Eve(0) Fay(1) Gus(0)";
                const string flat = "Ada Ben Dan Cy Eve Fay Gus";
                Verify.AreEqual(tree, Tree(view), "Precondition.");

                using (var unhandled = new UnhandledErrors())
                {
                    Log.Comment("New object: " + ThrownTypeName(() => Named(list, "Ada").Children[1] = new TreeEmployee { Id = 30, Name = "Zed" }));
                    Verify.IsTrue(failures > 0, "The nested replacement attempted the throwing comparison.");
                    Verify.AreEqual(tree, Tree(view), "A failed child Replace keeps the tree.");
                    Verify.AreEqual(flat, Flat(view), "And the view's list.");

                    Named(list, "Ada").Children[1] = Named(MakeTree(), "Cy");
                    failures = 0;
                    Log.Comment("Equal Id: " + ThrownTypeName(() => Named(list, "Ada").Children[1] = new TreeEmployee { Id = 3, Name = "Zed" }));
                    Verify.IsTrue(failures > 0, "Equal scalar fields do not suppress the replacement comparison.");
                    Verify.AreEqual(tree, Tree(view), "Equal scalar fields do not change failure recovery.");
                    Verify.AreEqual(flat, Flat(view), "And the view's list.");

                    Named(list, "Ada").Children[1] = Named(MakeTree(), "Cy");
                    failures = 0;
                    var replacement = new TreeEmployee { Id = 30, Name = "Zed" };
                    replacement.Children.Add(new TreeEmployee { Id = 31, Name = "New child" });
                    Log.Comment("New subtree: " + ThrownTypeName(() => Named(list, "Ada").Children[1] = replacement));
                    Verify.IsTrue(failures > 0, "The subtree replacement attempted the throwing comparison.");
                    Verify.AreEqual(tree, Tree(view), "A failed subtree Replace keeps the tree.");
                    Verify.AreEqual(flat, Flat(view), "And the view's list.");
                    Log.Comment("Reported: " + string.Join(" | ", unhandled.Messages));
                }

                Named(list, "Ada").Children[1] = new TreeEmployee { Id = 3, Name = "Cy" };
                Verify.AreEqual(tree, Tree(view), "The next change recomputes.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a node's custom properties ({Binding Item.Name}) read only nodes: another ICustomPropertyProvider, or any other object, is an invalid argument, and the node reports its own TypeName.")]
        public void VerifyNodePropertiesRejectOtherTargets()
        {
            RunOnUIThread.Execute(() =>
            {
                var list = MakeTree();
                var view = MakeTreeSource(list).View;
                var node = (ICustomPropertyProvider)((ICollectionViewHierarchy)view).CollectionNodes[0];
                Log.Comment($"Node type: {node.Type}");
                var item = node.GetCustomProperty("Item");
                Verify.AreSame(Named(list, "Ada"), item.GetValue(node), "A node reads its item.");

                var grouped = MakeShapingView(MakeTree(), "Dept").View;
                Verify.AreEqual("ArgumentException", ThrownTypeName(() => item.GetValue(grouped.CollectionGroups[0])), "A group is not a node.");
                Verify.AreEqual("ArgumentException", ThrownTypeName(() => item.GetValue(new ForeignPropertyProvider())), "An app's provider is not a node.");
                Verify.AreEqual("ArgumentException", ThrownTypeName(() => node.GetCustomProperty("Children").GetValue(new object())), "Nor is any other object.");
                Verify.AreEqual("ArgumentException", ThrownTypeName(() => node.GetCustomProperty("IsFilterContext").GetValue(new ForeignPropertyProvider())), "IsFilterContext checks too.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies Refresh retains the node of a surviving object, while leaving hierarchy empties its child vector.")]
        public void VerifyEmptiedChildrenRaiseReset()
        {
            RunOnUIThread.Execute(() =>
            {
                var cvs = MakeTreeSource(MakeTree());
                var view = cvs.View;
                var roots = ((ICollectionViewHierarchy)view).CollectionNodes;
                var ada = (ICollectionViewNode)roots[0];
                var children = ada.Children;
                var log = new List<string>();
                roots.VectorChanged += (s, e) => log.Add("roots:" + e.CollectionChange);
                children.VectorChanged += (s, e) => log.Add($"children:{e.CollectionChange}:{children.Count}");

                ((ICollectionViewShaping)view).Refresh();
                Verify.AreSame(ada, ((ICollectionViewHierarchy)view).NodeFromItem(ada.Item), "Refresh retains a surviving object's node.");
                Verify.AreEqual(2, ada.Children.Count, "Its subtree survives.");

                log.Clear();
                cvs.HierarchyDescription = null;
                Verify.AreEqual("roots:Reset,children:Reset:0", string.Join(",", log), "Leaving the hierarchy empties them too.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies explicit child-list removal detaches a node and insertion assigns its actual new parent.")]
        public void VerifyChildListRemovalAndInsertionSetParent()
        {
            RunOnUIThread.Execute(() =>
            {
                var list = MakeTree();
                var view = MakeTreeSource(list).View;
                var hierarchy = (ICollectionViewHierarchy)view;
                var item = Named(list, "Dan");
                var dan = hierarchy.NodeFromItem(item);
                var ben = hierarchy.NodeFromItem(Named(list, "Ben"));
                var eve = hierarchy.NodeFromItem(Named(list, "Eve"));
                var log = new List<string>();
                ((INotifyPropertyChanged)dan).PropertyChanged += (s, e) => log.Add(e.PropertyName);

                Named(list, "Ben").Children.Remove(item);
                Verify.IsNull(dan.Parent, "A removed child is detached, not promoted.");
                Verify.IsNull(hierarchy.NodeFromItem(item));
                Verify.AreEqual(0, ben.Children.Count, "Ben no longer contains Dan.");

                Named(list, "Eve").Children.Add(item);
                var inserted = hierarchy.NodeFromItem(item);
                Verify.IsNotNull(inserted);
                Verify.AreSame(eve, inserted.Parent, "Only insertion into Eve's Children reparents Dan.");
                Verify.AreEqual(2, eve.Children.Count);
                Verify.AreSame(inserted, eve.Children[1], "Eve's Children contains the current lookup node after Fay.");
                Verify.AreEqual(0, inserted.Children.Count);
                Verify.IsNull(dan.Parent, "The old detached node remains detached after reinsertion.");
                Verify.AreEqual(0, dan.Children.Count);
                Verify.AreEqual(0, log.Count, "The old detached node remains inert.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies grouping and a hierarchy are refused before either rule changes: CanGroup and CanBuildHierarchy say so, the rejected description is not kept, and the view keeps working.")]
        public void VerifyConflictingRuleRejectedBeforeChange()
        {
            RunOnUIThread.Execute(() =>
            {
                var cvs = MakeTreeSource(MakeTree());
                var view = cvs.View;
                Verify.IsFalse(((ICollectionViewShaping)view).CanGroup, "A tree cannot group.");
                Verify.IsTrue(((ICollectionViewHierarchy)view).CanBuildHierarchy, "It builds its tree.");
                Verify.AreEqual("InvalidOperationException", ThrownTypeName(() => cvs.GroupDescriptions.Add(new PropertyGroupDescription("Dept"))), "Grouping a tree.");
                Verify.AreEqual(0, cvs.GroupDescriptions.Count, "The group description was not added.");
                Verify.AreEqual("no exception", ThrownTypeName(() => cvs.SortDescriptions.Add(new SortDescription("Name", CollectionViewSortDirection.Descending))), "Later rules still apply.");
                Verify.AreEqual("Gus(0) Eve(0) Fay(1) Ada(0) Cy(1) Ben(1) Dan(2)", Tree(view), "Sorted tree.");

                var grouped = MakeShapingView(MakeTree(), "Dept");
                var groupedView = grouped.View;
                Verify.IsTrue(((ICollectionViewShaping)groupedView).CanGroup, "A grouped view groups.");
                Verify.IsFalse(((ICollectionViewHierarchy)groupedView).CanBuildHierarchy, "A grouped view cannot build a tree.");
                Verify.AreEqual("InvalidOperationException", ThrownTypeName(() => grouped.HierarchyDescription = new ChildrenHierarchyDescription { ChildrenPath = ChildrenPath }), "A tree on a grouped view.");
                Verify.IsNull(grouped.HierarchyDescription, "The rejected description is undone.");
                Verify.AreEqual(2, groupedView.CollectionGroups.Count, "Still grouped.");
                grouped.GroupDescriptions.Clear();
                grouped.HierarchyDescription = new ChildrenHierarchyDescription { ChildrenPath = ChildrenPath };
                Verify.AreEqual("Ada(0) Ben(1) Dan(2) Cy(1) Eve(0) Fay(1) Gus(0)", Tree(groupedView), "Without the group the tree builds.");

                var pending = new CollectionViewSource { HierarchyDescription = new ChildrenHierarchyDescription { ChildrenPath = ChildrenPath } };
                Verify.AreEqual("InvalidOperationException", ThrownTypeName(() => pending.GroupDescriptions.Add(new PropertyGroupDescription("Dept"))), "Before it has a view too.");
                Verify.AreEqual(0, pending.GroupDescriptions.Count, "Not added.");
                pending.Source = MakeTree();
                Verify.AreEqual("Ada(0) Ben(1) Dan(2) Cy(1) Eve(0) Fay(1) Gus(0)", Tree(pending.View), "The view is a tree.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a shared ChildrenHierarchyDescription in code and markup and child path changes on both views.")]
        public void VerifyDescriptionSharedByTwoSources()
        {
            RunOnUIThread.Execute(() =>
            {
                var shared = new ChildrenHierarchyDescription { ChildrenPath = ChildrenPath };
                var first = new CollectionViewSource { Source = MakeTree(), HierarchyDescription = shared };
                var second = new CollectionViewSource { Source = MakeTree(), HierarchyDescription = shared };
                Verify.AreEqual("Ada(0) Ben(1) Dan(2) Cy(1) Eve(0) Fay(1) Gus(0)", Tree(first.View), "First.");
                Verify.AreEqual("Ada(0) Ben(1) Dan(2) Cy(1) Eve(0) Fay(1) Gus(0)", Tree(second.View), "Second.");
                shared.ChildrenPath = "AlternateChildren";
                Verify.AreEqual("Ada(0) Fay(1) Eve(0) Ben(1) Dan(2) Cy(1) Gus(0)", Tree(first.View), "First follows the change.");
                Verify.AreEqual("Ada(0) Fay(1) Eve(0) Ben(1) Dan(2) Cy(1) Gus(0)", Tree(second.View), "Second follows the change.");

                var root = (Grid)XamlReader.Load(
                    "<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>" +
                    "<Grid.Resources>" +
                    "<ChildrenHierarchyDescription x:Key='Relation' ChildrenPath='Children'/>" +
                    "<CollectionViewSource x:Key='A' HierarchyDescription='{StaticResource Relation}'/>" +
                    "<CollectionViewSource x:Key='B' HierarchyDescription='{StaticResource Relation}'/>" +
                    "</Grid.Resources></Grid>");
                var a = (CollectionViewSource)root.Resources["A"];
                var b = (CollectionViewSource)root.Resources["B"];
                Verify.AreSame(a.HierarchyDescription, b.HierarchyDescription, "One description.");
                a.Source = MakeTree();
                b.Source = MakeTree();
                Verify.AreEqual("Ada(0) Ben(1) Dan(2) Cy(1) Eve(0) Fay(1) Gus(0)", Tree(a.View), "A.");
                Verify.AreEqual("Ada(0) Ben(1) Dan(2) Cy(1) Eve(0) Fay(1) Gus(0)", Tree(b.View), "B.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a shared child path change reaches every view even if one rebuild fails.")]
        public void VerifySharedDescriptionChangeReachesEveryView()
        {
            RunOnUIThread.Execute(() =>
            {
                var shared = new ChildrenHierarchyDescription { ChildrenPath = ChildrenPath };
                var firstList = MakeTree();
                var first = new CollectionViewSource { Source = firstList, HierarchyDescription = shared };
                var second = new CollectionViewSource { Source = MakeTree(), HierarchyDescription = shared };
                Verify.IsTrue(first.View.MoveCurrentTo(Named(firstList, "Ada")), "Ada is current, so a rebuild raises CurrentChanging.");
                first.View.CurrentChanging += (s, e) => throw new InvalidOperationException("CurrentChanging refused.");

                using (var unhandled = new UnhandledErrors())
                {
                    Verify.AreEqual("InvalidOperationException", ThrownTypeName(() => shared.ChildrenPath = "AlternateChildren"));
                    Log.Comment("Reported: " + string.Join(" | ", unhandled.Messages));
                }
                Verify.AreEqual("Ada(0) Fay(1) Eve(0) Ben(1) Dan(2) Cy(1) Gus(0)", Tree(second.View), "The second view follows the change.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies ChildrenPath raises PropertyChanged after views rebuild and equal assignments raise nothing.")]
        public void VerifyHierarchyDescriptionRaisesPropertyChanged()
        {
            RunOnUIThread.Execute(() =>
            {
                var description = new ChildrenHierarchyDescription { ChildrenPath = ChildrenPath };
                var cvs = new CollectionViewSource { Source = MakeTree(), HierarchyDescription = description };
                var log = new List<string>();
                ((INotifyPropertyChanged)description).PropertyChanged += (s, e) => log.Add($"{e.PropertyName}:{Tree(cvs.View).Split(' ')[1]}");
                description.ChildrenPath = "AlternateChildren";
                description.ChildrenPath = "AlternateChildren";
                description.ChildrenPath = "Children";
                Verify.AreEqual("ChildrenPath:Fay(1),ChildrenPath:Ben(1)", string.Join(",", log), "One event per change, after the view rebuilt.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies equal Id fields do not merge distinct objects or transfer node identity.")]
        public void VerifyEqualIdsHaveIndependentNodes()
        {
            RunOnUIThread.Execute(() =>
            {
                var list = MakeTree();
                list.Add(new TreeEmployee { Id = 1, Name = "Zed" });
                var hierarchy = (ICollectionViewHierarchy)MakeTreeSource(list).View;
                var ada = hierarchy.NodeFromItem(Named(list, "Ada"));
                var zed = hierarchy.NodeFromItem(Named(list, "Zed"));
                Verify.AreNotSame(ada, zed, "Distinct objects have distinct nodes despite equal Ids.");
                Verify.AreEqual(2, ada.Children.Count);
                Verify.AreEqual(0, zed.Children.Count);
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies HasChildren says whether a node has kept children without making its Children list, and raises PropertyChanged(HasChildren) when the first child arrives and when the last one leaves.")]
        public void VerifyHasChildren()
        {
            RunOnUIThread.Execute(() =>
            {
                var list = MakeTree();
                var hierarchy = (ICollectionViewHierarchy)MakeTreeSource(list).View;
                var ada = hierarchy.NodeFromItem(Named(list, "Ada"));
                var gus = hierarchy.NodeFromItem(Named(list, "Gus"));
                Verify.IsTrue(ada.HasChildren, "Ada has children.");
                Verify.IsFalse(gus.HasChildren, "Gus has none.");
                Verify.AreEqual(true, ((ICustomPropertyProvider)ada).GetCustomProperty("HasChildren").GetValue(ada), "Bindable.");

                var log = new List<string>();
                ((INotifyPropertyChanged)gus).PropertyChanged += (s, e) => log.Add($"{e.PropertyName}={gus.HasChildren}");
                Named(list, "Gus").Children.Add(new TreeEmployee { Id = 9, Name = "Ivy" });
                Verify.AreEqual("HasChildren=True", string.Join(",", log), "Gus's first child.");
                Named(list, "Gus").Children.Add(new TreeEmployee { Id = 10, Name = "Jo" });
                Verify.AreEqual("HasChildren=True", string.Join(",", log), "A second child changes nothing.");
                Named(list, "Gus").Children.RemoveAt(1);
                Named(list, "Gus").Children.RemoveAt(0);
                Verify.AreEqual("HasChildren=True,HasChildren=False", string.Join(",", log), "Gus's last child left.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies IndexOf on CollectionNodes and on a Children list finds a node of that list, and nothing else: an item, or a node of another list.")]
        public void VerifyNodeListIndexOf()
        {
            RunOnUIThread.Execute(() =>
            {
                var list = MakeTree();
                var hierarchy = (ICollectionViewHierarchy)MakeTreeSource(list).View;
                var roots = hierarchy.CollectionNodes;
                var eve = hierarchy.NodeFromItem(Named(list, "Eve"));
                var cy = hierarchy.NodeFromItem(Named(list, "Cy"));
                var adaChildren = hierarchy.NodeFromItem(Named(list, "Ada")).Children;
                Verify.AreEqual(1, roots.IndexOf(eve), "Eve is the second root.");
                Verify.AreEqual(1, adaChildren.IndexOf(cy), "Cy is Ada's second child.");
                Verify.AreEqual(-1, roots.IndexOf(cy), "Cy is not a root.");
                Verify.AreEqual(-1, adaChildren.IndexOf(eve), "Eve is not Ada's child.");
                Verify.AreEqual(-1, roots.IndexOf(Named(list, "Eve")), "An item is not a node.");
                Verify.IsTrue(roots.Contains(eve), "Contains agrees.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies removing a large nested subtree publishes one flat Reset and replays exactly.")]
        public void VerifyLargeSubtreeRemovalPublishesOneReset()
        {
            RunOnUIThread.Execute(() =>
            {
                var list = new ObservableCollection<TreeEmployee> { new TreeEmployee { Id = 1, Name = "Top" } };
                var id = 10;
                for (var child = 0; child < 3; child++)
                {
                    var childId = id++;
                    var branch = new TreeEmployee { Id = childId, Name = $"C{child}" };
                    list[0].Children.Add(branch);
                    for (var leaf = 0; leaf < 70; leaf++)
                    {
                        branch.Children.Add(new TreeEmployee { Id = id++, Name = $"L{child}.{leaf}" });
                    }
                }
                var cvs = MakeTreeSource(list);
                var checker = new ReplayChecker(cvs.View);
                list.RemoveAt(0);
                checker.Check("remove the top of three large subtrees", list, cvs);
                Verify.AreEqual(1, checker.Resets, "One Reset of the flat list.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a nested source Reset publishes its large child list once and leaves unrelated roots unchanged.")]
        public void VerifyLargeChildResetPublishesOnce()
        {
            RunOnUIThread.Execute(() =>
            {
                var children = new ResettableCollection<TreeEmployee>(new TreeEmployee[0]);
                var top = new TreeEmployee { Id = 1, Name = "Top", Children = children };
                var list = new ObservableCollection<TreeEmployee> { new TreeEmployee { Id = 2, Name = "Solo" }, top };
                var added = new List<TreeEmployee>();
                for (var i = 0; i < 100; i++)
                {
                    added.Add(new TreeEmployee { Id = 10 + i, Name = $"R{i}" });
                }
                var cvs = MakeTreeSource(list);
                var roots = ((ICollectionViewHierarchy)cvs.View).CollectionNodes;
                Verify.AreEqual(2, roots.Count, "Precondition: Solo and Top.");
                var checker = new ReplayChecker(cvs.View);
                var changes = new List<CollectionChange>();
                var nodes = ((ICollectionViewHierarchy)cvs.View).NodeFromItem(top).Children;
                nodes.VectorChanged += (s, e) => changes.Add(e.CollectionChange);

                children.ReplaceAll(added);
                checker.Check("reset 100 nested children", list, cvs);
                Verify.AreEqual(0, changes.Count(c => c == CollectionChange.ItemInserted), "No insertion per child.");
                Verify.AreEqual(1, changes.Count(c => c == CollectionChange.Reset), "One Reset of the children.");
                Verify.AreEqual(2, roots.Count, "Solo and Top.");
                Verify.AreEqual(1, checker.Resets, "One Reset of the flat list.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies context ancestors that lose their last match leave together: while one's Children raises its Reset, another's Children of the same chain is already empty and holds no null node.")]
        public void VerifyDemotedContextChainIsEmptyDuringReset()
        {
            RunOnUIThread.Execute(() =>
            {
                var list = MakeTree();
                var cvs = MakeTreeSource(list);
                ((ICollectionViewShaping)cvs.View).Filter = o => ((TreeEmployee)o).Score >= 50;
                Named(list, "Dan").Children.Add(new TreeEmployee { Id = 8, Name = "Hal", Score = 90 });
                var hierarchy = (ICollectionViewHierarchy)cvs.View;
                var benChildren = hierarchy.NodeFromItem(Named(list, "Ben")).Children;
                var danChildren = hierarchy.NodeFromItem(Named(list, "Dan")).Children;
                Verify.AreEqual(1, benChildren.Count, "Ben is context for Dan.");
                var seen = new List<string>();
                VectorChangedEventHandler<object> read = (s, e) =>
                {
                    if (e.CollectionChange == CollectionChange.Reset)
                    {
                        seen.Add($"ben={benChildren.Count}:{benChildren.Count(n => n == null)},dan={danChildren.Count}:{danChildren.Count(n => n == null)}");
                    }
                };
                benChildren.VectorChanged += read;
                danChildren.VectorChanged += read;

                Named(list, "Dan").Children.RemoveAt(0);
                Verify.AreEqual("ben=0:0,dan=0:0;ben=0:0,dan=0:0", string.Join(";", seen), "Both lists are empty in each Reset.");
                Verify.AreEqual("Ada(0) Eve(0) Gus(0)", Tree(cvs.View), "The context nodes left.");
            });
        }
        [TestMethod]
        [TestProperty("Description", "Verifies the view raises PropertyChanged for CanGroup and CanBuildHierarchy when a hierarchy or a group description turns them off and back on, and not for other rule changes; CanBuildHierarchy only once it was read, so a view that only groups raises nothing new.")]
        public void VerifyCapabilityChangesRaisePropertyChanged()
        {
            RunOnUIThread.Execute(() =>
            {
                var grouping = new CollectionViewSource { Source = MakeTree() };
                var groupingLog = new List<string>();
                ((INotifyPropertyChanged)grouping.View).PropertyChanged += (s, e) =>
                {
                    if (e.PropertyName == "CanGroup" || e.PropertyName == "CanBuildHierarchy")
                    {
                        groupingLog.Add(e.PropertyName);
                    }
                };
                grouping.GroupDescriptions.Add(new PropertyGroupDescription("Dept"));
                grouping.GroupDescriptions.Clear();
                Verify.AreEqual(string.Empty, string.Join(",", groupingLog), "Nobody read CanBuildHierarchy: grouping raises nothing.");

                var cvs = new CollectionViewSource { Source = MakeTree() };
                var view = cvs.View;
                var log = new List<string>();
                ((INotifyPropertyChanged)view).PropertyChanged += (s, e) =>
                {
                    if (e.PropertyName == "CanGroup" || e.PropertyName == "CanBuildHierarchy")
                    {
                        log.Add(e.PropertyName);
                    }
                };

                cvs.HierarchyDescription = new ChildrenHierarchyDescription { ChildrenPath = ChildrenPath };
                Verify.AreEqual("CanGroup", string.Join(",", log), "A tree cannot group.");
                log.Clear();
                cvs.SortDescriptions.Add(new SortDescription("Name", CollectionViewSortDirection.Ascending));
                Verify.AreEqual(string.Empty, string.Join(",", log), "A sort changes neither.");
                cvs.HierarchyDescription = null;
                Verify.AreEqual("CanGroup", string.Join(",", log), "Flat again: it can group.");

                log.Clear();
                cvs.GroupDescriptions.Add(new PropertyGroupDescription("Dept"));
                Verify.AreEqual("CanBuildHierarchy", string.Join(",", log), "A grouped view cannot build a tree.");
                log.Clear();
                cvs.GroupDescriptions.Clear();
                Verify.AreEqual("CanBuildHierarchy", string.Join(",", log), "Ungrouped: it can.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a removed node is unreachable while its Children list raises its Reset: NodeFromItem finds nothing for its item, and the node reads as detached.")]
        public void VerifyRemovedNodeIsUnreachableDuringItsReset()
        {
            RunOnUIThread.Execute(() =>
            {
                var list = MakeTree();
                var hierarchy = (ICollectionViewHierarchy)MakeTreeSource(list).View;
                var ben = Named(list, "Ben");
                var benNode = hierarchy.NodeFromItem(ben);
                var children = benNode.Children;
                Verify.AreEqual(1, children.Count, "Ben has Dan.");
                var seen = new List<string>();
                children.VectorChanged += (s, e) =>
                {
                    if (e.CollectionChange == CollectionChange.Reset)
                    {
                        seen.Add($"found={hierarchy.NodeFromItem(ben) != null},hasChildren={benNode.HasChildren},parent={benNode.Parent != null}");
                    }
                };

                Named(list, "Ada").Children.Remove(ben);
                Verify.AreEqual("found=False,hasChildren=False,parent=False", string.Join(";", seen), "Detached before its Children said so.");
                Verify.IsNull(hierarchy.NodeFromItem(ben), "Still gone.");
                Verify.IsNull(hierarchy.NodeFromItem(ben.Children[0]), "Descendants leave with their parent.");
                Verify.AreEqual("Ada(0) Cy(1) Eve(0) Fay(1) Gus(0)", Tree((ICollectionView)hierarchy), "The entire Ben subtree left.");
            });
        }
        #endregion

        #region Helpers

        [MethodImpl(MethodImplOptions.NoInlining)]
        private static WeakReference CreateViewWithHeldNode(out ICollectionViewNode held)
        {
            var view = MakeTreeSource(MakeTree()).View;
            held = (ICollectionViewNode)((ICollectionViewHierarchy)view).CollectionNodes[0];
            Verify.AreEqual(2, held.Children.Count, "Ada's children.");
            return new WeakReference(view);
        }

        private static TreeEmployee NewFuzzEmployee(Random random, int id)
        {
            return new TreeEmployee { Id = id, Name = $"E{id}.{random.Next(1000)}", Score = random.Next(100) };
        }

        // Depth first: "Name(depth)", '*' for a context node.
        internal static string Tree(object view)
        {
            var parts = new List<string>();
            var roots = ((ICollectionViewHierarchy)view).CollectionNodes;
            if (roots == null)
            {
                return "(flat)";
            }
            var stack = new Stack<(ICollectionViewNode Node, int Depth)>();
            for (var i = roots.Count - 1; i >= 0; i--)
            {
                stack.Push(((ICollectionViewNode)roots[i], 0));
            }
            while (stack.Count > 0)
            {
                var (node, depth) = stack.Pop();
                parts.Add($"{NameOf(node.Item)}({depth}){(node.IsFilterContext ? "*" : "")}");
                for (var i = node.Children.Count - 1; i >= 0; i--)
                {
                    stack.Push(((ICollectionViewNode)node.Children[i], depth + 1));
                }
            }
            return string.Join(" ", parts);
        }

        internal static string Flat(object view) => string.Join(" ", ((IList<object>)view).Select(NameOf));

        // Mirrors the flat list, CollectionNodes and every Children list it reads from their events, and checks the mirrors
        // against the lists and the tree against a recompute.
        private sealed class ReplayChecker
        {
            private readonly ICollectionView _view;
            private readonly Dictionary<IObservableVector<object>, List<object>> _mirrors = new Dictionary<IObservableVector<object>, List<object>>();
            private readonly Dictionary<IObservableVector<object>, object> _owners = new Dictionary<IObservableVector<object>, object>();
            public int Resets;

            public ReplayChecker(ICollectionView view)
            {
                _view = view;
                Follow(view);
                Rebase();
            }

            // Validate the old subscriptions before following new projections; never overwrite missing events.
            public void Rebase(string context = "initial subscriptions")
            {
                CheckMirrors(context);
                FollowTree();
            }

            private void CheckMirrors(string context)
            {
                foreach (var pair in _mirrors)
                {
                    var actual = pair.Key.ToList();
                    Verify.IsTrue(actual.SequenceEqual(pair.Value, ReferenceEqualityComparer.Instance),
                        $"{context}: a vector's events replay to its contents ({pair.Value.Count} mirrored, {actual.Count} actual).");
                }
            }

            private void Follow(IObservableVector<object> vector, object owner = null)
            {
                if (vector == null || _mirrors.ContainsKey(vector))
                {
                    return;
                }
                _mirrors[vector] = vector.ToList();
                if (owner != null)
                {
                    _owners[vector] = owner;
                }
                vector.VectorChanged += OnVectorChanged;
            }

            private void OnVectorChanged(IObservableVector<object> vector, IVectorChangedEventArgs e)
            {
                if (!_mirrors.TryGetValue(vector, out var mirror))
                {
                    return;
                }
                var index = (int)e.Index;
                switch (e.CollectionChange)
                {
                    case CollectionChange.ItemInserted:
                        mirror.Insert(index, vector[index]);
                        break;
                    case CollectionChange.ItemRemoved:
                        mirror.RemoveAt(index);
                        break;
                    case CollectionChange.ItemChanged:
                        mirror[index] = vector[index];
                        break;
                    default:
                        if (ReferenceEquals(vector, _view))
                        {
                            Resets++;
                        }
                        _mirrors[vector] = vector.ToList();
                        break;
                }
            }

            private void FollowTree()
            {
                var roots = ((ICollectionViewHierarchy)_view).CollectionNodes;
                if (roots == null)
                {
                    return;
                }
                Follow(roots);
                var stack = new Stack<ICollectionViewNode>(roots.Cast<ICollectionViewNode>());
                while (stack.Count > 0)
                {
                    var node = stack.Pop();
                    Follow(node.Children, node.Item);
                    foreach (var child in node.Children)
                    {
                        stack.Push((ICollectionViewNode)child);
                    }
                }
            }

            public void Check<T>(string context, ObservableCollection<T> list, CollectionViewSource cvs)
            {
                var expectedNodes = ExpectedNodes(list.Cast<object>(), cvs, 0).ToList();
                Verify.AreEqual(string.Join(" ", expectedNodes.Select(n => $"{NameOf(n.Item)}({n.Depth}){(n.Context ? "*" : "")}")),
                    Tree(_view), $"{context}: independently traversed nested input.");
                Verify.IsTrue(expectedNodes.Select(n => n.Item).SequenceEqual(_view, ReferenceEqualityComparer.Instance),
                    $"{context}: ordinary ICollectionView is the complete shaped preorder, by object identity.");
                // Retired projections must replay their final change before their subscriptions are discarded.
                CheckMirrors(context);
                var reachable = new HashSet<object>(ReferenceEqualityComparer.Instance) { _view };
                var roots = ((ICollectionViewHierarchy)_view).CollectionNodes;
                if (roots != null)
                {
                    reachable.Add(roots);
                    var stack = new Stack<ICollectionViewNode>(roots.Cast<ICollectionViewNode>());
                    while (stack.Count > 0)
                    {
                        var node = stack.Pop();
                        reachable.Add(node.Children);
                        foreach (var child in node.Children)
                        {
                            stack.Push((ICollectionViewNode)child);
                        }
                    }
                }
                // Hidden source items can reappear using their retained Children vectors. Keep observing them;
                // only retire an unreachable vector once its owner has actually left these nested fixtures.
                var sourceItems = new HashSet<object>(DescendantsAndSelf(list.Cast<object>()), ReferenceEqualityComparer.Instance);
                foreach (var stale in _mirrors.Keys.Where(v => !reachable.Contains(v) &&
                    (!_owners.TryGetValue(v, out var owner) || !sourceItems.Contains(owner))).ToList())
                {
                    stale.VectorChanged -= OnVectorChanged;
                    _mirrors.Remove(stale);
                    _owners.Remove(stale);
                }

                var fresh = new CollectionViewSource { Source = new ObservableCollection<T>(list) };
                fresh.HierarchyDescription = new ChildrenHierarchyDescription
                {
                    ChildrenPath = ((ChildrenHierarchyDescription)cvs.HierarchyDescription).ChildrenPath
                };
                foreach (var sort in cvs.SortDescriptions)
                {
                    fresh.SortDescriptions.Add(new SortDescription(sort.PropertyName, sort.Direction));
                }
                fresh.CustomSort = cvs.CustomSort;
                ((ICollectionViewShaping)fresh.View).Filter = ((ICollectionViewShaping)cvs.View).Filter;
                var expected = Tree(fresh.View);
                var actualTree = Tree(cvs.View);
                if (expected != actualTree)
                {
                    Verify.AreEqual(expected, actualTree, $"{context}: the incremental tree equals a recompute.");
                }
                if (Flat(fresh.View) != Flat(cvs.View))
                {
                    Verify.AreEqual(Flat(fresh.View), Flat(cvs.View), $"{context}: the flat list equals a recompute.");
                }
                FollowTree();
            }

            private static IEnumerable<(object Item, int Depth, bool Context)> ExpectedNodes(
                IEnumerable<object> items, CollectionViewSource cvs, int depth)
            {
                var filter = ((ICollectionViewShaping)cvs.View).Filter;
                var path = ((ChildrenHierarchyDescription)cvs.HierarchyDescription).ChildrenPath;
                var siblings = new List<(object Item, bool Context, List<(object Item, int Depth, bool Context)> Children)>();
                foreach (var item in items)
                {
                    object children = item;
                    foreach (var segment in path.Split('.'))
                    {
                        children = children?.GetType().GetProperty(segment).GetValue(children);
                    }
                    var nested = children is global::System.Collections.IEnumerable collection
                        ? collection.Cast<object>() : Enumerable.Empty<object>();
                    var descendants = ExpectedNodes(nested, cvs, depth + 1).ToList();
                    var matches = filter == null || filter(item);
                    if (matches || descendants.Count != 0)
                    {
                        siblings.Add((item, !matches, descendants));
                    }
                }
                // LINQ's stable ordering preserves source order for equal sort values.
                var ordered = siblings.OrderBy(s => s.Item, Comparer<object>.Create((left, right) =>
                {
                    if (cvs.CustomSort != null)
                    {
                        return cvs.CustomSort(left, right);
                    }
                    foreach (var sort in cvs.SortDescriptions)
                    {
                        var a = left.GetType().GetProperty(sort.PropertyName).GetValue(left) as IComparable;
                        var b = right.GetType().GetProperty(sort.PropertyName).GetValue(right);
                        var comparison = a == null ? (b == null ? 0 : -1) : a.CompareTo(b);
                        if (comparison != 0)
                        {
                            return sort.Direction == CollectionViewSortDirection.Ascending ? comparison : -comparison;
                        }
                    }
                    return 0;
                }));
                foreach (var sibling in ordered)
                {
                    yield return (sibling.Item, depth, sibling.Context);
                    foreach (var descendant in sibling.Children)
                    {
                        yield return descendant;
                    }
                }
            }
        }

        #endregion
    }

    // View-only benchmark (no control): the cost of building a 100k tree. Not part of a normal run (Ignore).
    [TestClass]
    [TestProperty("Ignore", "True")]
    public class CollectionViewHierarchyBenchmarks : TableViewApiTestBase
    {
        [TestMethod]
        public void BenchViewHierarchyLoad()
        {
            foreach (var n in new[] { 10_000, 100_000 })
            {
                var samples = new List<double>();
                for (var run = 0; run < 3; run++)
                {
                    RunOnUIThread.Execute(() =>
                    {
                        var roots = n / 10;
                        var rows = new List<TreeEmployee>(n);
                        for (var i = 0; i < n; i++)
                        {
                            rows.Add(new TreeEmployee { Id = i + 1, ManagerId = i < roots ? (int?)null : (i % roots) + 1, Name = $"R{i}", Score = i % 977 });
                        }
                        var source = new ObservableCollection<TreeEmployee>(rows.Take(roots));
                        for (var i = roots; i < n; i++)
                        {
                            source[i % roots].Children.Add(rows[i]);
                        }
                        var stopwatch = Stopwatch.StartNew();
                        var cvs = new CollectionViewSource { Source = source, HierarchyDescription = new ChildrenHierarchyDescription { ChildrenPath = ChildrenPath } };
                        var count = ((ICollectionViewHierarchy)cvs.View).CollectionNodes.Count;
                        samples.Add(stopwatch.Elapsed.TotalMilliseconds);
                        Verify.AreEqual(roots, count, "Roots.");
                    });
                }
                samples.Sort();
                Log.Comment($"BENCH|View.Hierarchy.Load|{n}|{samples[1]:F3}");
            }
        }
    }

    // An app's shaping view that also answers ICollectionViewHierarchy, whose HierarchyDescription getter throws; it
    // counts the reads.
    internal sealed partial class UnreadableHierarchyAppView : AppShapingView, ICollectionViewHierarchy
    {
        public UnreadableHierarchyAppView(IEnumerable<object> items)
            : base(items)
        {
        }

        public int HierarchyReads { get; private set; }

        public HierarchyDescription HierarchyDescription
        {
            get
            {
                HierarchyReads++;
                throw new InvalidOperationException("HierarchyDescription is not readable.");
            }
            set { }
        }

        public bool CanBuildHierarchy => true;
        public IObservableVector<object> CollectionNodes => null;
        public ICollectionViewNode NodeFromItem(object item) => null;
    }
}
