// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Microsoft.UI.Private.Controls;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation.Provider;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Tabular;
using Microsoft.UI.Xaml.Data;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using MUXControlsTestApp.Utilities;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Threading;

using WEX.Logging.Interop;
using WEX.TestExecution;
using WEX.TestExecution.Markup;

using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.TableViewTestHelpers;
using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.TableViewAutomationTestHelpers;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    // Category 12 of the TableView API test plan: accessibility and automation.
    //
    // Expectations here come from TableView.idl:617-690, which declares the exact provider interface
    // list for each of the five peers, and from TableView-dev-spec.md:329, which states that the UIA
    // grid model is on a VISIBLE-column basis - a deliberate divergence from WPF's
    // DataGridAutomationPeer. Where neither says anything, the test's comment says so.
    //
    // Two structural facts shape every test in this file:
    //
    //   * The column header peer is virtual. Its Owner() is the TableView, not a header element, and
    //     it is manufactured per column by TableViewAutomationPeer::GetOrCreateColumnHeaderPeer. The
    //     table-level route (IGridProvider.GetColumnHeaders) returns IRawElementProviderSimple and
    //     there is no public provider->peer conversion, so tests that assert on header naming, help
    //     text or set position construct the peer directly. TableView.idl:670 makes that constructor
    //     public for exactly this reason.
    //
    //   * Providers are opaque to a C# test. Anything typed IRawElementProviderSimple can only be
    //     asserted for null / non-null / count / reference identity, unless a test opens it through
    //     a peer subclass's protected PeerFromProvider (the GetSelection tests). No test in this repo
    //     prises one open with raw UIA pattern ids, and these do not start.
    //
    // NOT COVERED HERE, deliberately:
    //   * Tooltip -> HelpText mapping and its duplicate suppression - Category 14. This file keeps
    //     only the sort-state half of header help text, which has no tooltip in play.
    //   * "Invoke sorts the column" - Category 7.5 owns the positive path; this file owns the
    //     withholding. Rule of thumb: what happens to the DATA is Category 7, what the PEER
    //     ADVERTISES is Category 12.
    //   * Automation events (structure-changed, ExpandCollapseState property-changed). The product
    //     gates every raise on AutomationPeer.ListenerExists(...), which is false unless a real UIA
    //     client is attached. An API test cannot attach one, so such a test would pass identically if
    //     the events were deleted. See section 12.6 of the plan.
    [TestClass]
    public partial class TableViewAutomationPeerTests : TableViewApiTestBase
    {
        // ---------- 12.1 TableView peer patterns and identity ----------

        [TestMethod]
        [TestProperty("Description", "Verifies the TableView peer advertises Grid, Table and ItemContainer, and answers each as itself.")]
        public void VerifyTableViewPeerAdvertisesGridTableAndItemContainer()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var peer = RequireTablePeer(tableView);

                // TableView.idl:617-624 declares IGridProvider, ITableProvider, ISelectionProvider and
                // IItemContainerProvider on the runtimeclass. Grid, Table and ItemContainer describe
                // the control's shape rather than its state, so they are unconditional.
                foreach (var pattern in new[] { PatternInterface.Grid, PatternInterface.Table, PatternInterface.ItemContainer })
                {
                    var provider = peer.GetPattern(pattern);
                    if (provider == null)
                    {
                        Verify.Fail($"The TableView peer must advertise the {pattern} pattern; TableView.idl:617-624 declares it.");
                        continue;
                    }

                    // Structural patterns are implemented by the peer itself, not forwarded, so an
                    // AT client that casts the provider back gets the peer it queried.
                    Verify.IsTrue(ReferenceEquals(provider, peer),
                        $"The {pattern} pattern should be answered by the TableView peer itself.");
                }

                Verify.IsNotNull(peer.GetPattern(PatternInterface.Grid) as IGridProvider, "Grid must cast to IGridProvider.");
                Verify.IsNotNull(peer.GetPattern(PatternInterface.Table) as ITableProvider, "Table must cast to ITableProvider.");
                Verify.IsNotNull(peer.GetPattern(PatternInterface.ItemContainer) as IItemContainerProvider, "ItemContainer must cast to IItemContainerProvider.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the Selection pattern is advertised under SelectionMode.Single and withheld under None.")]
        public void VerifySelectionPatternTracksSelectionMode()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                tableView.SelectionMode = TableViewSelectionMode.Single;
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var peer = RequireTablePeer(tableView);

                // TableView.idl:619 declares ISelectionProvider, so the positive half is the published
                // contract.
                Verify.IsNotNull(peer.GetPattern(PatternInterface.Selection) as ISelectionProvider,
                    "Selection must be advertised while SelectionMode is Single.");

                tableView.SelectionMode = TableViewSelectionMode.None;
                tableView.UpdateLayout();

                // The conditional withholding is NOT stated in the IDL or the design spec - it is a
                // product-code rationale that matches UIA guidance (do not advertise a pattern you
                // cannot honour). Flagged in the plan as (needs spec decision): a reader of the IDL
                // alone would conclude the pattern is unconditional.
                Verify.IsNull(peer.GetPattern(PatternInterface.Selection),
                    "Selection must be withheld while SelectionMode is None; advertising it tells an AT client the grid is selectable when every Select() would be refused.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the selection provider reports single-select semantics and the current selection.")]
        public void VerifySelectionProviderReportsSingleSelectSemantics()
        {
            TableView tableView = null;
            List<Person> items = null;

            RunOnUIThread.Execute(() =>
            {
                items = MakeItems();
                tableView = CreateAutomationTable(items);
                tableView.SelectionMode = TableViewSelectionMode.Single;
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var peer = RequireTablePeer(tableView);
                var selection = peer.GetPattern(PatternInterface.Selection) as ISelectionProvider;
                if (selection == null)
                {
                    Verify.Fail("Selection must be advertised while SelectionMode is Single.");
                    return;
                }

                // TableView.idl:531-554 limits SelectionMode to None/Single this release, which makes
                // CanSelectMultiple == false a contract rather than an implementation detail.
                Verify.IsFalse(selection.CanSelectMultiple,
                    "CanSelectMultiple must be false; true makes AT offer multi-select affordances the control refuses.");

                // DeselectAll() is public, so selection can always be empty.
                Verify.IsFalse(selection.IsSelectionRequired,
                    "IsSelectionRequired must be false; DeselectAll() is public, so an empty selection is always reachable.");

                var empty = selection.GetSelection();
                Verify.AreEqual(0, empty == null ? 0 : empty.Length, "With nothing selected the selection array must be empty.");

                // Row 1 is realized at this size, so this asserts the selection report rather than the
                // virtualization behaviour; VerifyGetSelectionReportsUnrealizedSelectedRow covers that.
                tableView.Select(1);
                tableView.UpdateLayout();

                var selected = selection.GetSelection();
                Verify.AreEqual(1, selected == null ? 0 : selected.Length,
                    "Exactly one provider must be reported for a realized selected row.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies GetSelection reports an off-screen selected row through a data-item peer, without realizing the row or moving the viewport.")]
        public void VerifyGetSelectionReportsUnrealizedSelectedRow()
        {
            TableView tableView = null;
            AutomationPeer itemPeer = null;
            string unrealizedName = null;
            var items = MakeNamedPeople(200);
            int target = -1;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateNamedPeopleTable(items);
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() => GetBodyScroller(tableView).ChangeView(null, 2000.0, null, true));
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var scroller = GetBodyScroller(tableView);
                var repeater = GetRowsRepeater(tableView);
                Verify.IsGreaterThan(scroller.VerticalOffset, 0.0, "Precondition: the body must have scrolled.");

                target = Math.Min(RealizedRowIndices(tableView).Max() + 50, items.Count - 1);
                tableView.Select(target);
                tableView.UpdateLayout();
                Verify.IsNull(repeater.TryGetElement(target), "Precondition: the selected row must not be realized.");

                var offset = scroller.VerticalOffset;
                var realized = string.Join(",", RealizedRowIndices(tableView));

                // Report the selected row without realizing it, which would re-anchor the repeater.
                var selected = RequireSelectionProvider(tableView).GetSelection();
                tableView.UpdateLayout();

                Verify.AreEqual(1, selected == null ? 0 : selected.Length,
                    "GetSelection must report the selected row even when it is not realized.");
                Verify.AreEqual(offset, scroller.VerticalOffset, "GetSelection must not scroll.");
                Verify.AreEqual(realized, string.Join(",", RealizedRowIndices(tableView)),
                    "GetSelection must not change which rows are realized.");
                Verify.IsNull(repeater.TryGetElement(target), "GetSelection must not realize the selected row.");

                itemPeer = new ProviderPeerProbe().ToPeer(selected[0]);
                Verify.IsNotNull(itemPeer, "The reported provider must resolve to a peer.");
                unrealizedName = itemPeer.GetName();
                Verify.IsTrue(unrealizedName.Contains(items[target].Name), $"The data-item peer must be named from its item (got '{unrealizedName}').");
                Verify.AreEqual(AutomationControlType.DataItem, itemPeer.GetAutomationControlType(), "A row is a DataItem.");
                Verify.IsTrue(itemPeer.IsOffscreen(), "An unrealized row is off screen.");
                var selectionItem = itemPeer.GetPattern(PatternInterface.SelectionItem) as ISelectionItemProvider;
                Verify.IsNotNull(selectionItem, "The data-item peer must offer SelectionItem.");
                Verify.IsTrue(selectionItem.IsSelected, "The data-item peer must report itself selected.");
                Verify.IsNotNull(itemPeer.GetPattern(PatternInterface.VirtualizedItem) as IVirtualizedItemProvider,
                    "An unrealized row must offer VirtualizedItem.");
                Verify.AreSame(itemPeer, new ProviderPeerProbe().ToPeer(RequireSelectionProvider(tableView).GetSelection()[0]),
                    "Repeated GetSelection calls must hand back the same provider.");

                ((IVirtualizedItemProvider)itemPeer.GetPattern(PatternInterface.VirtualizedItem)).Realize();
                // Realize is synchronous: a client re-queries the provider as soon as it returns.
                Verify.IsNotNull(GetRowsRepeater(tableView).TryGetElement(target), "Realize must create the selected row before it returns.");
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var scroller = GetBodyScroller(tableView);
                var row = GetRowsRepeater(tableView).TryGetElement(target) as TableViewRow;
                Verify.IsNotNull(row, "Realize must create the selected row.");
                var top = row.TransformToVisual(scroller).TransformPoint(new global::Windows.Foundation.Point(0, 0)).Y;
                Verify.IsTrue(top >= -0.5 && top + row.ActualHeight <= scroller.ViewportHeight + 0.5,
                    $"Realize must bring the row into view (top {top}, height {row.ActualHeight}, viewport {scroller.ViewportHeight}).");
                Verify.IsNull(itemPeer.GetPattern(PatternInterface.VirtualizedItem),
                    "Once realized, the data-item peer must stop offering VirtualizedItem.");

                // A client may keep the provider it was handed; it must now describe the realized row.
                var rowPeer = FrameworkElementAutomationPeer.CreatePeerForElement(row);
                var bounds = itemPeer.GetBoundingRectangle();
                Verify.IsTrue(bounds.Width > 0 && bounds.Height > 0, $"The held peer must report the row's bounds (got {bounds}).");
                Verify.IsFalse(itemPeer.IsOffscreen(), "The held peer must not report an on-screen row as off screen.");
                Verify.AreEqual(rowPeer.GetName(), itemPeer.GetName(), "The held peer must report the row's name.");
                Verify.AreEqual(unrealizedName, itemPeer.GetName(), "Realizing the row must not change the data-item peer's name.");
                Verify.AreSame(rowPeer.Navigate(AutomationNavigationDirection.Parent), itemPeer.Navigate(AutomationNavigationDirection.Parent),
                    "The data-item peer must have the same parent as a realized row.");

                // Walking the held peer's children must not take the row's cell peers away from the row.
                var cells = rowPeer.GetChildren();
                Verify.IsTrue(cells != null && cells.Count > 0, "The realized row must expose its cells.");
                itemPeer.GetChildren();
                Verify.AreSame(rowPeer, cells[0].Navigate(AutomationNavigationDirection.Parent),
                    "A cell's parent must still be its row after the data-item peer's children were read.");

                Verify.AreSame(RowPeerOf(row), new ProviderPeerProbe().ToPeer(RequireSelectionProvider(tableView).GetSelection()[0]),
                    "A realized selected row must be reported through the peer UIA sees for it.");
                scroller.ChangeView(null, 0.0, null, true);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(GetRowsRepeater(tableView).TryGetElement(target), "Precondition: the selected row must be unrealized again.");
                Verify.AreSame(itemPeer, new ProviderPeerProbe().ToPeer(RequireSelectionProvider(tableView).GetSelection()[0]),
                    "An item that scrolls back out must be reported through the same data-item peer as before.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies retained data-item providers enforce single-selection and disabled-state rules without realizing their rows.")]
        public void VerifyGetSelectionDataItemPeerSelectionMutationValidation()
        {
            TableView tableView = null;
            var items = MakeNamedPeople(200);

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateNamedPeopleTable(items);
                LoadContent(tableView);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var repeater = GetRowsRepeater(tableView);
                tableView.Select(150);
                tableView.UpdateLayout();
                Verify.IsNull(repeater.TryGetElement(150), "Precondition: the first selected row is unrealized.");
                var firstPeer = new ProviderPeerProbe().ToPeer(RequireSelectionProvider(tableView).GetSelection()[0]);
                var first = (ISelectionItemProvider)firstPeer.GetPattern(PatternInterface.SelectionItem);
                first.AddToSelection();
                Verify.AreEqual(150, tableView.SelectedIndex, "Adding the selected item must not toggle it off.");

                tableView.Select(180);
                tableView.UpdateLayout();
                Verify.IsNull(repeater.TryGetElement(180), "Precondition: the second selected row is unrealized.");
                var secondPeer = new ProviderPeerProbe().ToPeer(RequireSelectionProvider(tableView).GetSelection()[0]);
                var second = (ISelectionItemProvider)secondPeer.GetPattern(PatternInterface.SelectionItem);
                Verify.IsFalse(first.IsSelected, "A retained reference-item provider remains available after another row is selected.");
                int selectionChangedCount = 0;
                tableView.SelectionChanged += (s, e) => selectionChangedCount++;

                VerifyFailsWithHResult(UIA_E_INVALIDOPERATION, () => first.AddToSelection(),
                    "Adding a retained unselected item must not replace the single selection.");
                first.RemoveFromSelection();
                Verify.AreEqual(180, tableView.SelectedIndex, "Removing an unselected item must preserve the selected row.");

                tableView.IsEnabled = false;
                VerifyFailsWithHResult(UIA_E_ELEMENTNOTENABLED, () => first.Select(), "A disabled data-item provider cannot select.");
                VerifyFailsWithHResult(UIA_E_ELEMENTNOTENABLED, () => first.AddToSelection(), "A disabled data-item provider cannot add.");
                VerifyFailsWithHResult(UIA_E_ELEMENTNOTENABLED, () => second.RemoveFromSelection(), "A disabled data-item provider cannot remove.");
                Verify.AreEqual(180, tableView.SelectedIndex, "Rejected mutations must preserve the selection.");
                Verify.AreEqual(0, selectionChangedCount, "Rejected or no-op mutations must not raise SelectionChanged.");

                tableView.IsEnabled = true;
                first.Select();
                Verify.AreEqual(150, tableView.SelectedIndex, "Select may replace another row once the table is enabled.");
                first.RemoveFromSelection();
                Verify.AreEqual(-1, tableView.SelectedIndex, "An enabled provider can remove its selected row.");
                first.AddToSelection();
                Verify.AreEqual(150, tableView.SelectedIndex, "A retained reference-item provider can add to an empty selection.");
                Verify.IsNull(repeater.TryGetElement(150), "Selection mutations must not realize the first row.");
                Verify.IsNull(repeater.TryGetElement(180), "Selection mutations must not realize the second row.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies an unrealized selected null entry has a stable index-based provider that does not realize rows and becomes unavailable on deselection.")]
        public void VerifyGetSelectionReportsUnrealizedNullSelectedRow()
        {
            TableView tableView = null;
            var items = MakeNamedPeople(200);
            items[150] = null;
            items[180] = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateNamedPeopleTable(items);
                LoadContent(tableView);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var repeater = GetRowsRepeater(tableView);
                tableView.Select(150);
                tableView.UpdateLayout();
                Verify.AreEqual(150, tableView.SelectedIndex, "Precondition: the null source entry is selected by index.");
                Verify.IsNull(repeater.TryGetElement(150), "Precondition: the null entry is unrealized.");
                var offset = GetBodyScroller(tableView).VerticalOffset;
                var realized = string.Join(",", RealizedRowIndices(tableView));
                var selection = RequireSelectionProvider(tableView);
                var selected = selection.GetSelection();
                Verify.AreEqual(1, selected == null ? 0 : selected.Length, "A selected null entry must have a provider.");
                var firstPeer = new ProviderPeerProbe().ToPeer(selected[0]);
                var first = (ISelectionItemProvider)firstPeer.GetPattern(PatternInterface.SelectionItem);
                Verify.IsTrue(first.IsSelected);
                Verify.AreSame(firstPeer, new ProviderPeerProbe().ToPeer(selection.GetSelection()[0]),
                    "Repeated reads must reuse the null entry's provider.");

                tableView.Select(180);
                VerifyElementNotAvailable(() => _ = first.IsSelected, "IsSelected after another null entry is selected");
                VerifyElementNotAvailable(() => first.AddToSelection(), "AddToSelection on a stale null-entry provider");
                VerifyElementNotAvailable(() => first.Select(), "Select on a stale null-entry provider");
                var secondPeer = new ProviderPeerProbe().ToPeer(selection.GetSelection()[0]);
                Verify.AreNotSame(firstPeer, secondPeer, "Different null source entries must have different providers.");
                var second = (ISelectionItemProvider)secondPeer.GetPattern(PatternInterface.SelectionItem);
                second.RemoveFromSelection();
                var empty = selection.GetSelection();
                Verify.AreEqual(0, empty == null ? 0 : empty.Length, "Deselecting the null entry clears the reported selection.");
                VerifyElementNotAvailable(() => second.RemoveFromSelection(), "RemoveFromSelection after deselection");

                tableView.Select(150);
                Verify.AreNotSame(firstPeer, new ProviderPeerProbe().ToPeer(selection.GetSelection()[0]),
                    "Reselecting after deselection must create a fresh provider.");
                tableView.UpdateLayout();
                Verify.AreEqual(offset, GetBodyScroller(tableView).VerticalOffset, "Provider reads must not scroll.");
                Verify.AreEqual(realized, string.Join(",", RealizedRowIndices(tableView)), "Provider reads must not change realization.");
                Verify.IsNull(repeater.TryGetElement(150));
                Verify.IsNull(repeater.TryGetElement(180));
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the data-item peer for an unrealized selected row reports ElementNotAvailable once its item leaves the source.")]
        public void VerifyGetSelectionDataItemPeerForRemovedItemIsNotAvailable()
        {
            TableView tableView = null;
            var items = new global::System.Collections.ObjectModel.ObservableCollection<NamedPerson>(MakeNamedPeople(200));

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateNamedPeopleTable(items);
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                tableView.Select(150);
                tableView.UpdateLayout();
                Verify.IsNull(GetRowsRepeater(tableView).TryGetElement(150), "Precondition: the selected row must not be realized.");

                var itemPeer = new ProviderPeerProbe().ToPeer(RequireSelectionProvider(tableView).GetSelection()[0]);
                var selectionItem = itemPeer.GetPattern(PatternInterface.SelectionItem) as ISelectionItemProvider;
                Verify.IsTrue(selectionItem.IsSelected, "Precondition: the data-item peer reports itself selected.");
                Verify.AreEqual(151, itemPeer.GetPositionInSet(), "An unrealized flat row's PositionInSet is computed from its index.");
                Verify.AreEqual(200, itemPeer.GetSizeOfSet(), "An unrealized flat row's SizeOfSet is the row count.");
                Verify.AreEqual(0, itemPeer.GetLevel(), "A flat row reports no Level.");
                Verify.IsNull(GetRowsRepeater(tableView).TryGetElement(150), "Reading the set values must not realize the row.");

                items.RemoveAt(150);
                tableView.UpdateLayout();

                VerifyElementNotAvailable(() => _ = selectionItem.IsSelected, "IsSelected");
                VerifyElementNotAvailable(() => _ = selectionItem.SelectionContainer, "SelectionContainer");
                VerifyElementNotAvailable(() => selectionItem.AddToSelection(), "AddToSelection");
                VerifyElementNotAvailable(() => selectionItem.RemoveFromSelection(), "RemoveFromSelection");
                VerifyElementNotAvailable(() => selectionItem.Select(), "Select");
                VerifyElementNotAvailable(() => _ = itemPeer.GetName(), "GetName");
                VerifyElementNotAvailable(() => _ = itemPeer.GetLevel(), "GetLevel");
                VerifyElementNotAvailable(() => _ = itemPeer.GetPositionInSet(), "GetPositionInSet");
                VerifyElementNotAvailable(() => _ = itemPeer.GetSizeOfSet(), "GetSizeOfSet");
                Verify.IsNull(itemPeer.GetPattern(PatternInterface.SelectionItem), "A removed item must stop offering SelectionItem.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the data-item peer follows the selected occurrence of an item that appears twice in the source.")]
        public void VerifyGetSelectionDataItemPeerTracksSelectedDuplicate()
        {
            TableView tableView = null;
            var items = MakeNamedPeople(200);
            items[180] = items[150];

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateNamedPeopleTable(items);
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var repeater = GetRowsRepeater(tableView);
                tableView.Select(150);
                tableView.UpdateLayout();
                Verify.IsNull(repeater.TryGetElement(150), "Precondition: the selected row must not be realized.");
                RequireSelectionProvider(tableView).GetSelection();

                // The same item, now selected at its other unrealized occurrence.
                tableView.Select(180);
                tableView.UpdateLayout();
                Verify.IsNull(repeater.TryGetElement(180), "Precondition: the selected row must not be realized.");

                var itemPeer = new ProviderPeerProbe().ToPeer(RequireSelectionProvider(tableView).GetSelection()[0]);
                Verify.IsTrue(((ISelectionItemProvider)itemPeer.GetPattern(PatternInterface.SelectionItem)).IsSelected,
                    "The peer for the selected occurrence must report itself selected.");
                ((IVirtualizedItemProvider)itemPeer.GetPattern(PatternInterface.VirtualizedItem)).Realize();
                Verify.IsNotNull(repeater.TryGetElement(180), "Realize must create the selected occurrence.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the data-item peer of a scrolled-out selected row from a source that boxes values keeps its name after a garbage collection.")]
        public void VerifyGetSelectionDataItemPeerForBoxedValuesKeepsNameAfterCollection()
        {
            TableView tableView = null;
            AutomationPeer itemPeer = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableViewShell(new BoxingIntList(200), 600, 300);
                tableView.Columns.Add(MakeTextTemplateColumn("Value", "."));
                tableView.SelectionMode = TableViewSelectionMode.Single;
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                tableView.Select(2);
                tableView.UpdateLayout();
                GetBodyScroller(tableView).ChangeView(null, 2000.0, null, true);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(GetRowsRepeater(tableView).TryGetElement(2), "Precondition: the selected row must have scrolled out of realization.");
                var view = GetRowsRepeater(tableView).ItemsSourceView;
                Log.Comment($"The source hands out the same object on re-read: {ReferenceEquals(view.GetAt(2), view.GetAt(2))}.");
                itemPeer = new ProviderPeerProbe().ToPeer(RequireSelectionProvider(tableView).GetSelection()[0]);
            });

            // The box the peer was created for is referenced by nothing else.
            for (int i = 0; i < 2; ++i)
            {
                GC.Collect();
                GC.WaitForPendingFinalizers();
            }

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("2", itemPeer.GetName(), "The data-item peer must keep its name after the boxed item is collected.");
                Verify.IsTrue(((ISelectionItemProvider)itemPeer.GetPattern(PatternInterface.SelectionItem)).IsSelected,
                    "The data-item peer must still report itself selected.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies an unrealized row of DisplayMemberBinding columns is named from the bound values, as its realized row is.")]
        public void VerifyUnrealizedRowNameUsesDisplayMemberBinding()
        {
            TableView tableView = null;
            AutomationPeer itemPeer = null;
            string unrealizedName = null;
            // No ToString override, so a missing column value would surface as the type name.
            var items = Enumerable.Range(0, 200).Select(i => new PlainPerson { Name = $"Person {i}", Role = $"Role {i}" }).ToList();

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableViewShell(items, 600, 300);
                tableView.Columns.Add(new TableViewColumn { Header = "Name", DisplayMemberBinding = new Binding { Path = new PropertyPath("Name") } });
                tableView.Columns.Add(new TableViewColumn { Header = "Role", DisplayMemberBinding = new Binding { Path = new PropertyPath("Role") } });
                tableView.SelectionMode = TableViewSelectionMode.Single;
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                tableView.Select(150);
                tableView.UpdateLayout();
                Verify.IsNull(GetRowsRepeater(tableView).TryGetElement(150), "Precondition: the selected row must not be realized.");

                itemPeer = new ProviderPeerProbe().ToPeer(RequireSelectionProvider(tableView).GetSelection()[0]);
                unrealizedName = itemPeer.GetName();
                Verify.IsTrue(unrealizedName.Contains("Person 150") && unrealizedName.Contains("Role 150"),
                    $"The unrealized row must be named from its DisplayMemberBinding values (got '{unrealizedName}').");
                ((IVirtualizedItemProvider)itemPeer.GetPattern(PatternInterface.VirtualizedItem)).Realize();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var row = GetRowsRepeater(tableView).TryGetElement(150) as TableViewRow;
                Verify.IsNotNull(row, "Realize must create the selected row.");
                Verify.AreEqual(FrameworkElementAutomationPeer.CreatePeerForElement(row).GetName(), unrealizedName,
                    "An unrealized row must be named as it is once realized.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies an unrealized row is named through each DisplayMemberBinding's Converter, ConverterParameter and TargetNullValue, as its realized row is.")]
        public void VerifyUnrealizedRowNameAppliesDisplayMemberBindingConverter()
        {
            var items = Enumerable.Range(0, 200).Select(i => new PlainPerson { Name = $"Person {i}", Role = i == 150 ? null : $"Role {i}" }).ToList();
            var name = VerifyUnrealizedRowNamedAsRealized(items, tableView =>
            {
                tableView.Columns.Add(new TableViewColumn { Header = "Name", DisplayMemberBinding = new Binding { Path = new PropertyPath("Name"), Converter = new TagConverter(), ConverterParameter = "p" } });
                tableView.Columns.Add(new TableViewColumn { Header = "Role", DisplayMemberBinding = new Binding { Path = new PropertyPath("Role"), TargetNullValue = "No role" } });
            });
            Verify.IsTrue(name.Contains("[Person 150|p]") && name.Contains("No role"), $"The unrealized name must apply the converter and TargetNullValue (got '{name}').");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies an unrealized row is named from DisplayMemberBinding, not SortMemberPath, when they differ; columns without DisplayMemberBinding contribute nothing.")]
        public void VerifyUnrealizedRowNameIgnoresSortMemberPath()
        {
            var items = Enumerable.Range(0, 200).Select(i => new PlainPerson { Name = $"Person {i}", Role = $"Role {i}" }).ToList();
            var name = VerifyUnrealizedRowNamedAsRealized(items, tableView =>
            {
                tableView.Columns.Add(new TableViewColumn { Header = "Name", SortMemberPath = "Role", DisplayMemberBinding = new Binding { Path = new PropertyPath("Name") } });
                tableView.Columns.Add(new TableViewColumn { Header = "Sort only", SortMemberPath = "Role" });
            });
            Verify.AreEqual("Person 150", name, "Only the DisplayMemberBinding value may name the unrealized row.");
        }

        private string VerifyUnrealizedRowNamedAsRealized(List<PlainPerson> items, Action<TableView> addColumns)
        {
            TableView tableView = null;
            AutomationPeer itemPeer = null;
            string unrealizedName = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableViewShell(items, 600, 300);
                addColumns(tableView);
                tableView.SelectionMode = TableViewSelectionMode.Single;
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                tableView.Select(150);
                tableView.UpdateLayout();
                Verify.IsNull(GetRowsRepeater(tableView).TryGetElement(150), "Precondition: the selected row must not be realized.");
                itemPeer = new ProviderPeerProbe().ToPeer(RequireSelectionProvider(tableView).GetSelection()[0]);
                unrealizedName = itemPeer.GetName();
                ((IVirtualizedItemProvider)itemPeer.GetPattern(PatternInterface.VirtualizedItem)).Realize();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var row = GetRowsRepeater(tableView).TryGetElement(150) as TableViewRow;
                Verify.IsNotNull(row, "Realize must create the selected row.");
                Verify.AreEqual(FrameworkElementAutomationPeer.CreatePeerForElement(row).GetName(), unrealizedName,
                    "An unrealized row must be named as it is once realized.");
            });
            return unrealizedName;
        }

        private sealed class TagConverter : IValueConverter
        {
            public object Convert(object value, Type targetType, object parameter, string language) => $"[{value}|{parameter}]";
            public object ConvertBack(object value, Type targetType, object parameter, string language) => throw new NotSupportedException();
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a held data-item peer keeps its name when its row is realized, then forwards the row's enabled state, culture and ScrollItem.")]
        public void VerifyRealizedDataItemPeerForwardsRowState()
        {
            TableView tableView = null;
            AutomationPeer itemPeer = null;
            string unrealizedName = null;
            // No ToString override, so the item's own string is its type name.
            var items = Enumerable.Range(0, 200).Select(i => new PlainPerson { Name = $"Person {i}", Role = $"Role {i}" }).ToList();

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateNamedPeopleTable(items);
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                tableView.Select(150);
                tableView.UpdateLayout();
                Verify.IsNull(GetRowsRepeater(tableView).TryGetElement(150), "Precondition: the selected row must not be realized.");

                itemPeer = new ProviderPeerProbe().ToPeer(RequireSelectionProvider(tableView).GetSelection()[0]);
                unrealizedName = itemPeer.GetName();
                Verify.IsFalse(unrealizedName.Contains(nameof(PlainPerson)),
                    $"An unrealized row must not be named after its item's type (got '{unrealizedName}').");
                Verify.IsNull(itemPeer.GetPattern(PatternInterface.ScrollItem), "An unrealized row has no element to scroll into view.");
                ((IVirtualizedItemProvider)itemPeer.GetPattern(PatternInterface.VirtualizedItem)).Realize();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var row = GetRowsRepeater(tableView).TryGetElement(150) as TableViewRow;
                Verify.IsNotNull(row, "Realize must create the selected row.");
                var rowPeer = FrameworkElementAutomationPeer.CreatePeerForElement(row);
                Verify.AreEqual(rowPeer.GetName(), unrealizedName, "An unrealized row must be named as it is once realized.");
                Verify.AreEqual(rowPeer.GetCulture(), itemPeer.GetCulture(), "The held peer must report the row's culture.");

                Verify.IsTrue(itemPeer.IsEnabled(), "Precondition: the row is enabled.");
                row.IsEnabled = false;
                Verify.IsFalse(itemPeer.IsEnabled(), "The held peer must report a disabled row as disabled.");
                var selectionItem = (ISelectionItemProvider)itemPeer.GetPattern(PatternInterface.SelectionItem);
                VerifyFailsWithHResult(UIA_E_ELEMENTNOTENABLED, () => selectionItem.Select(), "A held provider cannot select its disabled realized row.");
                VerifyFailsWithHResult(UIA_E_ELEMENTNOTENABLED, () => selectionItem.AddToSelection(), "A held provider cannot add its disabled realized row.");
                VerifyFailsWithHResult(UIA_E_ELEMENTNOTENABLED, () => selectionItem.RemoveFromSelection(), "A held provider cannot remove its disabled realized row.");
                Verify.AreEqual(150, tableView.SelectedIndex, "Rejected mutations must preserve the selected row.");
                row.IsEnabled = true;

                Verify.IsNotNull(itemPeer.GetPattern(PatternInterface.ScrollItem) as IScrollItemProvider, "A realized row must offer ScrollItem.");
                var scroller = GetBodyScroller(tableView);
                scroller.ChangeView(null, scroller.VerticalOffset + scroller.ViewportHeight + 1, null, true);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var row = GetRowsRepeater(tableView).TryGetElement(150) as TableViewRow;
                Verify.IsNotNull(row, "Precondition: the row must still be realized.");
                Verify.IsFalse(IsInViewport(row, GetBodyScroller(tableView)), "Precondition: the row must be out of view.");
                ((IScrollItemProvider)itemPeer.GetPattern(PatternInterface.ScrollItem)).ScrollIntoView();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var row = GetRowsRepeater(tableView).TryGetElement(150) as TableViewRow;
                Verify.IsTrue(row != null && IsInViewport(row, GetBodyScroller(tableView)), "ScrollIntoView must bring the row into view.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a held data-item peer is parented with the realized rows after the TableView template is reapplied.")]
        public void VerifyDataItemPeerParentFollowsReappliedTemplate()
        {
            TableView tableView = null;
            AutomationPeer itemPeer = null;
            ItemsRepeater oldRepeater = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateNamedPeopleTable(MakeNamedPeople(200));
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                tableView.Select(150);
                tableView.UpdateLayout();
                itemPeer = new ProviderPeerProbe().ToPeer(RequireSelectionProvider(tableView).GetSelection()[0]);
                oldRepeater = GetRowsRepeater(tableView);

                var template = tableView.Template;
                tableView.Template = null;
                tableView.UpdateLayout();
                tableView.Template = template;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var repeater = GetRowsRepeater(tableView);
                Verify.AreNotSame(oldRepeater, repeater, "Precondition: reapplying the template must replace the rows repeater.");
                var row = repeater.TryGetElement(0);
                Verify.IsNotNull(row, "Precondition: the first row must be realized.");
                Verify.AreSame(FrameworkElementAutomationPeer.CreatePeerForElement(row).Navigate(AutomationNavigationDirection.Parent),
                    itemPeer.Navigate(AutomationNavigationDirection.Parent),
                    "A held data-item peer must have the same parent as the current realized rows.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies Realize fails, without scrolling or pinning the layout, when an ElementPrepared handler rebinds the data-item peer to another occurrence.")]
        public void VerifyDataItemPeerRealizeFailsWhenReboundDuringCreation()
        {
            TableView tableView = null;
            var items = MakeNamedPeople(200);
            items[180] = items[150];
            double offset = 0;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateNamedPeopleTable(items);
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var repeater = GetRowsRepeater(tableView);
                tableView.Select(150);
                tableView.UpdateLayout();
                Verify.IsNull(repeater.TryGetElement(150), "Precondition: the selected row must not be realized.");

                var itemPeer = new ProviderPeerProbe().ToPeer(RequireSelectionProvider(tableView).GetSelection()[0]);
                var virtualized = (IVirtualizedItemProvider)itemPeer.GetPattern(PatternInterface.VirtualizedItem);
                offset = GetBodyScroller(tableView).VerticalOffset;

                bool rebound = false;
                global::Windows.Foundation.TypedEventHandler<ItemsRepeater, ItemsRepeaterElementPreparedEventArgs> handler = (sender, args) =>
                {
                    if (args.Index == 150 && !rebound)
                    {
                        rebound = true;
                        tableView.Select(180);
                        RequireSelectionProvider(tableView).GetSelection();
                    }
                };
                repeater.ElementPrepared += handler;
                try
                {
                    VerifyElementNotAvailable(() => virtualized.Realize(), "Realize of a rebound peer");
                }
                finally
                {
                    repeater.ElementPrepared -= handler;
                }
                Verify.IsTrue(rebound, "Precondition: the handler must have rebound the peer.");
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var scroller = GetBodyScroller(tableView);
                Verify.AreEqual(offset, scroller.VerticalOffset, "A failed Realize must not scroll.");
                scroller.ChangeView(null, 3000.0, null, true);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var scroller = GetBodyScroller(tableView);
                var repeater = GetRowsRepeater(tableView);
                Verify.IsTrue(RealizedRowIndices(tableView).Any(i => IsInViewport((FrameworkElement)repeater.TryGetElement(i), scroller)),
                    "After a failed Realize, realized rows must follow the viewport.");
            });
        }

        [TestMethod]
        public void VerifySelectedNullItemRemainsAccessibleAfterRealize()
        {
            TableView table = null;
            AutomationPeer peer = null;
            var items = MakeNamedPeople(200);
            items[150] = null;
            items[180] = null;
            RunOnUIThread.Execute(() =>
            {
                table = CreateNamedPeopleTable(items);
                LoadContent(table);
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                table.Select(150);
                table.UpdateLayout();
                Verify.IsNull(GetRowsRepeater(table).TryGetElement(150));
                var probe = new ProviderPeerProbe();
                peer = probe.ToPeer(RequireSelectionProvider(table).GetSelection()[0]);
                var provider = (ISelectionItemProvider)peer.GetPattern(PatternInterface.SelectionItem);
                Verify.IsTrue(provider.IsSelected);
                ((IVirtualizedItemProvider)peer.GetPattern(PatternInterface.VirtualizedItem)).Realize();
                Verify.IsNotNull(GetRowsRepeater(table).TryGetElement(150));
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                var probe = new ProviderPeerProbe();
                var row = GetRowsRepeater(table).TryGetElement(150) as TableViewRow;
                Verify.IsNotNull(row, "The null row remains realized after bring-into-view completion.");
                var realized = probe.ToPeer(RequireSelectionProvider(table).GetSelection()[0]);
                Verify.AreEqual(peer.GetName(), realized.GetName(), "Realization must not make null data unavailable.");
                var realizedProvider = (ISelectionItemProvider)realized.GetPattern(PatternInterface.SelectionItem);
                Verify.IsTrue(realizedProvider.IsSelected);
                var grid = RequireGridProvider(table);
                var cellProvider = grid.GetItem(150, 0);
                Verify.IsNotNull(cellProvider, "A realized null data row is still a valid grid row.");
                var cell = probe.ToPeer(cellProvider);
                Verify.IsNotNull(cell);
                Verify.IsNotNull(cell.GetName(), "Reading the null data cell's name must not report element-not-available.");
                Verify.AreEqual(GetCellPeer(GetRowPeer(row), 0).GetName(), cell.GetName(), "Grid navigation and row children describe the same null data cell.");
                var gridItem = cell.GetPattern(PatternInterface.GridItem) as IGridItemProvider;
                Verify.IsNotNull(gridItem);
                Verify.AreEqual(150, gridItem.Row);
                Verify.AreEqual(0, gridItem.Column);
                Verify.IsNotNull(gridItem.ContainingGrid);
                Verify.AreSame(RequireTablePeer(table), probe.ToPeer(gridItem.ContainingGrid), "The null cell still belongs to its table.");
                realizedProvider.RemoveFromSelection();
                Verify.AreEqual(-1, table.SelectedIndex);
                table.ItemsSource = TableViewTreeTestHelpers.MakeShapingView(TableViewShapingTestHelpers.MakeShapedPeople(), "Role").View;
            });
            SettleLayout(table);
            RunOnUIThread.Execute(() =>
            {
                var header = new ProviderPeerProbe().ToPeer(RequireGridProvider(table).GetItem(0, 0));
                Verify.IsNotNull(header, "Grid navigation still exposes the group header.");
                Verify.AreEqual(AutomationControlType.Group, header.GetAutomationControlType(), "A header is not a null data row.");
                table.Select(0);
                Verify.AreEqual(-1, table.SelectedIndex, "A group header must not become a selected data row.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies an empty selection drops the cached data-item peer, so a later selection of the same row gets a new one.")]
        public void VerifyGetSelectionDropsDataItemPeerOnEmptySelection()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateNamedPeopleTable(MakeNamedPeople(200));
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                tableView.Select(150);
                tableView.UpdateLayout();
                Verify.IsNull(GetRowsRepeater(tableView).TryGetElement(150), "Precondition: the selected row must not be realized.");
                var first = new ProviderPeerProbe().ToPeer(RequireSelectionProvider(tableView).GetSelection()[0]);

                tableView.Deselect(150);
                var empty = RequireSelectionProvider(tableView).GetSelection();
                Verify.AreEqual(0, empty == null ? 0 : empty.Length, "Precondition: the selection must be empty.");

                tableView.Select(150);
                Verify.AreNotSame(first, new ProviderPeerProbe().ToPeer(RequireSelectionProvider(tableView).GetSelection()[0]),
                    "An empty selection must release the cached data-item peer.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the data-item peer follows the selected occurrence when an insert moves another occurrence of its item to the index it last had.")]
        public void VerifyDataItemPeerPrefersSelectedOccurrenceAfterInsert()
        {
            TableView tableView = null;
            var items = new global::System.Collections.ObjectModel.ObservableCollection<NamedPerson>(MakeNamedPeople(200));
            items[149] = items[150];

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateNamedPeopleTable(items);
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                tableView.Select(150);
                tableView.UpdateLayout();
                Verify.IsNull(GetRowsRepeater(tableView).TryGetElement(150), "Precondition: the selected row must not be realized.");
                var itemPeer = new ProviderPeerProbe().ToPeer(RequireSelectionProvider(tableView).GetSelection()[0]);
                var selectionItem = (ISelectionItemProvider)itemPeer.GetPattern(PatternInterface.SelectionItem);

                items.Insert(0, new NamedPerson { Name = "Inserted", Role = "Inserted" });
                tableView.UpdateLayout();
                Verify.AreEqual(151, tableView.SelectedIndex, "Precondition: the selection must move with the inserted row.");

                Verify.IsTrue(selectionItem.IsSelected, "The data-item peer must follow the selected occurrence, not the one now at its old index.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies SelectionItem calls on the data-item peer of an unrealized row fail with UIA_E_ELEMENTNOTENABLED on a disabled table, as the row peer's do.")]
        public void VerifyDataItemPeerSelectionItemFailsWhenTableIsDisabled()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateNamedPeopleTable(MakeNamedPeople(200));
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var selectionItem = RequireUnrealizedDataItemSelectionItem(tableView, 150);

                tableView.IsEnabled = false;
                tableView.UpdateLayout();
                VerifyFailsWithHResult(UIA_E_ELEMENTNOTENABLED, () => selectionItem.RemoveFromSelection(), "RemoveFromSelection() on a disabled table must fail.");
                Verify.AreEqual(150, tableView.SelectedIndex, "A failed RemoveFromSelection() must leave the row selected.");

                tableView.IsEnabled = true;
                tableView.Select(0);
                tableView.IsEnabled = false;
                tableView.UpdateLayout();
                VerifyFailsWithHResult(UIA_E_ELEMENTNOTENABLED, () => selectionItem.Select(), "Select() on a disabled table must fail.");
                VerifyFailsWithHResult(UIA_E_ELEMENTNOTENABLED, () => selectionItem.AddToSelection(), "AddToSelection() on a disabled table must fail.");
                Verify.AreEqual(0, tableView.SelectedIndex, "Failed calls on a disabled table must leave the selection unchanged.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies AddToSelection on the data-item peer of an unrealized row fails with UIA_E_INVALIDOPERATION in Single mode when another row is selected, as the row peer's does.")]
        public void VerifyDataItemPeerAddToSelectionFailsWhenAnotherRowIsSelectedInSingleMode()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateNamedPeopleTable(MakeNamedPeople(200));
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var selectionItem = RequireUnrealizedDataItemSelectionItem(tableView, 150);

                selectionItem.AddToSelection();
                Verify.AreEqual(150, tableView.SelectedIndex, "AddToSelection() on the selected row must succeed.");

                tableView.Select(0);
                tableView.UpdateLayout();
                int selectionChangedCount = 0;
                tableView.SelectionChanged += (s, e) => selectionChangedCount++;

                VerifyFailsWithHResult(UIA_E_INVALIDOPERATION, () => selectionItem.AddToSelection(),
                    "AddToSelection() on another row of a single-select table must fail.");
                tableView.UpdateLayout();
                Verify.AreEqual(0, tableView.SelectedIndex, "A failed AddToSelection() must leave the selection on row 0.");
                Verify.IsFalse(selectionItem.IsSelected, "The data-item peer's row must not become selected.");
                Verify.AreEqual(0, selectionChangedCount, "A failed AddToSelection() must not raise SelectionChanged.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the row peer's SelectionItem calls act on its own row when an app-derived IsEnabledCore inserts a row before it.")]
        public void VerifyRowPeerSelectionItemResolvesRowAfterEnabledCheck()
        {
            TableView tableView = null;
            var items = new global::System.Collections.ObjectModel.ObservableCollection<NamedPerson>(MakeNamedPeople(20));

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateNamedPeopleTable(items);
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var target = items[3];
                var row = GetRowsRepeater(tableView).TryGetElement(3) as TableViewRow;
                Verify.IsNotNull(row, "Precondition: the target row must be realized.");
                var peer = new InsertingOnEnabledQueryRowPeer(row);
                var selectionItem = (ISelectionItemProvider)peer;
                int inserted = 0;
                Action insertBefore = () => items.Insert(0, new NamedPerson { Name = $"Inserted {++inserted}", Role = "Inserted" });

                peer.OnEnabledQuery = insertBefore;
                selectionItem.Select();
                Verify.AreEqual(1, inserted, "Precondition: the enabled check must have inserted a row.");
                Verify.AreSame(target, tableView.SelectedItem, "Select() must select the peer's own row.");

                peer.OnEnabledQuery = insertBefore;
                selectionItem.AddToSelection();
                Verify.AreSame(target, tableView.SelectedItem, "AddToSelection() on the selected row must succeed and keep it selected.");

                peer.OnEnabledQuery = insertBefore;
                selectionItem.RemoveFromSelection();
                Verify.AreEqual(3, inserted, "Precondition: each call must have inserted a row.");
                Verify.AreEqual(-1, tableView.SelectedIndex, "RemoveFromSelection() must deselect the peer's own row.");
            });
        }

        private sealed class InsertingOnEnabledQueryRowPeer : TableViewRowAutomationPeer
        {
            public InsertingOnEnabledQueryRowPeer(TableViewRow owner) : base(owner) { }

            public Action OnEnabledQuery { get; set; }

            protected override bool IsEnabledCore()
            {
                var action = OnEnabledQuery;
                OnEnabledQuery = null;
                action?.Invoke();
                return base.IsEnabledCore();
            }
        }

        private static ISelectionItemProvider RequireUnrealizedDataItemSelectionItem(TableView tableView, int index)
        {
            tableView.Select(index);
            tableView.UpdateLayout();
            Verify.IsNull(GetRowsRepeater(tableView).TryGetElement(index), "Precondition: the selected row must not be realized.");
            var itemPeer = new ProviderPeerProbe().ToPeer(RequireSelectionProvider(tableView).GetSelection()[0]);
            Verify.IsTrue(itemPeer.IsOffscreen(), "Precondition: the selection must be reported through the off-screen data-item peer.");
            var selectionItem = itemPeer.GetPattern(PatternInterface.SelectionItem) as ISelectionItemProvider;
            Verify.IsNotNull(selectionItem, "The data-item peer must offer SelectionItem.");
            return selectionItem;
        }

        private static bool IsInViewport(FrameworkElement element, ScrollViewer scroller)
        {
            var top = element.TransformToVisual(scroller).TransformPoint(new global::Windows.Foundation.Point(0, 0)).Y;
            return top >= -0.5 && top + element.ActualHeight <= scroller.ViewportHeight + 0.5;
        }

        private sealed class PlainPerson
        {
            public string Name { get; set; }

            public string Role { get; set; }
        }

        // A non-generic list that hands out a new box on every read, so its items have no stable identity.
        private sealed class BoxingIntList : global::System.Collections.IList
        {
            private readonly int[] _values;

            public BoxingIntList(int count) { _values = Enumerable.Range(0, count).ToArray(); }

            public object this[int index] { get => (object)_values[index]; set => throw new global::System.NotSupportedException(); }
            public bool IsFixedSize => true;
            public bool IsReadOnly => true;
            public int Count => _values.Length;
            public bool IsSynchronized => false;
            public object SyncRoot => this;
            public int Add(object value) => throw new global::System.NotSupportedException();
            public void Clear() => throw new global::System.NotSupportedException();
            public bool Contains(object value) => IndexOf(value) >= 0;
            public int IndexOf(object value) => value is int i ? global::System.Array.IndexOf(_values, i) : -1;
            public void Insert(int index, object value) => throw new global::System.NotSupportedException();
            public void Remove(object value) => throw new global::System.NotSupportedException();
            public void RemoveAt(int index) => throw new global::System.NotSupportedException();
            public void CopyTo(global::System.Array array, int index) => _values.CopyTo(array, index);
            public global::System.Collections.IEnumerator GetEnumerator() => _values.GetEnumerator();
        }

        private static void VerifyElementNotAvailable(Action action, string what)
        {
            int hr = 0;
            try
            {
                action();
            }
            catch (global::System.Exception e)
            {
                hr = e.HResult;
            }
            Verify.AreEqual(unchecked((int)0x80040201), hr, $"{what} must fail with UIA_E_ELEMENTNOTAVAILABLE for a removed item.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies GetSelection reports a realized selected row through that row's own peer.")]
        public void VerifyGetSelectionReturnsRealizedRowPeer()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateNamedPeopleTable(MakeNamedPeople(200));
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() => GetBodyScroller(tableView).ChangeView(null, 2000.0, null, true));
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var index = RealizedRowIndices(tableView).First();
                tableView.Select(index);
                tableView.UpdateLayout();

                var row = GetRowsRepeater(tableView).TryGetElement(index);
                Verify.IsNotNull(row, "Precondition: the selected row must be realized.");

                var selected = RequireSelectionProvider(tableView).GetSelection();
                Verify.AreEqual(1, selected == null ? 0 : selected.Length, "GetSelection must report the selected row.");
                Verify.AreSame(RowPeerOf(row), new ProviderPeerProbe().ToPeer(selected[0]),
                    "A realized selected row must be reported through the peer UIA sees for it.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a held row element never reads or acts on the item its row is recycled to by filtering; it reports ElementNotAvailable (#12444).")]
        public void VerifyHeldRowPeerNeverActsOnReplacementItem()
        {
            var people = MakeNamedPeople(60);
            CollectionViewSource source = null;
            TableView tableView = null;
            TableViewRow container = null;
            NamedPerson heldItem = null;
            AutomationPeer held = null;
            ISelectionItemProvider selection = null;
            IScrollItemProvider scrollItem = null;

            RunOnUIThread.Execute(() =>
            {
                source = new CollectionViewSource { Source = people };
                tableView = CreateNamedPeopleTable(source.View);
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                container = (TableViewRow)GetRowsRepeater(tableView).TryGetElement(3);
                heldItem = (NamedPerson)container.DataContext;
                held = RowPeerOf(container);
                Verify.AreNotSame(FrameworkElementAutomationPeer.CreatePeerForElement(container), held, "UIA must see the row through its item peer.");
                Verify.IsTrue(held.GetName().StartsWith(heldItem.Name + ","), $"Precondition: the held peer names {heldItem.Name}, saw '{held.GetName()}'.");
                selection = (ISelectionItemProvider)held.GetPattern(PatternInterface.SelectionItem);
                scrollItem = (IScrollItemProvider)held.GetPattern(PatternInterface.ScrollItem);
                ((ICollectionViewShaping)source.View).Filter = o => o != heldItem;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var repeater = GetRowsRepeater(tableView);
                Verify.IsTrue(repeater.GetElementIndex(container) >= 0 && !ReferenceEquals(container.DataContext, heldItem),
                    "Precondition: the held peer's row must now show another item.");
                tableView.DeselectAll();

                VerifyElementNotAvailable(() => held.GetName(), "Name");
                VerifyElementNotAvailable(() => held.GetPattern(PatternInterface.SelectionItem), "GetPattern");
                VerifyElementNotAvailable(() => held.GetBoundingRectangle(), "BoundingRectangle");
                VerifyElementNotAvailable(() => held.Navigate(AutomationNavigationDirection.Parent), "Navigate");
                VerifyElementNotAvailable(() => held.GetChildren(), "GetChildren");
                VerifyElementNotAvailable(() => held.GetLevel(), "Level");
                VerifyElementNotAvailable(() => held.GetPositionInSet(), "PositionInSet");
                VerifyElementNotAvailable(() => held.GetSizeOfSet(), "SizeOfSet");
                VerifyElementNotAvailable(() => selection.Select(), "Select");
                VerifyElementNotAvailable(() => selection.AddToSelection(), "AddToSelection");
                VerifyElementNotAvailable(() => selection.RemoveFromSelection(), "RemoveFromSelection");
                VerifyElementNotAvailable(() => { var _ = selection.IsSelected; }, "IsSelected");
                VerifyElementNotAvailable(() => scrollItem.ScrollIntoView(), "ScrollIntoView");
                Verify.IsNull(tableView.SelectedItem, "No call on the held peer may select the row's new item.");

                foreach (var row in GetRealizedRows(tableView).Where(r => repeater.GetElementIndex(r) >= 0))
                {
                    Verify.AreNotSame(held, RowPeerOf(row), "No row may expose the stale peer.");
                }
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a recycled row exposes a fresh, working peer for its new item, while its previous peer keeps naming its own item: name, selection, navigation, cells and FindItemByProperty (#12444).")]
        public void VerifyRecycledRowExposesWorkingPeerForItsItem()
        {
            TableView tableView = null;
            var items = MakeNamedPeople(200);
            var before = new Dictionary<TableViewRow, (AutomationPeer peer, NamedPerson item)>();

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateNamedPeopleTable(items);
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                foreach (var row in GetRealizedRows(tableView))
                {
                    before[row] = (RowPeerOf(row), (NamedPerson)row.DataContext);
                }
                GetBodyScroller(tableView).ChangeView(null, 2000.0, null, true);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var repeater = GetRowsRepeater(tableView);
                var probe = new ProviderPeerProbe();
                var container = (IItemContainerProvider)RequireTablePeer(tableView).GetPattern(PatternInterface.ItemContainer);
                var rows = GetRealizedRows(tableView).Where(r => repeater.GetElementIndex(r) >= 0).OrderBy(r => repeater.GetElementIndex(r)).ToList();
                var recycled = 0;
                AutomationPeer stale = null;
                NamedPerson staleItem = null;
                var withNext = 0;

                foreach (var row in rows)
                {
                    var item = (NamedPerson)row.DataContext;
                    var peer = RowPeerOf(row);
                    if (before.TryGetValue(row, out var old))
                    {
                        recycled++;
                        stale = old.peer;
                        staleItem = old.item;
                        Verify.AreNotSame(old.peer, peer, $"{item.Name}'s recycled row must expose a new peer.");
                        var oldName = old.peer.GetName();
                        Verify.IsTrue(oldName.StartsWith(old.item.Name + ","),
                            $"The row's previous peer must keep naming {old.item.Name}, not the row's new item; saw '{oldName}'.");
                    }
                    Verify.IsTrue(peer.GetName().StartsWith(item.Name + ","), $"{item.Name}'s row must expose a peer naming it; saw '{peer.GetName()}'.");

                    var parent = peer.Navigate(AutomationNavigationDirection.Parent) as AutomationPeer;
                    Verify.IsTrue(parent != null && parent.GetChildren().Any(child => (child.EventsSource ?? child) == peer), $"{item.Name}'s parent must list its peer.");
                    if (peer.Navigate(AutomationNavigationDirection.NextSibling) is AutomationPeer sibling)
                    {
                        withNext++;
                        var back = sibling.Navigate(AutomationNavigationDirection.PreviousSibling) as AutomationPeer;

                        Verify.AreSame(peer, back?.EventsSource ?? back, $"Next then Previous from {item.Name} must come back to it.");
                    }
                    var cells = peer.GetChildren();
                    Verify.IsTrue(cells != null && cells.Count > 0, $"{item.Name}'s peer must expose its cells.");
                    Verify.AreSame(peer, cells[0].Navigate(AutomationNavigationDirection.Parent), $"{item.Name}'s cells must be parented to its peer.");

                    ((ISelectionItemProvider)peer.GetPattern(PatternInterface.SelectionItem)).Select();
                    Verify.AreSame(item, tableView.SelectedItem, $"Select on {item.Name}'s peer must select {item.Name}.");
                }
                Verify.IsTrue(recycled > 0, "Precondition: at least one row must have been recycled to another item.");
                Verify.IsTrue(withNext > 0, "Row peers must reach their siblings.");

                var next = probe.ToPeer(container.FindItemByProperty(probe.ToProvider(RowPeerOf(rows[0])), null, null));
                Verify.AreSame(RowPeerOf(rows[1]), next, "FindItemByProperty after a row's peer must return the next row's peer.");
                var afterStale = probe.ToPeer(container.FindItemByProperty(probe.ToProvider(stale), null, null));
                var expectedAfterStale = items[items.IndexOf(staleItem) + 1].Name;
                Verify.IsTrue(afterStale != null && afterStale.GetName().StartsWith(expectedAfterStale + ","),
                    $"FindItemByProperty after a recycled row's previous peer must continue after its item, at {expectedAfterStale}; saw '{afterStale?.GetName()}'.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a held row element reports ElementNotAvailable once its item is removed or replaced, or ItemsSource is replaced, and after the table is gone (#12444).")]
        public void VerifyHeldRowPeerIsGoneAfterRemoveOrReplace()
        {
            TableView tableView = null;
            AutomationPeer held = null;
            ISelectionItemProvider selection = null;
            var items = new global::System.Collections.ObjectModel.ObservableCollection<NamedPerson>(MakeNamedPeople(50));
            var steps = new (string what, Action<int> change)[]
            {
                ("its item was removed", index => items.RemoveAt(index)),
                ("its item was replaced", index => items[index] = new NamedPerson { Name = "Replacement", Role = "Role" }),
                ("ItemsSource was replaced", _ => tableView.ItemsSource = MakeNamedPeople(50)),
            };

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateNamedPeopleTable(items);
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            foreach (var (what, change) in steps)
            {
                RunOnUIThread.Execute(() =>
                {
                    held = RowPeerOf(GetRowsRepeater(tableView).TryGetElement(2));
                    Verify.IsNotNull(held.GetName(), $"Precondition: the held peer answers before {what}.");
                    selection = (ISelectionItemProvider)held.GetPattern(PatternInterface.SelectionItem);
                    change(2);
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    VerifyElementNotAvailable(() => held.GetName(), $"Name after {what}");
                    VerifyElementNotAvailable(() => selection.Select(), $"Select after {what}");
                    Verify.IsNull(tableView.SelectedItem, $"Select on the held peer must not select anything after {what}.");
                });
            }

            RunOnUIThread.Execute(() => Content = null);
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                tableView = null;
                global::System.GC.Collect();
                global::System.GC.WaitForPendingFinalizers();
                VerifyElementNotAvailable(() => held.GetName(), "Name after the table was released");
                VerifyElementNotAvailable(() => held.GetPattern(PatternInterface.SelectionItem), "GetPattern after the table was released");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a held cell element reports ElementNotAvailable once its row's item is replaced, with or without a row peer, instead of describing the replacement (#12444).")]
        public void VerifyHeldCellPeerIsGoneAfterReplace()
        {
            TableView tableView = null;
            AutomationPeer viaRowPeer = null;
            AutomationPeer withoutRowPeer = null;
            var items = new global::System.Collections.ObjectModel.ObservableCollection<NamedPerson>(MakeNamedPeople(50));

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateNamedPeopleTable(items);
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var repeater = GetRowsRepeater(tableView);
                viaRowPeer = GetCellPeer((TableViewRow)repeater.TryGetElement(2), 0);
                // Row 3 never gets a peer: its cell's peer comes straight from the cell element.
                withoutRowPeer = FrameworkElementAutomationPeer.CreatePeerForElement(GetRowCell((TableViewRow)repeater.TryGetElement(3), 0));
                Verify.IsTrue(viaRowPeer.GetName().Contains("Person 2"), $"Precondition: the held cell describes Person 2, saw '{viaRowPeer.GetName()}'.");
                Verify.IsTrue(withoutRowPeer.GetName().Contains("Person 3"), $"Precondition: the held cell describes Person 3, saw '{withoutRowPeer.GetName()}'.");
                items[2] = new NamedPerson { Name = "Replacement 2", Role = "Role" };
                items[3] = new NamedPerson { Name = "Replacement 3", Role = "Role" };
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                VerifyElementNotAvailable(() => viaRowPeer.GetName(), "Name of the cell held through its row peer");
                VerifyElementNotAvailable(() => withoutRowPeer.GetName(), "Name of the cell held without a row peer");

                var repeater = GetRowsRepeater(tableView);
                foreach (var index in new[] { 2, 3 })
                {
                    var live = FrameworkElementAutomationPeer.CreatePeerForElement(GetRowCell((TableViewRow)repeater.TryGetElement(index), 0));
                    Verify.IsTrue(live.GetName().Contains($"Replacement {index}"), $"The live cell at row {index} must describe its replacement, saw '{live.GetName()}'.");
                }
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies FindItemByProperty accepts GetSelection's element for an unrealized selected row as its start and returns the next row.")]
        public void VerifyFindItemByPropertyStartsAfterUnrealizedSelectedRow()
        {
            TableView tableView = null;
            var items = MakeNamedPeople(200);

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateNamedPeopleTable(items);
                LoadContent(tableView);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                const int target = 150;
                tableView.Select(target);
                tableView.UpdateLayout();
                Verify.IsNull(GetRowsRepeater(tableView).TryGetElement(target), "Precondition: the selected row must not be realized.");

                var probe = new ProviderPeerProbe();
                var selected = RequireSelectionProvider(tableView).GetSelection();
                Verify.AreEqual(1, selected.Length, "Precondition: GetSelection reports the unrealized selected row.");

                var container = (IItemContainerProvider)RequireTablePeer(tableView).GetPattern(PatternInterface.ItemContainer);
                var next = probe.ToPeer(container.FindItemByProperty(selected[0], null, null));
                Verify.IsNotNull(next, "FindItemByProperty must resolve the unrealized selected row's element as its start.");
                Verify.IsTrue(next.GetName().Contains($"Person {target + 1}"), $"FindItemByProperty must return the row after the selection, saw '{next.GetName()}'.");
            });
        }

        // Releases the row a lookup realized and lets the repeater reuse it for rows near the top.
        // Runs off the UI thread.
        private static void RecycleMadeRows(TableView tableView)
        {
            SettleLayout(tableView);
            ScrollBodyTo(tableView, ScrollAxis.Vertical, 200.0);
            ScrollBodyTo(tableView, ScrollAxis.Vertical, 0.0);
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a row FindItemByProperty realized off-screen does not stay the repeater's anchor, so the viewport's rows stay realized.")]
        public void VerifyFindItemByPropertyFarRowReleasesAnchor()
        {
            const int target = 150;
            TableView tableView = null;
            var items = MakeNamedPeople(200);

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateNamedPeopleTable(items);
                LoadContent(tableView);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                // A selected row has a container-free peer, so the lookup after it realizes the target off-screen.
                tableView.Select(target - 1);
                tableView.UpdateLayout();
                Verify.IsNull(GetRowsRepeater(tableView).TryGetElement(target), "Precondition: the target row must not be realized.");

                var selected = RequireSelectionProvider(tableView).GetSelection();
                var container = (IItemContainerProvider)RequireTablePeer(tableView).GetPattern(PatternInterface.ItemContainer);
                var found = new ProviderPeerProbe().ToPeer(container.FindItemByProperty(selected[0], null, null));
                Verify.IsNotNull(found, "FindItemByProperty must return the off-screen row.");
                Verify.IsTrue(found.GetName().Contains($"Person {target}"), $"FindItemByProperty must return the row after the selection, saw '{found.GetName()}'.");
            });

            RecycleMadeRows(tableView);

            RunOnUIThread.Execute(() =>
            {
                var repeater = GetRowsRepeater(tableView);
                Verify.IsNull(repeater.TryGetElement(target), "The found row must have been released.");
                Verify.IsNotNull(repeater.TryGetElement(0), "The top rows must stay realized after the lookup; a stuck anchor leaves the viewport blank.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a row FindItemByProperty realized off-screen stays a valid startAfter after its row recycles, without scrolling or keeping the row realized.")]
        public void VerifyFindItemByPropertyFoundRowContinuesAfterRecycle()
        {
            const int target = 150;
            TableView tableView = null;
            IRawElementProviderSimple foundProvider = null;
            AutomationPeer found = null;
            var items = MakeNamedPeople(200);

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateNamedPeopleTable(items);
                LoadContent(tableView);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                tableView.Select(target - 1);
                tableView.UpdateLayout();
                Verify.IsNull(GetRowsRepeater(tableView).TryGetElement(target), "Precondition: the target row must not be realized.");

                var selected = RequireSelectionProvider(tableView).GetSelection();
                var container = (IItemContainerProvider)RequireTablePeer(tableView).GetPattern(PatternInterface.ItemContainer);
                foundProvider = container.FindItemByProperty(selected[0], null, null);
                found = new ProviderPeerProbe().ToPeer(foundProvider);
                Verify.IsTrue(found.GetName().StartsWith($"Person {target},"), $"Precondition: the lookup must return the target, saw '{found.GetName()}'.");
            });

            RecycleMadeRows(tableView);

            RunOnUIThread.Execute(() =>
            {
                var repeater = GetRowsRepeater(tableView);
                Verify.IsNull(repeater.TryGetElement(target), "Precondition: the found row must have been released.");
                Verify.IsTrue(found.GetName().StartsWith($"Person {target},"), $"The found element must keep naming its item after its row recycles, saw '{found.GetName()}'.");

                var offset = GetBodyScroller(tableView).VerticalOffset;
                var probe = new ProviderPeerProbe();
                var container = (IItemContainerProvider)RequireTablePeer(tableView).GetPattern(PatternInterface.ItemContainer);
                var next = probe.ToPeer(container.FindItemByProperty(foundProvider, null, null));
                Verify.IsNotNull(next, "The found element must remain a valid startAfter after its row recycles.");
                Verify.AreSame(RowPeerOf(repeater.TryGetElement(target + 1)), next, "Lookup must continue at the row after the found element.");
                Verify.AreEqual(offset, GetBodyScroller(tableView).VerticalOffset, "Lookup must not scroll.");
                Verify.IsNotNull(repeater.TryGetElement(0), "The top rows must stay realized after the lookup.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a detached row element follows its item when the source moves it, and becomes unavailable once the item is removed.")]
        public void VerifyDetachedRowPeerFollowsMoveAndIsGoneAfterRemove()
        {
            const int target = 150;
            TableView tableView = null;
            IRawElementProviderSimple foundProvider = null;
            AutomationPeer found = null;
            var items = new global::System.Collections.ObjectModel.ObservableCollection<NamedPerson>(MakeNamedPeople(200));
            var person = items[target];

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateNamedPeopleTable(items);
                LoadContent(tableView);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                tableView.Select(target - 1);
                tableView.UpdateLayout();
                var selected = RequireSelectionProvider(tableView).GetSelection();
                var container = (IItemContainerProvider)RequireTablePeer(tableView).GetPattern(PatternInterface.ItemContainer);
                foundProvider = container.FindItemByProperty(selected[0], null, null);
                found = new ProviderPeerProbe().ToPeer(foundProvider);
                Verify.IsTrue(found.GetName().StartsWith($"{person.Name},"), $"Precondition: the lookup must return the target, saw '{found.GetName()}'.");
            });

            RecycleMadeRows(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(GetRowsRepeater(tableView).TryGetElement(target), "Precondition: the found row must have been released.");
                items.Move(target, 20);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var container = (IItemContainerProvider)RequireTablePeer(tableView).GetPattern(PatternInterface.ItemContainer);
                Verify.IsTrue(found.GetName().StartsWith($"{person.Name},"), $"The element must follow its moved item, saw '{found.GetName()}'.");
                var next = new ProviderPeerProbe().ToPeer(container.FindItemByProperty(foundProvider, null, null));
                Verify.IsTrue(next != null && next.GetName().StartsWith($"{items[21].Name},"),
                    $"Lookup must continue after the item's new position, at {items[21].Name}; saw '{next?.GetName()}'.");
                items.Remove(person);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var container = (IItemContainerProvider)RequireTablePeer(tableView).GetPattern(PatternInterface.ItemContainer);
                VerifyElementNotAvailable(() => found.GetName(), "Name after the item was removed");
                Verify.IsNull(container.FindItemByProperty(foundProvider, null, null), "A removed item's element must not be a valid startAfter.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a detached row element whose item occurs more than once becomes unavailable once the source shifts, rather than naming another occurrence.")]
        public void VerifyDetachedDuplicateRowPeerIsGoneAfterShift()
        {
            const int target = 150;
            TableView tableView = null;
            IRawElementProviderSimple foundProvider = null;
            var items = new global::System.Collections.ObjectModel.ObservableCollection<NamedPerson>(MakeNamedPeople(200));
            items[10] = items[target];

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateNamedPeopleTable(items);
                LoadContent(tableView);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                tableView.Select(target - 1);
                tableView.UpdateLayout();
                var selected = RequireSelectionProvider(tableView).GetSelection();
                var container = (IItemContainerProvider)RequireTablePeer(tableView).GetPattern(PatternInterface.ItemContainer);
                foundProvider = container.FindItemByProperty(selected[0], null, null);
                Verify.IsNotNull(foundProvider, "Precondition: the lookup must return the target.");
            });

            RecycleMadeRows(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(GetRowsRepeater(tableView).TryGetElement(target), "Precondition: the found row must have been released.");
                var container = (IItemContainerProvider)RequireTablePeer(tableView).GetPattern(PatternInterface.ItemContainer);
                var next = new ProviderPeerProbe().ToPeer(container.FindItemByProperty(foundProvider, null, null));
                Verify.IsTrue(next != null && next.GetName().StartsWith($"{items[target + 1].Name},"),
                    $"Before the source changes, lookup must continue after the found occurrence; saw '{next?.GetName()}'.");
                items.Insert(0, new NamedPerson { Name = "Inserted", Role = "Role" });
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var container = (IItemContainerProvider)RequireTablePeer(tableView).GetPattern(PatternInterface.ItemContainer);
                Verify.IsNull(container.FindItemByProperty(foundProvider, null, null),
                    "Once the source shifts, a detached element cannot tell which occurrence it was and must not be a valid startAfter.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a row of a string source that FindItemByProperty realized off-screen stays a valid startAfter after its row recycles, and keeps naming its value after the source shifts.")]
        public void VerifyFindItemByPropertyFoundStringRowContinuesAfterRecycle()
        {
            const int target = 150;
            TableView tableView = null;
            IRawElementProviderSimple foundProvider = null;
            AutomationPeer found = null;
            var items = new global::System.Collections.ObjectModel.ObservableCollection<string>(Enumerable.Range(0, 200).Select(i => $"Value {i}"));

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableViewShell(items, 600, 300);
                tableView.Columns.Add(MakeTextTemplateColumn("Value", "."));
                tableView.SelectionMode = TableViewSelectionMode.Single;
                LoadContent(tableView);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                tableView.Select(target - 1);
                tableView.UpdateLayout();
                Verify.IsNull(GetRowsRepeater(tableView).TryGetElement(target), "Precondition: the target row must not be realized.");
                var selected = RequireSelectionProvider(tableView).GetSelection();
                var container = (IItemContainerProvider)RequireTablePeer(tableView).GetPattern(PatternInterface.ItemContainer);
                foundProvider = container.FindItemByProperty(selected[0], null, null);
                found = new ProviderPeerProbe().ToPeer(foundProvider);
                Verify.AreEqual($"Value {target}", found.GetName(), "Precondition: the lookup must return the target.");
            });

            RecycleMadeRows(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(GetRowsRepeater(tableView).TryGetElement(target), "Precondition: the found row must have been released.");
                var container = (IItemContainerProvider)RequireTablePeer(tableView).GetPattern(PatternInterface.ItemContainer);
                var next = new ProviderPeerProbe().ToPeer(container.FindItemByProperty(foundProvider, null, null));
                Verify.IsTrue(next != null && next.GetName() == $"Value {target + 1}",
                    $"The found string row must remain a valid startAfter after its row recycles; saw '{next?.GetName()}'.");
                items.Insert(0, "Inserted");
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                // After the shift, the element either still names its value or is gone; it never names another row.
                string name = null;
                try { name = found.GetName(); } catch (global::System.Exception) { }
                Verify.IsTrue(name == null || name == $"Value {target}", $"The element must never name another row after the source shifts; saw '{name}'.");
                var container = (IItemContainerProvider)RequireTablePeer(tableView).GetPattern(PatternInterface.ItemContainer);
                var next = new ProviderPeerProbe().ToPeer(container.FindItemByProperty(foundProvider, null, null));
                Verify.IsTrue(next == null || next.GetName() == $"Value {target + 1}",
                    $"Lookup after the shift must not continue from another row; saw '{next?.GetName()}'.");
            });
        }
        [TestMethod]
        [TestProperty("Description", "Verifies a group header FindItemByProperty realized off-screen stays a valid startAfter after its header recycles.")]
        public void VerifyFindItemByPropertyFoundGroupContinuesAfterRecycle()
        {
            TableView tableView = null;
            IRawElementProviderSimple foundProvider = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateManyGroupsTable();
                LoadContent(tableView);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var repeater = GetRowsRepeater(tableView);
                var probe = new ProviderPeerProbe();
                var container = (IItemContainerProvider)RequireTablePeer(tableView).GetPattern(PatternInterface.ItemContainer);
                // Each group has a header and ten data rows. G6's header follows G5's last row.
                var start = probe.ToProvider(RowPeerOf(repeater.GetOrCreateElement(65)));
                Verify.IsNull(repeater.TryGetElement(66), "Precondition: G6's header must not be realized.");
                foundProvider = container.FindItemByProperty(start, AutomationElementIdentifiers.ControlTypeProperty, (int)AutomationControlType.Group);
                Verify.AreSame(RowPeerOf(repeater.TryGetElement(66)), probe.ToPeer(foundProvider), "Precondition: the lookup must return G6's header.");
            });

            RecycleMadeRows(tableView);

            RunOnUIThread.Execute(() =>
            {
                var repeater = GetRowsRepeater(tableView);
                Verify.IsNull(repeater.TryGetElement(66), "Precondition: G6's header must have been released.");

                var container = (IItemContainerProvider)RequireTablePeer(tableView).GetPattern(PatternInterface.ItemContainer);
                var next = new ProviderPeerProbe().ToPeer(container.FindItemByProperty(foundProvider, null, null));
                Verify.IsNotNull(next, "The found group element must remain a valid startAfter after its header recycles.");
                Verify.AreSame(RowPeerOf(repeater.TryGetElement(67)), next, "Lookup must continue at G6's first data row.");
                Verify.IsNotNull(repeater.TryGetElement(0), "The top rows must stay realized after the lookup.");
            });
        }
        public void VerifyGridGetItemFarCellSurvivesRecycle()
        {
            const int target = 150;
            TableView tableView = null;
            IRawElementProviderSimple cellProvider = null;
            var items = MakeNamedPeople(200);

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateNamedPeopleTable(items);
                LoadContent(tableView);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(GetRowsRepeater(tableView).TryGetElement(target), "Precondition: the target row must not be realized.");
                cellProvider = RequireGridProvider(tableView).GetItem(target, 1);
                Verify.IsNotNull(cellProvider, "GetItem must return a provider for an off-screen cell.");
            });

            RecycleMadeRows(tableView);

            RunOnUIThread.Execute(() =>
            {
                var repeater = GetRowsRepeater(tableView);
                Verify.IsNull(repeater.TryGetElement(target), "Precondition: the cell's row must have been released.");
                Verify.IsNotNull(repeater.TryGetElement(0), "The top rows must stay realized after the lookup; a stuck anchor leaves the viewport blank.");

                var cell = new ProviderPeerProbe().ToPeer(cellProvider);
                Verify.IsTrue(cell.GetName().Contains($"Role {target}"), $"The cell must still describe its item after recycling, saw '{cell.GetName()}'.");

                var gridItem = (IGridItemProvider)cell.GetPattern(PatternInterface.GridItem);
                Verify.AreEqual(target, gridItem.Row, "The cell must report its item's row.");
                Verify.AreEqual(1, gridItem.Column, "The cell must report its column.");

                var virtualized = cell.GetPattern(PatternInterface.VirtualizedItem) as IVirtualizedItemProvider;
                Verify.IsNotNull(virtualized, "An unrealized cell must advertise VirtualizedItem.");
                virtualized.Realize();
                tableView.UpdateLayout();
                Verify.IsNotNull(repeater.TryGetElement(target), "Realize must realize the cell's row.");

                var scrollItem = cell.GetPattern(PatternInterface.ScrollItem) as IScrollItemProvider;
                Verify.IsNotNull(scrollItem, "A realized cell must advertise ScrollItem.");
                scrollItem.ScrollIntoView();
                Verify.IsTrue(cell.GetName().Contains($"Role {target}"), $"The realized cell must describe its item, saw '{cell.GetName()}'.");
            });
        }
        [TestMethod]
        [TestProperty("Description", "Verifies FindItemByProperty(Name) finds an unrealized row by the name composed from its DisplayMemberBinding values.")]
        public void VerifyFindItemByPropertyNameMatchesUnrealizedComposedName()
        {
            TableView tableView = null;
            var items = MakeNamedPeople(200);

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateNamedPeopleTable(items);
                LoadContent(tableView);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                const int target = 150;
                var repeater = GetRowsRepeater(tableView);
                Verify.IsNull(repeater.TryGetElement(target), "Precondition: the target row must not be realized.");

                var probe = new ProviderPeerProbe();
                var container = (IItemContainerProvider)RequireTablePeer(tableView).GetPattern(PatternInterface.ItemContainer);
                var composedName = $"Person {target}, Role {target}";
                var found = probe.ToPeer(container.FindItemByProperty(null, AutomationElementIdentifiers.NameProperty, composedName));
                Verify.IsNotNull(found, "FindItemByProperty(Name) must match an unrealized row's composed name.");
                Verify.AreEqual(composedName, found.GetName());
                Verify.AreSame(RowPeerOf(repeater.TryGetElement(target)), found, "FindItemByProperty must return the target row's peer.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies FindItemByProperty(ValueProperty) returns no match even for displayed values in realized and unrealized rows.")]
        public void VerifyFindItemByPropertyValueReturnsNoMatch()
        {
            TableView tableView = null;
            // String items make the displayed value and the item's string representation identical:
            // the removed ValueProperty matching branch would have returned a match for these values.
            var items = Enumerable.Range(0, 200).Select(i => $"Value {i}").ToList();

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableViewShell(items, 500, 300);
                tableView.Columns.Add(new TableViewColumn
                {
                    Header = "Value",
                    DisplayMemberBinding = new Binding(),
                });
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var repeater = GetRowsRepeater(tableView);
                var firstRow = repeater.TryGetElement(0) as TableViewRow;
                Verify.IsNotNull(firstRow, "Precondition: the first row is realized.");
                Verify.AreEqual(items[0], GetCellText(GetRowCell(firstRow, 0)),
                    "Precondition: the queried value is displayed, not absent from the source.");
                Verify.IsNull(repeater.TryGetElement(150), "Precondition: the second queried row is offscreen.");

                var container = (IItemContainerProvider)RequireTablePeer(tableView).GetPattern(PatternInterface.ItemContainer);
                Verify.IsNull(container.FindItemByProperty(null, ValuePatternIdentifiers.ValueProperty, items[0]),
                    "ValueProperty must not match a realized row's displayed value.");
                Verify.IsNull(container.FindItemByProperty(null, ValuePatternIdentifiers.ValueProperty, items[150]),
                    "ValueProperty must not match an unrealized row's value.");
                Verify.IsNull(repeater.TryGetElement(150), "An unsupported-property query must not realize the offscreen row.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies creating a peer for a removed column's header before layout does not throw and does not describe the removed column.")]
        public void VerifyRemovedColumnHeaderPeerCreationDoesNotThrow()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                LoadContent(tableView);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var column = tableView.Columns[1];
                var header = GetColumnHeader(tableView, column);
                tableView.Columns.Remove(column);

                AutomationPeer peer = null;
                try
                {
                    peer = FrameworkElementAutomationPeer.CreatePeerForElement(header);
                }
                catch (Exception e)
                {
                    Verify.Fail($"Creating a peer for a removed column's header must not throw: {e.Message}");
                }
                Verify.IsNotNull(peer, "The removed column's header must still get a peer.");
                Verify.IsFalse(peer is TableViewColumnHeaderAutomationPeer, "The header no longer describes a column of its table.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies ControlType.Group lookup realizes off-screen group headers and advances past a returned group.")]
        public void VerifyFindItemByPropertyFindsUnrealizedGroupByControlType() =>
            VerifyFindItemByPropertyAcrossUnrealizedGroup(byClassName: false, findGroup: true);

        [TestMethod]
        [TestProperty("Description", "Verifies ClassName lookup finds off-screen group headers rather than treating them as TableViewRow.")]
        public void VerifyFindItemByPropertyFindsUnrealizedGroupByClassName() =>
            VerifyFindItemByPropertyAcrossUnrealizedGroup(byClassName: true, findGroup: true);

        [TestMethod]
        [TestProperty("Description", "Verifies ControlType.DataItem lookup skips an off-screen group header and returns the following data row.")]
        public void VerifyFindItemByPropertySkipsUnrealizedGroupForDataItem() =>
            VerifyFindItemByPropertyAcrossUnrealizedGroup(byClassName: false, findGroup: false);

        [TestMethod]
        [TestProperty("Description", "Verifies row ClassName lookup cannot return an off-screen group header.")]
        public void VerifyFindItemByPropertySkipsUnrealizedGroupForRowClassName() =>
            VerifyFindItemByPropertyAcrossUnrealizedGroup(byClassName: true, findGroup: false);

        private void VerifyFindItemByPropertyAcrossUnrealizedGroup(bool byClassName, bool findGroup)
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateManyGroupsTable();
                LoadContent(tableView);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var repeater = GetRowsRepeater(tableView);
                var probe = new ProviderPeerProbe();
                var container = (IItemContainerProvider)RequireTablePeer(tableView).GetPattern(PatternInterface.ItemContainer);
                var expectedType = findGroup ? AutomationControlType.Group : AutomationControlType.DataItem;
                var expectedClass = RowPeerOf(repeater.TryGetElement(findGroup ? 0 : 1)).GetClassName();
                var property = byClassName ? AutomationElementIdentifiers.ClassNameProperty : AutomationElementIdentifiers.ControlTypeProperty;
                object value = byClassName ? (object)expectedClass : (int)expectedType;

                // Each group has a header and ten data rows. G6's header follows G5's last row.
                var start = probe.ToProvider(RowPeerOf(repeater.GetOrCreateElement(65)));
                Verify.IsNull(repeater.TryGetElement(66), "Precondition: G6's header must not be realized.");
                Verify.IsNull(repeater.TryGetElement(67), "Precondition: G6's first data row must not be realized.");

                var found = container.FindItemByProperty(start, property, value);
                Verify.IsNotNull(found, "Lookup must find a matching item beyond the realized viewport.");
                var peer = probe.ToPeer(found);
                Verify.AreEqual(expectedType, peer.GetAutomationControlType(), "The returned element must have the requested kind.");
                Verify.AreEqual(expectedClass, peer.GetClassName(), "The returned element must have the requested class.");
                int expectedIndex = findGroup ? 66 : 67;
                Verify.AreSame(RowPeerOf(repeater.TryGetElement(expectedIndex)), peer, "Lookup must return the first matching source item.");

                var next = probe.ToPeer(container.FindItemByProperty(found, null, null));
                Verify.AreSame(RowPeerOf(repeater.TryGetElement(expectedIndex + 1)), next,
                    "A newly realized group's or row's provider must be a valid exclusive startAfter anchor.");

                if (findGroup)
                {
                    var last = container.FindItemByProperty(found, property, value);
                    Verify.IsNotNull(last, "The search must advance to G7 rather than return G6 again.");
                    Verify.AreSame(RowPeerOf(repeater.TryGetElement(77)), probe.ToPeer(last), "The next matching header must be G7.");
                    Verify.IsNull(container.FindItemByProperty(last, property, value), "Enumeration must end after the last group.");
                }
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies ControlType lookup rechecks a group header's effective peer after realization.")]
        public void VerifyFindItemByPropertyRechecksUnrealizedGroupControlType() =>
            VerifyFindItemByPropertyUsesEffectivePeer(byClassName: false, groupHeader: true, initiallyRealized: false);

        [TestMethod]
        [TestProperty("Description", "Verifies ClassName lookup rechecks a group header's effective peer after realization.")]
        public void VerifyFindItemByPropertyRechecksUnrealizedGroupClassName() =>
            VerifyFindItemByPropertyUsesEffectivePeer(byClassName: true, groupHeader: true, initiallyRealized: false);

        [TestMethod]
        [TestProperty("Description", "Verifies ControlType lookup uses an already realized group header's effective peer.")]
        public void VerifyFindItemByPropertyMatchesRealizedGroupControlType() =>
            VerifyFindItemByPropertyUsesEffectivePeer(byClassName: false, groupHeader: true, initiallyRealized: true);

        [TestMethod]
        [TestProperty("Description", "Verifies ClassName lookup uses an already realized group header's effective peer.")]
        public void VerifyFindItemByPropertyMatchesRealizedGroupClassName() =>
            VerifyFindItemByPropertyUsesEffectivePeer(byClassName: true, groupHeader: true, initiallyRealized: true);

        [TestMethod]
        [TestProperty("Description", "Verifies ControlType lookup rechecks a data row's effective peer after realization.")]
        public void VerifyFindItemByPropertyRechecksUnrealizedRowControlType() =>
            VerifyFindItemByPropertyUsesEffectivePeer(byClassName: false, groupHeader: false, initiallyRealized: false);

        [TestMethod]
        [TestProperty("Description", "Verifies ClassName lookup rechecks a data row's effective peer after realization.")]
        public void VerifyFindItemByPropertyRechecksUnrealizedRowClassName() =>
            VerifyFindItemByPropertyUsesEffectivePeer(byClassName: true, groupHeader: false, initiallyRealized: false);

        [TestMethod]
        [TestProperty("Description", "Verifies ControlType lookup uses an already realized data row's effective peer.")]
        public void VerifyFindItemByPropertyMatchesRealizedRowControlType() =>
            VerifyFindItemByPropertyUsesEffectivePeer(byClassName: false, groupHeader: false, initiallyRealized: true);

        [TestMethod]
        [TestProperty("Description", "Verifies ClassName lookup uses an already realized data row's effective peer.")]
        public void VerifyFindItemByPropertyMatchesRealizedRowClassName() =>
            VerifyFindItemByPropertyUsesEffectivePeer(byClassName: true, groupHeader: false, initiallyRealized: true);

        private void VerifyFindItemByPropertyUsesEffectivePeer(bool byClassName, bool groupHeader, bool initiallyRealized)
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateManyGroupsTable();
                LoadContent(tableView);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var repeater = GetRowsRepeater(tableView);
                var probe = new ProviderPeerProbe();
                var container = (IItemContainerProvider)RequireTablePeer(tableView).GetPattern(PatternInterface.ItemContainer);
                var defaultPeer = RowPeerOf(repeater.TryGetElement(groupHeader ? 0 : 1));
                var expectedType = defaultPeer.GetAutomationControlType();
                var expectedClass = defaultPeer.GetClassName();
                var property = byClassName ? AutomationElementIdentifiers.ClassNameProperty : AutomationElementIdentifiers.ControlTypeProperty;
                object value = byClassName ? (object)expectedClass : (int)expectedType;
                AutomationPeer customPeer = null;
                int candidateIndex = groupHeader ? 66 : 67;
                int expectedIndex = groupHeader ? 77 : 68;
                int preparedCount = 0;
                var start = probe.ToProvider(RowPeerOf(repeater.GetOrCreateElement(candidateIndex - 1)));
                Verify.IsNull(repeater.TryGetElement(candidateIndex), "Precondition: the customized candidate must start unrealized.");

                global::Windows.Foundation.TypedEventHandler<ItemsRepeater, ItemsRepeaterElementPreparedEventArgs> handler = (sender, args) =>
                {
                    if (args.Index == candidateIndex)
                    {
                        customPeer = new FindItemPropertyPeer((FrameworkElement)args.Element);
                        FrameworkElementAutomationPeer.CreatePeerForElement(args.Element).EventsSource = customPeer;
                        preparedCount++;
                    }
                };
                repeater.ElementPrepared += handler;
                try
                {
                    if (initiallyRealized)
                    {
                        repeater.GetOrCreateElement(candidateIndex);
                        Verify.AreSame(customPeer, RowPeerOf(repeater.TryGetElement(candidateIndex)),
                            "Precondition: the realized candidate must expose the custom peer.");
                    }

                    var found = container.FindItemByProperty(start, property, value);
                    Verify.AreEqual(1, preparedCount, "The lookup scenario must customize exactly one candidate.");
                    Verify.IsNotNull(customPeer, "The candidate must expose the custom property values.");
                    Verify.IsNotNull(found, "A mismatched effective peer must not hide a later match.");
                    if (customPeer == null || found == null)
                    {
                        return;
                    }
                    var foundPeer = probe.ToPeer(found);
                    var actualType = foundPeer.GetAutomationControlType();
                    var actualClass = foundPeer.GetClassName();
                    Verify.AreEqual(expectedType, actualType);
                    Verify.AreEqual(expectedClass, actualClass);
                    if (actualType != expectedType || actualClass != expectedClass)
                    {
                        return;
                    }
                    Verify.AreSame(RowPeerOf(repeater.TryGetElement(expectedIndex)), foundPeer,
                        "Lookup must skip the customized candidate and return the next matching item.");

                    object customValue = byClassName ? (object)customPeer.GetClassName() : (int)customPeer.GetAutomationControlType();
                    var customMatch = container.FindItemByProperty(start, property, customValue);
                    Verify.IsNotNull(customMatch, "The realized candidate must be discoverable by its effective peer's property.");
                    if (customMatch != null)
                    {
                        Verify.AreSame(customPeer, probe.ToPeer(customMatch));
                    }
                    var next = container.FindItemByProperty(found, null, null);
                    Verify.IsNotNull(next, "Enumeration must continue after the matching item.");
                    if (next != null)
                    {
                        Verify.AreSame(RowPeerOf(repeater.TryGetElement(expectedIndex + 1)), probe.ToPeer(next),
                            "The matching provider must remain an exclusive startAfter anchor.");
                    }
                }
                finally
                {
                    repeater.ElementPrepared -= handler;
                    Content = null;
                }
            });
        }

        private sealed partial class FindItemPropertyPeer : FrameworkElementAutomationPeer
        {
            public FindItemPropertyPeer(FrameworkElement owner) : base(owner) { }

            protected override string GetClassNameCore() => nameof(FindItemPropertyPeer);
            protected override AutomationControlType GetAutomationControlTypeCore() => AutomationControlType.Button;
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a failed candidate realization does not hide a later matching item.")]
        public void VerifyFindItemByPropertyContinuesAfterRealizationFailure() =>
            VerifyFindItemByPropertyContinuesAfterUnavailableCandidate(throwOnRealization: true);

        [TestMethod]
        [TestProperty("Description", "Verifies a candidate with no automation peer does not hide a later matching item.")]
        public void VerifyFindItemByPropertyContinuesAfterMissingPeer() =>
            VerifyFindItemByPropertyContinuesAfterUnavailableCandidate(throwOnRealization: false);

        private void VerifyFindItemByPropertyContinuesAfterUnavailableCandidate(bool throwOnRealization)
        {
            TableView tableView = null;
            FindItemElementFactory factory = null;
            var items = MakeNamedPeople(200);

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateNamedPeopleTable(items);
                LoadContent(tableView);
                // Inject a single inaccessible candidate without changing the table's source or lookup path.
                factory = new FindItemElementFactory(items[150], throwOnRealization);
                GetRowsRepeater(tableView).ItemTemplate = factory;
                tableView.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                try
                {
                    var repeater = GetRowsRepeater(tableView);
                    var probe = new ProviderPeerProbe();
                    var container = (IItemContainerProvider)RequireTablePeer(tableView).GetPattern(PatternInterface.ItemContainer);
                    var start = probe.ToProvider(RowPeerOf(repeater.GetOrCreateElement(149)));
                    Verify.IsNull(repeater.TryGetElement(150), "Precondition: the failing candidate must not be realized.");
                    Verify.IsNull(repeater.TryGetElement(151), "Precondition: the later match must not be realized.");
                    Verify.AreEqual(0, factory.FailureCount, "Precondition: the fault must not fire before the lookup.");

                    var found = container.FindItemByProperty(start, null, null);
                    Verify.AreEqual(1, factory.FailureCount, "The lookup must exercise the injected candidate failure.");
                    Verify.IsNotNull(found, "An unavailable candidate must not terminate the scan.");
                    Verify.AreSame(RowPeerOf(repeater.TryGetElement(151)), probe.ToPeer(found), "The next available item must be returned.");
                    if (!throwOnRealization)
                    {
                        Verify.IsNull(FrameworkElementAutomationPeer.CreatePeerForElement(repeater.TryGetElement(150)),
                            "Precondition: the skipped element really has no automation peer.");
                    }
                }
                finally
                {
                    // A fault-injection fixture must not participate in a later queued layout pass.
                    Content = null;
                }
            });
        }

        private sealed partial class FindItemElementFactory : ElementFactory
        {
            private readonly object _unavailableItem;
            private readonly bool _throwOnRealization;

            public FindItemElementFactory(object unavailableItem, bool throwOnRealization)
            {
                _unavailableItem = unavailableItem;
                _throwOnRealization = throwOnRealization;
            }

            public int FailureCount { get; private set; }

            protected override UIElement GetElementCore(ElementFactoryGetArgs args)
            {
                if (ReferenceEquals(args.Data, _unavailableItem) && FailureCount == 0)
                {
                    FailureCount++;
                    if (_throwOnRealization)
                    {
                        throw new InvalidOperationException("Injected candidate realization failure.");
                    }
                    return new PeerlessTableViewRow();
                }
                return new TableViewRow();
            }

            protected override void RecycleElementCore(ElementFactoryRecycleArgs args) { }
        }

        private sealed partial class PeerlessTableViewRow : TableViewRow
        {
            protected override AutomationPeer OnCreateAutomationPeer() => null;
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a group header keeps an EventsSource the app installed on its peer when it re-syncs its group's element, as a row does.")]
        public void VerifyGroupHeaderKeepsAppInstalledEventsSource()
        {
            TableView tableView = null;
            TableViewGroupHeader header = null;
            AutomationPeer headerPeer = null;
            AutomationPeer appSource = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateManyGroupsTable();
                LoadContent(tableView);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                header = (TableViewGroupHeader)GetRowsRepeater(tableView).TryGetElement(0);
                headerPeer = FrameworkElementAutomationPeer.CreatePeerForElement(header);
                appSource = FrameworkElementAutomationPeer.CreatePeerForElement(new Button());
                headerPeer.EventsSource = appSource;
                // The toggle replaces G0's entry, so the header is re-prepared for the same group.
                ((IExpandCollapseProvider)headerPeer.GetPattern(PatternInterface.ExpandCollapse)).Collapse();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreSame(header, GetRowsRepeater(tableView).TryGetElement(0), "Precondition: the same header still shows G0.");
                Verify.AreSame(appSource, headerPeer.EventsSource, "The app's EventsSource must survive the header re-syncing its group's element.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a row's UIA element forwards the row's AutomationProperties.LocalizedControlType.")]
        public void VerifyRowElementForwardsLocalizedControlType()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateNamedPeopleTable(MakeNamedPeople(10));
                LoadContent(tableView);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var row = GetRowsRepeater(tableView).TryGetElement(0);
                AutomationProperties.SetLocalizedControlType(row, "record");
                var element = RowPeerOf(row);
                Verify.AreNotSame(FrameworkElementAutomationPeer.FromElement(row), element, "Precondition: UIA is handed the row's binding element.");
                Verify.AreEqual("record", element.GetLocalizedControlType(), "The row's element must report the row's LocalizedControlType.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a held group header element cannot act on the group its recycled header shows next, and the group's current element works (#12443).")]
        public void VerifyHeldGroupHeaderElementCannotActOnAnotherGroup()
        {
            TableView tableView = null;
            TableViewGroupHeader container = null;
            AutomationPeer held = null;
            IExpandCollapseProvider heldProvider = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateManyGroupsTable();
                LoadContent(tableView);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                container = (TableViewGroupHeader)GetRowsRepeater(tableView).TryGetElement(0);
                held = RowPeerOf(container);
                Verify.AreNotSame(FrameworkElementAutomationPeer.FromElement(container), held, "UIA must be handed the group's element, not the header's own peer.");
                Verify.IsTrue(held.GetName().StartsWith("G0 "), $"Precondition: the held element is G0's header, saw '{held.GetName()}'.");
                Verify.IsTrue(held.IsControlElement() && held.GetAutomationControlType() == AutomationControlType.Group, "The group's element must be a Group in the control view.");
                heldProvider = (IExpandCollapseProvider)held.GetPattern(PatternInterface.ExpandCollapse);
                GetBodyScroller(tableView).ChangeView(null, 100000.0, null, true);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(GetRowsRepeater(tableView).GetElementIndex(container) < 0 || (string)((TableViewGroupInfo)container.Content).Key != "G0",
                    "Precondition: G0's header must have been recycled.");
                VerifyElementNotAvailable(() => held.GetName(), "Name of a recycled group's element");
                VerifyElementNotAvailable(() => heldProvider.Collapse(), "Collapse through a recycled group's element");
                Verify.AreEqual(80, GetProjectedItems(tableView).OfType<Person>().Count(), "No group may have been collapsed.");
                GetBodyScroller(tableView).ChangeView(null, 0.0, null, true);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var current = RowPeerOf(GetRowsRepeater(tableView).TryGetElement(0));
                Verify.IsTrue(current.GetName().StartsWith("G0 "), $"The first header must show G0 again, saw '{current.GetName()}'.");
                Verify.AreSame(held, current, "G0's element must follow G0 back to the header that shows it again.");
                Verify.IsTrue(held.GetName().StartsWith("G0 "), "The held element must answer again once G0 is shown.");
                ((IExpandCollapseProvider)current.GetPattern(PatternInterface.ExpandCollapse)).Collapse();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var roles = GetProjectedItems(tableView).OfType<Person>().Select(p => p.Role).Distinct().ToList();
                Verify.IsFalse(roles.Contains("G0"), "G0's current element must collapse G0.");
                Verify.AreEqual(7, roles.Count, "Only G0 may be collapsed.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a held group header element outlives its torn-down, collected header and follows its group to the header that shows it next (#12443).")]
        public void VerifyHeldGroupHeaderElementOutlivesItsHeader()
        {
            TableView tableView = null;
            AutomationPeer held = null;
            ControlTemplate template = null;
            var tracked = new Dictionary<string, WeakReference>();

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateManyGroupsTable();
                LoadContent(tableView);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var header = GetRowsRepeater(tableView).TryGetElement(0);
                held = RowPeerOf(header);
                Verify.IsTrue(held.GetName().StartsWith("G0 "), "Precondition: the held element is G0's header.");
                tracked["G0 header"] = new WeakReference(header);
                template = tableView.Template;
                tableView.Template = null;
                tableView.UpdateLayout();
            });
            TableViewLifetimeTestHelpers.AssertCollected(tracked);

            RunOnUIThread.Execute(() =>
            {
                VerifyElementNotAvailable(() => held.GetName(), "Name of a group's element after its header was collected");
                VerifyElementNotAvailable(() => held.GetPattern(PatternInterface.ExpandCollapse), "ExpandCollapse of a group's element after its header was collected");
                tableView.Template = template;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNotNull(new ProviderPeerProbe().ToProvider(held), "The held element must still open a provider.");
                var current = RowPeerOf(GetRowsRepeater(tableView).TryGetElement(0));
                Verify.IsTrue(current.GetName().StartsWith("G0 "), $"The rebuilt table's first header must show G0, saw '{current.GetName()}'.");
                Verify.AreSame(held, current, "G0's element must follow G0 to the header the rebuilt table shows it on.");
                Verify.IsTrue(held.GetName().StartsWith("G0 "), "The held element must answer for G0 again.");
                Verify.IsNotNull(held.GetPattern(PatternInterface.ExpandCollapse), "The held element must serve ExpandCollapse again.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a held group header element survives toggling its own group and keeps describing it (#12443).")]
        public void VerifyHeldGroupHeaderElementSurvivesItsOwnToggle()
        {
            TableView tableView = null;
            AutomationPeer held = null;
            IExpandCollapseProvider heldProvider = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateManyGroupsTable();
                LoadContent(tableView);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                held = RowPeerOf(GetRowsRepeater(tableView).TryGetElement(0));
                Verify.IsTrue(held.GetName().StartsWith("G0 "), $"Precondition: the held element is G0's header, saw '{held.GetName()}'.");
                heldProvider = (IExpandCollapseProvider)held.GetPattern(PatternInterface.ExpandCollapse);
                heldProvider.Collapse();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(70, GetProjectedItems(tableView).OfType<Person>().Count(), "Collapse through the held element must collapse G0.");
                Verify.IsTrue(held.GetName().StartsWith("G0 "), $"The held element must still describe G0, saw '{held.GetName()}'.");
                Verify.AreEqual(ExpandCollapseState.Collapsed, heldProvider.ExpandCollapseState, "The held pattern must report G0 collapsed.");
                Verify.AreSame(held, RowPeerOf(GetRowsRepeater(tableView).TryGetElement(0)), "G0's header must still expose the held element.");
                heldProvider.Expand();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(80, GetProjectedItems(tableView).OfType<Person>().Count(), "Expand through the held element must expand G0.");
                Verify.AreEqual(ExpandCollapseState.Expanded, heldProvider.ExpandCollapseState, "The held pattern must report G0 expanded.");
                Verify.AreSame(held, RowPeerOf(GetRowsRepeater(tableView).TryGetElement(0)), "G0's header must still expose the held element.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that when the first of two groups with one key leaves the view, the group that takes its identity keeps its own expansion, and neither the element held for the group that left nor the one held for the identity the remaining group left can act on a group, including a group with the key added later.")]
        public void VerifyHeldDuplicateKeyGroupElementIsRetiredWhenItsGroupLeaves()
        {
            TableView tableView = null;
            AppObservableVector<object> groups = null;
            IExpandCollapseProvider heldProvider = null;
            IExpandCollapseProvider heldSecondProvider = null;

            RunOnUIThread.Execute(() =>
            {
                var people = TableViewShapingTestHelpers.MakeShapedPeople().Cast<object>().ToList();
                groups = new AppObservableVector<object>();
                groups.Add(AppViewGroup.WithItems("Team", people.Take(3)));
                groups.Add(AppViewGroup.WithItems("Team", people.Skip(3)));
                tableView = TableViewBindingTestHelpers.CreateBindingTable(new AppCollectionView(people, groups));
                LoadContent(tableView);
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var held = RowPeerOf(GetGroupHeader(tableView, 0));
                heldProvider = (IExpandCollapseProvider)held.GetPattern(PatternInterface.ExpandCollapse);
                heldSecondProvider = (IExpandCollapseProvider)RowPeerOf(GetGroupHeader(tableView, 1)).GetPattern(PatternInterface.ExpandCollapse);
                heldProvider.Collapse();
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(GetGroupInfo(tableView, 0).IsExpanded, "Precondition: the first group collapsed.");
                Verify.IsTrue(GetGroupInfo(tableView, 1).IsExpanded, "Precondition: the second group is expanded.");
                groups.RemoveAt(0);
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(1 + 3, GetProjectedItems(tableView).Count, "Precondition: the remaining group's header and rows are shown.");
                Verify.IsTrue(GetGroupInfo(tableView, 0).IsExpanded, "The remaining group keeps its own expanded state.");
                VerifyElementNotAvailable(() => heldProvider.Collapse(), "Collapse through the element of the group that left");
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(GetGroupInfo(tableView, 0).IsExpanded, "The remaining group was not collapsed through it.");
                // Takes the identity the remaining group left.
                groups.Add(AppViewGroup.WithItems("Team", new object[] { new ShapedPerson("Kai", "Counsel", "Legal") }));
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(GetGroupInfo(tableView, 1).IsExpanded, "Precondition: the added group is expanded.");
                VerifyElementNotAvailable(() => heldSecondProvider.Collapse(), "Collapse through the element held for the identity the remaining group left");
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(GetGroupInfo(tableView, 0).IsExpanded, "The remaining group was not collapsed.");
                Verify.IsTrue(GetGroupInfo(tableView, 1).IsExpanded, "The added group was not collapsed.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a group header element forwards the header's AutomationProperties and culture, and its ScrollItem brings the header into view (#12443).")]
        public void VerifyGroupHeaderElementForwardsMetadataCultureAndScrollItem()
        {
            TableView tableView = null;
            AutomationPeer element = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateManyGroupsTable();
                LoadContent(tableView);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var header = (TableViewGroupHeader)GetRowsRepeater(tableView).TryGetElement(0);
                AutomationProperties.SetItemStatus(header, "Pinned");
                AutomationProperties.SetFullDescription(header, "First group");
                AutomationProperties.SetHelpText(header, "Group help");
                AutomationProperties.SetCulture(header, 1036);
                element = RowPeerOf(header);
                Verify.AreNotSame(FrameworkElementAutomationPeer.FromElement(header), element, "Precondition: UIA sees the group's element.");

                Verify.AreEqual("Pinned", element.GetItemStatus(), "ItemStatus must come from the header.");
                Verify.AreEqual("First group", element.GetFullDescription(), "FullDescription must come from the header.");
                Verify.AreEqual("Group help", element.GetHelpText(), "HelpText must come from the header.");
                Verify.AreEqual(1036, element.GetCulture(), "Culture must come from the header.");
                Verify.IsNotNull(element.GetPattern(PatternInterface.ScrollItem), "The group's element must offer ScrollItem.");
            });

            ScrollBodyTo(tableView, ScrollAxis.Vertical, 60.0);

            RunOnUIThread.Execute(() =>
            {
                var scroller = GetBodyScroller(tableView);
                Verify.IsTrue(scroller.VerticalOffset > 30.0, $"Precondition: the table must have scrolled, offset {scroller.VerticalOffset}.");
                Verify.IsTrue(element.GetName().StartsWith("G0 "), "Precondition: G0's header must still be realized.");
            });
            RunAndWaitForBodyViewChange(tableView,
                () => ((IScrollItemProvider)element.GetPattern(PatternInterface.ScrollItem)).ScrollIntoView());

            RunOnUIThread.Execute(() =>
            {
                var offset = GetBodyScroller(tableView).VerticalOffset;
                Verify.IsTrue(offset < 1.0, $"ScrollIntoView must bring G0's header back into view, offset {offset}.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a row element forwards set position, the row's AutomationProperties and keyboard focus (#12444).")]
        public void VerifyRowElementForwardsSetPositionMetadataAndFocus()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateNamedPeopleTable(MakeNamedPeople(5));
                LoadContent(tableView);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var repeater = GetRowsRepeater(tableView);
                for (var i = 0; i < 5; ++i)
                {
                    var element = RowPeerOf(repeater.TryGetElement(i));
                    Verify.AreEqual(i + 1, element.GetPositionInSet(), $"Row {i} must report its position.");
                    Verify.AreEqual(5, element.GetSizeOfSet(), $"Row {i} must report the set size.");
                }

                var row = (TableViewRow)repeater.TryGetElement(2);
                AutomationProperties.SetItemStatus(row, "Busy");
                AutomationProperties.SetFullDescription(row, "Third person");
                AutomationProperties.SetPositionInSet(row, 42);
                var held = RowPeerOf(row);
                Verify.AreEqual("Busy", held.GetItemStatus(), "ItemStatus must come from the row.");
                Verify.AreEqual("Third person", held.GetFullDescription(), "FullDescription must come from the row.");
                Verify.AreEqual(42, held.GetPositionInSet(), "An app-set PositionInSet must win through the row's element.");

                row.Focus(FocusState.Keyboard);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var row = (TableViewRow)GetRowsRepeater(tableView).TryGetElement(2);
                Verify.IsTrue(GetRowPeer(row).HasKeyboardFocus(), "Precondition: the row's peer reports keyboard focus.");
                Verify.IsTrue(RowPeerOf(row).HasKeyboardFocus(), "The row's element must report the row's keyboard focus.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies grouped row elements report set positions relative to their group (#12444).")]
        public void VerifyGroupedRowElementReportsGroupRelativePosition()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = TableViewAutomationTestHelpers.CreateTwoGroupAutomationTable();
                LoadContent(tableView);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var labels = string.Join(" ", GetProjectedElements(tableView).OfType<TableViewRow>()
                    .Select(r => RowPeerOf(r))
                    .Select(e => $"{e.GetPositionInSet()}/{e.GetSizeOfSet()}"));
                Verify.AreEqual("1/2 2/2 1/3 2/3 3/3", labels, "Row elements must report positions relative to their group.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a held tree row element expands and collapses its own item and stays the row's element across the toggle (#12444).")]
        public void VerifyTreeRowElementExpandsItsOwnItemAndSurvivesTheToggle()
        {
            var tableView = PlaceTreeTable(() => TableViewTreeTestHelpers.MakeTree());
            AutomationPeer held = null;
            IExpandCollapseProvider heldProvider = null;

            RunOnUIThread.Execute(() =>
            {
                held = RowPeerOf(TableViewTreeTestHelpers.FindTreeRow(tableView, "Ada"));
                Verify.AreEqual(1, held.GetLevel(), "Ada's element must report Level 1.");
                heldProvider = (IExpandCollapseProvider)held.GetPattern(PatternInterface.ExpandCollapse);
                Verify.IsNotNull(heldProvider, "Ada's element must offer ExpandCollapse.");
                Verify.AreEqual(ExpandCollapseState.Collapsed, heldProvider.ExpandCollapseState, "Ada starts collapsed.");
                heldProvider.Expand();
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(5, GetProjectedCount(tableView), "Expanding Ada must project Ben and Cy.");
                Verify.AreSame(held, RowPeerOf(TableViewTreeTestHelpers.FindTreeRow(tableView, "Ada")), "Ada's row must keep the held element.");
                Verify.AreEqual(ExpandCollapseState.Expanded, heldProvider.ExpandCollapseState, "The held pattern must report Ada expanded.");
                var ben = RowPeerOf(TableViewTreeTestHelpers.FindTreeRow(tableView, "Ben"));
                Verify.AreEqual(2, ben.GetLevel(), "Ben's element must report Level 2.");
                Verify.AreEqual("1/2", $"{ben.GetPositionInSet()}/{ben.GetSizeOfSet()}", "Ben's element must count Ada's children.");
                heldProvider.Collapse();
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(3, GetProjectedCount(tableView), "Collapse through the held element must collapse Ada.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies held row elements follow their items through a sort and never describe another item, and every row's current element names its own item (#12444).")]
        public void VerifyHeldRowElementsNeverRetargetAfterSort()
        {
            CollectionViewSource source = null;
            TableView tableView = null;
            var held = new List<(NamedPerson item, AutomationPeer element)>();

            RunOnUIThread.Execute(() =>
            {
                source = new CollectionViewSource { Source = MakeNamedPeople(40) };
                tableView = CreateNamedPeopleTable(source.View);
                LoadContent(tableView);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var repeater = GetRowsRepeater(tableView);
                foreach (var row in GetRealizedRows(tableView).Where(r => repeater.GetElementIndex(r) >= 0))
                {
                    held.Add(((NamedPerson)row.DataContext, RowPeerOf(row)));
                }
                Verify.IsTrue(held.Count > 1, "Precondition: several rows must be realized.");
                source.SortDescriptions.Add(new SortDescription("Name", CollectionViewSortDirection.Descending));
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var staleCount = 0;
                foreach (var (item, element) in held)
                {
                    string name = null;
                    try
                    {
                        name = element.GetName();
                    }
                    catch (Exception e)
                    {
                        Verify.AreEqual(unchecked((int)0x80040201), e.HResult, $"{item.Name}'s stale element must fail with ElementNotAvailable.");
                    }
                    staleCount += name == null ? 1 : 0;
                    Verify.IsTrue(name == null || name.StartsWith(item.Name + ","), $"{item.Name}'s held element must not describe another item, saw '{name}'.");
                }
                // Reversing the order moves the initially realized items out of their rows. Every item
                // is still in the source, so each held element follows its item instead of going stale.
                Verify.AreEqual(0, staleCount, "A sort keeps every item in the source, so no held element may go stale.");

                var repeater = GetRowsRepeater(tableView);
                foreach (var row in GetRealizedRows(tableView).Where(r => repeater.GetElementIndex(r) >= 0))
                {
                    var item = (NamedPerson)row.DataContext;
                    var name = RowPeerOf(row).GetName();
                    Verify.IsTrue(name.StartsWith(item.Name + ","), $"{item.Name}'s row element must name it, saw '{name}'.");
                }
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies rows showing the same item twice expose distinct elements that navigate and select their own row (#12444).")]
        public void VerifyDuplicateItemRowsExposeDistinctElements()
        {
            TableView tableView = null;
            var items = new global::System.Collections.ObjectModel.ObservableCollection<NamedPerson>(MakeNamedPeople(6));

            RunOnUIThread.Execute(() =>
            {
                items[3] = items[1];
                tableView = CreateNamedPeopleTable(items);
                LoadContent(tableView);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var repeater = GetRowsRepeater(tableView);
                var first = RowPeerOf(repeater.TryGetElement(1));
                var second = RowPeerOf(repeater.TryGetElement(3));
                Verify.AreNotSame(first, second, "Each row must expose its own element.");
                Verify.IsTrue(first.GetName().StartsWith(items[1].Name + ",") && second.GetName().StartsWith(items[1].Name + ","),
                    "Both elements must name the shared item.");

                var probe = new ProviderPeerProbe();
                var container = (IItemContainerProvider)RequireTablePeer(tableView).GetPattern(PatternInterface.ItemContainer);
                Verify.AreSame(RowPeerOf(repeater.TryGetElement(2)), probe.ToPeer(container.FindItemByProperty(probe.ToProvider(first), null, null)),
                    "FindItemByProperty after row 1 must return row 2.");
                Verify.AreSame(RowPeerOf(repeater.TryGetElement(4)), probe.ToPeer(container.FindItemByProperty(probe.ToProvider(second), null, null)),
                    "FindItemByProperty after row 3 must return row 4.");

                ((ISelectionItemProvider)second.GetPattern(PatternInterface.SelectionItem)).Select();
                Verify.AreEqual(3, tableView.SelectedIndex, "Select through row 3's element must select row 3.");
            });
        }

        private static TableView CreateManyGroupsTable()
        {
            var source = TableViewTreeTestHelpers.MakeShapingView(Enumerable.Range(0, 80).Select(i => new Person { Name = $"P{i}", Role = $"G{i / 10}" }).ToList(), "Role");
            var tableView = CreateTableViewShell(source.View, 600, 300);
            tableView.Columns.Add(MakeTextTemplateColumn("Name"));
            return tableView;
        }

        private static AutomationPeer RowPeerOf(UIElement row)
        {
            var peer = FrameworkElementAutomationPeer.CreatePeerForElement(row);
            return peer?.EventsSource ?? peer;
        }

        // AutomationPeer.PeerFromProvider is protected; a peer subclass is the only way to open a provider here.
        private sealed class ProviderPeerProbe : FrameworkElementAutomationPeer
        {
            public ProviderPeerProbe() : base(new Border()) { }

            public AutomationPeer ToPeer(IRawElementProviderSimple provider) => PeerFromProvider(provider);

            public IRawElementProviderSimple ToProvider(AutomationPeer peer) => ProviderFromPeer(peer);
        }

        private sealed class NamedPerson
        {
            public string Name { get; set; }

            public string Role { get; set; }

            public override string ToString() => Name;
        }

        private static List<NamedPerson> MakeNamedPeople(int count) => Enumerable
            .Range(0, count)
            .Select(i => new NamedPerson { Name = $"Person {i}", Role = $"Role {i}" })
            .ToList();

        private static TableView CreateNamedPeopleTable(object items)
        {
            var tableView = CreateTableViewShell(items, 600, 300);
            tableView.Columns.Add(new TableViewColumn { Header = "Name", DisplayMemberBinding = new Binding { Path = new PropertyPath("Name") } });
            tableView.Columns.Add(new TableViewColumn { Header = "Role", DisplayMemberBinding = new Binding { Path = new PropertyPath("Role") } });
            tableView.SelectionMode = TableViewSelectionMode.Single;
            return tableView;
        }

        private static ISelectionProvider RequireSelectionProvider(TableView tableView)
        {
            var selection = RequireTablePeer(tableView).GetPattern(PatternInterface.Selection) as ISelectionProvider;
            Verify.IsNotNull(selection, "Selection must be advertised while SelectionMode is Single.");
            return selection;
        }

        private static List<int> RealizedRowIndices(TableView tableView)
        {
            var repeater = GetRowsRepeater(tableView);
            return GetRealizedRows(tableView)
                .Select(row => repeater.GetElementIndex(row))
                .Where(index => index >= 0)
                .OrderBy(index => index)
                .ToList();
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the Scroll pattern is answered by the TableView peer itself, so repeated lookups return one stable provider.")]
        public void VerifyScrollPatternIsAnsweredByTheStablePeer()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable(TableViewRowTestHelpers.MakeManyItems(200));
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var peer = RequireTablePeer(tableView);
                var provider = peer.GetPattern(PatternInterface.Scroll);

                // Narrator scrolls a grid through this pattern; without it every row below the fold is
                // unreachable by AT.
                if (provider == null)
                {
                    Verify.Fail("The TableView peer must answer the Scroll pattern so AT can scroll to unrealized rows.");
                    return;
                }

                // A fresh non-peer object per lookup would be kept by the framework until the peer is torn down.
                Verify.IsTrue(ReferenceEquals(provider, peer), "Scroll must be answered by the TableView peer itself.");
                Verify.IsTrue(ReferenceEquals(provider, peer.GetPattern(PatternInterface.Scroll)), "Repeated Scroll lookups must return the same provider.");
                Verify.IsNotNull(provider as IScrollProvider, "The Scroll provider must cast to IScrollProvider.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies one SetScrollPercent(NoScroll, 100) lands on the last row when rows near the end are taller than the estimate (#12449), 0 returns to the top, and 50 lands mid-extent.")]
        public void VerifySetScrollPercentReachesLastRowWithVariableHeightRows()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                var items = Enumerable.Range(0, 200)
                    .Select(i => new SizedPerson { Name = $"Person {i}", RowHeight = i < 150 ? 24.0 : 140.0 + (i % 4) * 20.0 })
                    .ToList();
                tableView = CreateTableViewShell(items, 600, 300);
                tableView.Columns.Add(MakeTextTemplateColumn("Name"));
                tableView.Columns.Add(MakeTemplateColumn("Body", (DataTemplate)XamlReader.Load(
                    @"<DataTemplate xmlns=""http://schemas.microsoft.com/winfx/2006/xaml/presentation"">
                          <Border Height=""{Binding RowHeight}"" />
                      </DataTemplate>")));
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var first = GetRowsRepeater(tableView).TryGetElement(0) as FrameworkElement;
                Verify.IsNotNull(first, "Precondition: row 0 is realized.");
                Log.Comment($"Row 0 ActualHeight={first.ActualHeight}");
                Verify.IsLessThan(first.ActualHeight, 60.0, "Precondition: the early rows are short.");
            });

            VerifySetScrollPercentToEndAndBack(tableView, minLastRowHeight: 140.0, verifyMidpoint: true);
        }

        [TestMethod]
        [TestProperty("Description", "Non-regression control: one SetScrollPercent(NoScroll, 100) still lands on the last row with fixed-height rows, and 0 returns to the top.")]
        public void VerifySetScrollPercentReachesLastRowWithFixedHeightRows()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable(TableViewRowTestHelpers.MakeManyItems(200));
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();
            VerifySetScrollPercentToEndAndBack(tableView, minLastRowHeight: 0.0, verifyMidpoint: false);
        }

        [TestMethod]
        [TestProperty("Description", "Verifies one SetScrollPercent(NoScroll, 100) lands on the last row when a few very tall rows follow many short ones.")]
        public void VerifySetScrollPercentReachesLastRowWithShortThenTallRows()
        {
            foreach (var (notesWidth, density) in new[]
            {
                (280.0, TableViewDensity.Compact),
                (320.0, TableViewDensity.Standard),
                (360.0, TableViewDensity.Compact),
                (360.0, TableViewDensity.Standard),
                (360.0, TableViewDensity.Comfortable)
            })
            {
                TableView tableView = null;

                RunOnUIThread.Execute(() =>
                {
                    tableView = CreateShortThenTallTable(width: 600);
                    tableView.Density = density;
                    tableView.Columns[1].Width = new GridLength(notesWidth);
                    Log.Comment($"Short/tall rows: density={density}, notes width={notesWidth}");
                    LoadContent(tableView);
                });

                IdleSynchronizer.Wait();
                VerifySetScrollPercentToEndAndBack(tableView, minLastRowHeight: 100.0, verifyMidpoint: false);
            }
        }

        // 50 one-line rows, then 10 rows of wrapped text well over 100px tall, as on the sample's Fix demos page. Rows
        // re-measured above the viewport shift the ScrollViewer's anchor element while aiming for the end.
        private TableView CreateShortThenTallTable(double width)
        {
            var items = Enumerable.Range(1, 60)
                .Select(i => new SizedPerson
                {
                    Name = $"Row {i}",
                    Notes = i <= 50 ? "Short note." : string.Concat(Enumerable.Repeat("This row has a long note that wraps onto several lines, so it is much taller than the rows above it. ", 4 + (i % 3))),
                })
                .ToList();
            var tableView = CreateTableViewShell(items, width, 320);
            tableView.Columns.Add(MakeTextTemplateColumn("Name"));
            var notes = MakeTemplateColumn("Notes", (DataTemplate)XamlReader.Load(
                @"<DataTemplate xmlns=""http://schemas.microsoft.com/winfx/2006/xaml/presentation"">
                      <TextBlock Text=""{Binding Notes}"" TextWrapping=""Wrap"" />
                  </DataTemplate>"));
            notes.Width = new GridLength(320);
            tableView.Columns.Add(notes);
            return tableView;
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a SetScrollPercent(100) retry stops once a newer Scroll request arrives during its layout pass.")]
        public void VerifySetScrollPercentRetryYieldsToNewerRequest()
        {
            TableView tableView = null;
            double noScroll = ScrollPatternIdentifiers.NoScroll;

            RunOnUIThread.Execute(() =>
            {
                var items = Enumerable.Range(0, 200)
                    .Select(i => new SizedPerson { Name = $"Person {i}", RowHeight = i < 150 ? 24.0 : 140.0 + (i % 4) * 20.0 })
                    .ToList();
                tableView = CreateTableViewShell(items, 600, 300);
                tableView.Columns.Add(MakeTextTemplateColumn("Name"));
                tableView.Columns.Add(MakeTemplateColumn("Body", (DataTemplate)XamlReader.Load(
                    @"<DataTemplate xmlns=""http://schemas.microsoft.com/winfx/2006/xaml/presentation"">
                          <Border Height=""{Binding RowHeight}"" />
                      </DataTemplate>")));
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var scroller = GetBodyScroller(tableView);
                bool issued = false;
                EventHandler<object> handler = null;
                handler = (s, e) =>
                {
                    if (!issued && scroller.VerticalOffset > 0)
                    {
                        issued = true;
                        scroller.LayoutUpdated -= handler;
                        ((IScrollProvider)RequireTablePeer(tableView).GetPattern(PatternInterface.Scroll)).SetScrollPercent(noScroll, 0.0);
                    }
                };
                scroller.LayoutUpdated += handler;
                ((IScrollProvider)RequireTablePeer(tableView).GetPattern(PatternInterface.Scroll)).SetScrollPercent(noScroll, 100.0);
                scroller.LayoutUpdated -= handler;
                Verify.IsTrue(issued, "Precondition: the newer request was issued during the first request's layout.");
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var scroll = (IScrollProvider)RequireTablePeer(tableView).GetPattern(PatternInterface.Scroll);
                Log.Comment($"After the superseding request: table={scroll.VerticalScrollPercent} offset={GetBodyScroller(tableView).VerticalOffset}");
                Verify.AreEqual(0.0, scroll.VerticalScrollPercent, "The newer SetScrollPercent(NoScroll, 0) must win.");
                Verify.AreEqual(0.0, GetBodyScroller(tableView).VerticalOffset, "The body must be at the top.");
            });
        }

        private static IScrollProvider BodyScrollProvider(TableView tableView) =>
            (IScrollProvider)FrameworkElementAutomationPeer.CreatePeerForElement(GetBodyScroller(tableView)).GetPattern(PatternInterface.Scroll);

        private static void SetScrollPercentAndWaitForViewChange(TableView tableView, double verticalPercent)
        {
            RunAndWaitForBodyViewChange(tableView, () =>
            {
                var scroll = (IScrollProvider)RequireTablePeer(tableView).GetPattern(PatternInterface.Scroll);
                scroll.SetScrollPercent(ScrollPatternIdentifiers.NoScroll, verticalPercent);
            });
        }

        // Runs action on the UI thread and waits for the body scroller's final ViewChanged.
        private static void RunAndWaitForBodyViewChange(TableView tableView, Action action)
        {
            using (var viewChanged = new AutoResetEvent(false))
            {
                ScrollViewer scroller = null;
                EventHandler<ScrollViewerViewChangedEventArgs> handler = (sender, args) =>
                {
                    if (!args.IsIntermediate)
                    {
                        viewChanged.Set();
                    }
                };
                try
                {
                    RunOnUIThread.Execute(() =>
                    {
                        scroller = GetBodyScroller(tableView);
                        scroller.ViewChanged += handler;
                        action();
                    });
                    Verify.IsTrue(viewChanged.WaitOne(DefaultWaitTimeInMS), "The requested scroll must complete.");
                    IdleSynchronizer.Wait();
                }
                finally
                {
                    RunOnUIThread.Execute(() =>
                    {
                        if (scroller != null)
                        {
                            scroller.ViewChanged -= handler;
                        }
                    });
                }
            }
        }

        private static void VerifySetScrollPercentToEndAndBack(TableView tableView, double minLastRowHeight, bool verifyMidpoint)
        {
            RunOnUIThread.Execute(() =>
            {
                var scroll = RequireTablePeer(tableView).GetPattern(PatternInterface.Scroll) as IScrollProvider;
                Verify.IsNotNull(scroll, "The TableView peer must answer the Scroll pattern.");
                Verify.AreEqual(0.0, scroll.VerticalScrollPercent, "Precondition: the table starts at the top.");
            });

            SetScrollPercentAndWaitForViewChange(tableView, 100.0);

            RunOnUIThread.Execute(() =>
            {
                var scroll = (IScrollProvider)RequireTablePeer(tableView).GetPattern(PatternInterface.Scroll);
                var scroller = GetBodyScroller(tableView);
                Log.Comment($"After SetScrollPercent(100): table={scroll.VerticalScrollPercent} bodyScroller={BodyScrollProvider(tableView).VerticalScrollPercent} offset={scroller.VerticalOffset} scrollable={scroller.ScrollableHeight}");
                Verify.AreEqual(100.0, scroll.VerticalScrollPercent, "One SetScrollPercent(NoScroll, 100) must report 100.");
                Verify.IsLessThanOrEqual(Math.Abs(scroller.ScrollableHeight - scroller.VerticalOffset), 0.5, "The body must be at the end of its extent.");
                var lastIndex = GetRowsRepeater(tableView).ItemsSourceView.Count - 1;
                var last = GetRowsRepeater(tableView).TryGetElement(lastIndex) as FrameworkElement;
                Verify.IsTrue(last != null && IsInViewport(last, scroller), "The last row must be realized and fully visible.");
                Log.Comment($"Last row ActualHeight={last?.ActualHeight}");
                Verify.IsGreaterThanOrEqual(last.ActualHeight, minLastRowHeight, "The last row must have its own height.");
                Verify.IsNotNull(scroller.CurrentAnchor, "Row anchoring must resume after the explicit scroll.");
            });

            SetScrollPercentAndWaitForViewChange(tableView, 0.0);

            RunOnUIThread.Execute(() =>
            {
                var scroll = (IScrollProvider)RequireTablePeer(tableView).GetPattern(PatternInterface.Scroll);
                Verify.AreEqual(0.0, scroll.VerticalScrollPercent, "SetScrollPercent(NoScroll, 0) must return to the top.");
                Verify.AreEqual(0.0, GetBodyScroller(tableView).VerticalOffset, "The body must be back at offset 0.");
                var first = GetRowsRepeater(tableView).TryGetElement(0) as FrameworkElement;
                Verify.IsTrue(first != null && IsInViewport(first, GetBodyScroller(tableView)), "The first row must be visible again.");
            });

            if (!verifyMidpoint)
            {
                return;
            }

            SetScrollPercentAndWaitForViewChange(tableView, 50.0);

            RunOnUIThread.Execute(() =>
            {
                var scroll = (IScrollProvider)RequireTablePeer(tableView).GetPattern(PatternInterface.Scroll);
                var scroller = GetBodyScroller(tableView);
                Log.Comment($"After SetScrollPercent(50): table={scroll.VerticalScrollPercent} offset={scroller.VerticalOffset} scrollable={scroller.ScrollableHeight}");
                // The percent is of the estimated extent, which can still move after the one correction.
                var percent = scroll.VerticalScrollPercent;
                Verify.IsLessThanOrEqual(Math.Abs(percent - 50.0), 5.0, $"SetScrollPercent(NoScroll, 50) must land mid-extent; got {percent}.");
            });
        }

        public sealed class SizedPerson
        {
            public string Name { get; set; }

            public double RowHeight { get; set; }

            public string Notes { get; set; }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the control types of the table, row and cell peers.")]
        public void VerifyTableViewPeerControlTypeIsDataGrid()
        {
            TableView tableView = null;
            List<Person> items = null;

            RunOnUIThread.Execute(() =>
            {
                items = MakeItems();
                tableView = CreateAutomationTable(items);
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var tablePeer = RequireTablePeer(tableView);
                Verify.AreEqual(AutomationControlType.DataGrid, tablePeer.GetAutomationControlType(),
                    "The TableView peer must report DataGrid; anything else loses table reading mode in Narrator.");

                var rowPeer = RequireRowPeer(tableView, 0);
                // TableView-dev-spec.md:170 states the row peer is a DataItem outright.
                Verify.AreEqual(AutomationControlType.DataItem, rowPeer.GetAutomationControlType(),
                    "The row peer must report DataItem.");

                var cellPeer = GetCellPeer(rowPeer, 0);
                Verify.AreEqual(AutomationControlType.DataItem, cellPeer.GetAutomationControlType(),
                    "The cell peer must report DataItem so Narrator reads the composed cell name.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies all five TableView peers report non-empty, pairwise distinct class names aligned to their owner type.")]
        public void VerifyPeerClassNamesAreDistinctAndOwnerAligned()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateGroupedAutomationTable();
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var tablePeer = RequireTablePeer(tableView);
                var rowPeer = RequireRowPeer(tableView, 0);
                var cellPeer = GetCellPeer(rowPeer, 0);
                var headerPeer = CreateColumnHeaderPeer(tableView, tableView.Columns[0]);
                var groupHeaderPeer = GetGroupHeaderPeer(tableView, 0);

                var names = new Dictionary<string, string>
                {
                    { "TableView", tablePeer.GetClassName() },
                    { "TableViewRow", rowPeer.GetClassName() },
                    { "TableViewCell", cellPeer.GetClassName() },
                    { "TableViewColumnHeader", headerPeer.GetClassName() },
                    { "TableViewGroupHeader", groupHeaderPeer.GetClassName() },
                };

                foreach (var entry in names)
                {
                    Log.Comment($"{entry.Key} peer class name: '{entry.Value}'");
                    Verify.IsFalse(string.IsNullOrEmpty(entry.Value), $"The {entry.Key} peer must report a class name.");

                    // Deliberately asserts the SUFFIX, not the exact qualification. The five peers are
                    // inconsistent today: TableView and TableViewRow use hstring_name_of<T>() (the
                    // repo-wide convention), while the cell, column-header and group-header peers
                    // return hardcoded short literals. Pinning one exact form would freeze half of
                    // them into the wrong convention, so the plan carries this as
                    // (needs spec decision): pick one, then tighten this to equality.
                    Verify.IsTrue(entry.Value != null && entry.Value.EndsWith(entry.Key, StringComparison.Ordinal),
                        $"The {entry.Key} peer's class name should end in its owner's type name; saw '{entry.Value}'.");
                }

                // Two peers sharing a class name makes them indistinguishable to AT scripts and to
                // UIA-driven tooling, which commonly select by class name.
                Verify.AreEqual(names.Count, names.Values.Distinct().Count(),
                    "All five peer class names must be pairwise distinct.");
            });
        }

        // ---------- 12.2 Grid coordinates ----------

        [TestMethod]
        [TestProperty("Description", "Verifies RowCount spans the whole item source and ColumnCount counts visible columns.")]
        public void VerifyGridRowAndColumnCountsMatchVisibleGrid()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable(TableViewRowTestHelpers.MakeManyItems(10));
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var grid = RequireGridProvider(tableView);

                // Not stated in the spec: reasoned from the UIA grid contract, which is defined over
                // the logical grid rather than the realized window. If RowCount reported only realized
                // rows, Narrator would announce "row 3 of 7" on a 200-item grid and stop navigating at
                // the realization boundary.
                Verify.AreEqual(10, grid.RowCount, "RowCount must span the whole item source, not just realized rows.");
                Verify.AreEqual(3, grid.ColumnCount, "ColumnCount must report the visible column count.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies IGridProvider.GetItem returns a provider for a realized cell.")]
        public void VerifyGridGetItemReturnsProviderForRealizedCell()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var grid = RequireGridProvider(tableView);

                // The most basic grid navigation there is: "move to column 2" on a row that is on screen.
                Verify.IsNotNull(grid.GetItem(0, 1), "GetItem must return a provider for a realized cell.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies IGridProvider.GetItem realizes a row far outside the realization window.")]
        public void VerifyGridGetItemRealizesOffscreenRow()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable(TableViewRowTestHelpers.MakeManyItems(200));
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var grid = RequireGridProvider(tableView);

                // Spec silent. Reasoned from the UIA grid contract, which has no notion of realization:
                // the alternative (returning null) would need VirtualizedItemPattern to be honest, and
                // the control does not implement it. The realization is deliberately bounded to the one
                // requested row, so this asserts reachability, never "the whole source realized".
                Verify.IsNotNull(grid.GetItem(150, 0),
                    "GetItem must realize the requested row on demand; otherwise AT can only reach rows the user already scrolled to.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies IGridProvider.GetItem returns null for out-of-range coordinates without crashing.")]
        public void VerifyGridGetItemOutOfRangeReturnsNull()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var grid = RequireGridProvider(tableView);
                int rowCount = grid.RowCount;
                int columnCount = grid.ColumnCount;

                // UIA permits either null or a failure HRESULT here. This pins null, which is the safer
                // of the two and the one a C# caller can handle; the plan carries it as
                // (needs spec decision). AT clients do probe grid bounds, so the real assertion is that
                // probing neither crashes the app nor corrupts the realization window.
                Verify.IsNull(grid.GetItem(-1, 0), "A negative row index must return null.");
                Verify.IsNull(grid.GetItem(0, -1), "A negative column index must return null.");
                Verify.IsNull(grid.GetItem(rowCount, 0), "A row index at RowCount must return null.");
                Verify.IsNull(grid.GetItem(0, columnCount), "A column index at ColumnCount must return null.");

                Verify.IsNotNull(grid.GetItem(0, 0), "The grid must still be usable after out-of-range probes.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a collapsed column is absent from ColumnCount and from the row peer's children.")]
        public void VerifyHiddenColumnsAreSkippedInGridCoordinates()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                tableView.Columns[1].Visibility = Visibility.Collapsed;
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var grid = RequireGridProvider(tableView);

                // TableView-dev-spec.md:329 states this outright, including that it intentionally
                // diverges from WPF's DataGridAutomationPeer, which indexes the full collection.
                Verify.AreEqual(2, grid.ColumnCount, "A collapsed column must not be counted in the UIA grid.");

                var rowPeer = RequireRowPeer(tableView, 0);
                var children = rowPeer.GetChildren();
                Verify.AreEqual(2, children == null ? 0 : children.Count,
                    "The row peer must expose one cell per VISIBLE column; a zero-width invisible cell would make Narrator stop on nothing.");

                // The deliberate asymmetry worth knowing: the visual layer still generates a hidden cell
                // per collapsed column, so the cell-host child count and the UIA child count legitimately
                // differ. Do not "fix" a failure here by counting panel children.
                var cellsHost = GetCellsHost(GetRealizedRows(tableView)[0]);
                Verify.AreEqual(3, cellsHost.Children.Count,
                    "The visual layer keeps a cell per column; only the UIA projection filters to visible columns.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies collapsing a column shifts the GridItem.Column of the columns after it.")]
        public void VerifyHiddenColumnShiftsSubsequentColumnIndices()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                tableView.Columns[0].Visibility = Visibility.Collapsed;
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var rowPeer = RequireRowPeer(tableView, 0);
                var children = rowPeer.GetChildren();
                if (children == null || children.Count != 2)
                {
                    Verify.Fail($"Expected 2 visible cells after collapsing the first column; saw {children?.Count ?? 0}.");
                    return;
                }

                // Same spec sentence as the count test (TableView-dev-spec.md:329), different
                // assertion: that test proves the SIZE of the model, this proves the MAPPING. A
                // regression that renumbers without recounting breaks exactly one of them, which is why
                // both are kept.
                var first = children[0].GetPattern(PatternInterface.GridItem) as IGridItemProvider;
                var second = children[1].GetPattern(PatternInterface.GridItem) as IGridItemProvider;
                if (first == null || second == null)
                {
                    Verify.Fail("Both remaining cells must advertise GridItem.");
                    return;
                }

                Verify.AreEqual(0, first.Column, "The first visible column must report index 0 once the column before it is collapsed.");
                Verify.AreEqual(1, second.Column, "Indices to the right must shift down by one, so they stay inside 0..ColumnCount-1.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the table provider reports RowMajor and no row headers.")]
        public void VerifyTableProviderReportsRowMajorAndNoRowHeaders()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var peer = RequireTablePeer(tableView);
                var table = peer.GetPattern(PatternInterface.Table) as ITableProvider;
                if (table == null)
                {
                    Verify.Fail("The TableView peer must advertise the Table pattern.");
                    return;
                }

                // Spec silent on RowOrColumnMajor; reasoned from the control being row-oriented
                // throughout (TableView-dev-spec.md:165 describes keyboard handling as row-oriented).
                // ColumnMajor would make Narrator read down columns instead of across rows.
                Verify.AreEqual(RowOrColumnMajor.RowMajor, table.RowOrColumnMajor, "A row-oriented grid must report RowMajor.");

                // TableView has no row-header element at all, so a non-empty array would hold providers
                // for elements that do not exist.
                var rowHeaders = table.GetRowHeaders();
                Verify.AreEqual(0, rowHeaders == null ? 0 : rowHeaders.Length, "TableView has no row headers.");
            });
        }

        // ---------- 12.3 Cell and row peers ----------

        [TestMethod]
        [TestProperty("Description", "Verifies a row peer exposes one cell peer per visible column, in visible-column order.")]
        public void VerifyRowPeerExposesOneCellPerVisibleColumn()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                tableView.Columns[1].Visibility = Visibility.Collapsed;
                // Alias over Role, so its cells read differently from the Name column's.
                tableView.Columns.RemoveAt(2);
                tableView.Columns.Add(MakeTextTemplateColumn("Alias", "Role"));
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var rowPeer = RequireRowPeer(tableView, 0);
                var children = rowPeer.GetChildren();

                // TableView-dev-spec.md:170 states the row peer exposes its cell peers as children.
                // Without them the row is an opaque leaf: AT reaches the row but not the values in it.
                if (children == null || children.Count != 2)
                {
                    Verify.Fail($"The row peer must expose one cell peer per visible column; saw {children?.Count ?? 0}.");
                    return;
                }

                // Assert the cast rather than using `as` and skipping - a null child must fail loudly.
                for (int i = 0; i < children.Count; i++)
                {
                    Verify.IsTrue(children[i] is TableViewCellAutomationPeer,
                        $"Row peer child {i} must be a TableViewCellAutomationPeer.");
                    // Cells are read-only and their text is the Name; there is no Value pattern to offer.
                    Verify.IsNull(children[i].GetPattern(PatternInterface.Value),
                        $"Cell peer {i} must not offer the Value pattern.");
                    Verify.IsFalse(children[i] is IValueProvider,
                        $"Cell peer {i} must not implement IValueProvider.");
                }

                // Visible-column order: the collapsed column is the middle one, so the two survivors are
                // the first and third columns' cells.
                for (int i = 0; i < children.Count; i++)
                {
                    var gridItem = children[i].GetPattern(PatternInterface.GridItem) as IGridItemProvider;
                    Verify.AreEqual(i, gridItem?.Column ?? -1, $"Cell peer {i} must report visible column {i}.");
                }
                Verify.AreEqual("Asha", ((TableViewCellAutomationPeer)children[0]).GetName(),
                    "The first cell peer must belong to the first visible column.");
                Verify.AreEqual("Designer", ((TableViewCellAutomationPeer)children[1]).GetName(),
                    "The second cell peer must belong to the third column, the next visible one.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a cell peer reports its grid coordinates and unit spans.")]
        public void VerifyCellPeerGridItemCoordinates()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var rowPeer = RequireRowPeer(tableView, 1);
                var cellPeer = GetCellPeer(rowPeer, 2);

                // TableView.idl:676-683 declares IGridItemProvider on the cell peer.
                var gridItem = cellPeer.GetPattern(PatternInterface.GridItem) as IGridItemProvider;
                if (gridItem == null)
                {
                    Verify.Fail("The cell peer must advertise GridItem.");
                    return;
                }

                // A cell reporting a position inconsistent with the one GetItem used to find it makes
                // Narrator's "row 2, column 3" contradict where the user actually is.
                Verify.AreEqual(1, gridItem.Row, "The cell must report the row index it was reached through.");
                Verify.AreEqual(2, gridItem.Column, "The cell must report its visible-column index.");

                // Spans of 1 are not spec'd; TableView has no merged cells, so anything else would be
                // meaningless.
                Verify.AreEqual(1, gridItem.RowSpan, "Cells never span rows.");
                Verify.AreEqual(1, gridItem.ColumnSpan, "Cells never span columns.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the public cell peer constructor derives row and column from a realized cell element, matching the peer the row exposes.")]
        public void VerifyCellPeerConstructorFromRealizedCell()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var row = GetProjectedRow(tableView, 1);
                var peer = new TableViewCellAutomationPeer(GetRowCell(row, 1));
                var gridItem = peer.GetPattern(PatternInterface.GridItem) as IGridItemProvider;

                Verify.IsNotNull(gridItem, "The constructed cell peer must offer GridItem.");
                Verify.AreEqual(1, gridItem?.Row ?? -1, "The row must be derived from the cell.");
                Verify.AreEqual(1, gridItem?.Column ?? -1, "The column must be derived from the cell.");
                Verify.AreEqual(GetCellPeer(row, 1).GetName(), peer.GetName(), "The constructed peer must describe the same cell as the row's child peer.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the public cell peer constructor rejects an owner that is not a TableView cell.")]
        public void VerifyCellPeerConstructorRejectsNonCellOwner()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var row = GetProjectedRow(tableView, 0);
                Verify.Throws<ArgumentException>(() => new TableViewCellAutomationPeer(new Grid()), "A detached Grid is not a cell.");
                Verify.Throws<ArgumentException>(() => new TableViewCellAutomationPeer(row), "A row is not a cell.");
                Verify.Throws<ArgumentException>(() => new TableViewCellAutomationPeer((FrameworkElement)GetCellContent(GetRowCell(row, 0))),
                    "The content inside a cell is not the cell.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a cell peer whose row is gone throws ElementNotAvailable from GridItem.Row instead of reporting -1.")]
        public void VerifyStaleCellPeerGridItemRowThrowsElementNotAvailable()
        {
            TableView tableView = null;
            IGridItemProvider gridItem = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                gridItem = GetCellPeer(RequireRowPeer(tableView, 1), 2).GetPattern(PatternInterface.GridItem) as IGridItemProvider;
                Verify.IsNotNull(gridItem, "Precondition: the cell peer advertises GridItem.");
                Verify.AreEqual(1, gridItem.Row, "Precondition: the live cell reports its row.");

                tableView.ItemsSource = new List<Person>();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                VerifyGridItemRowThrowsElementNotAvailable(gridItem, "a cell whose row was removed");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a cell peer replaced by a column reorder on the same row throws ElementNotAvailable from GridItem.Row and Column.")]
        public void VerifyRebuiltCellPeerGridItemThrowsElementNotAvailable()
        {
            TableView tableView = null;
            IGridItemProvider gridItem = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                gridItem = GetCellPeer(RequireRowPeer(tableView, 0), 0).GetPattern(PatternInterface.GridItem) as IGridItemProvider;
                Verify.IsNotNull(gridItem, "Precondition: the cell peer advertises GridItem.");
                Verify.AreEqual(0, gridItem.Column, "Precondition: the live cell reports its column.");

                // Only the row's cells are rebuilt, so the old provider's column would name another cell.
                var alias = tableView.Columns[2];
                tableView.Columns.RemoveAt(2);
                tableView.Columns.Insert(0, alias);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                VerifyGridItemCoordinateThrowsElementNotAvailable(() => gridItem.Row, "Row", "a cell rebuilt by a column reorder");
                VerifyGridItemCoordinateThrowsElementNotAvailable(() => gridItem.Column, "Column", "a cell rebuilt by a column reorder");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a recycled group header peer throws ElementNotAvailable from GridItem.Row instead of reporting -1.")]
        public void VerifyRecycledGroupHeaderGridItemRowThrowsElementNotAvailable()
        {
            TableView tableView = null;
            IGridItemProvider gridItem = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateGroupedAutomationTable();
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                gridItem = GetGroupHeaderPeer(tableView, 0).GetPattern(PatternInterface.GridItem) as IGridItemProvider;
                Verify.IsNotNull(gridItem, "Precondition: the group header peer advertises GridItem.");
                Verify.AreEqual(0, gridItem.Row, "Precondition: the live header reports its row.");

                tableView.ItemsSource = new List<Person>();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                VerifyGridItemRowThrowsElementNotAvailable(gridItem, "a recycled group header");
            });
        }

        private static void VerifyGridItemRowThrowsElementNotAvailable(IGridItemProvider gridItem, string subject)
            => VerifyGridItemCoordinateThrowsElementNotAvailable(() => gridItem.Row, "Row", subject);

        private static void VerifyGridItemCoordinateThrowsElementNotAvailable(Func<int> read, string coordinate, string subject)
        {
            Exception error = null;
            int value = int.MinValue;
            try
            {
                value = read();
            }
            catch (Exception exception)
            {
                error = exception;
            }

            Verify.AreNotEqual(-1, value, $"GridItem.{coordinate} on {subject} must not report -1, which reads as a real coordinate.");
            Verify.IsNotNull(error, $"GridItem.{coordinate} on {subject} must throw; it returned {value}.");
            Verify.AreEqual(unchecked((int)0x80040201), error.HResult, $"GridItem.{coordinate} on {subject} must fail with UIA_E_ELEMENTNOTAVAILABLE.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a cell peer reports its containing grid and exactly one column header, and no row headers.")]
        public void VerifyCellPeerTableItemReportsContainingGridAndColumnHeader()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var rowPeer = RequireRowPeer(tableView, 0);
                var cellPeer = GetCellPeer(rowPeer, 1);

                // TableView.idl:676-683 declares ITableItemProvider. Only non-null and count are
                // assertable - IRawElementProviderSimple is opaque to a C# test.
                var tableItem = cellPeer.GetPattern(PatternInterface.TableItem) as ITableItemProvider;
                if (tableItem == null)
                {
                    Verify.Fail("The cell peer must advertise TableItem.");
                    return;
                }

                var gridItem = cellPeer.GetPattern(PatternInterface.GridItem) as IGridItemProvider;
                Verify.IsNotNull(gridItem?.ContainingGrid, "A cell must report the grid that contains it.");

                // This is how a user orients themselves in an unfamiliar table: Narrator announces which
                // column the cell belongs to.
                var columnHeaders = tableItem.GetColumnHeaderItems();
                Verify.AreEqual(1, columnHeaders == null ? 0 : columnHeaders.Length,
                    "A cell must report exactly one column header.");

                var rowHeaders = tableItem.GetRowHeaderItems();
                Verify.AreEqual(0, rowHeaders == null ? 0 : rowHeaders.Length, "TableView has no row headers.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a cell's automation name is its value while column headers are shown.")]
        public void VerifyCellNameIsValueWhenColumnHeadersAreShown()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var rowPeer = RequireRowPeer(tableView, 0);
                var cellPeer = GetCellPeer(rowPeer, 0);

                Verify.AreEqual("Asha", cellPeer.GetName(),
                    "The cell name must be the cell value while the column header is reachable.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a cell name does not repeat a column header that GetColumnHeaderItems already reports.")]
        public void VerifyCellNameDoesNotRepeatReachableColumnHeader()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var cellPeer = GetCellPeer(RequireRowPeer(tableView, 0), 0);
                var tableItem = cellPeer.GetPattern(PatternInterface.TableItem) as ITableItemProvider;
                if (tableItem == null)
                {
                    Verify.Fail("The cell peer must advertise TableItem.");
                    return;
                }

                // Screen readers already speak the header items on entering a column.
                var columnHeaders = tableItem.GetColumnHeaderItems();
                Verify.AreEqual(1, columnHeaders == null ? 0 : columnHeaders.Length,
                    "The shown column header must be reported through GetColumnHeaderItems.");
                Verify.AreEqual("Asha", cellPeer.GetName(),
                    "The cell name must not repeat the column header reported through GetColumnHeaderItems.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a cell name carries the column header only while column headers are hidden.")]
        public void VerifyCellNameKeepsHeaderPrefixWhenHeadersHidden()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                tableView.HeadersVisibility = TableViewHeadersVisibility.None;
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var cellPeer = GetCellPeer(RequireRowPeer(tableView, 0), 0);
                var tableItem = cellPeer.GetPattern(PatternInterface.TableItem) as ITableItemProvider;
                if (tableItem == null)
                {
                    Verify.Fail("The cell peer must advertise TableItem.");
                    return;
                }

                Verify.AreEqual("Name, Asha", cellPeer.GetName(),
                    "With column headers hidden the cell name must carry the column header.");
                var hiddenHeaders = tableItem.GetColumnHeaderItems();
                Verify.AreEqual(0, hiddenHeaders == null ? 0 : hiddenHeaders.Length,
                    "With column headers hidden GetColumnHeaderItems must be empty.");

                tableView.HeadersVisibility = TableViewHeadersVisibility.Column;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var cellPeer = GetCellPeer(RequireRowPeer(tableView, 0), 0);
                Verify.AreEqual("Asha", cellPeer.GetName(),
                    "Once column headers are shown again the cell name must drop the header.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a cell name drops a missing header without a dangling separator and names an empty cell blank, with headers shown or hidden.")]
        public void VerifyCellNameFallsBackWhenEitherPartIsMissing()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                var items = new List<Person> { new Person { Name = string.Empty, Role = "Designer" } };

                tableView = CreateTableViewShell(items, 500, 300);

                // A non-string header has no textual prefix. It must be an object that is neither
                // IStringable nor a String-typed IPropertyValue - a boxed primitive is NOT one, because
                // PropertyValue implements IStringable and stringifies happily.
                tableView.Columns.Add(new TableViewTemplateColumn
                {
                    Header = new Border { Width = 20, Height = 12 },
                    CellTemplate = MakeTextCellTemplate("Role"),
                });

                // A string header over an empty value.
                tableView.Columns.Add(MakeTextTemplateColumn("Name"));

                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var rowPeer = RequireRowPeer(tableView, 0);

                // Spec states the composed form but not the degenerate cases; reasoned from the composed
                // form being meaningless when a part is empty. A dangling ", " is announced literally by
                // Narrator ("comma Designer"), and a name that is only punctuation is worse than none.
                Verify.AreEqual("Designer", GetCellPeer(rowPeer, 0).GetName(),
                    "With no string header the value must stand alone, with no leading separator.");
                Verify.AreEqual("blank", GetCellPeer(rowPeer, 1).GetName(),
                    "An empty cell under a shown header must be named blank, not after the header GetColumnHeaderItems already reports.");

                tableView.HeadersVisibility = TableViewHeadersVisibility.None;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Name, blank", GetCellPeer(RequireRowPeer(tableView, 0), 1).GetName(),
                    "An empty cell under a hidden header must carry the header and still read as blank.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a hidden non-string column header still names the cell through the header's automation name.")]
        public void VerifyCellNameUsesObjectHeaderAutomationNameWhenHeadersHidden()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableViewShell(MakeItems(), 500, 300);
                var icon = new SymbolIcon { Symbol = Symbol.Important };
                AutomationProperties.SetName(icon, "Priority");
                tableView.Columns.Add(new TableViewTemplateColumn
                {
                    Header = icon,
                    CellTemplate = MakeTextCellTemplate("Name"),
                });
                tableView.HeadersVisibility = TableViewHeadersVisibility.None;
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Priority, Asha", GetCellPeer(RequireRowPeer(tableView, 0), 0).GetName(),
                    "A hidden object header must prefix the cell name with the header's automation name.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the table reports no column headers while HeadersVisibility hides them, matching its cells.")]
        public void VerifyTableColumnHeadersFollowHeadersVisibility()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                tableView.HeadersVisibility = TableViewHeadersVisibility.None;
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var table = RequireTablePeer(tableView).GetPattern(PatternInterface.Table) as ITableProvider;
                if (table == null)
                {
                    Verify.Fail("The TableView peer must advertise the Table pattern.");
                    return;
                }

                var hidden = table.GetColumnHeaders();
                Verify.AreEqual(0, hidden == null ? 0 : hidden.Length,
                    "With column headers hidden the table must report none, as its cells' GetColumnHeaderItems do.");

                tableView.HeadersVisibility = TableViewHeadersVisibility.Column;
                var shown = table.GetColumnHeaders();
                Verify.AreEqual(3, shown == null ? 0 : shown.Length,
                    "With column headers shown the table must report one per visible column.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a cell holding an interactive control is named after its column header, with headers shown or hidden.")]
        public void VerifyInteractiveCellNameIsColumnHeader()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableViewShell(MakeItems(), 500, 300);
                tableView.Columns.Add(MakeTemplateColumn("Actions", (DataTemplate)XamlReader.Load(
                    @"<DataTemplate xmlns=""http://schemas.microsoft.com/winfx/2006/xaml/presentation"">
                          <Button Content=""Delete"" />
                      </DataTemplate>")));
                tableView.Columns.Add(MakeTemplateColumn("Active", (DataTemplate)XamlReader.Load(
                    @"<DataTemplate xmlns=""http://schemas.microsoft.com/winfx/2006/xaml/presentation"">
                          <ToggleSwitch />
                      </DataTemplate>")));
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            foreach (var visibility in new[] { TableViewHeadersVisibility.Column, TableViewHeadersVisibility.None })
            {
                RunOnUIThread.Execute(() =>
                {
                    tableView.HeadersVisibility = visibility;
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    var rowPeer = RequireRowPeer(tableView, 0);

                    // The control names itself ("Delete"), so a cell named "Delete" would be heard twice.
                    Verify.AreEqual("Actions", GetCellPeer(rowPeer, 0).GetName(),
                        $"A Button cell must be named after its column header (HeadersVisibility {visibility}).");
                    Verify.AreEqual("Active", GetCellPeer(rowPeer, 1).GetName(),
                        $"An unnamed ToggleSwitch cell must be named after its column header (HeadersVisibility {visibility}).");
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a cell showing an unnamed non-text visual is named after its column, not \"blank\".")]
        public void VerifyUnnamedVisualCellIsNotNamedBlank()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableViewShell(MakeItems(), 500, 300);
                tableView.Columns.Add(MakeTemplateColumn("Progress", (DataTemplate)XamlReader.Load(
                    @"<DataTemplate xmlns=""http://schemas.microsoft.com/winfx/2006/xaml/presentation"">
                          <ProgressBar Value=""40"" Width=""80"" />
                      </DataTemplate>")));
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Progress", GetCellPeer(RequireRowPeer(tableView, 0), 0).GetName(),
                    "A cell showing an unnamed ProgressBar is not blank; it is named after its column header.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a template column's cell name uses the template content's automation name.")]
        public void VerifyTemplateColumnCellNameUsesContentAutomationName()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableViewShell(MakeItems(), 500, 300);
                tableView.Columns.Add(new TableViewTemplateColumn
                {
                    Header = "Status",
                    CellTemplate = (DataTemplate)XamlReader.Load(
                        @"<DataTemplate xmlns=""http://schemas.microsoft.com/winfx/2006/xaml/presentation"">
                              <Border AutomationProperties.Name=""Active"" Width=""40"" Height=""20"" />
                          </DataTemplate>"),
                });

                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var rowPeer = RequireRowPeer(tableView, 0);
                var cellPeer = GetCellPeer(rowPeer, 0);

                // Spec silent; reasoned from text cells being named and other template content having
                // no reason to be a second-class citizen. A cell holding a button, a rating or a status
                // glyph is a common shape, and it must not read as nothing.
                Verify.AreEqual("Active", cellPeer.GetName(),
                    "A template column's cell name must incorporate the template content's automation name.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the row peer advertises SelectionItem under SelectionMode.Single and withholds it under None.")]
        public void VerifyRowPeerSelectionItemPatternTracksSelectionMode()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                tableView.SelectionMode = TableViewSelectionMode.Single;
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var rowPeer = RequireRowPeer(tableView, 0);

                // TableView.idl:629-633 declares ISelectionItemProvider on the row peer unconditionally,
                // so - as with the table-level selection test - the withholding half is reasoned from
                // UIA guidance rather than stated, and carries the same (needs spec decision).
                Verify.IsNotNull(rowPeer.GetPattern(PatternInterface.SelectionItem) as ISelectionItemProvider,
                    "SelectionItem must be advertised while SelectionMode is Single.");

                tableView.SelectionMode = TableViewSelectionMode.None;
                tableView.UpdateLayout();

                Verify.IsNull(RequireRowPeer(tableView, 0).GetPattern(PatternInterface.SelectionItem),
                    "SelectionItem must be withheld under SelectionMode.None; otherwise AT offers a per-row select the control refuses.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies row peers report IsSelected in step with the control's selection.")]
        public void VerifyRowPeerIsSelectedMatchesControlSelection()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                tableView.SelectionMode = TableViewSelectionMode.Single;
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                tableView.Select(1);
                tableView.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                for (int i = 0; i < 3; i++)
                {
                    var provider = RequireSelectionItemProvider(tableView, i);
                    if (provider == null)
                    {
                        return;
                    }

                    Verify.AreEqual(i == 1, provider.IsSelected,
                        $"Row {i} must report IsSelected == {i == 1}; otherwise Narrator announces the wrong row as selected.");
                }

                tableView.DeselectAll();
                tableView.UpdateLayout();

                for (int i = 0; i < 3; i++)
                {
                    var provider = RequireSelectionItemProvider(tableView, i);
                    if (provider == null)
                    {
                        return;
                    }

                    Verify.IsFalse(provider.IsSelected, $"Row {i} must report unselected after DeselectAll().");
                }
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies row-peer Select() makes the row the selection and AddToSelection() does not toggle it off.")]
        public void VerifyRowPeerSelectDrivesTheControlAndAddToSelectionDoesNotToggle()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                tableView.SelectionMode = TableViewSelectionMode.Single;
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var provider = RequireSelectionItemProvider(tableView, 2);
                if (provider == null)
                {
                    return;
                }

                provider.Select();
                tableView.UpdateLayout();
                Verify.AreEqual(2, tableView.SelectedIndex, "Select() on a row peer must make that row the control's selection.");

                // UIA forbids Select() from meaning "toggle": a client calling it twice would clear the
                // selection. AddToSelection on the row that is already the selection is a no-op.
                provider.AddToSelection();
                tableView.UpdateLayout();
                Verify.AreEqual(2, tableView.SelectedIndex, "AddToSelection() on the already selected row must leave it selected, not toggle it off.");
                Verify.IsTrue(provider.IsSelected, "The row must still report itself selected.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies AddToSelection in Single mode fails with UIA_E_INVALIDOPERATION when another row is selected, and leaves the selection alone (#12448).")]
        public void VerifyRowPeerAddToSelectionFailsWhenAnotherRowIsSelectedInSingleMode()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                tableView.SelectionMode = TableViewSelectionMode.Single;
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var first = RequireSelectionItemProvider(tableView, 1);
                var second = RequireSelectionItemProvider(tableView, 2);
                if (first == null || second == null)
                {
                    return;
                }

                first.AddToSelection();
                tableView.UpdateLayout();
                Verify.AreEqual(1, tableView.SelectedIndex, "AddToSelection() with nothing selected must select the row.");

                int selectionChangedCount = 0;
                tableView.SelectionChanged += (s, e) => selectionChangedCount++;

                VerifyFailsWithHResult(UIA_E_INVALIDOPERATION, () => second.AddToSelection(),
                    "AddToSelection() on another row of a single-select table must fail.");
                tableView.UpdateLayout();
                Verify.AreEqual(1, tableView.SelectedIndex, "A failed AddToSelection() must leave the selection on the first row.");
                Verify.IsFalse(second.IsSelected, "The second row must not become selected.");
                Verify.AreEqual(0, selectionChangedCount, "A failed AddToSelection() must not raise SelectionChanged.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies AddToSelection in Single mode, called while a row's IsSelected change is being raised, follows the selection model rather than the not-yet-updated SelectedIndex.")]
        public void VerifyRowPeerAddToSelectionDuringIsSelectedCallbackUsesModelSelection()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                tableView.SelectionMode = TableViewSelectionMode.Single;
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var rowOne = (TableViewRow)RequireRowPeer(tableView, 1).Owner;
                var first = RequireSelectionItemProvider(tableView, 1);
                var second = RequireSelectionItemProvider(tableView, 2);
                var zero = RequireSelectionItemProvider(tableView, 0);
                if (first == null || second == null || zero == null)
                {
                    return;
                }

                first.Select();
                tableView.UpdateLayout();
                Verify.AreEqual(1, tableView.SelectedIndex, "Precondition: row 1 is the selection.");

                // Moving the selection to row 2 deselects row 1 first; at that point the model already
                // selects row 2 while SelectedIndex still names row 1.
                ISelectionItemProvider addFromCallback = second;
                int callbackCount = 0;
                global::System.Exception callbackError = null;
                long token = rowOne.RegisterPropertyChangedCallback(TableViewRow.IsSelectedProperty, (s, dp) =>
                {
                    if (rowOne.IsSelected || addFromCallback == null)
                    {
                        return;
                    }
                    var target = addFromCallback;
                    addFromCallback = null;
                    callbackCount++;
                    try
                    {
                        target.AddToSelection();
                    }
                    catch (global::System.Exception ex)
                    {
                        callbackError = ex;
                    }
                });

                try
                {
                    second.Select();
                    tableView.UpdateLayout();
                    Verify.AreEqual(1, callbackCount, "Row 1's IsSelected callback must run once.");
                    Verify.IsNull(callbackError, "AddToSelection() on the row the model already selects must not fail: " + callbackError?.Message);
                    Verify.AreEqual(2, tableView.SelectedIndex, "The selection must end on row 2.");

                    // Clearing the selection: the model is empty while SelectedIndex still names row 1.
                    first.Select();
                    tableView.UpdateLayout();
                    Verify.AreEqual(1, tableView.SelectedIndex, "Precondition: row 1 is the selection again.");
                    addFromCallback = zero;
                    callbackCount = 0;
                    first.RemoveFromSelection();
                    tableView.UpdateLayout();
                    Verify.AreEqual(1, callbackCount, "Row 1's IsSelected callback must run once on the clear.");
                    Verify.IsNull(callbackError, "AddToSelection() with an empty selection model must not fail: " + callbackError?.Message);
                    Verify.AreEqual(0, tableView.SelectedIndex, "AddToSelection() from the callback must select row 0.");
                }
                finally
                {
                    rowOne.UnregisterPropertyChangedCallback(TableViewRow.IsSelectedProperty, token);
                }
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies SelectionItem calls on a row of a disabled table fail with UIA_E_ELEMENTNOTENABLED and leave the selection alone.")]
        public void VerifyRowPeerSelectionItemFailsWhenTableIsDisabled()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                tableView.SelectionMode = TableViewSelectionMode.Single;
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var selected = RequireSelectionItemProvider(tableView, 1);
                var other = RequireSelectionItemProvider(tableView, 2);
                if (selected == null || other == null)
                {
                    return;
                }

                selected.Select();
                tableView.IsEnabled = false;
                tableView.UpdateLayout();

                VerifyFailsWithHResult(UIA_E_ELEMENTNOTENABLED, () => other.Select(), "Select() on a disabled table must fail.");
                VerifyFailsWithHResult(UIA_E_ELEMENTNOTENABLED, () => other.AddToSelection(), "AddToSelection() on a disabled table must fail.");
                VerifyFailsWithHResult(UIA_E_ELEMENTNOTENABLED, () => selected.RemoveFromSelection(), "RemoveFromSelection() on a disabled table must fail.");
                Verify.AreEqual(1, tableView.SelectedIndex, "Failed calls on a disabled table must leave the selection unchanged.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies RemoveFromSelection on a row that is not the current selection is a no-op.")]
        public void VerifyRowPeerRemoveFromSelectionOnlyClearsWhenItIsTheSelection()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                tableView.SelectionMode = TableViewSelectionMode.Single;
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                tableView.Select(1);
                tableView.UpdateLayout();
                Verify.AreEqual(1, tableView.SelectedIndex, "Precondition: row 1 is the selection.");

                var otherRow = RequireSelectionItemProvider(tableView, 2);
                if (otherRow == null)
                {
                    return;
                }

                // Spec silent; reasoned from the operation being scoped to "this row". This is a real
                // sequence rather than a synthetic one: AT clients routinely cache providers across a
                // selection change, and a stale one must not be able to wipe the current selection.
                otherRow.RemoveFromSelection();
                tableView.UpdateLayout();

                Verify.AreEqual(1, tableView.SelectedIndex,
                    "RemoveFromSelection() on a row that is not the selection must not clear the selection.");

                var selectedRow = RequireSelectionItemProvider(tableView, 1);
                if (selectedRow == null)
                {
                    return;
                }

                selectedRow.RemoveFromSelection();
                tableView.UpdateLayout();
                Verify.AreEqual(-1, tableView.SelectedIndex,
                    "RemoveFromSelection() on the selected row must clear the selection.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a row peer reports a selection container, linking the row back to the grid.")]
        public void VerifyRowPeerSelectionContainerIsTheTableView()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                tableView.SelectionMode = TableViewSelectionMode.Single;
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var provider = RequireSelectionItemProvider(tableView, 0);
                if (provider == null)
                {
                    return;
                }

                // Only non-null is assertable; the provider is opaque. Kept because it costs two lines
                // inside a class that already constructs everything it needs, and a null breaks the
                // selection model's parent link.
                Verify.IsNotNull(provider.SelectionContainer, "A row peer must report the grid that owns its selection.");
            });
        }

        // ---------- 12.4 Header and group peers ----------

        [TestMethod]
        [TestProperty("Description", "Verifies a column header peer names itself from a string Header.")]
        public void VerifyColumnHeaderPeerNameUsesStringHeader()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var peer = CreateColumnHeaderPeer(tableView, tableView.Columns[0]);

                // The base implementation would produce the TableView's own name, because the peer's
                // Owner() is the TableView - so every column would read identically.
                Verify.AreEqual("Name", peer.GetName(), "A string Header must be the column header peer's name.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a template-header column peer falls back to the realized header cell's automation name.")]
        public void VerifyColumnHeaderPeerNameFallsBackToRealizedHeaderForTemplateHeaders()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableViewShell(MakeItems(), 500, 300);

                // A non-string header rendered through HeaderTemplate, with an automation name on the
                // template root. The header object must be neither IStringable nor a String-typed
                // IPropertyValue, or TryGetColumnHeaderText short-circuits the fallback under test -
                // a boxed primitive stringifies and would never reach it.
                tableView.Columns.Add(new TableViewTemplateColumn
                {
                    Header = new Border { Width = 20, Height = 12 },
                    HeaderTemplate = (DataTemplate)XamlReader.Load(
                        @"<DataTemplate xmlns=""http://schemas.microsoft.com/winfx/2006/xaml/presentation"">
                              <Border AutomationProperties.Name=""Priority"" Width=""30"" Height=""16"" />
                          </DataTemplate>"),
                    CellTemplate = MakeTextCellTemplate("Name"),
                });

                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var peer = CreateColumnHeaderPeer(tableView, tableView.Columns[0]);
                var name = peer.GetName();

                // Spec silent on the fallback ORDER; reasoned from string headers being the documented
                // primary source and template headers needing some name.
                Verify.AreEqual("Priority", name,
                    "A template header's peer must take its name from the realized header, not from the TableView owner and not empty.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a templated managed-object header is named from its template, not from the object's ToString.")]
        public void VerifyColumnHeaderNameIgnoresManagedObjectToStringWhenTemplated()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableViewShell(MakeItems(), 500, 300);
                tableView.Columns.Add(new TableViewTemplateColumn
                {
                    Header = new TitledColumnHeader { Title = "CPU" },
                    HeaderTemplate = (DataTemplate)XamlReader.Load(
                        @"<DataTemplate xmlns=""http://schemas.microsoft.com/winfx/2006/xaml/presentation"">
                              <TextBlock Text=""{Binding Title}"" />
                          </DataTemplate>"),
                    CellTemplate = MakeTextCellTemplate("Name"),
                });

                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var name = CreateColumnHeaderPeer(tableView, tableView.Columns[0]).GetName();

                Verify.AreEqual("CPU", name, "A templated object header must be named from the rendered template.");
                Verify.IsFalse(name.Contains(nameof(TitledColumnHeader)),
                    $"A templated object header must not be named after its type; saw '{name}'.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies an unnamed template header is not named by the resize gripper in its header cell.")]
        public void VerifyUnnamedTemplateHeaderIsNotNamedByResizeGripper()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableViewShell(MakeItems(), 500, 300);
                tableView.CanUserResizeColumns = true;
                tableView.Columns.Add(new TableViewTemplateColumn
                {
                    Header = new Border { Width = 20, Height = 12 },
                    CanUserResize = true,
                    CellTemplate = MakeTextCellTemplate("Name"),
                });

                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var gripperPeer = FrameworkElementAutomationPeer.CreatePeerForElement(RequireGripper(tableView, 0));
                var gripperName = gripperPeer?.GetName();
                Verify.IsFalse(string.IsNullOrEmpty(gripperName), "Precondition: the gripper must have a name.");

                var name = CreateColumnHeaderPeer(tableView, tableView.Columns[0]).GetName();
                Log.Comment($"Header name: '{name}'; gripper name: '{gripperName}'.");
                Verify.IsFalse(!string.IsNullOrEmpty(name) && name.Contains(gripperName),
                    $"An unnamed header must not take the resize gripper's name; saw '{name}'.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies column header peers have pairwise-distinct runtime ids and keep their identity across enumerations.")]
        public void VerifyColumnHeaderPeersAreDistinctAndStable()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var peer = RequireTablePeer(tableView);
                var table = peer.GetPattern(PatternInterface.Table) as ITableProvider;
                if (table == null)
                {
                    Verify.Fail("The TableView peer must advertise the Table pattern.");
                    return;
                }

                var first = table.GetColumnHeaders();
                var second = table.GetColumnHeaders();
                Verify.AreEqual(3, first == null ? 0 : first.Length, "Every visible column must contribute a header provider.");
                Verify.AreEqual(3, second == null ? 0 : second.Length, "A second enumeration must report the same three headers.");

                // Peer identity across enumerations is NOT assertable from a managed test: the array
                // holds IRawElementProviderSimple, ProviderFromPeer builds a fresh provider on each
                // enumeration, and the projection gives no stable reference identity for either. The
                // cache in TableViewAutomationPeer::GetColumnHeaders is what preserves peer identity,
                // and it is reachable only by code inspection. What IS observable is that the header
                // set is stable in shape and that its members stay individually identifiable.

                // The product states this as an invariant, with the reasoning written into
                // TableViewColumnHeaderAutomationPeer::GetRuntimeIdCore: the owner-derived id the base
                // class supplies is IDENTICAL for every column, which is a UIA protocol violation. A
                // self-contained per-column id is built instead.
                //
                // GetRuntimeId() is not callable from a managed test - only GetRuntimeIdCore is, and it
                // is protected. The generated automation id is the observable proxy: it is derived from
                // the same per-column IUnknown pointer, so if the runtime id collapsed to one value per
                // owner the generated id would collapse with it.
                var generatedIds = tableView.Columns
                    .Select(column => CreateColumnHeaderPeer(tableView, column).GetAutomationId())
                    .ToList();

                foreach (var id in generatedIds)
                {
                    Log.Comment($"Column header automation id: {id}");
                    Verify.IsFalse(string.IsNullOrEmpty(id),
                        "Each column header peer must generate a per-column automation id when none is authored.");
                }

                Verify.AreEqual(generatedIds.Count, generatedIds.Distinct().Count(),
                    "Column header ids must be pairwise distinct; identical ids make the headers indistinguishable to AT and conflate client caches.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies an authored AutomationId on a realized header cell wins over the generated per-column fallback.")]
        public void VerifyColumnHeaderAutomationIdPrefersAuthoredId()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var headerCells = GetHeaderCells(tableView);
                if (headerCells.Count < 2)
                {
                    Verify.Fail($"Expected at least two realized header cells; saw {headerCells.Count}.");
                    return;
                }

                AutomationProperties.SetAutomationId(headerCells[0], "AuthoredNameColumn");
                tableView.UpdateLayout();

                var authored = CreateColumnHeaderPeer(tableView, tableView.Columns[0]);
                var generated = CreateColumnHeaderPeer(tableView, tableView.Columns[1]);

                // An app that labels its headers for UI automation testing must not find its ids
                // silently ignored.
                Verify.AreEqual("AuthoredNameColumn", authored.GetAutomationId(), "An authored AutomationId must win.");

                // Without the generated fallback, headers are unaddressable before their templates
                // realize - which is the whole reason the peer is enumerable from Columns().
                var generatedId = generated.GetAutomationId();
                Log.Comment($"Generated automation id: '{generatedId}'");
                Verify.IsFalse(string.IsNullOrEmpty(generatedId), "A column with no authored id must still get a non-empty id.");
                Verify.AreNotEqual(authored.GetAutomationId(), generatedId, "Generated ids must differ between columns.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies column header PositionInSet and SizeOfSet are 1-based over visible columns.")]
        public void VerifyColumnHeaderPositionInSetAndSizeOfSetUseVisibleColumns()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                tableView.Columns[0].Visibility = Visibility.Collapsed;
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                // TableView-dev-spec.md:329 names PositionInSet / SizeOfSet explicitly among the values
                // that are on a visible-column basis, so this is directly spec-backed rather than
                // inferred from the count tests. Announcing "column 2 of 3" while only two columns
                // exist tells the user to look for a column that is not there.
                var second = CreateColumnHeaderPeer(tableView, tableView.Columns[1]);
                var third = CreateColumnHeaderPeer(tableView, tableView.Columns[2]);

                Verify.AreEqual(1, second.GetPositionInSet(), "The first visible column must report position 1.");
                Verify.AreEqual(2, second.GetSizeOfSet(), "SizeOfSet must count visible columns only.");
                Verify.AreEqual(2, third.GetPositionInSet(), "The second visible column must report position 2.");
                Verify.AreEqual(2, third.GetSizeOfSet(), "SizeOfSet must be the same for every header in the band.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the Invoke pattern is withheld when either sort gate is closed.")]
        public void VerifyInvokePatternIsWithheldWhenTheColumnCannotSort()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                tableView.CanUserSortColumns = true;
                tableView.Columns[0].CanUserSort = true;
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                // TableView.idl:666-670 declares IInvokeProvider unconditionally; the two gates come from
                // the sorting contract. Category 7.5 owns the positive path (invoke actually sorts).
                var column = tableView.Columns[0];
                Verify.IsNotNull(CreateColumnHeaderPeer(tableView, column).GetPattern(PatternInterface.Invoke),
                    "Invoke must be offered when both sort gates are open.");

                // Offering "invoke to sort" on a column the control will not sort is worse than no
                // affordance: the action appears to succeed and nothing happens.
                tableView.CanUserSortColumns = false;
                Verify.IsNull(CreateColumnHeaderPeer(tableView, column).GetPattern(PatternInterface.Invoke),
                    "Invoke must be withheld while CanUserSortColumns is false.");

                tableView.CanUserSortColumns = true;
                column.CanUserSort = false;
                Verify.IsNull(CreateColumnHeaderPeer(tableView, column).GetPattern(PatternInterface.Invoke),
                    "Invoke must be withheld while the column's CanUserSort is false.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a header is keyboard-focusable only while actionable, and Invoke is offered only when the column has a sort key.")]
        public void VerifyHeaderKeyboardFocusabilityAndInvokeTrackActionability()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                tableView.Columns.Add(new TableViewTemplateColumn { Header = "NoSortKey" });
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(CreateColumnHeaderPeer(tableView, tableView.Columns[3]).GetPattern(PatternInterface.Invoke),
                    "A column with CanUserSort but no sort key must not offer Invoke.");
                tableView.CanUserResizeColumns = false;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var peer = FrameworkElementAutomationPeer.CreatePeerForElement(GetHeaderCell(tableView, 0));
                Verify.IsTrue(peer.IsKeyboardFocusable(), "Sorting alone makes a header keyboard-focusable.");
                Verify.IsFalse(FrameworkElementAutomationPeer.CreatePeerForElement(GetHeaderCell(tableView, 3)).IsKeyboardFocusable(),
                    "A header that can neither sort nor resize is not keyboard-focusable.");

                tableView.CanUserSortColumns = false;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var header = (Control)GetHeaderCell(tableView, 0);
                var peer = FrameworkElementAutomationPeer.CreatePeerForElement(header);
                Verify.IsFalse(peer.IsKeyboardFocusable(), "A header with nothing to do is not keyboard-focusable.");
                header.Focus(FocusState.Programmatic);
                Verify.AreNotEqual<object>(header, Microsoft.UI.Xaml.Input.FocusManager.GetFocusedElement(header.XamlRoot), "Programmatic focus on a non-actionable header never lands on it.");

                tableView.Columns[0].HeaderToolTip = "Tip";
                Verify.IsTrue(peer.IsKeyboardFocusable(), "A header tooltip makes the header actionable.");
                header.Focus(FocusState.Programmatic);
                Verify.AreEqual<object>(header, Microsoft.UI.Xaml.Input.FocusManager.GetFocusedElement(header.XamlRoot), "An actionable header takes focus.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies TableView.Focus aimed at a non-actionable header lands on the table's entry header instead of failing.")]
        public void VerifyTableFocusSkipsNonActionableHeader()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                tableView.CanUserResizeColumns = false;
                tableView.Columns[0].CanUserSort = false;
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                tableView.Focus(FocusState.Programmatic);
                Verify.AreEqual<object>(GetHeaderCell(tableView, 1), Microsoft.UI.Xaml.Input.FocusManager.GetFocusedElement(tableView.XamlRoot),
                    "Focus must land on the first actionable header, not the non-actionable first header.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies clearing the only HeaderContextFlyout of a focused header takes it out of the tab order and hands focus to the next actionable header.")]
        public void VerifyClearingFocusedHeaderContextFlyoutMovesFocus()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                tableView.CanUserResizeColumns = false;
                tableView.Columns[0].CanUserSort = false;
                tableView.Columns[0].HeaderContextFlyout = new MenuFlyout();
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var header = (Control)GetHeaderCell(tableView, 0);
                Verify.IsTrue(header.Focus(FocusState.Keyboard), "Precondition: a header with a context flyout takes focus.");
                tableView.Columns[0].HeaderContextFlyout = null;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(((Control)GetHeaderCell(tableView, 0)).IsTabStop, "The header with nothing left to do leaves the tab order.");
                Verify.AreEqual<object>(GetHeaderCell(tableView, 1), Microsoft.UI.Xaml.Input.FocusManager.GetFocusedElement(tableView.XamlRoot),
                    "Focus must move to the next actionable header.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a directional focus move aimed at a row of a collapsed group, still parented in the repeater's pool, is refused and focus stays on the group header.")]
        public void VerifyDirectionalFocusNeverLandsOnCollapsedGroupRow()
        {
            TableView tableView = null;
            TableViewGroupHeader groupHeader = null;
            TableViewRow hiddenRow = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTwoGroupAutomationTable();
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() => tableView.CollapseAllGroups());
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var repeater = GetRowsRepeater(tableView);
                for (int i = 0; i < VisualTreeHelper.GetChildrenCount(repeater); i++)
                {
                    var child = VisualTreeHelper.GetChild(repeater, i) as UIElement;
                    int index = repeater.GetElementIndex(child);
                    if (child is TableViewGroupHeader header && index == 0)
                    {
                        groupHeader = header;
                    }
                    else if (child is TableViewRow row && index < 0 && row.Visibility == Visibility.Visible)
                    {
                        hiddenRow = row;
                    }
                }
                Verify.IsNotNull(groupHeader, "Precondition: the first group header is realized.");
                Verify.IsNotNull(hiddenRow, "Precondition: a collapsed row container is still parented in the repeater.");
                Verify.IsTrue(groupHeader.Focus(FocusState.Keyboard), "Precondition: the first group header takes focus.");

                bool redirected = false;
                EventHandler<Microsoft.UI.Xaml.Input.GettingFocusEventArgs> redirect = (s, e) =>
                {
                    if (!redirected && e.Direction == Microsoft.UI.Xaml.Input.FocusNavigationDirection.Up)
                    {
                        redirected = true;
                        e.TrySetNewFocusedElement(hiddenRow);
                    }
                };
                Microsoft.UI.Xaml.Input.FocusManager.GettingFocus += redirect;
                try
                {
                    Microsoft.UI.Xaml.Input.FocusManager.TryMoveFocus(Microsoft.UI.Xaml.Input.FocusNavigationDirection.Up,
                        new Microsoft.UI.Xaml.Input.FindNextElementOptions { SearchRoot = tableView.XamlRoot.Content });
                }
                finally
                {
                    Microsoft.UI.Xaml.Input.FocusManager.GettingFocus -= redirect;
                }
                Verify.IsTrue(redirected, "Precondition: an Up move was raised.");

                var focused = Microsoft.UI.Xaml.Input.FocusManager.GetFocusedElement(tableView.XamlRoot);
                Log.Comment($"Focused {focused?.GetType().Name}.");
                Verify.AreNotEqual<object>(hiddenRow, focused, "A directional move must never land on a row of a collapsed group.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies replacing ItemsSource while a row has focus does not pull focus onto the header row.")]
        public void VerifyItemsSourceReplacementKeepsFocusOffHeaders()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(GetRealizedRows(tableView)[0].Focus(FocusState.Keyboard), "Precondition: the first row takes focus.");
                tableView.ItemsSource = MakeItems();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var focused = Microsoft.UI.Xaml.Input.FocusManager.GetFocusedElement(tableView.XamlRoot) as DependencyObject;
                Log.Comment($"Focused {focused?.GetType().Name}.");
                bool inRow = false;
                for (var node = focused; node != null; node = VisualTreeHelper.GetParent(node))
                {
                    Verify.AreNotEqual<object>(GetHeaderHost(tableView), node, "The focus rescue must not land on the header row.");
                    inRow |= node is TableViewRow;
                }
                Verify.IsTrue(inRow, "The focus rescue must land in the body.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that in a read-only table a cell whose only interactive content is an inline Hyperlink is keyboard-focusable.")]
        public void VerifyCellWithInlineHyperlinkIsActionable()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                tableView.Columns.Add(new TableViewTemplateColumn
                {
                    Header = "Link",
                    CellTemplate = (DataTemplate)XamlReader.Load(
                        @"<DataTemplate xmlns=""http://schemas.microsoft.com/winfx/2006/xaml/presentation"">
                              <TextBlock><Run Text=""See ""/><Hyperlink><Run Text=""details""/></Hyperlink></TextBlock>
                          </DataTemplate>"),
                });
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var row = GetRealizedRows(tableView)[0];
                Verify.IsTrue(GetCellPeer(row, 3).IsKeyboardFocusable(), "A cell with an inline Hyperlink is actionable.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that in a read-only table a cell is actionable when its only interactive content is a Hyperlink inside nested Spans, a focusable non-Control element, or content past the per-level scan cap, and not when the focusable element is under a disabled Control.")]
        public void VerifyCellActionabilityCoversNestedLinksFocusablePanelsAndUnscannedChildren()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                tableView.Columns.Add(new TableViewTemplateColumn
                {
                    Header = "NestedLink",
                    CellTemplate = (DataTemplate)XamlReader.Load(
                        @"<DataTemplate xmlns=""http://schemas.microsoft.com/winfx/2006/xaml/presentation"">
                              <TextBlock><Bold><Italic><Hyperlink><Run Text=""details""/></Hyperlink></Italic></Bold></TextBlock>
                          </DataTemplate>"),
                });
                tableView.Columns.Add(new TableViewTemplateColumn
                {
                    Header = "Tile",
                    CellTemplate = (DataTemplate)XamlReader.Load(
                        @"<DataTemplate xmlns=""http://schemas.microsoft.com/winfx/2006/xaml/presentation"">
                              <Grid IsTabStop=""True"" Background=""Transparent""><TextBlock Text=""tile""/></Grid>
                          </DataTemplate>"),
                });
                tableView.Columns.Add(new TableViewTemplateColumn
                {
                    Header = "Many",
                    CellTemplate = (DataTemplate)XamlReader.Load(
                        @"<DataTemplate xmlns=""http://schemas.microsoft.com/winfx/2006/xaml/presentation"">
                              <StackPanel Orientation=""Horizontal"">" +
                                  string.Concat(Enumerable.Repeat(@"<TextBlock Text=""x""/>", 40)) +
                                  @"<Button Content=""Go""/>
                              </StackPanel>
                          </DataTemplate>"),
                });
                tableView.Columns.Add(new TableViewTemplateColumn
                {
                    Header = "DisabledTile",
                    CellTemplate = (DataTemplate)XamlReader.Load(
                        @"<DataTemplate xmlns=""http://schemas.microsoft.com/winfx/2006/xaml/presentation"">
                              <ContentControl IsEnabled=""False""><Grid IsTabStop=""True"" Background=""Transparent""><TextBlock Text=""tile""/></Grid></ContentControl>
                          </DataTemplate>"),
                });
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var row = GetRealizedRows(tableView)[0];
                Verify.IsTrue(GetCellPeer(row, 3).IsKeyboardFocusable(), "A Hyperlink inside nested Bold/Italic spans makes the cell actionable.");
                Verify.IsTrue(GetCellPeer(row, 4).IsKeyboardFocusable(), "A focusable Grid (IsTabStop) makes the cell actionable.");
                Verify.IsTrue(GetCellPeer(row, 5).IsKeyboardFocusable(), "Children past the per-level scan cap are assumed actionable.");
                Verify.IsFalse(GetCellPeer(row, 6).IsKeyboardFocusable(), "A focusable Grid under a disabled Control does not make the cell actionable.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a read-only cell whose TextBlock has a ContextFlyout binding that resolves to null, or fails and falls back to the built-in menu, is not actionable.")]
        public void VerifyNullContextFlyoutBindingDoesNotMakeCellActionable()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                tableView.Columns.Add(new TableViewTemplateColumn
                {
                    Header = "NullMenu",
                    CellTemplate = (DataTemplate)XamlReader.Load(
                        @"<DataTemplate xmlns=""http://schemas.microsoft.com/winfx/2006/xaml/presentation"">
                              <TextBlock Text=""{Binding Name}"" ContextFlyout=""{Binding Tag, RelativeSource={RelativeSource Self}}""/>
                          </DataTemplate>"),
                });
                tableView.Columns.Add(new TableViewTemplateColumn
                {
                    Header = "MissingMenu",
                    CellTemplate = (DataTemplate)XamlReader.Load(
                        @"<DataTemplate xmlns=""http://schemas.microsoft.com/winfx/2006/xaml/presentation"">
                              <TextBlock Text=""{Binding Name}"" ContextFlyout=""{Binding MissingMenu}""/>
                          </DataTemplate>"),
                });
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var row = GetRealizedRows(tableView)[0];
                var nullMenu = FindVisualChildrenByType<TextBlock>(GetRowCell(row, 3)).First();
                Verify.IsNotNull(nullMenu.GetBindingExpression(UIElement.ContextFlyoutProperty), "Precondition: the TextBlock's ContextFlyout is a local binding.");
                Verify.IsFalse(nullMenu.ContextFlyout is MenuFlyout, "Precondition: the binding supplies no app menu.");
                Verify.IsFalse(GetCellPeer(row, 3).IsKeyboardFocusable(), "A ContextFlyout binding that resolves to null is not a menu.");
                Verify.IsFalse(GetCellPeer(row, 4).IsKeyboardFocusable(), "A failed ContextFlyout binding's built-in menu is not an app menu.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies refreshing the header tab stops keeps an app's local IsTabStop binding and honors an app's local IsTabStop=false.")]
        public void VerifyHeaderTabStopRefreshKeepsAppLocalIsTabStop()
        {
            TableView tableView = null;
            Control boundHeader = null;
            Control optedOutHeader = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                boundHeader = (Control)GetHeaderCell(tableView, 0);
                optedOutHeader = (Control)GetHeaderCell(tableView, 1);
                boundHeader.SetBinding(UIElement.IsTabStopProperty, new Binding { Source = true });
                optedOutHeader.IsTabStop = false;
                // Restamps the header tab stops.
                tableView.Columns[2].HeaderToolTip = "Tip";
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNotNull(boundHeader.GetBindingExpression(UIElement.IsTabStopProperty), "The app's IsTabStop binding must survive the refresh.");
                Verify.IsFalse(optedOutHeader.IsTabStop, "The app's local IsTabStop=false must survive the refresh.");
                Verify.IsFalse(FrameworkElementAutomationPeer.CreatePeerForElement(optedOutHeader).IsKeyboardFocusable(),
                    "A header the app took out of the tab order is not keyboard-focusable.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a header whose only action would be resizing is not actionable while the column is resize-pinned (MinWidth equals MaxWidth, or a lone Star column), and becomes a tab stop once it can resize.")]
        public void VerifyResizePinnedHeaderIsNotActionable()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableViewShell(MakeItems(), 500, 300);
                var fixedColumn = MakeTextTemplateColumn("Name", width: new GridLength(120));
                fixedColumn.CanUserSort = false;
                fixedColumn.MinWidth = 120;
                fixedColumn.MaxWidth = 120;
                var starColumn = MakeTextTemplateColumn("Role", width: new GridLength(1, GridUnitType.Star));
                starColumn.CanUserSort = false;
                tableView.Columns.Add(fixedColumn);
                tableView.Columns.Add(starColumn);
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(tableView.CanUserResizeColumns, "Precondition: columns are user-resizable.");
                for (int i = 0; i < 2; i++)
                {
                    var header = (Control)GetHeaderCell(tableView, i);
                    Verify.IsFalse(FrameworkElementAutomationPeer.CreatePeerForElement(header).IsKeyboardFocusable(), $"Resize-pinned header {i} is not keyboard-focusable.");
                    Verify.IsFalse(header.IsTabStop, $"Resize-pinned header {i} is not a tab stop.");
                }
                tableView.Columns[0].MaxWidth = 300;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(((Control)GetHeaderCell(tableView, 0)).IsTabStop, "A header that can resize again is a tab stop.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies an app ToolTip that renders through its own Template with null Content makes a header actionable, and an empty app ToolTip does not.")]
        public void VerifyTemplatedAppToolTipWithoutContentMakesHeaderActionable()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                tableView.CanUserResizeColumns = false;
                tableView.Columns[0].CanUserSort = false;
                tableView.Columns[1].CanUserSort = false;
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var templated = GetHeaderCell(tableView, 0);
                var empty = GetHeaderCell(tableView, 1);
                ToolTipService.SetToolTip(templated, new ToolTip
                {
                    Template = (ControlTemplate)XamlReader.Load(
                        @"<ControlTemplate xmlns=""http://schemas.microsoft.com/winfx/2006/xaml/presentation"" TargetType=""ToolTip"">
                              <TextBlock Text=""Templated help""/>
                          </ControlTemplate>"),
                });
                ToolTipService.SetToolTip(empty, new ToolTip());
                Verify.IsTrue(FrameworkElementAutomationPeer.CreatePeerForElement(templated).IsKeyboardFocusable(),
                    "A templated app ToolTip with null Content makes the header actionable.");
                Verify.IsFalse(FrameworkElementAutomationPeer.CreatePeerForElement(empty).IsKeyboardFocusable(),
                    "An app ToolTip with neither Content nor a Template is not an action.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a retained header peer reports IsKeyboardFocusable=false while HeadersVisibility hides the column headers, and the header is a tab stop again once they are shown.")]
        public void VerifyHiddenHeaderIsNotKeyboardFocusable()
        {
            TableView tableView = null;
            AutomationPeer peer = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                peer = FrameworkElementAutomationPeer.CreatePeerForElement(GetHeaderCell(tableView, 0));
                Verify.IsTrue(peer.IsKeyboardFocusable(), "Precondition: a sortable header is keyboard-focusable.");
                tableView.HeadersVisibility = TableViewHeadersVisibility.None;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(peer.IsKeyboardFocusable(), "A hidden header is not keyboard-focusable.");
                // Restamps the header tab stops while the headers are hidden.
                tableView.Columns[0].HeaderToolTip = "Tip";
                tableView.HeadersVisibility = TableViewHeadersVisibility.Column;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(peer.IsKeyboardFocusable(), "A shown header is keyboard-focusable again.");
                Verify.IsTrue(((Control)GetHeaderCell(tableView, 0)).IsTabStop, "A shown actionable header is a tab stop again.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a generated DisplayMemberBinding cell has a UIA name but refuses keyboard focus and UIA SetFocus.")]
        public void VerifyDisplayMemberBindingCellIsInactiveAndNamed()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableViewShell(new List<Person> { new Person { Name = "Asha", Role = "Designer" } }, 500, 300);
                tableView.HeadersVisibility = TableViewHeadersVisibility.Column;
                tableView.Columns.Add(new TableViewColumn
                {
                    Header = "Name",
                    DisplayMemberBinding = new Binding { Path = new PropertyPath("Name") },
                });
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var row = GetRealizedRows(tableView).Single();
                var cell = GetRowCell(row, 0);
                Verify.IsTrue(GetCellContent(cell) is TextBlock, "Precondition: this is generated binding content, not a template.");
                var peer = GetCellPeer(row, 0);
                Verify.AreEqual("Asha", peer.GetName(), "Inactive generated cells must still expose their bound text to UIA.");
                Verify.IsFalse(peer.IsKeyboardFocusable(), "Plain generated text is not an actionable cell.");
                Verify.IsTrue(row.Focus(FocusState.Keyboard), "Precondition: focus starts on the owning row.");
                Verify.IsFalse(cell.Focus(FocusState.Keyboard), "The generated text cell must refuse keyboard focus.");

                bool threw = false;
                try { peer.SetFocus(); } catch (Exception) { threw = true; }
                Verify.IsTrue(threw, "UIA SetFocus on the inactive generated cell must fail.");
                Verify.AreEqual<object>(row, Microsoft.UI.Xaml.Input.FocusManager.GetFocusedElement(tableView.XamlRoot),
                    "Both failed focus attempts must leave focus on the owning row.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that in a read-only table a cell hosting a nested TableView is keyboard-focusable, while a plain text cell is not and refuses UIA SetFocus.")]
        public void VerifyCellHostingNestedTableIsActionable()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                tableView.Columns.Add(new TableViewTemplateColumn
                {
                    Header = "Nested",
                    CellTemplate = (DataTemplate)XamlReader.Load(
                        @"<DataTemplate xmlns=""http://schemas.microsoft.com/winfx/2006/xaml/presentation""
                                        xmlns:t=""using:Microsoft.UI.Xaml.Controls.Tabular"">
                              <t:TableView Height=""40"" />
                          </DataTemplate>"),
                });
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var row = GetRealizedRows(tableView)[0];
                Verify.IsFalse(GetCellPeer(row, 0).IsKeyboardFocusable(), "A read-only text cell with no tooltip is inactive.");
                Verify.IsTrue(GetCellPeer(row, 3).IsKeyboardFocusable(), "A cell hosting a nested TableView is actionable.");

                bool threw = false;
                try { GetCellPeer(row, 0).SetFocus(); } catch (Exception) { threw = true; }
                Verify.IsTrue(threw, "UIA SetFocus on an inactive cell must fail.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a header disabled by its HeaderStyle reports IsEnabled=false on its realized and table-owned peers and refuses Invoke.")]
        public void VerifyHeaderDisabledByStyleIsNotEnabledOrInvokable()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                tableView.CanUserSortColumns = true;
                tableView.Columns[0].CanUserSort = true;
                var disabledStyle = new Style(typeof(TableViewColumnHeader));
                disabledStyle.Setters.Add(new Setter(Control.IsEnabledProperty, false));
                tableView.Columns[0].HeaderStyle = disabledStyle;
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var column = tableView.Columns[0];
                var header = GetHeaderCell(tableView, 0) as Control;
                Verify.IsNotNull(header, "Precondition: the header cell is a Control.");
                Verify.IsFalse(header.IsEnabled, "Precondition: the HeaderStyle disables the header.");

                var peers = new (AutomationPeer Peer, string Kind)[]
                {
                    (FrameworkElementAutomationPeer.CreatePeerForElement(header), "realized"),
                    (CreateColumnHeaderPeer(tableView, column), "table-owned"),
                };
                foreach (var (peer, kind) in peers)
                {
                    Verify.IsFalse(peer.IsEnabled(), $"The {kind} peer of a disabled header must report IsEnabled=false.");
                    var invoke = peer.GetPattern(PatternInterface.Invoke) as IInvokeProvider;
                    Verify.IsNotNull(invoke, $"Precondition: the {kind} peer offers Invoke for a sortable column.");
                    VerifyFailsWithHResult(UIA_E_ELEMENTNOTENABLED, () => invoke.Invoke(),
                        $"Invoke on the {kind} peer of a disabled header must fail.");
                }

                Verify.AreEqual(SortDirection.None, column.SortDirection, "A disabled header must not sort through UIA.");
            });
        }

        private const int UIA_E_ELEMENTNOTENABLED = unchecked((int)0x80040200);
        private const int UIA_E_INVALIDOPERATION = unchecked((int)0x80131509);
        private const int E_INVALIDARG = unchecked((int)0x80070057);

        // By HRESULT rather than exception type: the projected type for a UIA_E_* code is not a contract.
        private static void VerifyFailsWithHResult(int expectedHResult, Action action, string message)
        {
            try
            {
                action();
            }
            catch (Exception e)
            {
                Verify.AreEqual(expectedHResult, e.HResult, $"{message} ({e.GetType().Name})");
                return;
            }

            Verify.Fail($"{message} The call did not fail.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the Transform pattern is offered only for columns the user may resize, and never moves or rotates.")]
        public void VerifyTransformPatternTracksColumnResizability()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = TableViewSizingTestHelpers.CreateResizableTable(
                    ("First", new GridLength(150.0, GridUnitType.Pixel)),
                    ("Second", new GridLength(150.0, GridUnitType.Pixel)));
                tableView.Columns[1].CanUserResize = false;
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                // UIA requires Transform on a HeaderItem the user can resize.
                var transform = CreateColumnHeaderPeer(tableView, tableView.Columns[0])
                    .GetPattern(PatternInterface.Transform) as ITransformProvider;
                Verify.IsNotNull(transform, "A resizable column's header must offer the Transform pattern.");
                Verify.IsTrue(transform.CanResize, "A resizable column must report CanResize.");
                Verify.IsFalse(transform.CanMove, "A column header cannot be moved through Transform.");
                Verify.IsFalse(transform.CanRotate, "A column header cannot be rotated.");

                Verify.IsNull(CreateColumnHeaderPeer(tableView, tableView.Columns[1]).GetPattern(PatternInterface.Transform),
                    "Transform must be withheld for a column whose CanUserResize is false.");

                tableView.CanUserResizeColumns = false;
                Verify.IsNull(CreateColumnHeaderPeer(tableView, tableView.Columns[0]).GetPattern(PatternInterface.Transform),
                    "Transform must be withheld while CanUserResizeColumns is false.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a pinned column keeps the Transform pattern but reports CanResize=false and rejects Resize.")]
        public void VerifyTransformCanResizeIsFalseForPinnedColumns()
        {
            TableView starTable = null;
            TableView pixelTable = null;

            RunOnUIThread.Execute(() =>
            {
                starTable = TableViewSizingTestHelpers.CreateResizableTable(
                    ("First", new GridLength(1.0, GridUnitType.Star)),
                    ("Second", new GridLength(1.0, GridUnitType.Star)));
                LoadContent(starTable);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                // Same rule as gripper visibility: the last Star column has no later Star column to trade with.
                var first = CreateColumnHeaderPeer(starTable, starTable.Columns[0])
                    .GetPattern(PatternInterface.Transform) as ITransformProvider;
                var last = CreateColumnHeaderPeer(starTable, starTable.Columns[1])
                    .GetPattern(PatternInterface.Transform) as ITransformProvider;
                Verify.IsNotNull(first, "The first Star column opts in to resizing, so Transform must be offered.");
                Verify.IsNotNull(last, "The pinned Star column still opts in to resizing, so Transform must be offered.");
                Verify.IsTrue(first.CanResize, "A Star column with a later Star donor can be resized.");
                Verify.IsFalse(last.CanResize, "The last Star column is pinned, so CanResize must be false.");

                var widthBefore = starTable.Columns[1].Width;
                VerifyFailsWithHResult(UIA_E_INVALIDOPERATION, () => last.Resize(80.0, 0.0),
                    "Resize on a pinned column must fail.");
                Verify.AreEqual(widthBefore, starTable.Columns[1].Width, "A rejected Resize must not touch Width.");

                pixelTable = TableViewSizingTestHelpers.CreateResizableTable(
                    ("First", new GridLength(120.0, GridUnitType.Pixel)));
                LoadContent(pixelTable);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var fixedColumn = pixelTable.Columns[0];
                fixedColumn.MinWidth = 120.0;
                fixedColumn.MaxWidth = 120.0;
                var fixedTransform = CreateColumnHeaderPeer(pixelTable, fixedColumn)
                    .GetPattern(PatternInterface.Transform) as ITransformProvider;
                Verify.IsNotNull(fixedTransform, "A fixed-width column that opts in to resizing still offers Transform.");
                Verify.IsFalse(fixedTransform.CanResize, "MinWidth == MaxWidth pins the column, so CanResize must be false.");

                fixedColumn.MaxWidth = double.PositiveInfinity;
                Verify.IsTrue(fixedTransform.CanResize, "Lifting MaxWidth must make the column resizable again.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies Transform.Resize sets the column width through the resize path and clamps to MinWidth/MaxWidth.")]
        public void VerifyTransformResizeSetsWidthAndClampsToBounds()
        {
            TableView tableView = null;
            ITransformProvider transform = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = TableViewSizingTestHelpers.CreateResizableTable(
                    ("First", new GridLength(150.0, GridUnitType.Pixel)),
                    ("Second", new GridLength(150.0, GridUnitType.Pixel)));
                tableView.Columns[0].MinWidth = 80.0;
                tableView.Columns[0].MaxWidth = 260.0;
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var column = tableView.Columns[0];
                transform = CreateColumnHeaderPeer(tableView, column)
                    .GetPattern(PatternInterface.Transform) as ITransformProvider;
                Verify.IsNotNull(transform, "A resizable column's header must offer the Transform pattern.");

                // Height is ignored: a column only resizes along its width. UIA widths are physical pixels.
                transform.Resize(200.0 * tableView.XamlRoot.RasterizationScale, 999.0);
                Verify.AreEqual(GridUnitType.Pixel, column.Width.GridUnitType, "A resize writes a pixel width.");
                Verify.AreEqual(200.0, column.Width.Value, "Resize must set the requested width.");
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var column = tableView.Columns[0];
                Verify.AreEqual(200.0, column.ActualWidth, "ActualWidth must follow the width Resize wrote.");
                Verify.AreEqual(150.0, tableView.Columns[1].Width.Value, "Resizing one column must not change another fixed column.");

                transform.Resize(1000.0 * tableView.XamlRoot.RasterizationScale, 0.0);
                Verify.AreEqual(260.0, column.Width.Value, "Resize must clamp to MaxWidth.");
                Content.UpdateLayout();

                transform.Resize(10.0 * tableView.XamlRoot.RasterizationScale, 0.0);
                Verify.AreEqual(80.0, column.Width.Value, "Resize must clamp to MinWidth.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies Transform.Resize reads its width in physical pixels, the units UIA reports bounds in.")]
        public void VerifyTransformResizeWidthIsPhysicalPixels()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = TableViewSizingTestHelpers.CreateResizableTable(
                    ("First", new GridLength(150.0, GridUnitType.Pixel)),
                    ("Second", new GridLength(150.0, GridUnitType.Pixel)));
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var column = tableView.Columns[0];
                var transform = CreateColumnHeaderPeer(tableView, column)
                    .GetPattern(PatternInterface.Transform) as ITransformProvider;
                Verify.IsNotNull(transform, "A resizable column's header must offer the Transform pattern.");

                var scale = tableView.XamlRoot.RasterizationScale;
                Log.Comment($"RasterizationScale = {scale}");
                if (scale == 1.0)
                {
                    // Not settable from a test, and at 1.0 pixels equal DIPs, so the conversion is unobservable.
                    Log.Warning("SKIPPED (reported as passed): the physical-pixel conversion cannot be observed at RasterizationScale 1.0; run on a scaled display to cover it.");
                    return;
                }

                transform.Resize(180.0 * scale, 0.0);
                Verify.IsTrue(Math.Abs(column.Width.Value - 180.0) < 0.01,
                    $"Resize must convert physical pixels to DIPs; expected 180, got {column.Width.Value}.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies Transform.Resize converts physical pixels through a scale applied above the table, not only the display scale.")]
        public void VerifyTransformResizeAccountsForAncestorScale()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = TableViewSizingTestHelpers.CreateResizableTable(
                    ("First", new GridLength(150.0, GridUnitType.Pixel)),
                    ("Second", new GridLength(150.0, GridUnitType.Pixel)));
                var scaledHost = new Grid { RenderTransform = new ScaleTransform { ScaleX = 2.0, ScaleY = 2.0 } };
                scaledHost.Children.Add(tableView);
                LoadContent(scaledHost);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var column = tableView.Columns[0];
                var transform = CreateColumnHeaderPeer(tableView, column)
                    .GetPattern(PatternInterface.Transform) as ITransformProvider;
                Verify.IsNotNull(transform, "A resizable column's header must offer the Transform pattern.");

                // On screen each DIP of the column spans this many physical pixels.
                var pixelsPerDip = tableView.XamlRoot.RasterizationScale * 2.0;
                transform.Resize(170.0 * pixelsPerDip, 0.0);
                Verify.IsTrue(Math.Abs(column.Width.Value - 170.0) < 0.01,
                    $"Resize must convert physical pixels through the ancestor scale; expected 170, got {column.Width.Value}.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies Transform.Resize applies a width change smaller than the pointer drag's jitter threshold.")]
        public void VerifyTransformResizeAppliesSmallWidthChange()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = TableViewSizingTestHelpers.CreateResizableTable(
                    ("First", new GridLength(150.0, GridUnitType.Pixel)),
                    ("Second", new GridLength(150.0, GridUnitType.Pixel)));
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var column = tableView.Columns[0];
                var transform = CreateColumnHeaderPeer(tableView, column)
                    .GetPattern(PatternInterface.Transform) as ITransformProvider;
                Verify.IsNotNull(transform, "A resizable column's header must offer the Transform pattern.");
                Verify.AreEqual(150.0, column.ActualWidth, "Precondition: the column starts at 150.");

                // One physical pixel at 300% scale; the pointer drag treats under half a DIP as jitter.
                transform.Resize(150.3 * tableView.XamlRoot.RasterizationScale, 0.0);
                Verify.IsTrue(Math.Abs(column.Width.Value - 150.3) < 0.01,
                    $"An absolute UIA width must be applied however small the change; expected 150.3, got {column.Width.Value}.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a Transform.Resize below the drag jitter threshold writes Width at most once, lands exactly next to a bound, and leaves an Auto column Auto when it asks for its current width.")]
        [TestProperty("data:Case", "{NearMin, NearMax, AtMin, AutoNoop}")]
        public void VerifyTransformResizeSmallWidthChangeWritesOnce()
        {
            var testCase = ((string)TestContext.DataRow["Case"]).Trim();
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = TableViewSizingTestHelpers.CreateResizableTable(
                    ("First", testCase == "AutoNoop" ? GridLength.Auto : new GridLength(150.0, GridUnitType.Pixel)),
                    ("Second", new GridLength(150.0, GridUnitType.Pixel)));
                var first = tableView.Columns[0];
                switch (testCase)
                {
                    case "NearMin": first.MinWidth = 100.0; first.Width = new GridLength(100.4, GridUnitType.Pixel); break;
                    case "NearMax": first.MaxWidth = 200.0; first.Width = new GridLength(199.6, GridUnitType.Pixel); break;
                    case "AtMin": first.MinWidth = 100.0; first.Width = new GridLength(100.0, GridUnitType.Pixel); break;
                }
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var column = tableView.Columns[0];
                var transform = CreateColumnHeaderPeer(tableView, column)
                    .GetPattern(PatternInterface.Transform) as ITransformProvider;
                Verify.IsNotNull(transform, "A resizable column's header must offer the Transform pattern.");

                double target = column.ActualWidth + 0.0001;
                double expected = column.ActualWidth;
                switch (testCase)
                {
                    case "NearMin": target = expected = 100.1; break;
                    case "NearMax": target = expected = 199.9; break;
                    case "AtMin": target = 99.7; expected = 100.0; break;
                }
                int expectedWrites = testCase == "NearMin" || testCase == "NearMax" ? 1 : 0;

                int widthWrites = 0;
                var widths = new List<string>();
                column.RegisterPropertyChangedCallback(TableViewColumn.WidthProperty, (s, dp) =>
                {
                    widthWrites++;
                    widths.Add(column.Width.ToString());
                });

                transform.Resize(target * tableView.XamlRoot.RasterizationScale, 0.0);
                Log.Comment($"{testCase}: Width writes [{string.Join(", ", widths)}], final {column.Width}.");

                Verify.AreEqual(expectedWrites, widthWrites, $"{testCase}: Width must be written {expectedWrites} time(s).");
                if (testCase == "AutoNoop")
                {
                    Verify.AreEqual(GridUnitType.Auto, column.Width.GridUnitType, "A request for the current width must leave an Auto column Auto.");
                }
                else
                {
                    Verify.IsTrue(Math.Abs(column.Width.Value - expected) < 0.01, $"{testCase}: expected {expected}, got {column.Width.Value}.");
                }
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies Transform.Move and Rotate fail, and Resize rejects a non-finite or negative width.")]
        public void VerifyTransformMoveRotateAndInvalidResizeFail()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = TableViewSizingTestHelpers.CreateResizableTable(
                    ("First", new GridLength(150.0, GridUnitType.Pixel)));
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var column = tableView.Columns[0];
                var transform = CreateColumnHeaderPeer(tableView, column)
                    .GetPattern(PatternInterface.Transform) as ITransformProvider;
                Verify.IsNotNull(transform, "A resizable column's header must offer the Transform pattern.");

                VerifyFailsWithHResult(UIA_E_INVALIDOPERATION, () => transform.Move(10.0, 10.0), "Move must fail: CanMove is false.");
                VerifyFailsWithHResult(UIA_E_INVALIDOPERATION, () => transform.Rotate(90.0), "Rotate must fail: CanRotate is false.");
                VerifyFailsWithHResult(E_INVALIDARG, () => transform.Resize(double.NaN, 0.0), "Resize must reject NaN.");
                VerifyFailsWithHResult(E_INVALIDARG, () => transform.Resize(double.PositiveInfinity, 0.0), "Resize must reject infinity.");
                VerifyFailsWithHResult(E_INVALIDARG, () => transform.Resize(-1.0, 0.0), "Resize must reject a negative width.");

                Verify.AreEqual(150.0, column.Width.Value, "A failed Transform call must leave the width untouched.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a column header peer is a childless HeaderItem.")]
        public void VerifyColumnHeaderPeerIsALeafHeaderItem()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var peer = CreateColumnHeaderPeer(tableView, tableView.Columns[0]);

                Verify.AreEqual(AutomationControlType.HeaderItem, peer.GetAutomationControlType(),
                    "HeaderItem is the UIA control type for table column headers.");

                // The peer is owned by the header, so its children are the header's own content, never
                // the TableView's rows.
                var children = peer.GetChildren();
                Verify.IsFalse(children != null && children.Any(child => child is TableViewRowAutomationPeer),
                    "A column header peer must not expose the TableView's rows.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the public header peer constructor binds the peer to the header, its column and its table.")]
        public void VerifyColumnHeaderPeerConstructorDerivesColumnFromHeader()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                tableView.CanUserSortColumns = true;
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var header = GetColumnHeader(tableView, tableView.Columns[1]);
                var peer = new TableViewColumnHeaderAutomationPeer(header);

                Verify.IsTrue(ReferenceEquals(header, peer.Owner), "The constructed peer must be owned by the header.");
                Verify.AreEqual(AutomationControlType.HeaderItem, peer.GetAutomationControlType(), "The constructed peer is a HeaderItem.");
                Verify.AreEqual(2, peer.GetPositionInSet(), "The peer must derive its column from the header.");

                var invoke = peer.GetPattern(PatternInterface.Invoke) as IInvokeProvider;
                Verify.IsNotNull(invoke, "A sortable column's constructed peer must offer Invoke.");
                invoke?.Invoke();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(SortDirection.Ascending, tableView.Columns[1].SortDirection,
                    "Invoke on the constructed peer must sort the header's column in its own table.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a header replaced by a header rebuild is detached: its peer's Invoke fails with ElementNotAvailable and a new peer for it is rejected.")]
        public void VerifyReplacedColumnHeaderIsDetachedFromItsColumn()
        {
            TableView tableView = null;
            TableViewColumnHeader oldHeader = null;
            TableViewColumnHeaderAutomationPeer oldPeer = null;
            IInvokeProvider oldInvoke = null;
            ITransformProvider oldTransform = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                tableView.CanUserSortColumns = true;
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                oldHeader = GetColumnHeader(tableView, tableView.Columns[1]);
                oldPeer = new TableViewColumnHeaderAutomationPeer(oldHeader);
                oldInvoke = oldPeer.GetPattern(PatternInterface.Invoke) as IInvokeProvider;
                Verify.IsNotNull(oldInvoke, "Baseline: a sortable column's header peer must offer Invoke.");
                oldTransform = oldPeer.GetPattern(PatternInterface.Transform) as ITransformProvider;
                Verify.IsNotNull(oldTransform, "Baseline: a resizable column's header peer must offer Transform.");

                // Opting another column out of sorting rebuilds every header.
                tableView.Columns[2].CanUserSort = false;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(ReferenceEquals(oldHeader, GetColumnHeader(tableView, tableView.Columns[1])),
                    "Baseline: the rebuild must replace the column's header.");
                Verify.IsNull(oldHeader.Column, "A replaced header must be detached from its column.");

                VerifyElementNotAvailable(() => oldInvoke.Invoke(), "Invoke on a replaced header's peer");
                Verify.IsNull(oldPeer.GetPattern(PatternInterface.Invoke), "A replaced header's peer must not offer Invoke.");
                Verify.IsNull(oldPeer.GetPattern(PatternInterface.Transform), "A replaced header's peer must not offer Transform.");
                Verify.IsFalse(oldTransform.CanResize, "A replaced header's peer must not report it can resize.");
                Verify.Throws<ArgumentException>(() => new TableViewColumnHeaderAutomationPeer(oldHeader),
                    "A peer for a replaced header must be rejected with E_INVALIDARG.");
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
                Verify.AreEqual(SortDirection.None, tableView.Columns[1].SortDirection,
                    "Invoke on a replaced header's peer must not sort the column."));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the TableView peer serves a TableView-owned header peer for a column whose header is not realized yet, with name, AutomationId, help text, ShowContextMenu and Invoke.")]
        public void VerifyTableOwnedHeaderPeerServesUnrealizedHeader()
        {
            TableView tableView = null;
            TableViewColumn extra = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                tableView.CanUserSortColumns = true;
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                // The header rebuild for a new column is queued, so in this turn its header is not realized.
                extra = MakeTextTemplateColumn("Extra", "Name");
                tableView.Columns.Add(extra);

                var tablePeer = new ProviderResolvingTableViewAutomationPeer(tableView);
                var headers = ((ITableProvider)tablePeer).GetColumnHeaders();
                Verify.AreEqual(4, headers?.Length ?? 0, "Every visible column must contribute a header provider.");

                var fallback = tablePeer.Resolve(headers[3]) as TableViewColumnHeaderAutomationPeer;
                Verify.IsNotNull(fallback, "The unrealized column must still get a column header peer.");
                Verify.IsTrue(fallback.Owner is TableView, "The fallback peer is owned by the TableView.");
                var children = fallback.GetChildren();
                Verify.IsTrue(children == null || children.Count == 0, "The fallback peer must not expose its owner TableView's children.");
                Verify.AreEqual("Extra", fallback.GetName(), "The fallback peer must name the column from its Header.");
                Verify.IsFalse(string.IsNullOrEmpty(fallback.GetAutomationId()), "The fallback peer must generate an AutomationId.");
                Verify.IsFalse(string.IsNullOrEmpty(fallback.GetHelpText()), "A sortable column's fallback peer must report its sort state.");

                fallback.ShowContextMenu();

                var invoke = fallback.GetPattern(PatternInterface.Invoke) as IInvokeProvider;
                Verify.IsNotNull(invoke, "The fallback peer must offer Invoke for a sortable column.");
                invoke?.Invoke();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
                Verify.AreEqual(SortDirection.Ascending, extra.SortDirection, "Invoke on the fallback peer must sort its column."));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies header help text carries a sort state only for columns the control will actually sort.")]
        public void VerifyColumnHeaderHelpTextReportsSortStateOnlyForSortableColumns()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                tableView.CanUserSortColumns = true;
                tableView.Columns[0].CanUserSort = true;
                tableView.Columns[1].CanUserSort = false;
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var sortable = tableView.Columns[0];
                var helpTexts = new List<string>();

                foreach (var direction in new[] { SortDirection.None, SortDirection.Ascending, SortDirection.Descending })
                {
                    tableView.SortByColumn(sortable, direction);
                    tableView.UpdateLayout();

                    var text = CreateColumnHeaderPeer(tableView, sortable).GetHelpText();
                    Log.Comment($"Help text for SortDirection.{direction}: '{text}'");

                    // Asserted as non-empty and pairwise distinct rather than matched against literals:
                    // these are localized resources, and pinning English text turns the test into a
                    // localization tripwire.
                    Verify.IsFalse(string.IsNullOrEmpty(text), $"A sortable column must report a sort state for SortDirection.{direction}.");
                    helpTexts.Add(text);
                }

                Verify.AreEqual(3, helpTexts.Distinct().Count(), "Each sort direction must produce a distinct help text.");

                // A column that cannot be sorted must not announce a sort state - that implies an
                // affordance which does not exist. Category 14 owns the tooltip/sort-state combination
                // and its duplicate suppression; there is no tooltip in play here.
                var notSortable = CreateColumnHeaderPeer(tableView, tableView.Columns[1]).GetHelpText();
                Verify.IsTrue(string.IsNullOrEmpty(notSortable),
                    $"A non-sortable column must report no sort state; saw '{notSortable}'.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the group header peer keeps advertising ExpandCollapse as its group collapses.")]
        public void VerifyGroupHeaderPeerExposesExpandCollapseUnconditionally()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateGroupedAutomationTable();
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                // ExpandCollapse is always present; a non-expandable group reports LeafNode.
                var peer = GetGroupHeaderPeer(tableView, 0);
                Verify.IsNotNull(peer.GetPattern(PatternInterface.ExpandCollapse) as IExpandCollapseProvider,
                    "An expanded group header must advertise ExpandCollapse.");
                Verify.IsTrue(GetGroupHeader(tableView, 0).IsExpandable, "A group with members is expandable.");

                tableView.CollapseGroup(GetGroupInfo(tableView, 0).Key);
                tableView.UpdateLayout();

                var provider = GetGroupHeaderPeer(tableView, 0).GetPattern(PatternInterface.ExpandCollapse) as IExpandCollapseProvider;
                Verify.IsNotNull(provider, "A collapsed group header must still advertise ExpandCollapse.");
                Verify.AreEqual(ExpandCollapseState.Collapsed, provider?.ExpandCollapseState ?? ExpandCollapseState.LeafNode,
                    "A collapsed group must report Collapsed, not LeafNode.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies ExpandCollapseState tracks the group header's IsExpanded.")]
        public void VerifyGroupHeaderExpandCollapseStateMatchesIsExpanded()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateGroupedAutomationTable();
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var key = GetGroupInfo(tableView, 0).Key;
                tableView.ExpandGroup(key);
                tableView.UpdateLayout();

                var provider = GetExpandCollapseProvider(tableView, 0);
                if (provider == null)
                {
                    return;
                }

                // Narrator announcing "collapsed" for a group whose rows are visible - or the inverse -
                // is the failure this guards.
                Verify.AreEqual(ExpandCollapseState.Expanded, provider.ExpandCollapseState, "An expanded group must report Expanded.");

                tableView.CollapseGroup(key);
                tableView.UpdateLayout();
                Verify.AreEqual(ExpandCollapseState.Collapsed, GetExpandCollapseProvider(tableView, 0).ExpandCollapseState,
                    "A collapsed group must report Collapsed.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies repeated Expand() and Collapse() calls in one turn are idempotent, not toggles.")]
        public void VerifyGroupHeaderExpandAndCollapseAreIdempotent()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateGroupedAutomationTable();
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var provider = GetExpandCollapseProvider(tableView, 0);
                if (provider == null)
                {
                    return;
                }

                // Both calls are made WITHIN ONE UI-thread turn on purpose. The product applies the
                // mutation on a later turn, so a guard reading IsExpanded() cannot make a toggle
                // directional - two Expand() calls in one client turn would queue two toggles and leave
                // the group COLLAPSED, the exact opposite of what was asked. Settling between the calls
                // destroys the condition under test and makes this vacuous.
                provider.Collapse();
                provider.Collapse();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(ExpandCollapseState.Collapsed, GetExpandCollapseProvider(tableView, 0).ExpandCollapseState,
                    "Two Collapse() calls in one turn must leave the group collapsed. Repeated calls are normal AT client behaviour.");

                var provider = GetExpandCollapseProvider(tableView, 0);
                provider.Expand();
                provider.Expand();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(ExpandCollapseState.Expanded, GetExpandCollapseProvider(tableView, 0).ExpandCollapseState,
                    "Two Expand() calls in one turn must leave the group expanded; ExpandCollapsePattern requires Expand/Collapse to be idempotent.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a group header spans every visible column as a merged cell.")]
        public void VerifyGroupHeaderGridItemSpansAllVisibleColumns()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateGroupedAutomationTable();
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var peer = GetGroupHeaderPeer(tableView, 0);
                var gridItem = peer.GetPattern(PatternInterface.GridItem) as IGridItemProvider;
                if (gridItem == null)
                {
                    Verify.Fail("A group header peer must advertise GridItem; TableView.idl:655-662 declares IGridItemProvider on it.");
                    return;
                }

                // A ColumnSpan of 1 would place the band in the first column only, so AT reports a
                // one-cell row where the user sees a full-width band, and the cells to its right appear
                // to belong to a row that has none.
                Verify.AreEqual(0, gridItem.Column, "The band starts at the first column.");
                Verify.AreEqual(1, gridItem.RowSpan, "The band occupies exactly one grid row.");
                Verify.AreEqual(3, gridItem.ColumnSpan, "The band must span every visible column.");

                // Row is the header's index in the flattened row list, so the first group header is the
                // first flattened row.
                Verify.AreEqual(0, gridItem.Row, "The first group header is the first row of the flattened list.");

                tableView.Columns[1].Visibility = Visibility.Collapsed;
                tableView.UpdateLayout();

                // Visible-column basis, consistent with 12.2.
                var narrowed = GetGroupHeaderPeer(tableView, 0).GetPattern(PatternInterface.GridItem) as IGridItemProvider;
                if (narrowed == null)
                {
                    Verify.Fail("The group header peer must still advertise GridItem after a column is collapsed.");
                    return;
                }

                Verify.AreEqual(2, narrowed.ColumnSpan,
                    "ColumnSpan must fall to the visible column count when a column is collapsed.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a group header peer's name composes the group's key text and count text.")]
        public void VerifyGroupHeaderPeerNameCombinesKeyAndCount()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateGroupedAutomationTable();
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var header = GetGroupHeader(tableView, 0);
                var info = header.Content as TableViewGroupInfo;
                if (info == null)
                {
                    Verify.Fail("A group header's Content must be the TableViewGroupInfo projection.");
                    return;
                }

                // Category 9 owns the VALUES of KeyText / ItemCountText; this owns only their
                // composition, so the expected string is built from the live projection. The name is
                // read from that projection rather than the visual tree, deliberately, so it reflects
                // current state rather than the last render.
                var expected = $"{info.KeyText} {info.ItemCountText}";
                Verify.AreEqual(expected, GetGroupHeaderPeer(tableView, 0).GetName(),
                    "The group header name must be the key text and the count text joined by a single space.");

                Verify.IsFalse(string.IsNullOrEmpty(info.KeyText), "Precondition: the group must have key text to announce.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a group header peer reports the Group control type.")]
        public void VerifyGroupHeaderControlTypeIsGroup()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateGroupedAutomationTable();
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                // DataItem would make Narrator read the band as a data row, so the user hears a row that
                // has no cells.
                Verify.AreEqual(AutomationControlType.Group, GetGroupHeaderPeer(tableView, 0).GetAutomationControlType(),
                    "The group-header band is a Group, not a DataItem.");
            });
        }

        // ---------- 12.6 Set metadata, names and re-exposure (#11820) ----------
        //
        // Moved here from the interaction tier: each asserts a peer VALUE an in-proc test reads just as
        // well as a client. Authority: TableView-spec.md (api-spec) :884-886 and TableView-dev-spec.md:205-213.

        [TestMethod]
        [TestProperty("Description", "Verifies row peers report 1-based PositionInSet and SizeOfSet over the rows of an ungrouped table.")]
        public void VerifyRowPeerPositionInSetAndSizeOfSetAreOneBasedOverRows()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                // api-spec:884 - "Rows report PositionInSet / SizeOfSet". UIA set metadata is 1-based and
                // dev-spec:213 reserves 0 for "cannot be resolved", which a realized flat row never is.
                for (int i = 0; i < 3; i++)
                {
                    var peer = GetRowPeer(GetProjectedRow(tableView, i));
                    Verify.AreEqual(i + 1, peer.GetPositionInSet(), $"Row {i} must report PositionInSet {i + 1}.");
                    Verify.AreEqual(3, peer.GetSizeOfSet(), $"Row {i} must report SizeOfSet 3.");
                }
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies grouped row peers report PositionInSet and SizeOfSet relative to their own group, excluding header bands.")]
        public void VerifyGroupedRowPeerPositionInSetIsRelativeToItsGroup()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTwoGroupAutomationTable();
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                // api-spec:884 - "When the source is grouped, both values are relative to the containing group and
                // exclude the group-header bands, matching ItemsControlAutomationPeer". Owner confirmed within-group
                // announcement; the #11820 PR's "flat" wording is superseded.
                var groups = new List<List<TableViewRow>>();
                foreach (var element in GetProjectedElements(tableView))
                {
                    if (element is TableViewGroupHeader)
                    {
                        groups.Add(new List<TableViewRow>());
                    }
                    else if (element is TableViewRow row)
                    {
                        if (groups.Count == 0)
                        {
                            Verify.Fail("A data row was projected before any group header.");
                            return;
                        }
                        groups[groups.Count - 1].Add(row);
                    }
                }

                var sizes = groups.Select(g => g.Count).OrderBy(c => c).ToList();
                Verify.AreEqual("2,3", string.Join(",", sizes), "Precondition: the fixture groups five rows as 2 Designers and 3 Engineers.");

                foreach (var group in groups)
                {
                    for (int i = 0; i < group.Count; i++)
                    {
                        var peer = GetRowPeer(group[i]);
                        Verify.AreEqual(i + 1, peer.GetPositionInSet(),
                            $"Row {i} of a {group.Count}-row group must report PositionInSet {i + 1}, relative to its group.");
                        Verify.AreEqual(group.Count, peer.GetSizeOfSet(),
                            $"A row in a {group.Count}-row group must report SizeOfSet {group.Count}, excluding header bands.");
                    }
                }
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies app-set AutomationProperties.PositionInSet and SizeOfSet on a row win over the computed values.")]
        public void VerifyAppSetPositionInSetAndSizeOfSetWinOnRowPeer()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                // api-spec:884 / dev-spec:213 - "an app-set AutomationProperties value always wins".
                var row = GetProjectedRow(tableView, 0);
                AutomationProperties.SetPositionInSet(row, 7);
                AutomationProperties.SetSizeOfSet(row, 42);

                var peer = GetRowPeer(row);
                Verify.AreEqual(7, peer.GetPositionInSet(), "An app-set PositionInSet must win over the computed one.");
                Verify.AreEqual(42, peer.GetSizeOfSet(), "An app-set SizeOfSet must win over the computed one.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a row peer's name is composed from its visible cells only, and an explicit AutomationProperties.Name wins.")]
        public void VerifyRowPeerNameComposesVisibleCellTextAndExplicitNameWins()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                // api-spec:884 - rows "compose their name from their visible cells"; api-spec:886 - explicit Name wins.
                // Containment, not equality: the separator is a localized resource.
                var composed = GetRowPeer(GetProjectedRow(tableView, 0)).GetName();
                Log.Comment($"Composed row name: '{composed}'.");
                Verify.IsTrue(composed.Contains("Asha"), "The row name must include the Name cell's text.");
                Verify.IsTrue(composed.Contains("Designer"), "The row name must include the Role cell's text.");

                tableView.Columns[1].Visibility = Visibility.Collapsed;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var narrowed = GetRowPeer(GetProjectedRow(tableView, 0)).GetName();
                Log.Comment($"Row name with Role collapsed: '{narrowed}'.");
                Verify.IsTrue(narrowed.Contains("Asha"), "The row name must still include visible cells.");
                Verify.IsFalse(narrowed.Contains("Designer"), "The row name must not include a collapsed column's text.");

                var row = GetProjectedRow(tableView, 0);
                AutomationProperties.SetName(row, "Authored row name");
                Verify.AreEqual("Authored row name", GetRowPeer(row).GetName(), "An explicit AutomationProperties.Name must win outright.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a single-level group header peer computes no Level (reports 0) and an app-set AutomationProperties.Level wins.")]
        public void VerifyGroupHeaderPeerReportsNoLevelAndAppSetLevelWins()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateGroupedAutomationTable();
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                // Owner decision, recorded in the dev-spec accessibility list: the group header peer computes NO Level
                // for single-level grouping, so it reports 0 ("not specified"). dev-spec:213 - an app-set value wins.
                var computed = GetGroupHeaderPeer(tableView, 0).GetLevel();
                Verify.AreEqual(0, computed, "A single-level group header must not announce a Level; it must report 0 ('not specified').");

                AutomationProperties.SetLevel(GetGroupHeader(tableView, 0), 3);
                Verify.AreEqual(3, GetGroupHeaderPeer(tableView, 0).GetLevel(), "An app-set Level must win over the computed one.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies every data row (with its cell children) is reachable from the TableView peer again after a group is collapsed and expanded.")]
        public void VerifyGroupRowsAreReexposedAfterCollapseAndExpand()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTwoGroupAutomationTable();
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var before = CollectRowPeers(RequireTablePeer(tableView));
                Verify.AreEqual(5, before.Count, "Precondition: all five data rows are reachable from the table peer before the collapse.");
                GetExpandCollapseProvider(tableView, 0).Collapse();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(ExpandCollapseState.Collapsed, GetExpandCollapseProvider(tableView, 0).ExpandCollapseState,
                    "Precondition: the first group must report Collapsed.");
                GetExpandCollapseProvider(tableView, 0).Expand();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                // dev-spec:205 - a row peer exposes its cell peers as children; api-spec:894 - tree enumeration connects
                // each cell to its row. The #11820 defect: cached peers outlived their containers, so the re-expanded
                // group's rows were absent from the tree.
                var after = CollectRowPeers(RequireTablePeer(tableView));
                Verify.AreEqual(5, after.Count, "After collapse and expand, every data row must be reachable from the table peer again.");

                foreach (var rowPeer in after)
                {
                    var children = rowPeer.GetChildren();
                    Verify.AreEqual(3, children?.Count ?? 0, $"Re-exposed row '{rowPeer.GetName()}' must expose one cell per visible column.");
                }
            });
        }

        // ---------- 12.5 Primitive peers ----------
        //
        // Both primitives are MUX_INTERNAL but are projected into the test app -
        // TableView_Sizing_APITests.cs already drives ResizeGripper directly. These assert through the
        // base AutomationPeer members, which need no cast to the peer type.

        [TestMethod]
        [TestProperty("Description", "Verifies the SortIndicator peer is decorative and excluded from both the control and content views.")]
        public void VerifySortIndicatorPeerIsDecorativeAndExcludedFromBothViews()
        {
            SortIndicator indicator = null;

            RunOnUIThread.Execute(() =>
            {
                indicator = new SortIndicator { Direction = SortIndicatorDirection.Ascending };
                LoadContent(indicator);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var peer = FrameworkElementAutomationPeer.CreatePeerForElement(indicator);
                if (peer == null)
                {
                    Verify.Fail("A SortIndicator must produce an automation peer.");
                    return;
                }

                // The owning header announces the sort state in its help text. If the glyph were also a
                // control or content element, Narrator would stop on it and the user would hear the sort
                // state twice - once from the header and once from a stray image.
                Verify.IsFalse(peer.IsControlElement(), "The sort glyph must be excluded from the control view.");
                Verify.IsFalse(peer.IsContentElement(), "The sort glyph must be excluded from the content view.");
                Verify.AreEqual(AutomationControlType.Image, peer.GetAutomationControlType(), "The sort glyph is an Image.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the ResizeGripper peer composes its owner's header text into its name.")]
        public void VerifyResizeGripperPeerNameIncludesOwningHeaderText()
        {
            ResizeGripper gripper = null;

            RunOnUIThread.Execute(() =>
            {
                gripper = new ResizeGripper { Width = 8, Height = 24 };
                LoadContent(gripper);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var peer = FrameworkElementAutomationPeer.CreatePeerForElement(gripper);
                if (peer == null)
                {
                    Verify.Fail("A ResizeGripper must produce an automation peer.");
                    return;
                }

                var bare = peer.GetName();
                Log.Comment($"Gripper name with no OwnerName: '{bare}'");
                Verify.IsFalse(string.IsNullOrEmpty(bare), "A gripper must always identify itself, even with no owner text.");

                gripper.OwnerName = "Price";
                gripper.UpdateLayout();

                var composed = FrameworkElementAutomationPeer.CreatePeerForElement(gripper).GetName();
                Log.Comment($"Gripper name with OwnerName 'Price': '{composed}'");

                // Containment rather than an exact string: the format comes from a localized resource
                // with a hardcoded fallback, so pinning either form is a localization tripwire. Without
                // the owner text every gripper in the table announces identically and a user moving
                // across the header row cannot tell which column they are about to resize.
                Verify.IsTrue(composed.Contains("Price"), $"The gripper name must carry its owner's header text; saw '{composed}'.");
                Verify.IsTrue(composed.Contains(bare), $"The gripper name must still carry the localized gripper name; saw '{composed}'.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the ResizeGripper peer never sources its name from Tag or from an ancestor.")]
        public void VerifyResizeGripperPeerNameIgnoresTagAndAncestors()
        {
            ResizeGripper gripper = null;
            string bare = null;

            RunOnUIThread.Execute(() =>
            {
                var host = new Grid();
                AutomationProperties.SetName(host, "AncestorDecoy");

                gripper = new ResizeGripper { Width = 8, Height = 24, Tag = "TagDecoy" };
                host.Children.Add(gripper);

                LoadContent(host);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var peer = FrameworkElementAutomationPeer.CreatePeerForElement(gripper);
                if (peer == null)
                {
                    Verify.Fail("A ResizeGripper must produce an automation peer.");
                    return;
                }

                bare = peer.GetName();
                Log.Comment($"Gripper name inside a named ancestor, with a Tag decoy: '{bare}'");

                // The product states the sourcing rule as an invariant: read from the declared OwnerName
                // property, never from Tag, never from an ancestor. Tag is a general-purpose slot a host
                // may already be using, which is what makes the decoy realistic - and the product calls
                // the failure out as "a silent wrong name is an accessibility bug". Silent is the
                // operative word: nothing else would catch it.
                Verify.IsFalse(bare.Contains("TagDecoy"), $"The gripper must not publish its Tag as a name; saw '{bare}'.");
                Verify.IsFalse(bare.Contains("AncestorDecoy"), $"The gripper must not publish an ancestor's name; saw '{bare}'.");
                Verify.IsFalse(string.IsNullOrEmpty(bare), "The gripper must still report its own localized name.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the ResizeGripper peer reports Thumb and an empty automation id.")]
        public void VerifyResizeGripperPeerControlTypeAndEmptyAutomationId()
        {
            ResizeGripper gripper = null;

            RunOnUIThread.Execute(() =>
            {
                gripper = new ResizeGripper { Width = 8, Height = 24 };
                LoadContent(gripper);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var peer = FrameworkElementAutomationPeer.CreatePeerForElement(gripper);
                if (peer == null)
                {
                    Verify.Fail("A ResizeGripper must produce an automation peer.");
                    return;
                }

                // Both choices are stated as deliberate in the product with their rationale, which makes
                // them invariants rather than incidental. Slider would make AT offer value and range
                // operations the gripper does not have: it reports drag distance and owns no value.
                Verify.AreEqual(AutomationControlType.Thumb, peer.GetAutomationControlType(), "The gripper is a Thumb, not a Slider.");

                // A constant id would be duplicated across every column's gripper, violating the
                // requirement that automation ids be unique among siblings.
                Verify.AreEqual(string.Empty, peer.GetAutomationId(), "With nothing authored the gripper's automation id must be empty.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies an authored AutomationProperties.Name on a gripper is used verbatim, with no owner text composed in.")]
        public void VerifyAuthoredAutomationNameWinsOnGripper()
        {
            ResizeGripper gripper = null;

            RunOnUIThread.Execute(() =>
            {
                gripper = new ResizeGripper { Width = 8, Height = 24, OwnerName = "Price" };
                AutomationProperties.SetName(gripper, "Column splitter");

                LoadContent(gripper);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var peer = FrameworkElementAutomationPeer.CreatePeerForElement(gripper);
                if (peer == null)
                {
                    Verify.Fail("A ResizeGripper must produce an automation peer.");
                    return;
                }

                // An app that names its grippers must not get a corrupted name - its text with the
                // framework's appended to it - and must have a way to opt out of the composition.
                Verify.AreEqual("Column splitter", peer.GetName(), "An authored automation name must win outright.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a data row, flat or grouped, exposes no ExpandCollapse pattern on its row peer or on the item element AT holds (its EventsSource), while the group header keeps it; an expandable tree row exposes it until the view's HierarchyDescription is cleared.")]
        public void VerifyDataRowHasNoExpandCollapse()
        {
            TableView flatTable = null;
            TableView groupedTable = null;

            RunOnUIThread.Execute(() =>
            {
                flatTable = CreateTableView();
                LoadContent(flatTable);
            });

            SettleLayout(flatTable);

            RunOnUIThread.Execute(() =>
            {
                var flatRow = GetProjectedRow(flatTable, 0);
                Verify.AreEqual(0, flatRow.Level, "A flat row must report Level 0.");
                Verify.IsNull(GetRowPeer(flatRow).GetPattern(PatternInterface.ExpandCollapse),
                    "A data row must not expose ExpandCollapse, or AT announces it as collapsed.");

                groupedTable = CreateTwoGroupAutomationTable();
                LoadContent(groupedTable);
            });

            SettleLayout(groupedTable);

            RunOnUIThread.Execute(() =>
            {
                // Projected row 0 is the Designer header; row 1 is Asha, a data row in that group.
                var rowPeer = GetRowPeer(GetProjectedRow(groupedTable, 1));
                Verify.IsNull(rowPeer.GetPattern(PatternInterface.ExpandCollapse), "A grouped data row's peer must not expose ExpandCollapse.");
                Verify.IsNotNull(rowPeer.EventsSource, "Precondition: the grouped row's peer has the item element AT holds.");
                Verify.IsNull(rowPeer.EventsSource.GetPattern(PatternInterface.ExpandCollapse),
                    "The item element must not forward an ExpandCollapse pattern for a grouped data row.");
                Verify.AreEqual(0, rowPeer.GetLevel(), "A single-level grouped data row reports no Level.");
                Verify.AreEqual(0, rowPeer.EventsSource.GetLevel(), "The item element reports no Level for a single-level grouped data row.");
                Verify.IsNotNull(GetGroupHeaderPeer(groupedTable, 0).GetPattern(PatternInterface.ExpandCollapse),
                    "The group header keeps ExpandCollapse.");
            });

            var treeTable = PlaceTreeTable(() => TableViewTreeTestHelpers.MakeTree());

            RunOnUIThread.Execute(() =>
            {
                var rowPeer = GetRowPeer(TableViewTreeTestHelpers.FindTreeRow(treeTable, "Ada"));
                Verify.IsNotNull(rowPeer.GetPattern(PatternInterface.ExpandCollapse), "An expandable tree row exposes ExpandCollapse.");
                Verify.IsNotNull(rowPeer.EventsSource, "Precondition: the tree row's peer has the item element AT holds.");
                Verify.IsNotNull(rowPeer.EventsSource.GetPattern(PatternInterface.ExpandCollapse),
                    "The item element forwards ExpandCollapse for a tree row.");
                TableViewTreeTestHelpers.TreeSourceOf(treeTable).HierarchyDescription = null;
            });

            SettleLayout(treeTable);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(TableViewTreeTestHelpers.GetRowExpandCollapse(TableViewTreeTestHelpers.FindTreeRow(treeTable, "Ada")),
                    "Once the relation is cleared the row is flat and must drop ExpandCollapse.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies with two GroupDescriptions the group header and data row peers report their 1-based depth as UIA Level, and an app-set Level wins.")]
        public void VerifyNestedGroupPeersReportLevel()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                var people = TableViewShapingTestHelpers.MakeShapedPeople();
                people.Add(new ShapedPerson("Zoe", "Architect", "Platform"));
                var cvs = TableViewTreeTestHelpers.MakeShapingView(people, "DepartmentName");
                cvs.GroupDescriptions.Add(new PropertyGroupDescription("Role"));
                tableView = TableViewShapingTestHelpers.CreateShapedTable(cvs.View);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                // Projection: #Studio, #Designer, Asha, Ines, #Platform, #Engineer, Diego, Rafa, Owen, #Architect, Zoe,
                // #Research, #Architect, Mei. Header ordinals: Studio 0, Designer 1, Platform 2, Engineer 3, Architect 4,
                // Research 5, Architect 6.
                Verify.AreEqual(1, GetGroupHeaderPeer(tableView, 0).GetLevel(), "A top-level group header is Level 1.");
                Verify.AreEqual(2, GetGroupHeaderPeer(tableView, 1).GetLevel(), "A subgroup header is Level 2.");
                var rowPeer = GetRowPeer(GetProjectedRow(tableView, 2));
                Verify.AreEqual(3, rowPeer.GetLevel(), "A data row under a subgroup is one deeper than its header.");
                Verify.AreEqual(3, rowPeer.EventsSource.GetLevel(), "The item element AT holds reports the same Level.");

                var expectedSets = new[] { (0, 1, 3), (1, 1, 1), (2, 2, 3), (3, 1, 2), (4, 2, 2), (5, 3, 3), (6, 1, 1) };
                foreach (var (header, position, size) in expectedSets)
                {
                    var peer = GetGroupHeaderPeer(tableView, header);
                    Verify.AreEqual(position, peer.GetPositionInSet(), $"Header {header}'s position among the headers under its parent.");
                    Verify.AreEqual(size, peer.GetSizeOfSet(), $"Header {header}'s count of headers under its parent.");
                    Verify.AreEqual(position, peer.EventsSource.GetPositionInSet(), $"Header {header}'s element AT holds reports the same position.");
                    Verify.AreEqual(size, peer.EventsSource.GetSizeOfSet(), $"Header {header}'s element AT holds reports the same count.");
                }

                AutomationProperties.SetLevel(GetGroupHeader(tableView, 1), 7);
                Verify.AreEqual(7, GetGroupHeaderPeer(tableView, 1).GetLevel(), "An app-set Level wins on a header.");
                AutomationProperties.SetPositionInSet(GetGroupHeader(tableView, 1), 5);
                Verify.AreEqual(5, GetGroupHeaderPeer(tableView, 1).GetPositionInSet(), "An app-set PositionInSet wins on a header.");
                AutomationProperties.SetLevel(GetProjectedRow(tableView, 2), 9);
                Verify.AreEqual(9, GetRowPeer(GetProjectedRow(tableView, 2)).GetLevel(), "An app-set Level wins on a row.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the data-item peer of an unrealized row under nested groups reports the row's depth as Level without realizing it.")]
        public void VerifyUnrealizedNestedRowItemPeerReportsLevel()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                var people = Enumerable.Range(0, 120)
                    .Select(i => new ShapedPerson($"P{i:D3}", $"R{i % 3}", $"D{i % 4}"))
                    .ToList();
                var cvs = TableViewTreeTestHelpers.MakeShapingView(people, "DepartmentName");
                cvs.GroupDescriptions.Add(new PropertyGroupDescription("Role"));
                tableView = CreateTableView(cvs.View, headers: new[] { "Name", "Role" }, width: 500, height: 200);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var repeater = GetRowsRepeater(tableView);
                // The last row is a data row: the last subgroup's last item.
                var target = GetProjectedCount(tableView) - 1;
                tableView.Select(target);
                tableView.UpdateLayout();
                Verify.IsNull(repeater.TryGetElement(target), "Precondition: the selected row must not be realized.");

                var selected = RequireSelectionProvider(tableView).GetSelection();
                Verify.AreEqual(1, selected == null ? 0 : selected.Length, "Precondition: the selected row is reported.");
                var itemPeer = new ProviderPeerProbe().ToPeer(selected[0]);
                Verify.AreEqual(3, itemPeer.GetLevel(), "An unrealized data row under a subgroup reports Level 3.");
                // D3's last subgroup, R2, holds 10 rows in source order; the target is its last.
                Verify.AreEqual(10, itemPeer.GetPositionInSet(), "An unrealized grouped row's PositionInSet is within its subgroup.");
                Verify.AreEqual(10, itemPeer.GetSizeOfSet(), "An unrealized grouped row's SizeOfSet is its subgroup's size.");
                Verify.IsNull(repeater.TryGetElement(target), "Reading Level must not realize the row.");
            });
        }

        #region Hierarchical rows

        // Nested Children fixture: Ada > { Ben > { Dan }, Cy }, Eve > { Fay }, Gus.

        [TestMethod]
        [TestProperty("Description", "Verifies a tree row's ExpandCollapse state matches its node, and Expand() grows the projection.")]
        public void VerifyExpandCollapseStates()
        {
            var tableView = PlaceTreeTable(() => TableViewTreeTestHelpers.MakeTree());
            var countBefore = 0;

            RunOnUIThread.Execute(() =>
            {
                countBefore = GetProjectedCount(tableView);
                Verify.AreEqual(3, countBefore, "Precondition: only the roots Ada, Eve and Gus are projected.");
                Verify.AreEqual("Collapsed", TreeRowState(tableView, "Ada"), "Ada has children and starts collapsed.");
                Verify.AreEqual("LeafNode", TreeRowState(tableView, "Gus"), "Gus has no children.");

                TableViewTreeTestHelpers.GetRowExpandCollapse(TableViewTreeTestHelpers.FindTreeRow(tableView, "Ada")).Expand();
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Expanded", TreeRowState(tableView, "Ada"), "Expand() must report Expanded.");
                Verify.AreEqual(countBefore + 2, GetProjectedCount(tableView), "Expanding Ada must project Ben and Cy.");
                Verify.AreEqual("Collapsed", TreeRowState(tableView, "Ben"), "Ben has a child and starts collapsed.");
                Verify.AreEqual("LeafNode", TreeRowState(tableView, "Cy"), "Cy has no children.");
                Verify.AreEqual("LeafNode", TreeRowState(tableView, "Gus"), "Gus has no children.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies tree row peers report Level, PositionInSet and SizeOfSet relative to their sibling set.")]
        public void VerifyLevelPositionSizeUngrouped()
        {
            var tableView = PlaceTreeTable(() => TableViewTreeTestHelpers.MakeTree());

            RunOnUIThread.Execute(() => TableViewTreeTestHelpers.ToggleTreeRow(tableView, "Ada", expand: true));
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var levels = string.Join(" ", GetProjectedElements(tableView).OfType<TableViewRow>()
                    .Select(r => $"{TableViewTreeTestHelpers.NameOf(r.DataContext)}:{GetRowPeer(r).GetLevel()}"));
                Verify.AreEqual("Ada:1 Ben:2 Cy:2 Eve:1 Gus:1", levels, "Peer Level must be the 1-based tree depth.");
                Verify.AreEqual("Ada 1/3 Ben 1/2 Cy 2/2 Eve 2/3 Gus 3/3", TableViewTreeTestHelpers.PositionLabels(tableView),
                    "PositionInSet and SizeOfSet must count siblings, not projected rows.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the data-item peer of an unrealized tree row reports its tree Level and sibling set without realizing it.")]
        public void VerifyUnrealizedTreeRowItemPeerReportsLevel()
        {
            var tableView = PlaceTreeTable(() =>
            {
                var root = new TreeEmployee { Id = 1, Name = "Root" };
                for (int i = 2; i <= 120; i++)
                {
                    root.Children.Add(new TreeEmployee { Id = i, Name = $"C{i:D3}" });
                }
                return new[] { root };
            });

            RunOnUIThread.Execute(() =>
            {
                tableView.Height = 200;
                tableView.ExpandAllRows();
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var repeater = GetRowsRepeater(tableView);
                var target = GetProjectedCount(tableView) - 1;
                Verify.AreEqual(119, target, "Precondition: the root and its 119 children are projected.");
                tableView.Select(target);
                tableView.UpdateLayout();
                Verify.IsNull(repeater.TryGetElement(target), "Precondition: the selected row must not be realized.");

                var selected = RequireSelectionProvider(tableView).GetSelection();
                Verify.AreEqual(1, selected == null ? 0 : selected.Length, "Precondition: the selected row is reported.");
                var itemPeer = new ProviderPeerProbe().ToPeer(selected[0]);
                Verify.AreEqual(2, itemPeer.GetLevel(), "An unrealized child row reports its 1-based tree depth.");
                Verify.AreEqual(119, itemPeer.GetPositionInSet(), "PositionInSet counts siblings under the same parent.");
                Verify.AreEqual(119, itemPeer.GetSizeOfSet(), "SizeOfSet is the parent's child count.");
                Verify.IsNull(repeater.TryGetElement(target), "Reading Level must not realize the row.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the data-item peer of an unrealized expandable tree row offers ExpandCollapse, reports its state and expands and collapses the row without realizing it first.")]
        public void VerifyUnrealizedTreeRowItemPeerExposesExpandCollapse()
        {
            TreeEmployee root = null;
            var tableView = PlaceTreeTable(() =>
            {
                root = new TreeEmployee { Id = 1, Name = "Root" };
                for (int i = 2; i <= 120; i++)
                {
                    root.Children.Add(new TreeEmployee { Id = i, Name = $"C{i:D3}" });
                }
                root.Children[root.Children.Count - 1].Children.Add(new TreeEmployee { Id = 121, Name = "Leaf" });
                return new[] { root };
            });

            IExpandCollapseProvider provider = null;
            RunOnUIThread.Execute(() =>
            {
                tableView.Height = 200;
                tableView.ExpandRow(root);
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var repeater = GetRowsRepeater(tableView);
                const int target = 119;
                Verify.AreEqual(120, GetProjectedCount(tableView), "Precondition: the root and its 119 children are projected.");
                tableView.Select(target);
                tableView.UpdateLayout();
                Verify.IsNull(repeater.TryGetElement(target), "Precondition: the selected row must not be realized.");

                var selected = RequireSelectionProvider(tableView).GetSelection();
                var itemPeer = new ProviderPeerProbe().ToPeer(selected[0]);
                provider = itemPeer.GetPattern(PatternInterface.ExpandCollapse) as IExpandCollapseProvider;
                Verify.IsNotNull(provider, "An unrealized expandable tree row must offer ExpandCollapse, as its realized row does.");
                Verify.AreEqual(ExpandCollapseState.Collapsed, provider.ExpandCollapseState, "The unrealized row reports its state from the row metadata.");
                provider.Expand();
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(121, GetProjectedCount(tableView), "Expand on the unrealized row's element shows its child.");
                Verify.AreEqual(ExpandCollapseState.Expanded, provider.ExpandCollapseState, "The element reports the new state.");
                provider.Collapse();
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(120, GetProjectedCount(tableView), "Collapse on the element hides the child again.");
                Verify.AreEqual(ExpandCollapseState.Collapsed, provider.ExpandCollapseState, "The element reports the collapsed state.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a cached selected or enumerated offscreen tree item peer raises ExpandCollapseState on itself exactly once per toggle without realizing its row.")]
        [TestProperty("data:Route", "{Selected, Enumerated}")]
        public void VerifyUnrealizedTreeItemPeerRaisesExpandCollapseState()
        {
            var route = ((string)TestContext.DataRow["Route"]).Trim();
            TreeEmployee root = null;
            var tableView = PlaceTreeTable(() =>
            {
                root = new TreeEmployee { Id = 1, Name = "Root" };
                for (var i = 2; i <= 120; i++)
                {
                    root.Children.Add(new TreeEmployee { Id = i, Name = $"C{i:D3}" });
                }
                root.Children[root.Children.Count - 1].Children.Add(new TreeEmployee { Id = 121, Name = "Leaf" });
                return new[] { root };
            });
            RunOnUIThread.Execute(() =>
            {
                tableView.Height = 200;
                tableView.Columns[0].DisplayMemberBinding = new Binding { Path = new PropertyPath("Name") };
                tableView.ExpandRow(root);
            });
            SettleLayout(tableView);

            const int target = 119;
            AutomationPeer itemPeer = null;
            IExpandCollapseProvider provider = null;
            var events = new List<(AutomationPeer Peer, string Property)>();
            EventHandler<object> handler = (sender, args) =>
            {
                var peer = sender as AutomationPeer;
                if (ReferenceEquals(peer, itemPeer))
                {
                    events.Add((peer, args as string));
                }
            };
            try
            {
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(120, GetProjectedCount(tableView), "The root and its 119 children are projected.");
                    var selectedIndex = route == "Selected" ? target : target - 1;
                    tableView.Select(selectedIndex);
                    Verify.AreSame(root.Children[selectedIndex - 1], tableView.SelectedItem, "Selection names the target or its immediate predecessor.");
                    tableView.UpdateLayout();
                });
                RecycleMadeRows(tableView);

                RunOnUIThread.Execute(() =>
                {
                    var repeater = GetRowsRepeater(tableView);
                    Verify.IsNull(repeater.TryGetElement(target), "The target row is offscreen before peer acquisition.");
                    var selected = RequireSelectionProvider(tableView).GetSelection();
                    Verify.AreEqual(1, selected == null ? 0 : selected.Length, "The selected offscreen item supplies a provider.");
                    var rawProvider = selected[0];
                    if (route == "Enumerated")
                    {
                        var container = RequireTablePeer(tableView).GetPattern(PatternInterface.ItemContainer) as IItemContainerProvider;
                        Verify.IsNotNull(container);
                        rawProvider = container.FindItemByProperty(rawProvider, null, null);
                        Verify.IsNotNull(rawProvider, "Enumeration returns the next offscreen item.");
                    }
                    itemPeer = new ProviderPeerProbe().ToPeer(rawProvider);
                    Verify.IsNotNull(itemPeer);
                });
                if (route == "Enumerated")
                {
                    // FindItemByProperty can make a temporary row; keep its peer, then recycle the row before toggling.
                    RecycleMadeRows(tableView);
                }

                RunOnUIThread.Execute(() =>
                {
                    var repeater = GetRowsRepeater(tableView);
                    Verify.IsNull(repeater.TryGetElement(target), "The cached peer's row is unrealized before its properties are read.");
                    Verify.IsTrue(itemPeer.GetName().Contains("C120"), "The cached peer names the expandable target, not its predecessor.");
                    provider = itemPeer.GetPattern(PatternInterface.ExpandCollapse) as IExpandCollapseProvider;
                    Verify.IsNotNull(provider);
                    Verify.AreEqual(ExpandCollapseState.Collapsed, provider.ExpandCollapseState);
                    Verify.IsNull(repeater.TryGetElement(target), "Acquiring and reading the peer does not realize the row.");
                    TableViewTestHooks.SetAutomationListenerForced(true);
                    TableViewTestHooks.RowAutomationPropertyChanged += handler;
                    provider.Expand();
                });
                SettleLayout(tableView);
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(121, GetProjectedCount(tableView), "Expansion projects the child.");
                    Verify.AreEqual(ExpandCollapseState.Expanded, provider.ExpandCollapseState);
                    Verify.AreEqual(1, events.Count, "Expansion raises one event on the cached virtual peer.");
                    if (events.Count == 1)
                    {
                        Verify.AreSame(itemPeer, events[0].Peer, "The event names the virtual item peer itself.");
                        Verify.AreEqual("ExpandCollapseState", events[0].Property);
                    }
                    Verify.IsNull(GetRowsRepeater(tableView).TryGetElement(target), "Expansion and event delivery leave the row unrealized.");
                    events.Clear();
                    provider.Collapse();
                });
                SettleLayout(tableView);
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(120, GetProjectedCount(tableView), "Collapse removes the child.");
                    Verify.AreEqual(ExpandCollapseState.Collapsed, provider.ExpandCollapseState);
                    Verify.AreEqual(1, events.Count, "Collapse raises one event on the cached virtual peer.");
                    if (events.Count == 1)
                    {
                        Verify.AreSame(itemPeer, events[0].Peer);
                        Verify.AreEqual("ExpandCollapseState", events[0].Property);
                    }
                    Verify.IsNull(GetRowsRepeater(tableView).TryGetElement(target), "Collapse and event delivery leave the row unrealized.");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    TableViewTestHooks.RowAutomationPropertyChanged -= handler;
                    TableViewTestHooks.SetAutomationListenerForced(false);
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies expansion lookup work is linear for client-held offscreen tree peers beyond the bounded cache, and only the changing peer raises a state event.")]
        [TestProperty("data:Route", "{Selected, Enumerated}")]
        public void VerifyHeldOffscreenTreePeersUseLinearExpansionLookup()
        {
            var route = ((string)TestContext.DataRow["Route"]).Trim();
            const int changingIndex = 40;
            const int firstRetainedIndex = 120;
            const int unaffectedPeerCount = 80;
            var roots = new List<TreeEmployee>();
            var tableView = PlaceTreeTable(() =>
            {
                for (var index = 0; index < 240; index++)
                {
                    var root = new TreeEmployee { Id = index * 2, Name = $"Root{index:D3}" };
                    root.Children.Add(new TreeEmployee { Id = index * 2 + 1, Name = $"Child{index:D3}" });
                    roots.Add(root);
                }
                return roots;
            });
            RunOnUIThread.Execute(() =>
            {
                tableView.Height = 200;
                tableView.Columns[0].DisplayMemberBinding = new Binding { Path = new PropertyPath("Name") };
            });
            SettleLayout(tableView);

            var retained = new List<(int Index, AutomationPeer Peer, string Name, IExpandCollapseProvider Provider)>();
            RunOnUIThread.Execute(() =>
            {
                var selection = RequireSelectionProvider(tableView);
                var probe = new ProviderPeerProbe();
                var container = RequireTablePeer(tableView).GetPattern(PatternInterface.ItemContainer) as IItemContainerProvider;
                if (route == "Enumerated")
                {
                    Verify.IsNotNull(container);
                }
                foreach (var index in new[] { changingIndex }.Concat(Enumerable.Range(firstRetainedIndex, unaffectedPeerCount)))
                {
                    tableView.Select(route == "Selected" ? index : index - 1);
                    var selected = selection.GetSelection();
                    Verify.AreEqual(1, selected == null ? 0 : selected.Length);
                    var rawProvider = selected[0];
                    if (route == "Enumerated")
                    {
                        // Use the established next-item enumeration path, not property search.
                        rawProvider = container.FindItemByProperty(rawProvider, null, null);
                        Verify.IsNotNull(rawProvider);
                    }
                    var peer = probe.ToPeer(rawProvider);
                    Verify.IsNotNull(peer);
                    Verify.IsFalse(retained.Any(entry => ReferenceEquals(entry.Peer, peer)), "Each client holds a distinct row peer.");
                    var provider = peer.GetPattern(PatternInterface.ExpandCollapse) as IExpandCollapseProvider;
                    Verify.IsNotNull(provider);
                    retained.Add((index, peer, peer.GetName(), provider));
                }
            });
            RecycleMadeRows(tableView);

            var events = new List<(AutomationPeer Peer, string Property)>();
            EventHandler<object> handler = (sender, args) =>
            {
                var peer = sender as AutomationPeer;
                if (retained.Any(entry => ReferenceEquals(entry.Peer, peer)))
                {
                    events.Add((peer, args as string));
                }
            };
            uint lookupBefore = 0;
            double offsetBefore = 0;
            var offscreenPreparations = 0;
            global::Windows.Foundation.TypedEventHandler<ItemsRepeater, ItemsRepeaterElementPreparedEventArgs> preparedHandler = (sender, args) =>
            {
                if (args.Index == changingIndex ||
                    (args.Index >= firstRetainedIndex && args.Index <= firstRetainedIndex + unaffectedPeerCount))
                {
                    offscreenPreparations++;
                }
            };
            try
            {
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(240, GetProjectedCount(tableView), "All roots start collapsed.");
                    Verify.AreEqual(unaffectedPeerCount + 1, retained.Count, "Client retention exceeds the 16-entry enumeration cache.");
                    foreach (var entry in retained)
                    {
                        Verify.IsNull(GetRowsRepeater(tableView).TryGetElement(entry.Index), "Every retained peer is offscreen before the toggle.");
                        Verify.IsTrue(entry.Name.Contains(roots[entry.Index].Name), "The held peer names its own root.");
                        Verify.AreEqual(ExpandCollapseState.Collapsed, entry.Provider.ExpandCollapseState);
                    }
                    offsetBefore = GetBodyScroller(tableView).VerticalOffset;
                    TableViewTestHooks.SetAutomationListenerForced(true);
                    TableViewTestHooks.RowAutomationPropertyChanged += handler;
                    GetRowsRepeater(tableView).ElementPrepared += preparedHandler;
                    lookupBefore = TableViewTestHooks.GetRowItemExpansionLookupCount();
                    retained[0].Provider.Expand();
                });
                SettleLayout(tableView);
                RunOnUIThread.Execute(() =>
                {
                    var projectedRowCount = GetProjectedCount(tableView);
                    Verify.AreEqual(241, projectedRowCount, "Only the near-top root's child was inserted.");
                    var lookupDelta = (long)TableViewTestHooks.GetRowItemExpansionLookupCount() - lookupBefore;
                    var lookupBound = 4L * projectedRowCount + 8L * retained.Count;
                    Verify.IsTrue(lookupDelta > 0, "The toggle exercised the cumulative expansion lookup instrumentation.");
                    Verify.IsTrue(lookupDelta <= lookupBound,
                        $"Capture and delivery must share linear identity lookup work: {lookupDelta} probes, bound {lookupBound}.");
                    Verify.AreEqual(1, events.Count, "Index shifts must not produce state events on unaffected client-held peers.");
                    if (events.Count == 1)
                    {
                        Verify.AreSame(retained[0].Peer, events[0].Peer);
                        Verify.AreEqual("ExpandCollapseState", events[0].Property);
                    }
                    for (var index = 0; index < retained.Count; index++)
                    {
                        var entry = retained[index];
                        Verify.AreEqual(entry.Name, entry.Peer.GetName(), "A client-held peer remains accessible after its index shifts.");
                        Verify.AreEqual(index == 0 ? ExpandCollapseState.Expanded : ExpandCollapseState.Collapsed,
                            entry.Provider.ExpandCollapseState, "Only the changing root expands.");
                        Verify.IsNull(GetRowsRepeater(tableView).TryGetElement(entry.Index + (index == 0 ? 0 : 1)),
                            "Event delivery and peer reads must not realize retained offscreen roots.");
                    }
                    Verify.AreEqual(offsetBefore, GetBodyScroller(tableView).VerticalOffset, "The automation toggle must not scroll.");
                    Verify.AreEqual(0, offscreenPreparations, "The toggle and peer queries must not even temporarily realize retained offscreen roots.");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    TableViewTestHooks.RowAutomationPropertyChanged -= handler;
                    TableViewTestHooks.SetAutomationListenerForced(false);
                    GetRowsRepeater(tableView).ElementPrepared -= preparedHandler;
                });
            }
        }

        private TableView PlaceTreeTable(Func<object> makeSource)
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                EnsureTabularControlsResources();
                tableView = TableViewTreeTestHelpers.CreateTreeTable(makeSource(),
                    TableViewTreeTestHelpers.ChildrenPath);
                LoadContent(tableView);
            });

            SettleLayout(tableView);
            return tableView;
        }

        // The row's ExpandCollapseState as text, or "none" when the pattern is absent.
        private static string TreeRowState(TableView tableView, string name)
        {
            var provider = TableViewTreeTestHelpers.GetRowExpandCollapse(TableViewTreeTestHelpers.FindTreeRow(tableView, name));
            return provider == null ? "none" : provider.ExpandCollapseState.ToString();
        }

        #endregion

        #region Teardown

        [TestMethod]
        [TestProperty("Description", "Verifies a keyboard-focused header cell's peer still answers after its TableView leaves the tree.")]
        public void VerifyFocusedHeaderPeerAnswersAfterTableLeavesTree()
        {
            TableView tableView = null;
            StackPanel host = null;
            FrameworkElement headerCell = null;
            AutomationPeer headerPeer = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateAutomationTable();
                host = new StackPanel();
                host.Children.Add(new Button { Content = "Sink" });
                host.Children.Add(tableView);
                LoadContent(host);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                headerCell = GetHeaderCell(tableView, 1);
                Verify.IsTrue(headerCell.Focus(FocusState.Keyboard), "Precondition: header cell 1 takes keyboard focus.");
                headerPeer = FrameworkElementAutomationPeer.CreatePeerForElement(headerCell);
                Verify.IsNotNull(headerPeer, "Precondition: the header cell has a peer.");
                Verify.AreEqual("Role", headerPeer.GetName(), "Precondition: the live header peer is named by its column.");
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() => host.Children.Remove(tableView));

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Exception error = null;
                try
                {
                    Log.Comment($"Detached header peer name: '{headerPeer.GetName()}'");
                    Verify.AreEqual(AutomationControlType.HeaderItem, headerPeer.GetAutomationControlType(),
                        "A detached header peer must still report its control type.");
                    Log.Comment($"Detached header peer has keyboard focus: {headerPeer.HasKeyboardFocus()}");
                }
                catch (Exception e)
                {
                    error = e;
                }

                Verify.IsTrue(error == null, $"Querying a detached header peer must not throw. Instead: {error?.Message}");
            });
        }

        #endregion
    }

    internal static class TableViewAutomationTestHelpers
    {
        // Three text template columns over distinct properties, so a composed cell name is unambiguous about
        // which column it came from.
        internal static TableView CreateAutomationTable() => CreateAutomationTable(MakeItems());

        internal static TableView CreateAutomationTable(List<Person> items)
            => AddAutomationColumns(CreateTableViewShell(items, 600, 300));

        // The same three columns over a source grouped by Role, so group headers realize.
        internal static TableView CreateGroupedAutomationTable()
        {
            var source = TableViewTreeTestHelpers.MakeShapingView(MakeItems(), "Role");

            return AddAutomationColumns(CreateTableViewShell(source.View, 600, 400));
        }

        private static TableView AddAutomationColumns(TableView tableView)
        {
            tableView.Columns.Add(MakeTextTemplateColumn("Name"));
            tableView.Columns.Add(MakeTextTemplateColumn("Role"));
            tableView.Columns.Add(MakeTextTemplateColumn("Alias", "Name"));

            return tableView;
        }

        // Five rows grouped by Role into a 2-row and a 3-row group, so group-relative set metadata is distinguishable
        // from flat metadata.
        internal static TableView CreateTwoGroupAutomationTable()
        {
            var source = TableViewTreeTestHelpers.MakeShapingView(new List<Person>
            {
                new Person { Name = "Asha", Role = "Designer" },
                new Person { Name = "Bo", Role = "Designer" },
                new Person { Name = "Diego", Role = "Engineer" },
                new Person { Name = "Eli", Role = "Engineer" },
                new Person { Name = "Fay", Role = "Engineer" },
            }, "Role");

            return AddAutomationColumns(CreateTableViewShell(source.View, 600, 500));
        }

        // Every row peer reachable from root, without descending into a row (its children are cells).
        internal static List<TableViewRowAutomationPeer> CollectRowPeers(AutomationPeer root)
        {
            var found = new List<TableViewRowAutomationPeer>();
            var children = root.GetChildren();
            if (children == null)
            {
                return found;
            }

            foreach (var child in children)
            {
                if (child is TableViewRowAutomationPeer rowPeer)
                {
                    found.Add(rowPeer);
                }
                else
                {
                    found.AddRange(CollectRowPeers(child));
                }
            }

            return found;
        }

        internal static TableViewAutomationPeer RequireTablePeer(TableView tableView)
        {
            var peer = FrameworkElementAutomationPeer.CreatePeerForElement(tableView) as TableViewAutomationPeer;
            Verify.IsTrue(peer != null, "A TableView must produce a TableViewAutomationPeer.");
            return peer;
        }

        internal static IGridProvider RequireGridProvider(TableView tableView)
        {
            var provider = RequireTablePeer(tableView).GetPattern(PatternInterface.Grid) as IGridProvider;
            Verify.IsTrue(provider != null, "The TableView peer must advertise IGridProvider.");
            return provider;
        }

        internal static TableViewRowAutomationPeer RequireRowPeer(TableView tableView, int rowIndex)
        {
            var rows = GetRealizedRows(tableView);
            Verify.IsTrue(rows.Count > rowIndex, $"The test needs a realized row at index {rowIndex}; saw {rows.Count} rows.");
            return GetRowPeer(rows[rowIndex]);
        }

        internal static ISelectionItemProvider RequireSelectionItemProvider(TableView tableView, int rowIndex)
        {
            var peer = RequireRowPeer(tableView, rowIndex);
            var provider = peer.GetPattern(PatternInterface.SelectionItem) as ISelectionItemProvider;
            Verify.IsTrue(provider != null, $"Row {rowIndex}'s peer must advertise SelectionItem for this test to drive selection.");
            return provider;
        }

        internal static List<FrameworkElement> GetHeaderCells(TableView tableView)
            => GetHeaderHost(tableView).Children
                .OfType<FrameworkElement>()
                .Where(child => child.Tag is TableViewColumn)
                .ToList();
    }

    // A plain managed header object: CsWinRT gives it IStringable, whose ToString is the type name.
    internal sealed class TitledColumnHeader
    {
        public string Title { get; set; }
    }

    // Exposes PeerFromProvider so a test can reach the peers behind ITableProvider.GetColumnHeaders.
    internal sealed partial class ProviderResolvingTableViewAutomationPeer : TableViewAutomationPeer
    {
        public ProviderResolvingTableViewAutomationPeer(TableView owner) : base(owner)
        {
        }

        public AutomationPeer Resolve(IRawElementProviderSimple provider) => PeerFromProvider(provider);
    }
}
