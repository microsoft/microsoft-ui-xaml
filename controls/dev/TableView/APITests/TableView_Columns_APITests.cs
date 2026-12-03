// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Microsoft.UI.Private.Controls;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Tabular;
using Microsoft.UI.Xaml.Data;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using MUXControlsTestApp.Utilities;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Runtime.InteropServices;
using Windows.Foundation.Collections;
using Windows.Graphics;

using WEX.Logging.Interop;
using WEX.TestExecution;
using WEX.TestExecution.Markup;

using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.TableViewTestHelpers;
using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.TableViewToolTipTestHelpers;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    // Category 3.1 of the TableView test plan: the Columns collection.
    //
    // These tests assert against two structures the control builds from Columns:
    //   - PART_HeaderHost, whose children are TableViewColumnHeader controls, each tagged with its column
    //     (TableView::RebuildHeaders, header.Tag(column)).
    //   - each realized TableViewRow's PART_CellsHost, whose children are Grid cell wrappers,
    //     each tagged with its column (TableViewRow.cpp:762, cellWrapper.Tag(column)).
    // The Tag is the supported way to map a rendered element back to the column that produced it,
    // and it is what the control's own frozen-column and recycling code uses.
    [TestClass]
    public class TableViewColumnsTests : TableViewApiTestBase
    {
        [TestMethod]
        [TestProperty("Description", "Verifies TableView.Columns is observable despite being typed as IVector, and raises VectorChanged.")]
        public void VerifyColumnsCollectionIsObservable()
        {
            RunOnUIThread.Execute(() =>
            {
                var tableView = new TableView();

                // TableView.idl:452 documents that the ABI exposes IVector but the backing vector is
                // observable, because the control relies on VectorChanged for live column updates.
                // If this cast ever stops working, every incremental column update silently becomes a
                // full rebuild or no rebuild at all, so pin it explicitly.
                var observable = tableView.Columns as IObservableVector<TableViewColumn>;
                Verify.IsNotNull(observable, "Columns should be castable to IObservableVector<TableViewColumn>.");

                var changes = new List<(CollectionChange Change, uint Index)>();
                void OnVectorChanged(IObservableVector<TableViewColumn> sender, IVectorChangedEventArgs args)
                    => changes.Add((args.CollectionChange, args.Index));

                observable.VectorChanged += OnVectorChanged;
                try
                {
                    var first = new TableViewTemplateColumn { Header = "Name" };
                    var second = new TableViewTemplateColumn { Header = "Role" };

                    tableView.Columns.Add(first);
                    tableView.Columns.Insert(0, second);
                    tableView.Columns.RemoveAt(0);
                    tableView.Columns.Clear();
                }
                finally
                {
                    observable.VectorChanged -= OnVectorChanged;
                }

                Verify.AreEqual(4, changes.Count, "Add, Insert, RemoveAt, and Clear should each raise exactly one notification.");
                Verify.AreEqual(CollectionChange.ItemInserted, changes[0].Change, "Add should report ItemInserted.");
                Verify.AreEqual(0u, changes[0].Index, "Add to an empty collection should report index 0.");
                Verify.AreEqual(CollectionChange.ItemInserted, changes[1].Change, "Insert should report ItemInserted.");
                Verify.AreEqual(0u, changes[1].Index, "Insert at 0 should report index 0.");
                Verify.AreEqual(CollectionChange.ItemRemoved, changes[2].Change, "RemoveAt should report ItemRemoved.");
                Verify.AreEqual(0u, changes[2].Index, "RemoveAt(0) should report index 0.");
                Verify.AreEqual(CollectionChange.Reset, changes[3].Change, "Clear should report Reset.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies adding a column creates its header and a cell in every realized row.")]
        public void VerifyAddColumnAddsHeaderAndCells()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateLoadedTableView("Name");
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                VerifyHeaderColumns(tableView, tableView.Columns.ToArray(), "before the add");
                VerifyEveryRowMatchesHeaders(tableView, "before the add");

                tableView.Columns.Add(new TableViewTemplateColumn { Header = "Role" });
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(2, tableView.Columns.Count);
                VerifyHeaderColumns(tableView, tableView.Columns.ToArray(), "after the add");
                VerifyEveryRowMatchesHeaders(tableView, "after the add");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies inserting a column places its header and cells at the requested index.")]
        public void VerifyInsertColumnPlacesHeaderAtIndex()
        {
            TableView tableView = null;
            TableViewColumn inserted = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateLoadedTableView("Name", "Role");
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                inserted = new TableViewTemplateColumn { Header = "City" };
                tableView.Columns.Insert(1, inserted);
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                // Order matters, not just membership: an insert that appends would still produce the
                // right set of headers while rendering the table in the wrong order.
                var headerColumns = GetHeaderColumns(tableView);
                Verify.AreEqual(3, headerColumns.Count);
                Verify.AreEqual(inserted, headerColumns[1], "The inserted column's header should be at index 1.");

                VerifyHeaderColumns(tableView, tableView.Columns.ToArray(), "after the insert");
                VerifyEveryRowMatchesHeaders(tableView, "after the insert");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies removing a column removes its header and its cell from every row.")]
        public void VerifyRemoveColumnRemovesHeaderAndCells()
        {
            TableView tableView = null;
            TableViewColumn removed = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateLoadedTableView("Name", "Role", "City");
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                removed = tableView.Columns[1];
                tableView.Columns.RemoveAt(1);
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var headerColumns = GetHeaderColumns(tableView);
                Verify.AreEqual(2, headerColumns.Count);
                Verify.IsFalse(headerColumns.Contains(removed), "The removed column should have no header.");

                foreach (var row in GetRealizedRows(tableView))
                {
                    Verify.IsFalse(GetRowCellColumns(row).Contains(removed), "The removed column should have no cell in any row.");
                }

                VerifyHeaderColumns(tableView, tableView.Columns.ToArray(), "after the remove");
                VerifyEveryRowMatchesHeaders(tableView, "after the remove");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies Columns.Clear removes every header and leaves rows with no cells.")]
        public void VerifyClearColumnsRemovesAllHeaders()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateLoadedTableView("Name", "Role");
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                tableView.Columns.Clear();
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(0, tableView.Columns.Count);
                Verify.AreEqual(0, GetHeaderColumns(tableView).Count, "Clearing Columns should leave no header cells.");

                foreach (var row in GetRealizedRows(tableView))
                {
                    Verify.AreEqual(0, GetRowCellColumns(row).Count, "Clearing Columns should leave every row with no cells.");
                }
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies replacing a column at an index swaps the header and cells at that position only.")]
        public void VerifyReplaceColumnSwapsHeaderAndCells()
        {
            TableView tableView = null;
            TableViewColumn replaced = null;
            TableViewColumn replacement = null;
            TableViewColumn untouched = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateLoadedTableView("Name", "Role");
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                replaced = tableView.Columns[0];
                untouched = tableView.Columns[1];
                replacement = new TableViewTemplateColumn { Header = "City" };

                tableView.Columns[0] = replacement;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var headerColumns = GetHeaderColumns(tableView);
                Verify.AreEqual(2, headerColumns.Count);
                Verify.AreEqual(replacement, headerColumns[0], "The replacement column should own index 0.");
                Verify.AreEqual(untouched, headerColumns[1], "The column at index 1 should be untouched by the replace.");
                Verify.IsFalse(headerColumns.Contains(replaced), "The replaced column should no longer have a header.");

                VerifyEveryRowMatchesHeaders(tableView, "after the replace");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies column edits made before the control loads are reflected on first layout.")]
        public void VerifyColumnsChangedBeforeLoadAppliesOnLoad()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                // Every mutation here happens with no template applied and no visual tree, so the
                // control cannot rebuild incrementally; it must reconcile on first layout instead.
                tableView = CreateTableViewShell(MakeItems(), 500, 300);

                var scratch = new TableViewTemplateColumn { Header = "Scratch" };
                tableView.Columns.Add(scratch);
                tableView.Columns.Add(new TableViewTemplateColumn { Header = "Name" });
                tableView.Columns.Insert(0, new TableViewTemplateColumn { Header = "Role" });
                tableView.Columns.Remove(scratch);

                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(2, tableView.Columns.Count);
                VerifyHeaderColumns(tableView, tableView.Columns.ToArray(), "after loading with pre-load column edits");
                VerifyEveryRowMatchesHeaders(tableView, "after loading with pre-load column edits");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the header host and every row's cells host stay in sync across add, insert, remove, and clear.")]
        public void VerifyHeaderAndRowCellsStayInSyncAfterColumnMutation()
        {
            // Headers and row cells are rebuilt by two independent reactions to the same
            // Columns.VectorChanged: TableView::RebuildHeaders and TableViewRow::OnColumnsVectorChanged.
            // If one path runs and the other does not, the two hosts desynchronize. That is checked
            // structurally here rather than by comparing pixel offsets: both hosts are the same
            // TableViewCellsPanel type and arrange children from column ActualWidth in Columns order,
            // so identical column lists are what alignment actually reduces to.
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateLoadedTableView("Name", "Role");
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() => VerifyEveryRowMatchesHeaders(tableView, "initial"));

            var mutations = new (string Name, Action<TableView> Apply)[]
            {
                ("add", tv => tv.Columns.Add(new TableViewTemplateColumn { Header = "City" })),
                ("insert", tv => tv.Columns.Insert(0, new TableViewTemplateColumn { Header = "Score" })),
                ("remove", tv => tv.Columns.RemoveAt(1)),
                ("replace", tv => tv.Columns[0] = new TableViewTemplateColumn { Header = "Notes" }),
                ("clear", tv => tv.Columns.Clear()),
            };

            foreach (var mutation in mutations)
            {
                var current = mutation;

                RunOnUIThread.Execute(() =>
                {
                    current.Apply(tableView);
                    Content.UpdateLayout();
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    VerifyHeaderColumns(tableView, tableView.Columns.ToArray(), $"after {current.Name}");
                    VerifyEveryRowMatchesHeaders(tableView, $"after {current.Name}");
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the same column instance added twice to one TableView renders twice without corrupting layout.")]
        public void VerifySameColumnInstanceAddedTwiceBehavesPerContract()
        {
            // TableViewColumn::SetOwningTableViewInternal rejects only a re-own by a *different*
            // TableView; re-owning by the same control returns true. So a duplicate entry in one
            // Columns collection is owned, tracked, and rendered like any other entry. This pins that
            // documented-by-code behavior: two headers and two cells per row for one column object.
            TableView tableView = null;
            TableViewColumn shared = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateLoadedTableView("Name");
                shared = tableView.Columns[0];
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                tableView.Columns.Add(shared);
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(2, tableView.Columns.Count, "The same instance should be accepted at two indices.");

                var headerColumns = GetHeaderColumns(tableView);
                Verify.AreEqual(2, headerColumns.Count, "A duplicated column should produce one header per entry.");
                Verify.AreEqual(shared, headerColumns[0]);
                Verify.AreEqual(shared, headerColumns[1]);

                VerifyEveryRowMatchesHeaders(tableView, "after duplicating a column instance");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a focused header keeps focus when the header band is rebuilt.")]
        public void VerifyHeaderFocusSurvivesHeaderRebuild()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateLoadedTableView("Name", "Role", "City");
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(GetHeaderCell(tableView, 1).Focus(FocusState.Keyboard), "Precondition: header 1 takes keyboard focus.");
                tableView.Columns[1].Header = "Renamed";
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyHeaderFocused(tableView, tableView.Columns[1], "after a header rename");
                tableView.CanUserSortColumns = false;
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyHeaderFocused(tableView, tableView.Columns[1], "after CanUserSortColumns = false");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a header rebuild leaves focus where the app moved it while the focused header's Content was being cleared.")]
        public void VerifyHeaderRebuildKeepsAppFocusMoveFromFocusedHeader()
        {
            TableView tableView = null;
            TextBox external = null;
            bool moved = false;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableView(headers: new[] { "Name", "Role", "City" });
                external = new TextBox();
                var host = new StackPanel();
                host.Children.Add(external);
                host.Children.Add(tableView);
                LoadContent(host);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var header = GetHeaderCell(tableView, 1) as ContentControl;
                Verify.IsNotNull(header, "Precondition: the header cell is a ContentControl.");
                Verify.IsTrue(header.Focus(FocusState.Keyboard), "Precondition: header 1 takes keyboard focus.");
                header.RegisterPropertyChangedCallback(ContentControl.ContentProperty, (sender, property) =>
                {
                    if (!moved && ((ContentControl)sender).Content == null)
                    {
                        moved = true;
                        external.Focus(FocusState.Programmatic);
                    }
                });
                tableView.CanUserSortColumns = false;
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(moved, "Precondition: the rebuild cleared the focused header's Content.");
                Verify.IsTrue(ReferenceEquals(external, FocusManager.GetFocusedElement(tableView.XamlRoot)),
                    "The rebuild must not pull focus back from where the app moved it.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a header rebuild leaves focus where the app moved it, out of the table, while the header's focused Button content is being released.")]
        [TestProperty("data:Move", "{ContentCallback, LosingFocusRedirect}")]
        public void VerifyHeaderRebuildKeepsAppFocusMoveFromFocusedHeaderContent()
        {
            var move = ((string)TestContext.DataRow["Move"]).Trim();
            TableView tableView = null;
            TextBox external = null;
            Button headerButton = null;
            bool moved = false;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableView(headers: new[] { "Name", "Role", "City" });
                headerButton = new Button { Content = "Role" };
                tableView.Columns[1].Header = headerButton;
                external = new TextBox();
                var host = new StackPanel();
                host.Children.Add(external);
                host.Children.Add(tableView);
                LoadContent(host);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var header = GetHeaderCell(tableView, 1) as ContentControl;
                Verify.IsNotNull(header, "Precondition: the header cell is a ContentControl.");
                Verify.IsTrue(ReferenceEquals(headerButton, header.Content), "Precondition: the header hosts the app's Button.");
                Verify.IsTrue(headerButton.Focus(FocusState.Keyboard), "Precondition: the header's Button takes keyboard focus.");
                if (move == "ContentCallback")
                {
                    header.RegisterPropertyChangedCallback(ContentControl.ContentProperty, (sender, property) =>
                    {
                        if (!moved && ((ContentControl)sender).Content == null)
                        {
                            moved = external.Focus(FocusState.Programmatic);
                        }
                    });
                }
                else
                {
                    // The app sends focus out of the table when its header content gives it up.
                    headerButton.LosingFocus += (sender, args) =>
                    {
                        if (!moved)
                        {
                            moved = args.TrySetNewFocusedElement(external);
                        }
                    };
                }
                tableView.CanUserSortColumns = false;
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(moved, "Precondition: the app moved focus during the rebuild.");
                var focused = FocusManager.GetFocusedElement(tableView.XamlRoot);
                Log.Comment($"Focused after rebuild: {(focused as FrameworkElement)?.GetType().Name}");
                Verify.IsTrue(ReferenceEquals(external, focused),
                    "The rebuild must not pull focus back from where the app moved it.");
            });
        }
        [TestMethod]
        [TestProperty("Description", "Verifies a focused header keeps focus across the header rebuild a theme change performs.")]
        public void VerifyHeaderFocusSurvivesThemeChange()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateLoadedTableView("Name", "Role", "City");
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(GetHeaderCell(tableView, 1).Focus(FocusState.Keyboard), "Precondition: header 1 takes keyboard focus.");
                // ActualThemeChanged only fires on a real change, so flip away from the current theme.
                tableView.RequestedTheme = tableView.ActualTheme == ElementTheme.Dark ? ElementTheme.Light : ElementTheme.Dark;
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyHeaderFocused(tableView, tableView.Columns[1], "after a theme change");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies hiding the focused column moves focus to the next visible header, or the previous one when it was last.")]
        public void VerifyHidingFocusedColumnMovesFocusToNextVisibleHeader()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateLoadedTableView("Name", "Role", "City");
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(GetHeaderCell(tableView, 1).Focus(FocusState.Keyboard), "Precondition: header 1 takes keyboard focus.");
                tableView.Columns[1].Visibility = Visibility.Collapsed;
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyHeaderFocused(tableView, tableView.Columns[2], "after hiding the focused middle column");

                Verify.IsTrue(GetHeaderCell(tableView, 2).Focus(FocusState.Keyboard), "Precondition: the last header takes keyboard focus.");
                tableView.Columns[2].Visibility = Visibility.Collapsed;
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyHeaderFocused(tableView, tableView.Columns[0], "after hiding the focused last column");
            });
        }

        private static void VerifyHeaderFocused(TableView tableView, TableViewColumn column, string context)
        {
            var focused = FocusManager.GetFocusedElement(tableView.XamlRoot) as FrameworkElement;
            Verify.IsNotNull(focused, $"Focus must stay in the header band {context}.");
            Verify.IsTrue(ReferenceEquals(GetHeaderHost(tableView), VisualTreeHelper.GetParent(focused)),
                $"The focused element must be a header cell {context}, not {focused.GetType().Name}.");
            Verify.IsTrue(ReferenceEquals(column, focused.Tag), $"The header of the expected column must hold focus {context}.");
        }


        // Builds a TableView with the given text template column headers, loads it, and lays it out.
        private TableView CreateLoadedTableView(params string[] headers)
        {
            var tableView = CreateTableView(headers: headers);
            LoadContent(tableView);
            return tableView;
        }
    }

    // Category 3.2 of the TableView test plan: column ownership.
    [TestClass]
    public class TableViewColumnOwnershipTests : TableViewApiTestBase
    {
        [TestMethod]
        [TestProperty("Description", "Verifies a column instance removed from Columns can be added back and renders again.")]
        public void VerifyRemovedColumnCanBeReAdded()
        {
            TableView tableView = null;
            TableViewColumn column = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableView(headers: new[] { "Name", "Role" });
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                column = tableView.Columns[0];
                tableView.Columns.RemoveAt(0);
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(1, GetHeaderColumns(tableView).Count, "The removed column should be gone before it is re-added.");

                // The same instance goes back in. Ownership was released on removal and has to be
                // re-acquired here, which is the part that can regress.
                tableView.Columns.Insert(0, column);
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var headerColumns = GetHeaderColumns(tableView);
                Verify.AreEqual(2, headerColumns.Count, "Re-adding the column should restore its header.");
                Verify.AreEqual(column, headerColumns[0], "The re-added column should own index 0 again.");
                VerifyEveryRowMatchesHeaders(tableView, "after re-adding a removed column");
            });
        }
    }

    // Categories 3.3 and 3.4 of the TableView test plan: header content and header visibility.
    //
    // Header content is read back from the ContentPresenter inside each header cell, which is where
    // RebuildHeaders puts Header, HeaderTemplate, and HeaderTemplateSelector.
    [TestClass]
    public class TableViewHeaderTests : TableViewApiTestBase
    {
        [TestMethod]
        [TestProperty("Description", "Verifies string, non-string, and null Header values all render a header cell.")]
        public void VerifyHeaderRendersStringObjectAndNull()
        {
            // Merged from three checklist items that differed only in the value assigned to Header.
            var objectHeader = new Person { Name = "Boxed", Role = "Header" };
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableView(headers: new string[0]);
                tableView.Columns.Add(new TableViewTemplateColumn { Header = "Name" });
                tableView.Columns.Add(new TableViewTemplateColumn { Header = objectHeader });
                tableView.Columns.Add(new TableViewTemplateColumn { Header = null });

                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(3, GetHeaderColumns(tableView).Count, "Every column should get a header cell, including the null-header one.");

                Verify.AreEqual("Name", GetRenderedHeaderText(tableView, 0), "A string Header should be presented verbatim.");
                Verify.AreEqual(objectHeader, GetHeaderPresenter(tableView, 1).Content, "A non-string Header should be presented as the object itself, not stringified.");
                Verify.IsNull(GetHeaderPresenter(tableView, 2).Content, "A null Header should present null rather than a placeholder.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies changing Header on a loaded column updates the rendered header.")]
        public void VerifyHeaderChangeAfterLoadUpdatesLive()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableView(headers: new[] { "Name", "Role" });
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Name", GetRenderedHeaderText(tableView, 0));

                tableView.Columns[0].Header = "Renamed";
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Renamed", GetRenderedHeaderText(tableView, 0),
                    "Changing Header after load should update the rendered header.");
                Verify.AreEqual("Role", GetRenderedHeaderText(tableView, 1),
                    "The other column's header should be untouched.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies HeaderTemplate is applied to the header content presenter.")]
        public void VerifyHeaderTemplateApplies()
        {
            TableView tableView = null;
            DataTemplate template = null;

            RunOnUIThread.Execute(() =>
            {
                template = CreateTextTemplate("Templated");
                tableView = CreateTableView(headers: new[] { "Name" });
                tableView.Columns[0].HeaderTemplate = template;

                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var presenter = GetHeaderPresenter(tableView, 0);
                Verify.AreEqual(template, presenter.ContentTemplate, "HeaderTemplate should be applied to the header presenter.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies HeaderTemplateSelector is applied to the header content presenter.")]
        public void VerifyHeaderTemplateSelectorApplies()
        {
            TableView tableView = null;
            TestHeaderTemplateSelector selector = null;

            RunOnUIThread.Execute(() =>
            {
                selector = new TestHeaderTemplateSelector { Template = CreateTextTemplate("Selected") };
                tableView = CreateTableView(headers: new[] { "Name" });
                tableView.Columns[0].HeaderTemplateSelector = selector;

                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var presenter = GetHeaderPresenter(tableView, 0);
                Verify.AreEqual(selector, presenter.ContentTemplateSelector, "HeaderTemplateSelector should be applied to the header presenter.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies HeaderTemplateSelector wins over HeaderTemplate when both are set, per TableView.idl.")]
        public void VerifyHeaderTemplateSelectorTakesPrecedenceOverHeaderTemplate()
        {
            // TableView.idl:178 states "Optional header template; HeaderTemplateSelector takes
            // precedence." That is the OPPOSITE of the ContentControl convention, where
            // ContentTemplate wins over ContentTemplateSelector. The deviation is deliberate and is
            // pinned here because it is exactly the kind of thing that gets "fixed" by accident.
            TableView tableView = null;
            TestHeaderTemplateSelector selector = null;

            RunOnUIThread.Execute(() =>
            {
                selector = new TestHeaderTemplateSelector { Template = CreateTextTemplate("Selected") };

                tableView = CreateTableView(headers: new[] { "Name" });
                tableView.Columns[0].HeaderTemplate = CreateTextTemplate("Templated");
                tableView.Columns[0].HeaderTemplateSelector = selector;

                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var presenter = GetHeaderPresenter(tableView, 0);
                Verify.AreEqual(selector, presenter.ContentTemplateSelector, "The selector should be applied when both are set.");
                Verify.IsNull(presenter.ContentTemplate, "HeaderTemplate must not be applied when a selector is present.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a header Style's ContentTemplate or ContentTemplateSelector renders a plain string Header, a selector returning no template keeps the trimming TextBlock, and the column's templates still win.")]
        [TestProperty("data:Setter", "{ContentTemplate, ContentTemplateSelector, NullSelector}")]
        public void VerifyHeaderStyleContentTemplateAppliesToStringHeader()
        {
            var setter = ((string)TestContext.DataRow["Setter"]).Trim();
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                var template = CreateTextTemplate("Styled");
                var style = new Style(typeof(TableViewColumnHeader));
                style.Setters.Add(setter == "ContentTemplate"
                    ? new Setter(ContentControl.ContentTemplateProperty, template)
                    : new Setter(ContentControl.ContentTemplateSelectorProperty,
                        new TestHeaderTemplateSelector { Template = setter == "NullSelector" ? null : template }));

                tableView = CreateTableView(headers: new[] { "Name", "Role", "City" });
                tableView.ColumnHeaderStyle = style;
                tableView.Columns[1].HeaderTemplate = CreateTextTemplate("Column");
                tableView.Columns[2].HeaderTemplateSelector = new TestHeaderTemplateSelector { Template = CreateTextTemplate("Selected") };

                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var header = (ContentControl)GetHeaderCell(tableView, 0);
                if (setter == "NullSelector")
                {
                    var block = header.Content as TextBlock;
                    Verify.IsNotNull(block, "A selector returning no template must keep the header's own TextBlock.");
                    Verify.AreEqual(TextTrimming.CharacterEllipsis, block.TextTrimming, "The header text must still ellipsize.");
                }
                else
                {
                    Verify.AreEqual("Name", header.Content as string, $"{setter}: the string Header must reach the style's template as data.");
                    Verify.IsTrue(FindVisualChildrenByType<TextBlock>(header).Any(t => t.Text == "Styled"),
                        $"{setter}: the header Style's template must render the string Header.");
                }
                Verify.IsTrue(FindVisualChildrenByType<TextBlock>(GetHeaderCell(tableView, 1)).Any(t => t.Text == "Column"),
                    $"{setter}: the column's HeaderTemplate must win over the header Style's.");
                Verify.IsTrue(FindVisualChildrenByType<TextBlock>(GetHeaderCell(tableView, 2)).Any(t => t.Text == "Selected"),
                    $"{setter}: the column's HeaderTemplateSelector must win over the header Style's.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a header Style's selector is asked once, with the string Header and a header container tagged with its column; its template is applied, and a null or throwing result keeps the trimming TextBlock.")]
        [TestProperty("data:Result", "{Template, Null, Throw}")]
        public void VerifyHeaderStyleSelectorProbeFallsBackToTrimmingText()
        {
            var result = ((string)TestContext.DataRow["Result"]).Trim();
            TableView tableView = null;
            RecordingHeaderTemplateSelector selector = null;

            RunOnUIThread.Execute(() =>
            {
                selector = new RecordingHeaderTemplateSelector { Throw = result == "Throw", Template = result == "Template" ? CreateTextTemplate("Styled") : null };
                var style = new Style(typeof(TableViewColumnHeader));
                style.Setters.Add(new Setter(ContentControl.ContentTemplateSelectorProperty, selector));
                tableView = CreateTableView(headers: new[] { "Name" });
                tableView.ColumnHeaderStyle = style;
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Log.Comment("Selector calls: " + string.Join("; ", selector.Calls.Select(call => $"{call.Item?.GetType().Name ?? "null"}:{call.Item}")));
                Verify.AreEqual(1, selector.Calls.Count, $"{result}: the selector must be asked exactly once.");
                Verify.AreEqual("Name", selector.Calls[0].Item as string, "The selector must be asked about the string Header.");
                var container = selector.Calls[0].Container as TableViewColumnHeader;
                Verify.IsNotNull(container, "The selector must receive the header as its container.");
                Verify.IsTrue(ReferenceEquals(tableView.Columns[0], container.Tag), "The container must already be tagged with its column.");

                var header = (ContentControl)GetHeaderCell(tableView, 0);
                if (result == "Template")
                {
                    Verify.AreEqual("Name", header.Content as string, "The string Header must reach the selected template as data.");
                    Verify.IsTrue(FindVisualChildrenByType<TextBlock>(header).Any(t => t.Text == "Styled"), "The selected template must render.");
                    return;
                }
                var block = header.Content as TextBlock;
                Verify.IsNotNull(block, $"{result}: the header must keep its own TextBlock.");
                Verify.AreEqual(TextTrimming.CharacterEllipsis, block.TextTrimming, "The header text must still ellipsize.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a header Style's ContentTemplate and ContentTemplateSelector follow WinUI setter precedence: the last setter in a Style wins, a derived Style wins over BasedOn, and a winning {x:Null} keeps the trimming TextBlock.")]
        [TestProperty("data:Setters", "{NullSelectorLast, NullTemplateLast, DerivedNullSelector, SelectorLast}")]
        public void VerifyHeaderStyleContentSettersUseLastMatch()
        {
            var setters = ((string)TestContext.DataRow["Setters"]).Trim();
            TableView tableView = null;
            RecordingHeaderTemplateSelector selector = null;

            RunOnUIThread.Execute(() =>
            {
                selector = new RecordingHeaderTemplateSelector { Template = CreateTextTemplate("Styled") };
                var style = new Style(typeof(TableViewColumnHeader));
                switch (setters)
                {
                    case "NullSelectorLast":
                        style.Setters.Add(new Setter(ContentControl.ContentTemplateSelectorProperty, selector));
                        style.Setters.Add(NullSetter("ContentTemplateSelector"));
                        break;
                    case "NullTemplateLast":
                        style.Setters.Add(new Setter(ContentControl.ContentTemplateProperty, CreateTextTemplate("Styled")));
                        style.Setters.Add(NullSetter("ContentTemplate"));
                        break;
                    case "DerivedNullSelector":
                        var basedOn = new Style(typeof(TableViewColumnHeader));
                        basedOn.Setters.Add(new Setter(ContentControl.ContentTemplateSelectorProperty, selector));
                        style.BasedOn = basedOn;
                        style.Setters.Add(NullSetter("ContentTemplateSelector"));
                        break;
                    case "SelectorLast":
                        style.Setters.Add(NullSetter("ContentTemplateSelector"));
                        style.Setters.Add(new Setter(ContentControl.ContentTemplateSelectorProperty, selector));
                        break;
                }
                tableView = CreateTableView(headers: new[] { "Name" });
                tableView.ColumnHeaderStyle = style;
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var header = (ContentControl)GetHeaderCell(tableView, 0);
                if (setters == "SelectorLast")
                {
                    Verify.AreEqual(1, selector.Calls.Count, "The last selector setter must be asked once.");
                    Verify.IsTrue(FindVisualChildrenByType<TextBlock>(header).Any(t => t.Text == "Styled"), "The last selector's template must render.");
                    return;
                }
                Verify.AreEqual(0, selector.Calls.Count, $"{setters}: a selector a later setter replaced must not be asked.");
                var block = header.Content as TextBlock;
                Verify.IsNotNull(block, $"{setters}: a winning null setter must keep the header's own TextBlock.");
                Verify.AreEqual((TextTrimming?)TextTrimming.CharacterEllipsis, block?.TextTrimming, "The header text must still ellipsize.");
            });
        }

        // A {x:Null} setter as XAML builds it.
        private static Setter NullSetter(string property)
        {
            var style = (Style)XamlReader.Load(
                "<Style xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' TargetType='ContentControl'>" +
                $"<Setter Property='{property}' Value='{{x:Null}}'/></Style>");
            var setter = (Setter)style.Setters[0];
            style.Setters.RemoveAt(0);
            return setter;
        }

        [TestMethod]
        [TestProperty("Description", "Verifies replacing HeaderTemplate on a loaded column rebuilds the header.")]
        public void VerifyHeaderTemplateChangeAfterLoadUpdatesLive()
        {
            TableView tableView = null;
            DataTemplate replacement = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableView(headers: new[] { "Name" });
                tableView.Columns[0].HeaderTemplate = CreateTextTemplate("First");

                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                replacement = CreateTextTemplate("Second");
                tableView.Columns[0].HeaderTemplate = replacement;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(replacement, GetHeaderPresenter(tableView, 0).ContentTemplate,
                    "Replacing HeaderTemplate after load should rebuild the header with the new template.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies replacing HeaderTemplateSelector on a loaded column rebuilds the header.")]
        public void VerifyHeaderTemplateSelectorChangeAfterLoadUpdatesLive()
        {
            // Kept separate from the HeaderTemplate test above: these are different property-changed
            // callbacks, so a regression can plausibly break one and not the other.
            TableView tableView = null;
            TestHeaderTemplateSelector replacement = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableView(headers: new[] { "Name" });
                tableView.Columns[0].HeaderTemplateSelector = new TestHeaderTemplateSelector { Template = CreateTextTemplate("First") };

                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                replacement = new TestHeaderTemplateSelector { Template = CreateTextTemplate("Second") };
                tableView.Columns[0].HeaderTemplateSelector = replacement;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(replacement, GetHeaderPresenter(tableView, 0).ContentTemplateSelector,
                    "Replacing HeaderTemplateSelector after load should rebuild the header and re-run selection.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies HeadersVisibility.Column renders a visible header row with non-zero height.")]
        public void VerifyHeadersVisibilityColumnShowsHeaderRow()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableView(headers: new[] { "Name", "Role" });
                Verify.AreEqual(TableViewHeadersVisibility.Column, tableView.HeadersVisibility, "Column is the documented default.");

                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var headerRow = GetHeaderRow(tableView);
                Verify.AreEqual(Visibility.Visible, headerRow.Visibility);
                Verify.IsGreaterThan(headerRow.ActualHeight, 0.0, "A visible header row should take up height.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies HeadersVisibility.None collapses the header row and reclaims its height.")]
        public void VerifyHeadersVisibilityNoneCollapsesHeaderRow()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableView(headers: new[] { "Name", "Role" });
                tableView.HeadersVisibility = TableViewHeadersVisibility.None;

                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var headerRow = GetHeaderRow(tableView);

                // Collapsed rather than Hidden is the whole point of the value: the band must not
                // reserve space behind the rows.
                Verify.AreEqual(Visibility.Collapsed, headerRow.Visibility);
                Verify.AreEqual(0.0, headerRow.ActualHeight, "A collapsed header row must contribute no height.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies toggling HeadersVisibility on a loaded control updates the header row both ways.")]
        public void VerifyHeadersVisibilityChangeAfterLoadUpdatesLive()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableView(headers: new[] { "Name", "Role" });
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                tableView.HeadersVisibility = TableViewHeadersVisibility.None;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(Visibility.Collapsed, GetHeaderRow(tableView).Visibility, "Switching to None should collapse the header row.");

                tableView.HeadersVisibility = TableViewHeadersVisibility.Column;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var headerRow = GetHeaderRow(tableView);
                Verify.AreEqual(Visibility.Visible, headerRow.Visibility, "Switching back to Column should show the header row.");
                Verify.IsGreaterThan(headerRow.ActualHeight, 0.0, "The restored header row should take up height again.");
            });
        }

        private static FrameworkElement GetHeaderRow(TableView tableView)
        {
            var headerRow = tableView.FindVisualChildByName("PART_HeaderRow");
            Verify.IsNotNull(headerRow, "PART_HeaderRow should exist once the template has applied.");
            return headerRow;
        }

        private static string GetRenderedHeaderText(TableView tableView, int index)
        {
            var textBlock = GetHeaderPresenter(tableView, index).Content as TextBlock;
            Verify.IsNotNull(textBlock, $"String header {index} should render through a TextBlock.");
            return textBlock.Text;
        }

        private sealed class TestHeaderTemplateSelector : DataTemplateSelector
        {
            public DataTemplate Template { get; set; }

            protected override DataTemplate SelectTemplateCore(object item) => Template;

            protected override DataTemplate SelectTemplateCore(object item, DependencyObject container) => Template;
        }

        private sealed class RecordingHeaderTemplateSelector : DataTemplateSelector
        {
            public bool Throw { get; set; }

            public DataTemplate Template { get; set; }

            public List<(object Item, DependencyObject Container)> Calls { get; } = new List<(object, DependencyObject)>();

            protected override DataTemplate SelectTemplateCore(object item) => SelectTemplateCore(item, null);

            protected override DataTemplate SelectTemplateCore(object item, DependencyObject container)
            {
                Calls.Add((item, container));
                if (Throw)
                {
                    throw new InvalidOperationException("Header selector fault");
                }
                return Template;
            }
        }
    }

    // Category 3.5 of the TableView test plan: column visibility.
    [TestClass]
    public class TableViewColumnVisibilityTests : TableViewApiTestBase
    {
        [TestMethod]
        [TestProperty("Description", "Verifies a collapsed column contributes no width to the header or to rows.")]
        public void VerifyCollapsedColumnRemovesCellsFromLayout()
        {
            TableView tableView = null;
            double headerHostWidthBefore = 0.0;
            double collapsedColumnWidth = 0.0;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableView(headers: new[] { "Name", "Role", "City" });
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsGreaterThan(GetHeaderCellWidth(tableView, 1), 0.0, "The column should occupy width before it is collapsed.");

                headerHostWidthBefore = GetHeaderHost(tableView).ActualWidth;
                collapsedColumnWidth = tableView.Columns[1].ActualWidth;

                tableView.Columns[1].Visibility = Visibility.Collapsed;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                VerifyCellTakesNoWidth(GetHeaderHost(tableView), 1, headerHostWidthBefore, collapsedColumnWidth, "header");

                foreach (var row in GetRealizedRows(tableView))
                {
                    // Every row's cells host is the same TableViewCellsPanel type as the header host, so
                    // the collapsed column has to drop out of its track the same way. The row's own
                    // pre-collapse width is not recorded because a row is arranged to the same total as
                    // the header; comparing against the header's total keeps one source of truth.
                    VerifyCellTakesNoWidth(GetCellsHost(row), 1, headerHostWidthBefore, collapsedColumnWidth, "row");
                }

                Verify.AreEqual(3, tableView.Columns.Count, "Collapsing must not remove the column from Columns.");
                Verify.IsGreaterThan(GetHeaderCellWidth(tableView, 2), 0.0, "The following column should still occupy width.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a collapsed column keeps its authored state while hidden.")]
        public void VerifyCollapsedColumnPreservesColumnState()
        {
            TableView tableView = null;
            TableViewColumn column = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableView(headers: new[] { "Name", "Role" });
                tableView.Columns[1].Width = new GridLength(180.0, GridUnitType.Pixel);
                tableView.Columns[1].MinWidth = 40.0;

                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                column = tableView.Columns[1];
                column.Visibility = Visibility.Collapsed;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                // Collapsing must be a presentation change, not a disguised remove: the authored
                // intent has to survive so showing the column again restores the user's sizing.
                Verify.AreEqual(new GridLength(180.0, GridUnitType.Pixel), column.Width, "Authored Width should survive collapse.");
                Verify.AreEqual(40.0, column.MinWidth, "MinWidth should survive collapse.");
                Verify.AreEqual("Role", column.Header as string, "Header should survive collapse.");
                Verify.AreEqual(column, tableView.Columns[1], "The column should stay at its index while collapsed.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies restoring Visibility brings a collapsed column's header and cells back.")]
        public void VerifyRestoringColumnVisibilityRestoresCells()
        {
            // Kept separate from the collapse test: hide and show are different transitions and a
            // regression can break only one of them.
            TableView tableView = null;
            double widthBeforeCollapse = 0.0;
            double headerHostWidthBefore = 0.0;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableView(headers: new[] { "Name", "Role", "City" });
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                widthBeforeCollapse = GetHeaderCellWidth(tableView, 1);
                headerHostWidthBefore = GetHeaderHost(tableView).ActualWidth;

                tableView.Columns[1].Visibility = Visibility.Collapsed;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                VerifyCellTakesNoWidth(GetHeaderHost(tableView), 1, headerHostWidthBefore, widthBeforeCollapse, "header");

                tableView.Columns[1].Visibility = Visibility.Visible;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(widthBeforeCollapse, GetHeaderCellWidth(tableView, 1),
                    "Restoring Visibility should restore the column's previous width.");
                Verify.AreEqual(headerHostWidthBefore, GetHeaderHost(tableView).ActualWidth,
                    "Restoring Visibility should give the header host its full width back.");

                foreach (var row in GetRealizedRows(tableView))
                {
                    Verify.IsGreaterThan(GetCellWidth(row, 1), 0.0, "Restored cells should occupy width again.");
                }

                VerifyEveryRowMatchesHeaders(tableView, "after restoring column visibility");
            });
        }

        // A collapsed column is asserted through the panel's arranged total and its neighbour's offset,
        // never through the collapsed element's own ActualWidth.
        //
        // ActualWidth is RenderSize, and XAML does not run a layout pass on a Collapsed element, so the
        // element keeps the width it last rendered at forever. Reading it reports the pre-collapse width
        // and looks like the control reserved a blank track, which it does not: TableViewCellsPanel
        // measures a non-visible column's cell at zero width (TableViewCellsPanel.cpp:156) and arranges
        // it at w = 0, accumulating only visible widths into the total it returns
        // (TableViewCellsPanel.cpp:264-272). Those two effects are what this checks.
        private static void VerifyCellTakesNoWidth(Panel host, int index, double hostWidthBefore, double columnWidth, string context)
        {
            var cell = (FrameworkElement)host.Children[index];

            Verify.AreEqual(Visibility.Collapsed, cell.Visibility,
                $"A collapsed column's {context} cell should itself be collapsed.");
            Verify.AreEqual(0.0, cell.DesiredSize.Width,
                $"A collapsed column's {context} cell must desire no width.");

            Verify.AreEqual(hostWidthBefore - columnWidth, host.ActualWidth,
                $"The {context} host must give back exactly the collapsed column's width.");

            var next = (FrameworkElement)host.Children[index + 1];
            Verify.AreEqual(cell.ActualOffset.X, next.ActualOffset.X,
                $"The following {context} cell must close up into the collapsed column's slot, leaving no gap.");
        }

        private static double GetHeaderCellWidth(TableView tableView, int index)
            => ((FrameworkElement)GetHeaderHost(tableView).Children[index]).ActualWidth;

        private static double GetCellWidth(TableViewRow row, int index)
            => ((FrameworkElement)GetCellsHost(row).Children[index]).ActualWidth;
    }

    // Category 3.6 of the TableView test plan: the cell element factory and custom columns.
    //
    // TableView.idl:198-201 states the contract these tests pin: the element returned by
    // GenerateElementCore "must bind reactively to its inherited DataContext (the row data item) and
    // must not set a local DataContext: rows are recycled and their DataContext is updated in place
    // ... baking it in as static content (or a local DataContext) will show stale data after
    // recycle."
    [TestClass]
    public class TableViewCellFactoryTests : TableViewApiTestBase
    {
        [TestMethod]
        [TestProperty("Description", "Verifies built-in columns do not set a local DataContext on generated cells.")]
        public void VerifyGenerateElementDoesNotSetLocalDataContext()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableView(headers: new[] { "Name" });
                tableView.Columns.Add(new TableViewTemplateColumn { Header = "Template", CellTemplate = CreateTextTemplate("Cell") });
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var row = GetProjectedRow(tableView, 0);
                var textElement = (FrameworkElement)GetCellContent(GetRowCell(row, 0));
                var templateElement = (FrameworkElement)GetCellContent(GetRowCell(row, 1));

                // The IDL imposes this rule on third-party columns; the built-ins are its reference
                // implementation and must follow it too.
                Verify.AreEqual(DependencyProperty.UnsetValue, textElement.ReadLocalValue(FrameworkElement.DataContextProperty),
                    "A text template cell must not carry a local DataContext.");
                Verify.AreEqual(DependencyProperty.UnsetValue, templateElement.ReadLocalValue(FrameworkElement.DataContextProperty),
                    "A template cell must not carry a local DataContext.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a realized TableViewTemplateColumn cell carries CellTemplate rather than falling back to text.")]
        public void VerifyTemplateColumnGenerateElementUsesCellTemplate()
        {
            TableView tableView = null;
            DataTemplate cellTemplate = null;

            RunOnUIThread.Execute(() =>
            {
                cellTemplate = CreateTextTemplate("FromTemplate");
                tableView = CreateTableView(headers: new string[0]);
                tableView.Columns.Add(new TableViewTemplateColumn { Header = "Template", CellTemplate = cellTemplate });
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var element = GetCellContent(GetRowCell(GetProjectedRow(tableView, 0), 0));
                Verify.IsNotNull(element, "A template column should produce a cell element.");

                var presenter = element as ContentPresenter;
                Verify.IsNotNull(presenter, "A template column should produce a ContentPresenter.");
                Verify.AreEqual(cellTemplate, presenter.ContentTemplate,
                    "The presenter should carry the column's CellTemplate.");
                Verify.IsNull(element as TextBlock,
                    "A template column must not fall back to a plain text cell when CellTemplate is set.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies realizing a row for a null data item does not throw out of cell generation.")]
        public void VerifyGenerateElementWithNullDataItemDoesNotCrash()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                // Null items are legal in a List<T> of reference types, so this has to survive.
                var items = new List<Person> { new Person { Name = "Asha", Role = "Designer" }, null };
                tableView = CreateTableView(items, headers: new[] { "Name" });
                tableView.Columns.Add(new TableViewTemplateColumn { Header = "Template", CellTemplate = CreateTextTemplate("Cell") });
                tableView.Columns.Add(new ProbeColumn { Header = "Probe" });
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(2, GetProjectedCount(tableView), "Both items, including the null one, must be projected.");
                Verify.IsNotNull(GetProjectedRow(tableView, 1), "The null item's row must realize.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a C#-derived column's GenerateElementCore override is invoked for realized cells.")]
        public void VerifyCustomColumnGenerateElementCoreIsCalled()
        {
            TableView tableView = null;
            ProbeColumn probe = null;

            RunOnUIThread.Execute(() =>
            {
                probe = new ProbeColumn { Header = "Probe" };
                tableView = CreateTableView(headers: new[] { "Name" });
                tableView.Columns.Add(probe);

                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var rowCount = GetRealizedRows(tableView).Count;
                Verify.IsGreaterThan(rowCount, 0, "At least one row should be realized.");
                Verify.IsGreaterThanOrEqual(probe.GenerateCount, rowCount,
                    "GenerateElementCore should be invoked at least once per realized row.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a derived column's GenerateElementCore supplies a distinct element for every realized cell.")]
        public void VerifyCustomColumnGeneratesAnElementPerRealizedCell()
        {
            TableView tableView = null;
            PrefixColumn column = null;

            RunOnUIThread.Execute(() =>
            {
                column = new PrefixColumn { Header = "P" };
                tableView = CreateTableView(headers: new[] { "Name" });
                tableView.Columns.Add(column);
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var cells = GetRealizedRows(tableView).Select(row => GetCellContent(GetRowCell(row, 1))).ToList();
                Verify.IsGreaterThan(cells.Count, 1, "Precondition: several rows are realized.");
                Verify.IsTrue(cells.All(cell => cell is TextBlock), "Every realized cell must host the element GenerateElementCore returned.");
                Verify.AreEqual(cells.Count, cells.Distinct().Count(), "No two realized cells may share an element.");
                Verify.IsGreaterThanOrEqual(column.GenerateCount, cells.Count, "GenerateElementCore must run at least once per realized cell.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies NotifyCellContentChanged from a derived column regenerates its realized cells and re-sizes an Auto width.")]
        public void VerifyNotifyCellContentChangedRegeneratesCells()
        {
            TableView tableView = null;
            PrefixColumn column = null;
            int generatedBefore = 0;
            double widthBefore = 0.0;

            RunOnUIThread.Execute(() =>
            {
                column = new PrefixColumn { Header = "P", Width = GridLength.Auto };
                tableView = CreateTableView(headers: new[] { "Name" });
                tableView.Columns.Add(column);
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                generatedBefore = column.GenerateCount;
                widthBefore = column.ActualWidth;
                column.Prefix = new string('W', 30);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var rows = GetRealizedRows(tableView);
                Verify.IsGreaterThan(rows.Count, 0, "At least one row should be realized.");
                Verify.IsGreaterThanOrEqual(column.GenerateCount - generatedBefore, rows.Count, "Every realized cell of the column must be regenerated.");
                foreach (var row in rows)
                {
                    Verify.AreEqual(column.Prefix, (GetCellContent(GetRowCell(row, 1)) as TextBlock)?.Text, "Every realized cell must show the new content.");
                }

                Verify.IsGreaterThan(column.ActualWidth, widthBefore, "An Auto column must re-measure to the regenerated content.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies NotifyCellContentChanged on a removed column regenerates its cells when it is re-inserted in the same turn.")]
        public void VerifyNotifyCellContentChangedWhileDetachedAppliesOnReinsert()
        {
            TableView tableView = null;
            PrefixColumn column = null;
            double widthBefore = 0.0;

            RunOnUIThread.Execute(() =>
            {
                column = new PrefixColumn { Header = "P", Width = GridLength.Auto };
                tableView = CreateTableView(headers: new[] { "Name" });
                tableView.Columns.Add(column);
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                widthBefore = column.ActualWidth;
                tableView.Columns.RemoveAt(1);
                column.Prefix = new string('W', 30);
                tableView.Columns.Insert(1, column);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var rows = GetRealizedRows(tableView);
                Verify.IsGreaterThan(rows.Count, 0, "At least one row should be realized.");
                foreach (var row in rows)
                {
                    Verify.AreEqual(column.Prefix, (GetCellContent(GetRowCell(row, 1)) as TextBlock)?.Text, "Every realized cell must show the new content.");
                }

                Verify.IsGreaterThan(column.ActualWidth, widthBefore, "An Auto column must re-measure to the regenerated content.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies NotifyCellContentChanged on a removed column regenerates its cells when it is re-inserted into an unloaded table.")]
        public void VerifyNotifyCellContentChangedWhileDetachedAppliesOnReinsertIntoUnloadedTable()
        {
            TableView tableView = null;
            PrefixColumn column = null;
            StackPanel host = null;

            RunOnUIThread.Execute(() =>
            {
                column = new PrefixColumn { Header = "P", Width = GridLength.Auto };
                tableView = CreateTableView(headers: new[] { "Name" });
                tableView.Columns.Add(column);
                host = new StackPanel();
                host.Children.Add(tableView);
                LoadContent(host);
            });

            SettleLayout(tableView);
            RunOnUIThread.Execute(() => host.Children.Remove(tableView));
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                tableView.Columns.RemoveAt(1);
                column.Prefix = new string('W', 30);
                tableView.Columns.Insert(1, column);
                host.Children.Add(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var rows = GetRealizedRows(tableView);
                Verify.IsGreaterThan(rows.Count, 0, "At least one row should be realized.");
                foreach (var row in rows)
                {
                    Verify.AreEqual(column.Prefix, (GetCellContent(GetRowCell(row, 1)) as TextBlock)?.Text, "Every realized cell must show the new content.");
                }
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a GenerateElementCore throw from a posted cell regeneration does not escape to the dispatcher, and a later change still regenerates the column.")]
        public void VerifyThrowingPostedCellRegenerationIsContained()
        {
            TableView tableView = null;
            FailingContentColumn column = null;
            int unhandled = 0;
            Microsoft.UI.Xaml.UnhandledExceptionEventHandler onUnhandled = (s, e) => { unhandled++; e.Handled = true; };

            RunOnUIThread.Execute(() =>
            {
                column = new FailingContentColumn { Header = "F" };
                tableView = CreateTableView(headers: new[] { "Name" });
                tableView.Columns.Add(column);
                Application.Current.UnhandledException += onUnhandled;
                LoadContent(tableView);
            });

            try
            {
                SettleLayout(tableView);
                RunOnUIThread.Execute(() => column.Change("B", fail: true));
                SettleLayout(tableView);

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsGreaterThan(column.Failures, 0, "Precondition: the posted regeneration must reach the throwing GenerateElementCore.");
                    Verify.AreEqual(0, unhandled, "A throw from a posted regeneration must not escape to the dispatcher.");
                    column.Change("C", fail: false);
                });
                SettleLayout(tableView);

                RunOnUIThread.Execute(() =>
                {
                    VerifyColumnShows(tableView, 1, "C", "after a change that follows the failed regeneration");
                    Verify.AreEqual(0, unhandled, "No exception may escape.");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() => Application.Current.UnhandledException -= onUnhandled);
            }
        }

        private static void VerifyColumnShows(TableView tableView, int cellIndex, string text, string context)
        {
            var rows = GetRealizedRows(tableView);
            Verify.IsGreaterThan(rows.Count, 0, $"At least one row should be realized ({context}).");
            foreach (var row in rows)
            {
                Verify.AreEqual(text, (GetCellContent(GetRowCell(row, cellIndex)) as TextBlock)?.Text, $"Every realized cell must show the new content ({context}).");
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a column re-added with a pending change to a table outside the live tree regenerates its retained cells once, after the Columns change is tracked, not inside it.")]
        public void VerifyPendingChangeReaddedOffTreeRegeneratesOnceAfterColumnsChange()
        {
            TableView tableView = null;
            ProbeContentColumn column = null;
            StackPanel host = null;
            int rowCount = 0;
            int before = 0;

            LoadOffTreeProbeTable(out tableView, out column, out host);
            RunOnUIThread.Execute(() =>
            {
                rowCount = GetRealizedRows(tableView).Count;
                Verify.IsGreaterThan(rowCount, 0, "Precondition: the unloaded table keeps its realized rows.");
                tableView.Columns.RemoveAt(1);
                column.Change("B");
                before = column.GenerateCount;
                tableView.Columns.Insert(1, column);
                Verify.AreEqual(before, column.GenerateCount, "No cell may be regenerated inside the Columns change.");
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(rowCount, column.GenerateCount - before, "Every retained cell of the column must be regenerated exactly once.");
                VerifyColumnShows(tableView, 1, "B", "in the unloaded table");
                host.Children.Add(tableView);
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => VerifyColumnShows(tableView, 1, "B", "once the table is back in the tree"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a GenerateElementCore that changes Columns while a re-added column's pending change regenerates leaves the column tracking consistent.")]
        public void VerifyColumnsChangeFromReaddedColumnRegenerationKeepsTracking()
        {
            TableView tableView = null;
            ProbeContentColumn column = null;
            StackPanel host = null;
            TableViewColumn extra = null;

            LoadOffTreeProbeTable(out tableView, out column, out host);
            RunOnUIThread.Execute(() =>
            {
                extra = MakeTextTemplateColumn("Extra");
                tableView.Columns.RemoveAt(1);
                column.Change("B");
                column.OnGenerate = () =>
                {
                    column.OnGenerate = null;
                    tableView.Columns.Insert(0, extra);
                };
                tableView.Columns.Insert(1, column);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(column.OnGenerate, "Precondition: the regeneration ran the app's Columns change.");
                host.Children.Add(tableView);
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(3, tableView.Columns.Count);
                VerifyHeaderColumns(tableView, tableView.Columns.ToList(), "after the Columns change from GenerateElementCore");
                VerifyEveryRowMatchesHeaders(tableView, "after the Columns change from GenerateElementCore");
                VerifyColumnShows(tableView, 2, "B", "after the Columns change from GenerateElementCore");
                // A misordered tracking list would detach another column here.
                tableView.Columns.RemoveAt(2);
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyHeaderColumns(tableView, tableView.Columns.ToList(), "after removing the re-added column");
                VerifyEveryRowMatchesHeaders(tableView, "after removing the re-added column");
            });
        }

        // A loaded table with a probe column, then taken out of the tree with its realized rows kept.
        private void LoadOffTreeProbeTable(out TableView tableView, out ProbeContentColumn column, out StackPanel host)
        {
            TableView table = null;
            ProbeContentColumn probe = null;
            StackPanel panel = null;
            RunOnUIThread.Execute(() =>
            {
                probe = new ProbeContentColumn { Header = "P" };
                table = CreateTableView(headers: new[] { "Name" });
                table.Columns.Add(probe);
                panel = new StackPanel();
                panel.Children.Add(table);
                LoadContent(panel);
            });
            SettleLayout(table);
            RunOnUIThread.Execute(() => panel.Children.Remove(table));
            IdleSynchronizer.Wait();
            tableView = table;
            column = probe;
            host = panel;
        }

        [TestMethod]
        [TestProperty("Description", "Verifies NotifyCellContentChanged called while only a cell's content is being measured is deferred: no cell is regenerated inside layout, and repeated calls collapse to one regeneration afterwards.")]
        public void VerifyNotifyCellContentChangedDuringMeasureIsDeferred()
        {
            VerifyNotifyCellContentChangedDuringLayoutIsDeferred(arrange: false);
        }

        [TestMethod]
        [TestProperty("Description", "Verifies NotifyCellContentChanged called while only a cell's content is being arranged is deferred: no cell is regenerated inside layout, and repeated calls collapse to one regeneration afterwards.")]
        public void VerifyNotifyCellContentChangedDuringArrangeIsDeferred()
        {
            VerifyNotifyCellContentChangedDuringLayoutIsDeferred(arrange: true);
        }

        private void VerifyNotifyCellContentChangedDuringLayoutIsDeferred(bool arrange)
        {
            TableView tableView = null;
            LayoutNotifyingColumn column = null;
            int generatedBefore = 0;
            int realizedRows = 0;

            RunOnUIThread.Execute(() =>
            {
                column = new LayoutNotifyingColumn { Header = "L", Width = new GridLength(120) };
                tableView = CreateTableView(headers: new[] { "Name" });
                tableView.Columns.Add(column);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var rows = GetRealizedRows(tableView);
                realizedRows = rows.Count;
                Verify.IsGreaterThan(realizedRows, 0, "At least one row should be realized.");
                generatedBefore = column.GenerateCount;

                // Only the cell content is dirtied, so layout reaches it without any TableView override.
                var content = (FrameworkElement)GetCellContent(GetRowCell(rows[0], 1));
                if (arrange)
                {
                    column.NotifyOnNextArrange = true;
                    content.InvalidateArrange();
                }
                else
                {
                    column.NotifyOnNextMeasure = true;
                    content.InvalidateMeasure();
                }
                tableView.UpdateLayout();

                Verify.IsFalse(column.NotifyOnNextMeasure || column.NotifyOnNextArrange, "Precondition: the cell's layout must have run and notified.");
                Verify.AreEqual(0, column.GenerationsDuringNotify, "NotifyCellContentChanged during layout must not regenerate cells re-entrantly.");
                Verify.AreEqual(generatedBefore, column.GenerateCount, "The regeneration must wait until layout has finished.");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(realizedRows, GetRealizedRows(tableView).Count, "Precondition: the realized rows must not change.");
                Verify.AreEqual(realizedRows, column.GenerateCount - generatedBefore, "The deferred calls must regenerate each realized cell exactly once.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the element a custom column returns is what appears in the row's cell.")]
        public void VerifyCustomColumnElementRendersInCell()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableView(headers: new[] { "Name" });
                tableView.Columns.Add(new ProbeColumn { Header = "Probe" });

                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var rows = GetRealizedRows(tableView);
                Verify.IsGreaterThan(rows.Count, 0, "At least one row should be realized.");

                foreach (var row in rows)
                {
                    var probeCells = FindVisualChildrenByType<TextBlock>(row)
                        .Where(t => t.Name == ProbeColumn.CellName)
                        .ToList();

                    Verify.AreEqual(1, probeCells.Count, "Each row should host exactly one element from the custom column.");
                }
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies custom cells bound to the inherited DataContext show the new row's data after recycling.")]
        public void VerifyCustomColumnElementUpdatesOnRecycle()
        {
            // This is the contract from TableView.idl:198-201. The failure mode it guards is silent
            // and data-corrupting: cells keep showing a previous row's values after a scroll.
            TableView tableView = null;
            ScrollViewer scroller = null;

            RunOnUIThread.Execute(() =>
            {
                var items = Enumerable.Range(0, 200)
                    .Select(i => new Person { Name = $"Person {i:D3}", Role = $"Role {i:D3}" })
                    .ToList();

                tableView = CreateTableViewShell(items, 500, 300);
                tableView.Columns.Add(new ProbeColumn { Header = "Probe" });

                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                VerifyProbeCellsMatchRowData(tableView, "before scrolling");

                scroller = GetBodyScroller(tableView);

                // Far enough that every row realized above has been recycled.
                scroller.ChangeView(null, 2000.0, null, true);
            });

            // A second layout pass and wait. ChangeView returns before the repeater has finished
            // re-assigning DataContext to the containers it recycles, and a row sampled in that window
            // is parented but not yet bound. Without this settle the test reads a transient state and
            // reports it as a product bug.
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsGreaterThan(scroller.VerticalOffset, 0.0, "The body should have actually scrolled.");
                VerifyProbeCellsMatchRowData(tableView, "after scrolling");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a base TableViewColumn with DisplayMemberBinding renders a read-only text cell that tracks property changes and recycled rows.")]
        public void VerifyDisplayMemberBindingRendersTextCell()
        {
            TableView tableView = null;
            List<NotifyingPerson> items = null;

            RunOnUIThread.Execute(() =>
            {
                items = Enumerable.Range(0, 200)
                    .Select(i => new NotifyingPerson { Name = $"Person {i:D3}", Role = $"Role {i:D3}" })
                    .ToList();
                tableView = CreateTableViewShell(items, 500, 300);
                tableView.Columns.Add(new TableViewColumn { Header = "Name", DisplayMemberBinding = new Binding { Path = new PropertyPath("Name") } });
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var cell = GetRowCell(GetProjectedRow(tableView, 0), 0);
                var text = GetCellContent(cell) as TextBlock;
                Verify.IsNotNull(text, "The cell content must be the generated TextBlock itself.");
                Verify.AreEqual("Person 000", text.Text, "The cell must show the bound value.");
                Verify.AreEqual(TextTrimming.CharacterEllipsis, text.TextTrimming, "Text cells trim with an ellipsis.");
                Verify.AreEqual(VerticalAlignment.Center, text.VerticalAlignment, "Text cells are vertically centered.");
                VerifyNoLocalDataContextOnCell(text);

                items[0].Name = "Renamed";
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Renamed", GetCellText(tableView, 0, 0), "The cell must track the item's change notification.");
                GetBodyScroller(tableView).ChangeView(null, 2000.0, null, true);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsGreaterThan(GetBodyScroller(tableView).VerticalOffset, 0.0, "The body should have actually scrolled.");
                foreach (var row in GetRealizedRows(tableView))
                {
                    if (row.DataContext is NotifyingPerson person)
                    {
                        Verify.AreEqual(person.Name, GetCellText(GetRowCell(row, 0)), "A recycled row must show its own item.");
                    }
                }
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies DisplayMemberBinding wins over a template column's CellTemplate (WPF GridViewColumn precedence), and CellTemplate applies once it is cleared.")]
        public void VerifyTemplateColumnDisplayMemberBindingPrecedence()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableViewShell(MakeItems(), 500, 300);
                var both = MakeTemplateColumn("Both", MakeTextCellTemplate("Role"));
                both.DisplayMemberBinding = new Binding { Path = new PropertyPath("Name") };
                tableView.Columns.Add(both);
                tableView.Columns.Add(new TableViewTemplateColumn { Header = "Text", DisplayMemberBinding = new Binding { Path = new PropertyPath("Name") } });
                tableView.Columns.Add(new TableViewTemplateColumn { Header = "Neither" });
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var row = GetProjectedRow(tableView, 0);
                Verify.IsTrue(GetCellContent(GetRowCell(row, 0)) is TextBlock, "DisplayMemberBinding must win when both are set.");
                Verify.AreEqual("Asha", GetCellText(GetRowCell(row, 0)), "DisplayMemberBinding's value, not the template's, must show.");
                Verify.IsTrue(GetCellContent(GetRowCell(row, 1)) is TextBlock, "Without a CellTemplate, DisplayMemberBinding must render text.");
                Verify.AreEqual("Asha", GetCellText(GetRowCell(row, 1)), "The text cell must show the bound value.");
                var empty = GetCellContent(GetRowCell(row, 2)) as ContentPresenter;
                Verify.IsNotNull(empty, "With neither set, the cell keeps the empty presenter.");
                Verify.IsNull(empty.Content, "The empty presenter must not render the item's string form.");

                // Clearing DisplayMemberBinding hands the cell back to the template.
                tableView.Columns[0].DisplayMemberBinding = null;
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var cell = GetRowCell(GetProjectedRow(tableView, 0), 0);
                Verify.IsTrue(GetCellContent(cell) is ContentPresenter, "Clearing DisplayMemberBinding must fall back to CellTemplate.");
                Verify.AreEqual("Designer", GetCellText(cell), "The fallback must show the template's value.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies changing DisplayMemberBinding at runtime regenerates realized cells, and clearing it leaves them empty.")]
        public void VerifyDisplayMemberBindingChangeUpdatesRealizedCells()
        {
            TableView tableView = null;
            TableViewColumn column = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableViewShell(MakeItems(), 500, 300);
                column = new TableViewColumn { Header = "Value", DisplayMemberBinding = new Binding { Path = new PropertyPath("Name") } };
                tableView.Columns.Add(column);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Asha", GetCellText(tableView, 0, 0), "Precondition: the cell shows Name.");
                column.DisplayMemberBinding = new Binding { Path = new PropertyPath("Role") };
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                for (int i = 0; i < 3; i++)
                {
                    Verify.AreEqual(MakeItems()[i].Role, GetCellText(tableView, i, 0), $"Row {i} must show the new binding's value.");
                }
                column.DisplayMemberBinding = null;
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(GetCellContent(GetRowCell(GetProjectedRow(tableView, 0), 0)), "Clearing DisplayMemberBinding must leave a base column's cell empty.");
            });
        }

        private static void VerifyNoLocalDataContextOnCell(FrameworkElement element)
            => Verify.AreEqual(DependencyProperty.UnsetValue, element.ReadLocalValue(FrameworkElement.DataContextProperty),
                "The text cell must inherit its DataContext so recycled rows update.");

        // Every realized row's custom cell must show that row's current data item.
        private static void VerifyProbeCellsMatchRowData(TableView tableView, string context)
        {
            var rows = GetRealizedRows(tableView);
            Verify.IsGreaterThan(rows.Count, 0, $"At least one row should be realized ({context}).");

            foreach (var row in rows)
            {
                var item = row.DataContext as Person;
                if (item == null)
                {
                    // Report and move on rather than dereferencing. TAEF's Verify logs and continues, so
                    // falling through to item.Name raises a NullReferenceException that crosses the WinRT
                    // boundary as 0xC000027B - a test-host crash with no managed stack, which hides the
                    // assertion that actually failed and looks like a product assert.
                    Verify.Fail($"A realized row should carry its data item as DataContext ({context}).");
                    continue;
                }

                var cell = FindVisualChildrenByType<TextBlock>(row).FirstOrDefault(t => t.Name == ProbeColumn.CellName);
                if (cell == null)
                {
                    Verify.Fail($"The custom column's cell should be present ({context}).");
                    continue;
                }

                Verify.AreEqual(item.Name, cell.Text, $"The cell should show its own row's data ({context}).");
            }
        }
    }

    // A derived column that calls NotifyCellContentChanged (twice) from inside one cell's measure or arrange.
    internal sealed partial class LayoutNotifyingColumn : TableViewColumn
    {
        private bool _notifying;

        public bool NotifyOnNextMeasure { get; set; }

        public bool NotifyOnNextArrange { get; set; }

        public int GenerateCount { get; private set; }

        public int GenerationsDuringNotify { get; private set; }

        protected override FrameworkElement GenerateElementCore(object dataItem)
        {
            GenerateCount++;
            if (_notifying)
            {
                GenerationsDuringNotify++;
            }
            return new MeasureHookGrid(this) { Children = { new TextBlock { Text = "L" } } };
        }

        internal void OnCellMeasure()
        {
            if (!NotifyOnNextMeasure)
            {
                return;
            }
            NotifyOnNextMeasure = false;
            NotifyTwice();
        }

        internal void OnCellArrange()
        {
            if (!NotifyOnNextArrange)
            {
                return;
            }
            NotifyOnNextArrange = false;
            NotifyTwice();
        }

        private void NotifyTwice()
        {
            _notifying = true;
            NotifyCellContentChanged();
            NotifyCellContentChanged();
            _notifying = false;
        }
    }

    internal sealed partial class MeasureHookGrid : Grid
    {
        private readonly LayoutNotifyingColumn _column;

        public MeasureHookGrid(LayoutNotifyingColumn column) { _column = column; }

        protected override global::Windows.Foundation.Size MeasureOverride(global::Windows.Foundation.Size availableSize)
        {
            _column.OnCellMeasure();
            return base.MeasureOverride(availableSize);
        }

        protected override global::Windows.Foundation.Size ArrangeOverride(global::Windows.Foundation.Size finalSize)
        {
            _column.OnCellArrange();
            return base.ArrangeOverride(finalSize);
        }
    }

    // A derived column that counts generations and can run app code from GenerateElementCore.
    internal sealed partial class ProbeContentColumn : TableViewColumn
    {
        private string _text = "A";

        public int GenerateCount { get; private set; }

        internal Action OnGenerate;

        public void Change(string text)
        {
            _text = text;
            NotifyCellContentChanged();
        }

        protected override FrameworkElement GenerateElementCore(object dataItem)
        {
            GenerateCount++;
            OnGenerate?.Invoke();
            return new TextBlock { Text = _text };
        }
    }

    // A derived column whose GenerateElementCore throws while the last change asked it to.
    internal sealed partial class FailingContentColumn : TableViewColumn
    {
        private string _text = "A";
        private bool _fail;

        public int Failures { get; private set; }

        public void Change(string text, bool fail)
        {
            _text = text;
            _fail = fail;
            NotifyCellContentChanged();
        }

        protected override FrameworkElement GenerateElementCore(object dataItem)
        {
            if (_fail)
            {
                Failures++;
                throw new InvalidOperationException("GenerateElementCore fault");
            }
            return new TextBlock { Text = _text };
        }
    }

    // A derived column whose cell content depends on column state, so changing it needs NotifyCellContentChanged.
    internal sealed partial class PrefixColumn : TableViewColumn
    {
        private string _prefix = "A";

        public int GenerateCount { get; private set; }

        public string Prefix
        {
            get => _prefix;
            set
            {
                _prefix = value;
                NotifyCellContentChanged();
            }
        }

        protected override FrameworkElement GenerateElementCore(object dataItem)
        {
            GenerateCount++;
            return new TextBlock { Text = _prefix };
        }
    }

    // User column reorder: CanUserReorderColumns, ColumnReordered and the Ctrl+Shift+Left/Right chord. The product reads
    // the chord's modifiers from the keyboard state and the drag from the header row's manipulation, so the tests in this
    // file inject real input and skip where it cannot reach the test window; TableView_ColumnReorder_APITests.cs drives
    // the drag through TableViewTestHooks instead.
    [TestClass]
    public partial class TableViewColumnReorderTests : TableViewApiTestBase
    {
        [TestMethod]
        [TestProperty("Description", "Verifies reorder is opt-in, header tab stops are unchanged while it is off, and a header with somewhere to move becomes actionable.")]
        public void VerifyReorderDefaultsAndHeaderTabStops()
        {
            TableView tableView = null;
            string baseline = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableView(headers: new[] { "Name", "Role", "City" }, width: 600);
                tableView.CanUserSortColumns = false;
                tableView.CanUserResizeColumns = false;
                tableView.Columns[2].HeaderContextFlyout = new MenuFlyout();
                Verify.IsFalse(tableView.CanUserReorderColumns, "CanUserReorderColumns must default to false.");
                Verify.IsNotNull(TableView.CanUserReorderColumnsProperty);
                LoadContent(tableView);
            });

            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                baseline = HeaderTabStops(tableView);
                Verify.AreEqual("False,False,True", baseline, "Precondition: only the header with a context menu is actionable.");
                Verify.AreEqual(DependencyProperty.UnsetValue, GetHeaderHost(tableView).ReadLocalValue(UIElement.ManipulationModeProperty));
                tableView.CanUserReorderColumns = true;
            });

            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("True,True,True", HeaderTabStops(tableView), "Every header that can move is actionable.");
                Verify.AreEqual(ManipulationModes.System | ManipulationModes.TranslateX, GetHeaderHost(tableView).ManipulationMode,
                    "The header row takes horizontal manipulations and leaves vertical pans to the system.");
                var moveText = TableViewLocalizationTestHelpers.TryResolve(TableViewLocalizationTestHelpers.RequireTableViewResourceMap(), "TableViewColumnMoveHelpText");
                Verify.IsFalse(string.IsNullOrEmpty(moveText), "TableViewColumnMoveHelpText must resolve.");
                Verify.AreEqual(moveText, FrameworkElementAutomationPeer.CreatePeerForElement(GetHeaderCell(tableView, 0)).GetHelpText(),
                    "A movable header's help text is the move keys.");
                tableView.CanUserReorderColumns = false;
            });

            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(baseline, HeaderTabStops(tableView), "Turning reorder off must restore the original tab stops.");
                Verify.AreEqual(DependencyProperty.UnsetValue, GetHeaderHost(tableView).ReadLocalValue(UIElement.ManipulationModeProperty),
                    "Turning reorder off must restore the header row's ManipulationMode.");
                var moveText = TableViewLocalizationTestHelpers.TryResolve(TableViewLocalizationTestHelpers.RequireTableViewResourceMap(), "TableViewColumnMoveHelpText");
                Verify.IsFalse(FrameworkElementAutomationPeer.CreatePeerForElement(GetHeaderCell(tableView, 0)).GetHelpText().Contains(moveText),
                    "Without reorder the help text does not mention the move keys.");
                tableView.CanUserReorderColumns = true;
                tableView.Columns[1].Visibility = Visibility.Collapsed;
                tableView.Columns[2].Visibility = Visibility.Collapsed;
            });

            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(((Control)GetHeaderCell(tableView, 0)).IsTabStop, "A header with nowhere to move stays inactive.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies Ctrl+Shift+Right/Left moves the focused header's column one position, raises ColumnReordered with Columns indexes after the move, keeps focus on the moved header, and does nothing when reorder is off.")]
        public void VerifyCtrlShiftArrowMovesFocusedHeader()
        {
            TableView tableView = null;
            TableViewColumn name = null;
            var events = new List<string>();

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateReorderTable("Name", "Role", "City");
                name = tableView.Columns[0];
                tableView.ColumnReordered += (s, e) => events.Add($"{e.Column.Header}:{e.OldIndex}->{e.NewIndex}:{s.Columns.IndexOf(e.Column)}");
                LoadContent(tableView);
            });

            if (!InputReachesTable(tableView))
            {
                return;
            }
            if (!FocusHeader(tableView, 0))
            {
                return;
            }
            ReorderInput.Send(right: true);
            RunOnUIThread.Execute(() =>
            {
                VerifyOrder(tableView, "Role,Name,City", "after Ctrl+Shift+Right");
                Verify.AreEqual("Name:0->1:1", string.Join("|", events), "ColumnReordered must follow the move, with Columns indexes.");
                VerifyHeaderFocused(tableView, name, "after the move");
                VerifyEveryRowMatchesHeaders(tableView, "after the move");
            });

            ReorderInput.Send(right: true);
            ReorderInput.Send(right: true);
            ReorderInput.Send(right: false);
            RunOnUIThread.Execute(() =>
            {
                VerifyOrder(tableView, "Role,Name,City", "after two presses (the last at the end) and one back");
                Verify.AreEqual(3, events.Count, "A press at the end moves nothing and raises nothing.");
                VerifyHeaderFocused(tableView, name, "after the presses");
                tableView.CanUserReorderColumns = false;
                tableView.CanUserSortColumns = true;
            });

            if (!FocusHeader(tableView, 1))
            {
                return;
            }
            ReorderInput.Send(right: true);
            RunOnUIThread.Execute(() =>
            {
                VerifyOrder(tableView, "Role,Name,City", "with CanUserReorderColumns=false");
                Verify.AreEqual(3, events.Count);
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a click on a header focuses that header, so Ctrl+Shift+Right then moves the clicked column and not the first one.")]
        public void VerifyChordMovesClickedHeader()
        {
            TableView tableView = null;
            TableViewColumn role = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateReorderTable("Name", "Role", "City");
                tableView.CanUserSortColumns = true;
                role = tableView.Columns[1];
                LoadContent(tableView);
            });

            if (!InputReachesTable(tableView))
            {
                return;
            }
            ReorderInput.MoveTo(HeaderPoint(tableView, 1, 0.5));
            ReorderInput.LeftDown();
            ReorderInput.LeftUp();
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                VerifyHeaderFocused(tableView, role, "after a click on it");
                Verify.AreEqual(FocusState.Pointer, ((Control)FocusManager.GetFocusedElement(tableView.XamlRoot)).FocusState, "A click focuses the header by pointer.");
            });

            if (!KeysReachTable(tableView, 1, focusHeader: false))
            {
                return;
            }
            ReorderInput.Send(right: true);
            RunOnUIThread.Execute(() =>
            {
                VerifyOrder(tableView, "Name,City,Role", "after a click on Role and Ctrl+Shift+Right");
                VerifyHeaderFocused(tableView, role, "after the move");
            });
        }
        [TestMethod]
        [TestProperty("Description", "Verifies the chord keeps a column on its side of the frozen boundary and frozen columns reorder among themselves.")]
        public void VerifyChordRespectsFrozenBoundary()
        {
            RunChordSteps(new[] { "Name", "Role", "City", "Team" }, tableView =>
                {
                    tableView.Columns[0].FrozenEdge = TableViewFrozenEdge.Leading;
                    tableView.Columns[1].FrozenEdge = TableViewFrozenEdge.Leading;
                },
                (2, false, "Name,Role,City,Team"),
                (1, true, "Name,Role,City,Team"),
                (-1, false, "Role,Name,City,Team"),
                (3, false, "Role,Name,Team,City"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies collapsed columns keep their place and are skipped: a move lands past the next visible column.")]
        public void VerifyChordSkipsCollapsedColumns()
        {
            RunChordSteps(new[] { "Name", "Hidden", "Role", "City" }, tableView => tableView.Columns[1].Visibility = Visibility.Collapsed,
                (0, true, "Hidden,Role,Name,City"),
                (-1, false, "Hidden,Name,Role,City"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the chord follows reading order under FlowDirection=RightToLeft.")]
        public void VerifyChordMirrorsUnderRightToLeft()
        {
            RunChordSteps(new[] { "Name", "Role", "City" }, tableView => tableView.FlowDirection = FlowDirection.RightToLeft,
                (0, false, "Role,Name,City"),
                (-1, true, "Name,Role,City"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a moved column keeps its sort direction and the row order, raises no Sorting, and that Pixel, Auto and Star widths, including a locked Star column's resize hold, are unchanged.")]
        public void VerifySortAndWidthsFollowReorderedColumn()
        {
            TableView tableView = null;
            TableViewColumn role = null;
            double[] widths = null;
            List<object> rowsBefore = null;
            int sorting = 0;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateReorderTable("Name", "Role", "City");
                tableView.CanUserSortColumns = true;
                tableView.CanUserResizeColumns = true;
                tableView.Columns[0].Width = new GridLength(1, GridUnitType.Star);
                tableView.Columns[0].CanUserResize = false;
                tableView.Columns[1].Width = GridLength.Auto;
                tableView.Columns[2].Width = new GridLength(90);
                role = tableView.Columns[1];
                LoadContent(tableView);
            });

            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(tableView.SortByColumn(role, SortDirection.Ascending), "Precondition: Role sorts.");
                // Resizing next to the locked Star column makes it hold its width.
                var gripper = RequireGripper(tableView, 2);
                gripper.BeginDrag();
                gripper.TryDrag(40.0);
                gripper.EndDrag(false);
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                widths = tableView.Columns.Select(c => c.ActualWidth).ToArray();
                rowsBefore = GetProjectedItems(tableView);
                tableView.Sorting += (s, e) => sorting++;
            });

            if (!InputReachesTable(tableView))
            {
                return;
            }
            if (!FocusHeader(tableView, 1))
            {
                return;
            }
            ReorderInput.Send(right: false);
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyOrder(tableView, "Role,Name,City", "after the move");
                Verify.AreEqual(SortDirection.Ascending, role.SortDirection, "The sort must follow the moved column.");
                Verify.AreEqual(0, sorting, "A reorder must not raise Sorting.");
                Verify.IsTrue(rowsBefore.SequenceEqual(GetProjectedItems(tableView)), "The row order must not change.");
                var byHeader = new[] { "Name", "Role", "City" }.Select(h => tableView.Columns.First(c => (string)c.Header == h).ActualWidth).ToArray();
                for (int i = 0; i < widths.Length; i++)
                {
                    Verify.AreEqual(widths[i], byHeader[i], $"Column {i} must keep its ActualWidth.");
                }
                Verify.AreEqual(GridUnitType.Auto, role.Width.GridUnitType, "A reorder must not rewrite Width.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a throwing ColumnReordered handler leaves the move applied and a later move still works.")]
        public void VerifyThrowingColumnReorderedHandlerKeepsMove()
        {
            TableView tableView = null;
            Microsoft.UI.Xaml.UnhandledExceptionEventHandler onUnhandled = (s, e) => e.Handled = true;
            RunOnUIThread.Execute(() =>
            {
                tableView = CreateReorderTable("Name", "Role", "City");
                tableView.ColumnReordered += (s, e) => throw new InvalidOperationException("ColumnReordered fault");
                Application.Current.UnhandledException += onUnhandled;
                LoadContent(tableView);
            });

            try
            {
                if (!InputReachesTable(tableView))
                {
                    return;
                }
                if (!FocusHeader(tableView, 0))
                {
                    return;
                }
                ReorderInput.Send(right: true);
                ReorderInput.Send(right: true);
                RunOnUIThread.Execute(() =>
                {
                    VerifyOrder(tableView, "Role,City,Name", "after two moves whose ColumnReordered handler threw");
                    VerifyHeaderFocused(tableView, tableView.Columns[2], "after the faults");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() => Application.Current.UnhandledException -= onUnhandled);
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies in LTR and RTL that the dragged header follows the pointer above the header it enters, which slides over, and that a drop or any cancel puts every header back.")]
        public void VerifyDragPreviewCommitAndCancel()
        {
            foreach (var flowDirection in new[] { FlowDirection.LeftToRight, FlowDirection.RightToLeft })
            {
                Log.Comment($"FlowDirection {flowDirection}.");
                TableView tableView = null;
                int reordered = 0;

                RunOnUIThread.Execute(() =>
                {
                    tableView = CreateReorderTable("Name", "Role", "City");
                    tableView.FlowDirection = flowDirection;
                    tableView.ColumnReordered += (s, e) => reordered++;
                    LoadContent(tableView);
                });

                SettleLayout(tableView);
                if (!InputReachesTable(tableView))
                {
                    return;
                }
                DragHeader(tableView, onDrag: () =>
                {
                    var name = GetHeaderCell(tableView, 0);
                    var role = GetHeaderCell(tableView, 1);
                    var city = GetHeaderCell(tableView, 2);
                    // Pressed at Name's middle, dragged to 1/4 of Role, short of its middle: entering Role is enough.
                    var travel = (name.ActualWidth * 0.5) + (role.ActualWidth * 0.25);
                    Log.Comment($"Translations: Name {name.Translation.X}, Role {role.Translation.X}, City {city.Translation.X}; pointer travel {travel}.");
                    Verify.IsLessThan(Math.Abs(role.Translation.X + name.ActualWidth), 0.5, "Role slides into Name's slot by Name's width as soon as the pointer enters it.");
                    Verify.AreEqual(0f, city.Translation.X, "City, which Name has not passed, stays.");
                    Verify.IsLessThan(Math.Abs(name.Translation.X - travel), 6.0, "Name follows the pointer, keeping the grab offset.");
                    Verify.AreEqual(0f, name.Translation.Y, "The drag is horizontal only.");
                    Verify.AreEqual(2, Canvas.GetZIndex(name), "The dragged header paints above the others.");
                    Verify.AreEqual("Pressed", CurrentState(name, "CommonStates"), "The dragged header stays Pressed under the header row's capture.");
                });
                RunOnUIThread.Execute(() =>
                {
                    VerifyOrder(tableView, "Role,Name,City", "after the drop");
                    Verify.AreEqual(1, reordered);
                    Verify.IsFalse(PreviewShown(tableView), "After the drop every header is back at Translation 0.");
                });
                var cancels = new (string name, Action action)[]
                {
                    ("Esc", () => ReorderInput.SendChord(ReorderInput.VkEscape)),
                    ("a Columns change", () => RunOnUIThread.Execute(() => tableView.Columns.Add(MakeTextTemplateColumn("Team", bound: false)))),
                    ("losing capture", () => RunOnUIThread.Execute(() => GetHeaderHost(tableView).ReleasePointerCaptures())),
                    ("a width change", () => RunOnUIThread.Execute(() => tableView.Columns[2].Width = new GridLength(tableView.Columns[2].ActualWidth + 20))),
                    ("a Density change", () => RunOnUIThread.Execute(() => tableView.Density = tableView.Density == TableViewDensity.Compact ? TableViewDensity.Standard : TableViewDensity.Compact)),
                    ("unloading", () => RunOnUIThread.Execute(() => Content = null)),
                };
                foreach (var (cancelName, cancel) in cancels)
                {
                    FrameworkElement source = null;
                    DragHeader(tableView, onDrag: () =>
                        {
                            Verify.IsTrue(PreviewShown(tableView), $"Precondition: dragging before {cancelName}.");
                            source = GetHeaderCell(tableView, 0);
                        },
                        cancel: () =>
                        {
                            cancel();
                            IdleSynchronizer.Wait();
                            RunOnUIThread.Execute(() =>
                            {
                                Verify.IsFalse(PreviewShown(tableView), $"{cancelName} must cancel the drag and put every header back at Translation 0.");
                                Verify.AreEqual("Normal", CurrentState(source, "CommonStates"), $"{cancelName} must take the dragged header out of Pressed.");
                            });
                        });
                }

                RunOnUIThread.Execute(() => LoadContent(tableView));
                SettleLayout(tableView);
                RunOnUIThread.Execute(() =>
                {
                    VerifyOrder(tableView, "Role,Name,City,Team", "after the canceled drags");
                    Verify.AreEqual(1, reordered, "A canceled drag moves nothing.");
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a VectorChanged subscriber that changes Columns between the move's RemoveAt and InsertAt is safe: a column put back stops the move with no ColumnReordered, and the moving column is never lost: after an unrelated insert, removal or a clear it is still inserted.")]
        public void VerifyColumnsChangedDuringMoveIsSafe()
        {
            foreach (var (mode, focus, expected, events) in new[]
                {
                    // The emptied vector is still Columns, so Name goes back in.
                    ("clear", 0, "Name", 1),
                    ("put back", 0, "Name,Role,City", 0),
                    ("add", 0, "Role,Name,City,Team", 1),
                    // Role's target index is now past the end; it lands last instead of being lost.
                    ("remove another", 1, "Name,Role", 1),
                })
            {
                Log.Comment($"The subscriber does: {mode}.");
                TableView tableView = null;
                int reordered = 0;
                RunOnUIThread.Execute(() =>
                {
                    tableView = CreateReorderTable("Name", "Role", "City");
                    tableView.ColumnReordered += (s, e) => reordered++;
                    LoadContent(tableView);
                    var moving = tableView.Columns[focus];
                    bool acted = false;
                    ((IObservableVector<TableViewColumn>)tableView.Columns).VectorChanged += (s, e) =>
                    {
                        if (acted || e.CollectionChange != CollectionChange.ItemRemoved)
                        {
                            return;
                        }
                        acted = true;
                        switch (mode)
                        {
                            case "clear": s.Clear(); break;
                            case "put back": s.Insert(0, moving); break;
                            case "remove another": s.RemoveAt(s.IndexOf(s.First(c => (string)c.Header == "City"))); break;
                            default: s.Add(MakeTextTemplateColumn("Team", bound: false)); break;
                        }
                    };
                });

                if (!InputReachesTable(tableView))
                {
                    return;
                }
                if (!FocusHeader(tableView, focus))
                {
                    return;
                }
                ReorderInput.Send(right: true);
                SettleLayout(tableView);
                RunOnUIThread.Execute(() =>
                {
                    VerifyOrder(tableView, expected, $"after the subscriber's {mode}");
                    Verify.AreEqual(events, reordered, $"ColumnReordered after the subscriber's {mode}.");
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies scrolling the body during a header drag cancels the drag and leaves the order unchanged.")]
        public void VerifyBodyScrollCancelsDrag()
        {
            TableView tableView = null;
            int reordered = 0;
            RunOnUIThread.Execute(() =>
            {
                tableView = CreateReorderTable("Name", "Role", "City", "Team");
                foreach (var column in tableView.Columns)
                {
                    column.Width = new GridLength(250);
                }
                tableView.ColumnReordered += (s, e) => reordered++;
                LoadContent(tableView);
            });

            SettleLayout(tableView);
            if (!InputReachesTable(tableView))
            {
                return;
            }
            DragHeader(tableView, onDrag: () => Verify.IsTrue(PreviewShown(tableView), "Precondition: dragging."),
                cancel: () =>
                {
                    ScrollBodyTo(tableView, ScrollAxis.Horizontal, 100);
                    RunOnUIThread.Execute(() => Verify.IsFalse(PreviewShown(tableView), "A body scroll must cancel the drag and reset every header."));
                });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                VerifyOrder(tableView, "Name,Role,City,Team", "after the canceled drag");
                Verify.AreEqual(0, reordered);
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies in LTR and RTL that with the table scrolled, a column dragged over the frozen band stops at its edge, leaves the frozen header pinned and drops past a column hidden under the band.")]
        public void VerifyDragOverFrozenBandSkipsHiddenColumns()
        {
            foreach (var flowDirection in new[] { FlowDirection.LeftToRight, FlowDirection.RightToLeft })
            {
                Log.Comment($"FlowDirection {flowDirection}.");
                var tableView = CreateScrolledFrozenTable(flowDirection, frozen: 1);
                if (!InputReachesTable(tableView))
                {
                    return;
                }
                float pin = 0;
                RunOnUIThread.Execute(() => pin = GetHeaderCell(tableView, 0).Translation.X);
                SnapshotHeaders(tableView);
                try
                {
                    // Over the band: without the clamp this drops before the hidden A.
                    ReorderInput.PressAndDrag(HeaderPoint(tableView, 4, 0.5), HeaderPoint(tableView, 0, 0.1));
                    RunOnUIThread.Execute(() =>
                    {
                        tableView.UpdateLayout();
                        var shifts = Enumerable.Range(0, 6).Select(i => GetHeaderCell(tableView, i).Translation.X).ToArray();
                        Log.Comment($"Pin {pin}; translations {string.Join(",", shifts)}.");
                        Verify.AreEqual(pin, shifts[0], "The frozen header keeps its pin.");
                        Verify.AreEqual("0,150,150,0", string.Join(",", new[] { shifts[1], shifts[2], shifts[3], shifts[5] }), "B and C slide over by D's width; the hidden A and E stay.");
                        // D starts at 4 * 150 - offset in the row and stops at the band's 150px edge.
                        Verify.IsLessThan((double)Math.Abs(shifts[4] - (150 - ((4 * 150) - pin))), 1.0, "D stops at the frozen band's edge.");
                    });
                }
                finally
                {
                    ReleaseDrag(tableView);
                }
                SettleLayout(tableView);
                RunOnUIThread.Execute(() =>
                {
                    VerifyOrder(tableView, "Name,A,D,B,C,E", "after dropping D over the frozen band");
                    Verify.IsFalse(PreviewShown(tableView), "After the drop every header is back at its pin or 0.");
                    // D now starts at 300 in the panel; 200 px scrolled, its first 50 px are under the 150 px band.
                    var clip = (GetHeaderCell(tableView, 2).Clip as RectangleGeometry)?.Rect;
                    Verify.IsNotNull(clip, "The partly hidden D is clipped out of the frozen band after the drop.");
                    Verify.AreEqual("50,100", $"{clip?.X},{clip?.Width}", "D's clip starts at the band's edge.");
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies in LTR and RTL that with the table scrolled, a frozen column dragged among the frozen columns moves its neighbour by its width from the pin, and that Esc puts both back.")]
        public void VerifyFrozenSourceDragKeepsPins()
        {
            foreach (var flowDirection in new[] { FlowDirection.LeftToRight, FlowDirection.RightToLeft })
            {
                Log.Comment($"FlowDirection {flowDirection}.");
                var tableView = CreateScrolledFrozenTable(flowDirection, frozen: 2);
                if (!InputReachesTable(tableView))
                {
                    return;
                }
                float pin = 0;
                RunOnUIThread.Execute(() => pin = GetHeaderCell(tableView, 0).Translation.X);
                Verify.IsGreaterThan(pin, 0f, "Precondition: the frozen headers are pinned against the scroll.");
                SnapshotHeaders(tableView);
                try
                {
                    ReorderInput.PressAndDrag(HeaderPoint(tableView, 1, 0.5), HeaderPoint(tableView, 0, 0.25));
                    RunOnUIThread.Execute(() =>
                    {
                        tableView.UpdateLayout();
                        var shifts = Enumerable.Range(0, 6).Select(i => GetHeaderCell(tableView, i).Translation.X).ToArray();
                        Log.Comment($"Pin {pin}; translations {string.Join(",", shifts)}.");
                        Verify.IsLessThan((double)Math.Abs(shifts[0] - (pin + 150)), 0.5, "Name slides into A's slot from its pin.");
                        Verify.IsLessThan((double)Math.Abs(shifts[1] - (pin - 150)), 1.0, "A stops at the row's leading edge, in Name's slot.");
                        Verify.AreEqual("0,0,0,0", string.Join(",", shifts.Skip(2)), "The scrolling headers stay.");
                        Verify.AreEqual(2, Canvas.GetZIndex(GetHeaderCell(tableView, 1)), "The dragged header paints above the frozen band.");
                    });
                    ReorderInput.SendChord(ReorderInput.VkEscape);
                    IdleSynchronizer.Wait();
                    RunOnUIThread.Execute(() =>
                    {
                        Verify.IsFalse(PreviewShown(tableView), "Esc puts the frozen headers back at the pin and ZIndex 1.");
                        Verify.AreEqual("Normal", CurrentState(GetHeaderCell(tableView, 1), "CommonStates"), "Esc takes A out of Pressed.");
                    });
                }
                finally
                {
                    ReleaseDrag(tableView);
                }
                SettleLayout(tableView);
                RunOnUIThread.Execute(() => VerifyOrder(tableView, "Name,A,B,C,D,E", "after the canceled drag"));
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a header on either side that the pointer enters and then leaves slides back to 0 while the drag goes on.")]
        public void VerifyEnteredNeighbourSlidesBack()
        {
            // Dragged header, neighbour entered, and the pointer's way back into the dragged header's slot.
            foreach (var (dragged, neighbour, back) in new[] { (0, 1, 0.75), (1, 0, 0.25) })
            {
                Log.Comment($"Dragging header {dragged} into header {neighbour} and back.");
                TableView tableView = null;
                RunOnUIThread.Execute(() =>
                {
                    tableView = CreateReorderTable("Name", "Role", "City");
                    LoadContent(tableView);
                });
                SettleLayout(tableView);
                if (!InputReachesTable(tableView))
                {
                    return;
                }
                SnapshotHeaders(tableView);
                // Measured before the drag moves the dragged header.
                var backPoint = HeaderPoint(tableView, dragged, back);
                try
                {
                    ReorderInput.PressAndDrag(HeaderPoint(tableView, dragged, 0.5), HeaderPoint(tableView, neighbour, 1 - back));
                    RunOnUIThread.Execute(() => Verify.AreNotEqual(0f, GetHeaderCell(tableView, neighbour).Translation.X, "Precondition: the neighbour slid over."));
                    ReorderInput.MoveTo(backPoint);
                    IdleSynchronizer.Wait();
                    RunOnUIThread.Execute(() =>
                    {
                        Verify.AreEqual(0f, GetHeaderCell(tableView, neighbour).Translation.X, "Leaving the neighbour slides it back.");
                        Verify.AreEqual(2, Canvas.GetZIndex(GetHeaderCell(tableView, dragged)), "The drag goes on.");
                    });
                    ReorderInput.SendChord(ReorderInput.VkEscape);
                }
                finally
                {
                    ReleaseDrag(tableView);
                }
                SettleLayout(tableView);
                RunOnUIThread.Execute(() => VerifyOrder(tableView, "Name,Role,City", "after the canceled drag"));
            }
        }
        // Name, A..E at 150px with the first columns frozen, scrolled by 200px. A is then under the band.
        private TableView CreateScrolledFrozenTable(FlowDirection flowDirection, int frozen)
        {
            TableView tableView = null;
            RunOnUIThread.Execute(() =>
            {
                tableView = CreateReorderTable("Name", "A", "B", "C", "D", "E");
                tableView.FlowDirection = flowDirection;
                foreach (var column in tableView.Columns)
                {
                    column.Width = new GridLength(150);
                }
                for (int i = 0; i < frozen; i++)
                {
                    tableView.Columns[i].FrozenEdge = TableViewFrozenEdge.Leading;
                }
                LoadContent(tableView);
            });
            SettleLayout(tableView);
            ScrollBodyTo(tableView, ScrollAxis.Horizontal, 200);
            return tableView;
        }
        [TestMethod]
        [TestProperty("Description", "Verifies replacing Columns during a header drag cancels the drag.")]
        public void VerifyReplacingColumnsCancelsDrag()
        {
            TableView tableView = null;
            int reordered = 0;
            RunOnUIThread.Execute(() =>
            {
                tableView = CreateReorderTable("Name", "Role", "City");
                tableView.ColumnReordered += (s, e) => reordered++;
                LoadContent(tableView);
            });

            SettleLayout(tableView);
            if (!InputReachesTable(tableView))
            {
                return;
            }
            DragHeader(tableView, onDrag: () => Verify.IsTrue(PreviewShown(tableView), "Precondition: dragging."),
                cancel: () =>
                {
                    RunOnUIThread.Execute(() => tableView.SetValue(TableView.ColumnsProperty, new List<TableViewColumn>(tableView.Columns)));
                    IdleSynchronizer.Wait();
                    RunOnUIThread.Execute(() => Verify.IsFalse(PreviewShown(tableView), "Replacing Columns must cancel the drag and reset every header."));
                });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Name,Role,City", string.Join(",", tableView.Columns.Select(c => (string)c.Header)));
                Verify.AreEqual(0, reordered);
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies dragging the column of the focused body cell keeps focus on that cell, and arrows then act on the moved order.")]
        public void VerifyBodyFocusFollowsMovedColumn()
        {
            TableView tableView = null;
            List<NotifyingPerson> items = null;
            RunOnUIThread.Execute(() =>
            {
                items = MakeNotifyingItems();
                tableView = CreateTableView(items, headers: new[] { "Name", "Role" }, width: 500, height: 300);
                tableView.Columns.Add(MakeTextTemplateColumn("Team", bound: false));
                MakeCellsActionable(tableView);
                                tableView.CanUserReorderColumns = true;
                tableView.CanUserSortColumns = false;
                tableView.CanUserResizeColumns = false;
                LoadContent(tableView);
            });
            SettleLayout(tableView);
            if (!InputReachesTable(tableView))
            {
                return;
            }

            string FocusedCell()
            {
                string result = null;
                RunOnUIThread.Execute(() =>
                {
                    var row = GetRowForItem(tableView, items[0]);
                    for (int i = 0; i < tableView.Columns.Count; i++)
                    {
                        if (GetCellPeer(row, i).HasKeyboardFocus())
                        {
                            result = (string)tableView.Columns[i].Header;
                        }
                    }
                });
                return result;
            }

            RunOnUIThread.Execute(() => GetCellPeer(tableView, items[0], 1).SetFocus());
            IdleSynchronizer.Wait();
            Verify.AreEqual("Role", FocusedCell(), "Precondition: the Role cell has focus.");
            try
            {
                ReorderInput.PressAndDrag(HeaderPoint(tableView, 1, 0.5), HeaderPoint(tableView, 0, 0.25));
                Verify.AreEqual("Role", FocusedCell(), "A header drag does not take focus.");
            }
            finally
            {
                ReleaseDrag(tableView);
            }
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => VerifyOrder(tableView, "Role,Name,Team", "after the drag"));
            Verify.AreEqual("Role", FocusedCell(), "The moved column's cell keeps focus.");

            object focusedBefore = null;
            var stateBefore = FocusState.Unfocused;
            RunOnUIThread.Execute(() =>
            {
                var focused = (UIElement)FocusManager.GetFocusedElement(tableView.XamlRoot);
                Verify.AreNotEqual(FocusState.Keyboard, focused.FocusState, "A mouse drag must not restore focus as keyboard focus.");
                focusedBefore = focused;
                stateBefore = focused.FocusState;
            });
            try
            {
                ReorderInput.PressAndDrag(HeaderPoint(tableView, 1, 0.5), HeaderPoint(tableView, 0, 0.25));
            }
            finally
            {
                ReleaseDrag(tableView);
            }
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                VerifyOrder(tableView, "Name,Role,Team", "after dragging another column");
                var focused = FocusManager.GetFocusedElement(tableView.XamlRoot) as UIElement;
                Log.Comment($"Focused after moving Name: {((focused as FrameworkElement)?.Tag as TableViewColumn)?.Header}, same element {ReferenceEquals(focusedBefore, focused)}, {focused?.FocusState}.");
                Verify.AreEqual(stateBefore, focused?.FocusState ?? FocusState.Unfocused, "Moving another column keeps the focus state.");
            });
            Verify.AreEqual("Role", FocusedCell(), "Moving another column keeps focus on the Role cell.");

            ReorderInput.SendChord(ReorderInput.VkLeft);
            Verify.AreEqual("Name", FocusedCell(), "Left moves to the previous column in the new order.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a ColumnReordered handler that removes the focused body cell's column, whether that column moved or another did, leaves no focus or cursor on a missing column.")]
        public void VerifyReorderHandlerRemovingFocusedColumnIsSafe()
        {
            foreach (var dragged in new[] { 0, 1 })
            {
                TableView tableView = null;
                List<NotifyingPerson> items = null;
                RunOnUIThread.Execute(() =>
                {
                    items = MakeNotifyingItems();
                    tableView = CreateTableView(items, headers: new[] { "Name", "Role" }, width: 500, height: 300);
                    tableView.Columns.Add(MakeTextTemplateColumn("Team", bound: false));
                    MakeCellsActionable(tableView);
                                        tableView.CanUserReorderColumns = true;
                    tableView.CanUserSortColumns = false;
                    tableView.CanUserResizeColumns = false;
                    var role = tableView.Columns[1];
                    tableView.ColumnReordered += (s, e) => s.Columns.Remove(role);
                    LoadContent(tableView);
                });
                SettleLayout(tableView);
                if (!InputReachesTable(tableView))
                {
                    return;
                }

                RunOnUIThread.Execute(() => GetCellPeer(tableView, items[0], 1).SetFocus());
                IdleSynchronizer.Wait();
                try
                {
                    ReorderInput.PressAndDrag(HeaderPoint(tableView, dragged, 0.5), HeaderPoint(tableView, 2, 0.75));
                }
                finally
                {
                    ReleaseDrag(tableView);
                }
                SettleLayout(tableView);
                RunOnUIThread.Execute(() =>
                {
                    VerifyOrder(tableView, dragged == 0 ? "Team,Name" : "Name,Team", $"after dragging column {dragged} and removing Role");
                    var focused = FocusManager.GetFocusedElement(tableView.XamlRoot) as FrameworkElement;
                    var focusedColumn = focused?.Tag as TableViewColumn;
                    Log.Comment($"Focused: {focused?.GetType().Name} {focusedColumn?.Header}.");
                    Verify.IsTrue(focusedColumn == null || tableView.Columns.Contains(focusedColumn), "Focus is not on a removed column.");
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies with sorting on that a header drag sorts nothing and raises no Sorting, and that a click on a header afterwards still sorts.")]
        public void VerifyDragDoesNotSortButALaterClickDoes()
        {
            TableView tableView = null;
            TableViewColumn name = null;
            int sorting = 0;
            RunOnUIThread.Execute(() =>
            {
                tableView = CreateReorderTable("Name", "Role", "City");
                tableView.CanUserSortColumns = true;
                name = tableView.Columns[0];
                tableView.Sorting += (s, e) => sorting++;
                LoadContent(tableView);
            });
            SettleLayout(tableView);
            if (!InputReachesTable(tableView))
            {
                return;
            }

            DragHeader(tableView, onDrag: () => Verify.IsTrue(PreviewShown(tableView), "Precondition: dragging."));
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                VerifyOrder(tableView, "Role,Name,City", "after the drag");
                Verify.AreEqual(0, sorting, "A drag raises no Sorting.");
                Verify.IsTrue(tableView.Columns.All(c => c.SortDirection == SortDirection.None), "A drag sorts nothing.");
            });

            // Past the double-click time, so the click is a Tapped of its own.
            global::System.Threading.Thread.Sleep(800);
            ReorderInput.MoveTo(HeaderPoint(tableView, 1, 0.5));
            ReorderInput.LeftDown();
            ReorderInput.LeftUp();
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(1, sorting, "A click after the drag sorts.");
                Verify.AreEqual(SortDirection.Ascending, name.SortDirection, "The clicked header sorts.");
                VerifyOrder(tableView, "Role,Name,City", "after the click");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies Esc, through DragEscapeHook, cancels a gripper resize and restores the column's Width, and cancels a header reorder drag, while reorder is on.")]
        public void VerifyEscapeCancelsGripperResizeAndReorderDrag()
        {
            TableView tableView = null;
            RunOnUIThread.Execute(() =>
            {
                tableView = CreateReorderTable("Name", "Role", "City");
                tableView.CanUserResizeColumns = true;
                tableView.Columns[0].Width = new GridLength(150);
                LoadContent(tableView);
            });
            SettleLayout(tableView);
            if (!KeysReachTable(tableView))
            {
                return;
            }

            ResizeGripper gripper = null;
            RunOnUIThread.Execute(() =>
            {
                gripper = RequireGripper(tableView, 0);
                gripper.BeginDrag();
                gripper.TryDrag(40.0);
            });
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(gripper.IsDragging, "Precondition: the gripper is dragging.");
                Verify.IsGreaterThan(tableView.Columns[0].Width.Value, 180.0, "Precondition: the drag widened the column.");
            });
            ReorderInput.SendChord(ReorderInput.VkEscape);
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(gripper.IsDragging, "Esc ends the gripper drag.");
                Verify.AreEqual(new GridLength(150), tableView.Columns[0].Width, "Esc restores the Width the drag started from.");
                Verify.AreEqual("Name,Role,City", string.Join(",", tableView.Columns.Select(c => (string)c.Header)), "A resize moves nothing.");

                SnapshotHeaders(tableView);
                Verify.IsTrue(TableViewTestHooks.BeginColumnReorderDrag(tableView, tableView.Columns[0]), "Precondition: a reorder drag starts.");
                TableViewTestHooks.UpdateColumnReorderDrag(tableView, 60.0);
                tableView.UpdateLayout();
                Verify.IsTrue(PreviewShown(tableView), "Precondition: dragging.");
            });
            ReorderInput.SendChord(ReorderInput.VkEscape);
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(TableViewTestHooks.IsColumnReorderDragging(tableView), "Esc ends the reorder drag.");
                Verify.IsFalse(PreviewShown(tableView), "Esc puts every header back.");
                VerifyOrder(tableView, "Name,Role,City", "after Esc");
            });
        }

        private void RunChordSteps(string[] headers, Action<TableView> setup, params (int focus, bool right, string expected)[] steps)
        {
            TableView tableView = null;
            RunOnUIThread.Execute(() =>
            {
                tableView = CreateReorderTable(headers);
                setup(tableView);
                LoadContent(tableView);
            });

            if (!InputReachesTable(tableView))
            {
                return;
            }
            try
            {
                foreach (var (focus, right, expected) in steps)
                {
                    if (focus >= 0)
                    {
                        if (!FocusHeader(tableView, focus))
                        {
                            return;
                        }
                    }
                    ReorderInput.Send(right);
                    RunOnUIThread.Execute(() => VerifyOrder(tableView, expected, $"after Ctrl+Shift+{(right ? "Right" : "Left")}"));
                }
            }
            finally
            {
                ReorderInput.ReleaseModifiers();
            }
        }

        // Drags header 0 a quarter into header 1, runs onDrag on the UI thread, then cancel (if any), then releases.
        private static void DragHeader(TableView tableView, Action onDrag, Action cancel = null)
        {
            SnapshotHeaders(tableView);
            try
            {
                ReorderInput.PressAndDrag(HeaderPoint(tableView, 0, 0.5), HeaderPoint(tableView, 1, 0.25));
                RunOnUIThread.Execute(() =>
                {
                    tableView.UpdateLayout();
                    onDrag();
                });
                cancel?.Invoke();
            }
            finally
            {
                ReleaseDrag(tableView);
            }
        }

        // Releases the button pressed for a header drag and waits until the drag has ended: the drop commits on
        // ManipulationCompleted, which can run after the release has been dispatched.
        private static void ReleaseDrag(TableView tableView)
        {
            ReorderInput.LeftUp();
            ReorderInput.WaitFor(() =>
            {
                bool dragging = true;
                RunOnUIThread.Execute(() => dragging = TableViewTestHooks.IsColumnReorderDragging(tableView));
                return !dragging;
            }, "the release to end the reorder drag");
        }

        // These tests drive real input. Some CI agents never deliver synthetic input to the test window; there the
        // tests report Skipped instead of failing on input that did not arrive.
        private static bool InputReachesTable(TableView tableView)
        {
            int moves = 0;
            var handler = new PointerEventHandler((s, e) => moves++);
            RunOnUIThread.Execute(() => tableView.AddHandler(UIElement.PointerMovedEvent, handler, true));
            var point = HeaderPoint(tableView, 0, 0.5);
            if (!ReorderInput.EnsureForeground(point))
            {
                Log.Result(TestResult.Skipped, "The test window cannot take the foreground on this machine, so keys would not reach it.");
                return false;
            }
            ReorderInput.MoveTo(new PointInt32(point.X + 4, point.Y));
            ReorderInput.MoveTo(point);
            int seen = 0;
            RunOnUIThread.Execute(() =>
            {
                tableView.RemoveHandler(UIElement.PointerMovedEvent, handler);
                seen = moves;
            });
            if (seen == 0)
            {
                Log.Result(TestResult.Skipped, "Synthetic input does not reach the test window on this machine.");
                return false;
            }
            return true;
        }

        private static PointInt32 HeaderPoint(TableView tableView, int index, double fraction)
        {
            PointInt32 point = default;
            RunOnUIThread.Execute(() =>
            {
                var cell = GetHeaderCell(tableView, index);
                point = ReorderInput.ToScreen(cell, cell.ActualWidth * fraction, cell.ActualHeight / 2);
            });
            return point;
        }

        // Header Translation.X and ZIndex before the drag. Call on the UI thread.
        private static (float x, int z)[] s_headersBeforeDrag = Array.Empty<(float, int)>();

        private static void SnapshotHeaders(TableView tableView)
            => RunOnUIThread.Execute(() => s_headersBeforeDrag = GetHeaderHost(tableView).Children.Select(cell => (cell.Translation.X, Canvas.GetZIndex(cell))).ToArray());

        // Whether any header has moved off its pre-drag Translation or ZIndex. Call on the UI thread.
        private static bool PreviewShown(TableView tableView)
            => GetHeaderHost(tableView).Children.Select((cell, i) => (cell, before: i < s_headersBeforeDrag.Length ? s_headersBeforeDrag[i] : (0f, 0)))
                .Any(p => p.cell.Translation.X != p.before.Item1 || Canvas.GetZIndex(p.cell) != p.before.Item2);

        private static string CurrentState(FrameworkElement control, string groupName)
            => VisualStateManager.GetVisualStateGroups((FrameworkElement)VisualTreeHelper.GetChild(control, 0)).FirstOrDefault(g => g.Name == groupName)?.CurrentState?.Name;

        private static string HeaderTabStops(TableView tableView)
            => string.Join(",", GetHeaderHost(tableView).Children.OfType<Control>().Select(header => header.IsTabStop));

        private static TableView CreateReorderTable(params string[] headers)
        {
            var tableView = CreateTableView(headers: headers, width: 600);
            tableView.CanUserReorderColumns = true;
            tableView.CanUserSortColumns = false;
            tableView.CanUserResizeColumns = false;
            return tableView;
        }

        // Gated as InputReachesTable is: reports Skipped, and returns false, when keys cannot reach the table.
        private static bool FocusHeader(TableView tableView, int index)
            => KeysReachTable(tableView, index, FocusState.Keyboard);

        // Focuses the header, unless focusHeader is false, and waits until a key press reaches the table; reports Skipped when none does.
        private static bool KeysReachTable(TableView tableView, int headerIndex = 0, FocusState focusState = FocusState.Programmatic, bool focusHeader = true)
        {
            SettleLayout(tableView);
            if (!ReorderInput.EnsureForeground(HeaderPoint(tableView, headerIndex, 0.5)))
            {
                Log.Result(TestResult.Skipped, "The test window cannot take the foreground on this machine, so keys would not reach it.");
                return false;
            }
            if (focusHeader)
            {
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(GetHeaderCell(tableView, headerIndex).Focus(focusState), $"Precondition: header {headerIndex} takes focus.");
                });
                IdleSynchronizer.Wait();
            }

            // Window activation can land after SetForegroundWindow returns; wait until a key press reaches the table.
            int keys = 0;
            int seen = 0;
            var handler = new KeyEventHandler((s, e) => keys++);
            RunOnUIThread.Execute(() => tableView.AddHandler(UIElement.KeyDownEvent, handler, true));
            for (int attempt = 0; attempt < 10 && seen == 0; attempt++)
            {
                ReorderInput.SendChord(ReorderInput.VkControl);
                RunOnUIThread.Execute(() => seen = keys);
                if (seen == 0)
                {
                    global::System.Threading.Thread.Sleep(200);
                }
            }
            RunOnUIThread.Execute(() => tableView.RemoveHandler(UIElement.KeyDownEvent, handler));
            if (seen == 0)
            {
                Log.Result(TestResult.Skipped, "Key presses do not reach the test window on this machine.");
                return false;
            }
            RunOnUIThread.Execute(() =>
                Verify.IsTrue(GetHeaderCell(tableView, headerIndex).FocusState != FocusState.Unfocused, $"Precondition: header {headerIndex} still has focus."));
            return true;
        }

        private static void VerifyOrder(TableView tableView, string expected, string context)
        {
            Verify.AreEqual(expected, string.Join(",", tableView.Columns.Select(c => (string)c.Header)), $"Columns order {context}.");
            Verify.AreEqual(expected, string.Join(",", GetHeaderColumns(tableView).Select(c => (string)c.Header)), $"Header order {context}.");
        }

        private static void VerifyHeaderFocused(TableView tableView, TableViewColumn column, string context)
        {
            var focused = FocusManager.GetFocusedElement(tableView.XamlRoot) as FrameworkElement;
            Verify.IsNotNull(focused, $"Focus must stay in the header band {context}.");
            Verify.IsTrue(ReferenceEquals(column, focused.Tag) && ReferenceEquals(GetHeaderHost(tableView), VisualTreeHelper.GetParent(focused)),
                $"The moved column's header must hold focus {context}.");
        }
    }

    // Real input through SendInput, so the product's keyboard-state reads and pointer routing see it.
    // The test window has to be in the foreground.
    internal static class ReorderInput
    {
        internal const ushort VkShift = 0x10;
        internal const ushort VkControl = 0x11;
        internal const ushort VkMenu = 0x12;
        internal const ushort VkEscape = 0x1B;
        internal const ushort VkLeft = 0x25;
        internal const ushort VkRight = 0x27;

        private const uint InputMouse = 0;
        private const uint InputKeyboard = 1;
        private const uint KeyEventExtendedKey = 0x1;
        private const uint KeyEventKeyUp = 0x2;
        private const uint MouseEventMove = 0x1;
        private const uint MouseEventLeftDown = 0x2;
        private const uint MouseEventLeftUp = 0x4;
        private const uint MouseEventVirtualDesk = 0x4000;
        private const uint MouseEventAbsolute = 0x8000;
        private const int SmXVirtualScreen = 76;
        private const int SmYVirtualScreen = 77;
        private const int SmCxVirtualScreen = 78;
        private const int SmCyVirtualScreen = 79;

        [StructLayout(LayoutKind.Sequential)]
        private struct KeyboardInput
        {
            public ushort Vk;
            public ushort Scan;
            public uint Flags;
            public uint Time;
            public IntPtr ExtraInfo;
        }

        [StructLayout(LayoutKind.Sequential)]
        private struct MouseInput
        {
            public int Dx;
            public int Dy;
            public uint MouseData;
            public uint Flags;
            public uint Time;
            public IntPtr ExtraInfo;
        }

        [StructLayout(LayoutKind.Explicit)]
        private struct InputUnion
        {
            [FieldOffset(0)] public MouseInput Mouse;
            [FieldOffset(0)] public KeyboardInput Keyboard;
        }

        [StructLayout(LayoutKind.Sequential)]
        private struct NativeInput
        {
            public uint Type;
            public InputUnion Data;
        }

        [DllImport("user32.dll", SetLastError = true)]
        private static extern uint SendInput(uint count, NativeInput[] inputs, int size);

        [DllImport("user32.dll")]
        private static extern int GetSystemMetrics(int index);

        private static NativeInput Key(ushort vk, bool up) => new NativeInput
        {
            Type = InputKeyboard,
            Data = new InputUnion
            {
                Keyboard = new KeyboardInput
                {
                    Vk = vk,
                    Flags = (up ? KeyEventKeyUp : 0) | (vk == VkLeft || vk == VkRight ? KeyEventExtendedKey : 0),
                },
            },
        };

        private static NativeInput Mouse(uint flags, int dx = 0, int dy = 0) => new NativeInput
        {
            Type = InputMouse,
            Data = new InputUnion { Mouse = new MouseInput { Dx = dx, Dy = dy, Flags = flags } },
        };

        private static void SendAll(params NativeInput[] inputs) => SendAll(null, inputs);

        // processed, when given, tells when the raw input thread has taken the input in.
        private static void SendAll(Func<bool> processed, params NativeInput[] inputs)
        {
            Verify.AreEqual((uint)inputs.Length, SendInput((uint)inputs.Length, inputs, Marshal.SizeOf<NativeInput>()),
                "SendInput must inject all of the input; the test window has to be in the foreground.");
            WaitForInputDispatched(processed);
        }

        [DllImport("user32.dll")]
        private static extern uint GetQueueStatus(uint flags);

        [DllImport("user32.dll")]
        private static extern short GetAsyncKeyState(int vk);

        [DllImport("user32.dll")]
        private static extern bool GetCursorPos(out PointInt32 point);

        // QS_KEY | QS_MOUSEMOVE | QS_MOUSEBUTTON | QS_RAWINPUT | QS_TOUCH | QS_POINTER.
        private const uint QsInput = 0x1C07;
        private const int VkLeftButton = 0x01;

        // SendInput returns once the raw input thread has the input; it reaches the UI thread's queue later, and work
        // RunOnUIThread and IdleSynchronizer post is dispatched ahead of queued input. So IdleSynchronizer alone can
        // report idle while a button release still waits in the queue (a drop then commits after the test checked it).
        // Waits until the raw input thread has processed the input and the UI thread has dispatched all queued input,
        // then for the work that input started.
        private static void WaitForInputDispatched(Func<bool> processed = null)
        {
            WaitFor(() => processed == null || processed(), "the raw input thread to process the injected input");
            bool queued = true;
            WaitFor(() =>
            {
                RunOnUIThread.Execute(() => queued = (GetQueueStatus(QsInput) >> 16) != 0);
                return !queued;
            }, "the UI thread to dispatch the injected input");
            IdleSynchronizer.Wait();
        }

        // Waits, a bounded time and letting the UI thread run in between, until condition holds. Returns whether it did.
        internal static bool WaitFor(Func<bool> condition, string what)
        {
            var timeout = global::System.Diagnostics.Stopwatch.StartNew();
            while (!condition())
            {
                if (timeout.Elapsed > TimeSpan.FromSeconds(5))
                {
                    Log.Warning($"Timed out waiting for {what}.");
                    return false;
                }
                IdleSynchronizer.Wait();
            }
            return true;
        }

        [DllImport("user32.dll")]
        private static extern IntPtr WindowFromPoint(PointInt32 point);

        [DllImport("user32.dll")]
        private static extern IntPtr GetAncestor(IntPtr window, uint flags);

        [DllImport("user32.dll")]
        private static extern IntPtr GetForegroundWindow();

        [DllImport("user32.dll")]
        private static extern bool SetForegroundWindow(IntPtr window);

        [DllImport("user32.dll")]
        private static extern uint GetWindowThreadProcessId(IntPtr window, out uint processId);

        // SendInput keys go to the foreground window, which the test window need not be on a CI agent.
        // Returns whether the test window is in the foreground.
        internal static bool EnsureForeground(PointInt32 point)
        {
            IntPtr window = GetAncestor(WindowFromPoint(point), 2 /* GA_ROOT */);
            GetWindowThreadProcessId(window, out uint processId);
            if (window == IntPtr.Zero || processId != (uint)global::System.Environment.ProcessId)
            {
                return false;
            }
            if (GetForegroundWindow() == window)
            {
                return true;
            }
            // A synthesized key press lets this process take the foreground.
            SendAll(Key(VkMenu, false), Key(VkMenu, true));
            SetForegroundWindow(window);
            IdleSynchronizer.Wait();
            Log.Comment($"Test window brought to the foreground: {GetForegroundWindow() == window}.");
            return GetForegroundWindow() == window;
        }

        // Ctrl+Shift+Left/Right.
        internal static void Send(bool right) => SendChord(right ? VkRight : VkLeft, VkControl, VkShift);

        internal static void SendChord(ushort key, params ushort[] modifiers)
        {
            try
            {
                SendAll(modifiers.Select(modifier => Key(modifier, false)).Concat(new[] { Key(key, false), Key(key, true) }).ToArray());
            }
            finally
            {
                SendInput((uint)modifiers.Length, Enumerable.Reverse(modifiers).Select(modifier => Key(modifier, true)).ToArray(), Marshal.SizeOf<NativeInput>());
                WaitForInputDispatched();
            }
        }

        // A failed step must not leave a modifier down for the next test.
        internal static void ReleaseModifiers()
        {
            var ups = new[] { VkControl, VkShift, VkMenu }.Select(vk => Key(vk, true)).ToArray();
            SendInput((uint)ups.Length, ups, Marshal.SizeOf<NativeInput>());
            WaitForInputDispatched();
        }

        // A point in element coordinates as a screen pixel. Call on the UI thread.
        internal static PointInt32 ToScreen(UIElement element, double x, double y)
            => element.XamlRoot.CoordinateConverter.ConvertLocalToScreen(
                element.TransformToVisual(null).TransformPoint(new global::Windows.Foundation.Point(x, y)));

        internal static void MoveTo(PointInt32 point)
        {
            int left = GetSystemMetrics(SmXVirtualScreen);
            int top = GetSystemMetrics(SmYVirtualScreen);
            int width = Math.Max(2, GetSystemMetrics(SmCxVirtualScreen));
            int height = Math.Max(2, GetSystemMetrics(SmCyVirtualScreen));
            SendAll(() => GetCursorPos(out var cursor) && Math.Abs(cursor.X - point.X) <= 1 && Math.Abs(cursor.Y - point.Y) <= 1,
                Mouse(MouseEventMove | MouseEventAbsolute | MouseEventVirtualDesk,
                (int)((point.X - left) * 65535L / (width - 1)),
                (int)((point.Y - top) * 65535L / (height - 1))));
        }

        internal static void LeftDown() => SendAll(() => (GetAsyncKeyState(VkLeftButton) & 0x8000) != 0, Mouse(MouseEventLeftDown));

        internal static void LeftUp() => SendAll(() => (GetAsyncKeyState(VkLeftButton) & 0x8000) == 0, Mouse(MouseEventLeftUp));

        // Presses at from and moves to to in steps, leaving the button down.
        internal static void PressAndDrag(PointInt32 from, PointInt32 to, int steps = 4)
        {
            EnsureForeground(from);
            MoveTo(from);
            LeftDown();
            for (int step = 1; step <= steps; step++)
            {
                MoveTo(new PointInt32(from.X + ((to.X - from.X) * step / steps), from.Y + ((to.Y - from.Y) * step / steps)));
            }
        }
    }
}
