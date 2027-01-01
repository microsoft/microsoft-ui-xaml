// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Tabular;
using Microsoft.UI.Xaml.Data;
using Microsoft.UI.Xaml.Markup;
using MUXControlsTestApp.Utilities;
using System;
using System.Collections;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.Linq;
using Windows.Foundation;

using WEX.Logging.Interop;
using WEX.TestExecution;
using WEX.TestExecution.Markup;

using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.TableViewTestHelpers;
using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.TableViewRowTestHelpers;
using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.TableViewShapingTestHelpers;
using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.TableViewBindingTestHelpers;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    // Category 2 of the TableView test plan: data binding and data source projection.
    //
    // SUBJECT. Category 2 is the binding pipeline - an UNSHAPED source reaching rendered cells.
    // Category 8 is the shaping algebra. The split is written up as plan section 2.0; the rule of
    // thumb is that a test which would still make sense with no shaping applied belongs here.
    //
    // OBSERVATION. Row order is read from PART_RowsRepeater through the shared helpers
    // (ProjectedCount / ProjectedLabels), the same route Category 8 uses, so the two categories
    // report order the same way. Cell values are read from the realized cell wrapper, because the
    // rendered TextBlock is the thing an app actually sees.
    //
    // DATA MODEL. ShapedPerson (declared alongside the Category 8 tests) is reused deliberately: it
    // raises INotifyPropertyChanged and carries a nested Department, which are exactly the two
    // things this category needs. Declaring a second near-identical item type would make the two
    // files drift.
    [TestClass]
    public class TableViewDataBindingTests : TableViewApiTestBase
    {
        #region 2.1 ItemsSource shapes

        [TestMethod]
        [TestProperty("Description", "Verifies every supported ItemsSource shape reads back by reference and renders one row per item in source order.")]
        [TestProperty("data:SourceKind", "{List, ObservableCollection, CollectionView}")]
        public void VerifyItemsSourceShapesRenderOneRowPerItem()
        {
            var sourceKind = ((string)TestContext.DataRow["SourceKind"]).Trim();
            Log.Comment($"Source shape under test: {sourceKind}.");

            TableView tableView = null;
            List<ShapedPerson> items = null;
            object assigned = null;

            RunOnUIThread.Execute(() =>
            {
                items = MakeShapedPeople();

                switch (sourceKind)
                {
                    case "List":
                        assigned = items;
                        break;
                    case "ObservableCollection":
                        assigned = new ObservableCollection<ShapedPerson>(items);
                        break;
                    case "CollectionView":
                        assigned = new CollectionViewSource { Source = items }.View;
                        break;
                    default:
                        Verify.Fail($"Unhandled source kind '{sourceKind}'.");
                        return;
                }

                tableView = CreateBindingTable(assigned);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(ReferenceEquals(assigned, tableView.ItemsSource),
                    $"{sourceKind}: ItemsSource must read back the same instance it was given.");

                VerifyRowItems(tableView, items, $"{sourceKind} source");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies assigning a different ItemsSource rebuilds every row against the new collection.")]
        public void VerifyItemsSourceSwapReplacesAllRows()
        {
            TableView tableView = null;
            List<ShapedPerson> first = null;
            List<ShapedPerson> second = null;

            RunOnUIThread.Execute(() =>
            {
                first = MakeShapedPeople();
                second = new List<ShapedPerson>
                {
                    new ShapedPerson("Nadia", "Engineer", "Platform"),
                    new ShapedPerson("Owen", "Engineer", "Platform"),
                    new ShapedPerson("Pia", "Designer", "Studio"),
                    new ShapedPerson("Quin", "Architect", "Research"),
                };

                tableView = CreateBindingTable(first);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyRowItems(tableView, first, "before the swap");
                tableView.ItemsSource = second;
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyRowItems(tableView, second, "after the swap");

                foreach (var row in GetRealizedRows(tableView))
                {
                    Verify.IsFalse(first.Contains(row.DataContext as ShapedPerson),
                        "No row may still carry an item from the discarded collection.");
                }
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies setting a populated ItemsSource back to null clears every row.")]
        public void VerifyItemsSourceSetToNullClearsRows()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateBindingTable(MakeShapedPeople());
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(6, GetProjectedCount(tableView), "Precondition: six rows before clearing.");
                tableView.ItemsSource = null;
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var repeater = GetRowsRepeater(tableView);
                var view = repeater?.ItemsSourceView;

                Verify.IsTrue(view == null || view.Count == 0,
                    $"A null ItemsSource must project no rows at all, projected {view?.Count}.");

                // Rows are not expected to leave the visual tree: ItemsRepeater parks cleared
                // containers at ClearedElementsArrangePosition (-10000, -10000) and keeps them
                // parented for reuse. What must be true is that none of them is still rendered
                // inside the control.
                foreach (var row in GetRealizedRows(tableView))
                {
                    var origin = row.TransformToVisual(tableView).TransformPoint(new Point(0, 0));
                    var offscreen =
                        origin.X + row.ActualWidth <= 0 || origin.X >= tableView.ActualWidth ||
                        origin.Y + row.ActualHeight <= 0 || origin.Y >= tableView.ActualHeight;

                    Verify.IsTrue(offscreen,
                        $"A row left over after clearing ItemsSource is still arranged inside the control at ({origin.X}, {origin.Y}).");
                }
            });
        }

        #endregion

        #region 2.2 Text template binding

        [TestMethod]
        [TestProperty("Description", "Verifies the generated text cell shows the value at the column's binding path, and shows nothing when the path cannot resolve.")]
        [TestProperty("data:BindingCase", "{Simple, Dotted, Invalid, None}")]
        public void VerifyTextCellTextFollowsTheBindingPath()
        {
            var bindingCase = ((string)TestContext.DataRow["BindingCase"]).Trim();
            Log.Comment($"Binding case under test: {bindingCase}.");

            TableView tableView = null;
            string expected = null;

            RunOnUIThread.Execute(() =>
            {
                string path = null;

                switch (bindingCase)
                {
                    case "Simple":
                        path = "Name";
                        expected = "Asha";
                        break;
                    case "Dotted":
                        path = "Department.Name";
                        expected = "Studio";
                        break;
                    case "Invalid":
                        path = "NoSuchProperty";
                        expected = string.Empty;
                        break;
                    case "None":
                        path = null;
                        expected = string.Empty;
                        break;
                    default:
                        Verify.Fail($"Unhandled binding case '{bindingCase}'.");
                        return;
                }

                tableView = CreateTableViewShell(MakeShapedPeople(), 500, 700);

                tableView.Columns.Add(new TableViewTemplateColumn
                {
                    Header = "Under test",
                    CellTemplate = path == null ? CreateTextTemplate(string.Empty) : MakeTextCellTemplate(path),
                });

                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var text = GetCellText(tableView, rowIndex: 0, columnIndex: 0);

                Verify.AreEqual(expected, text,
                    $"{bindingCase}: the first cell should read '{expected}', was '{text}'.");

                // The failure this is really guarding: an unresolved binding that falls back to the
                // item's ToString() looks like data and is far worse than an empty cell.
                Verify.IsFalse(text.Contains("ShapedPerson"),
                    $"{bindingCase}: a cell must never render the data item's type name.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies replacing the CellTemplate on a loaded text template column re-projects its realized cells.")]
        public void VerifyTextTemplateChangeAfterLoadUpdatesRealizedCells()
        {
            TableView tableView = null;
            TableViewTemplateColumn column = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableViewShell(MakeShapedPeople(), 500, 700);

                column = MakeTextTemplateColumn("Under test", "Name");

                tableView.Columns.Add(column);
                tableView.Columns.Add(MakeTextTemplateColumn("Role"));

                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Asha", GetCellText(tableView, 0, 0), "Precondition: the column starts bound to Name.");

                column.CellTemplate = MakeTextCellTemplate("Role");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Designer", GetCellText(tableView, 0, 0),
                    "Replacing the CellTemplate must re-project the realized cells of that column.");
                Verify.AreEqual("Engineer", GetCellText(tableView, 1, 0),
                    "Every realized row in the column must be re-projected, not only the first.");
                Verify.AreEqual("Designer", GetCellText(tableView, 0, 1),
                    "The untouched column must be left alone.");
            });
        }

        #endregion

        #region 2.3 Template column binding

        [TestMethod]
        [TestProperty("Description", "Verifies a template column with no CellTemplate renders an empty cell rather than the item's ToString().")]
        public void VerifyTemplateColumnWithNoCellTemplateRendersEmptyCell()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableViewShell(MakeShapedPeople(), 500, 700);

                tableView.Columns.Add(new TableViewTemplateColumn { Header = "Under test" });

                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var wrapper = GetRowCell(GetProjectedRow(tableView, 0), 0);
                if (wrapper == null)
                {
                    return;
                }

                var presenter = GetCellContent(wrapper) as ContentPresenter;
                if (presenter == null)
                {
                    Verify.Fail("A template column should still generate a ContentPresenter when CellTemplate is null.");
                    return;
                }

                Verify.IsNull(presenter.ContentTemplate,
                    "With no CellTemplate there is nothing to template the cell with.");

                var texts = TableViewTestHelpers.FindVisualChildrenByType<TextBlock>(presenter)
                    .Select(textBlock => textBlock.Text)
                    .Where(text => !string.IsNullOrEmpty(text))
                    .ToList();

                if (texts.Count > 0)
                {
                    Verify.Fail($"An unconfigured template column rendered text: '{string.Join("', '", texts)}'.");
                }
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies assigning a new CellTemplate to a loaded template column rebuilds its realized cells.")]
        public void VerifyCellTemplateChangeAfterLoadRebuildsRealizedCells()
        {
            TableView tableView = null;
            TableViewTemplateColumn column = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableViewShell(MakeShapedPeople(), 500, 700);

                column = new TableViewTemplateColumn
                {
                    Header = "Under test",
                    CellTemplate = CreateBoundTextTemplate("Name"),
                };

                tableView.Columns.Add(column);

                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Asha", GetCellText(tableView, 0, 0),
                    "Precondition: the first template cell renders through the first template.");

                column.CellTemplate = CreateBoundTextTemplate("Role");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Designer", GetCellText(tableView, 0, 0),
                    "A CellTemplate change must rebuild the realized cell content.");

                var row = GetProjectedRow(tableView, 0);
                if (row == null)
                {
                    return;
                }

                Verify.AreEqual(GetProjectedItem(tableView, 0), row.DataContext,
                    "Rebuilding cell content must not disturb the row's data item.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a CellTemplate change still rebuilds the cells when the column is removed and re-inserted, or re-assigned, in the same turn.")]
        public void VerifyCellTemplateChangeSurvivesColumnReinsertInSameTurn()
        {
            TableView tableView = null;
            TableViewTemplateColumn column = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableViewShell(MakeShapedPeople(), 500, 700);
                column = new TableViewTemplateColumn { Header = "Under test", CellTemplate = CreateBoundTextTemplate("Name") };
                tableView.Columns.Add(column);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Asha", GetCellText(tableView, 0, 0), "Precondition: the cell renders through the first template.");
                column.CellTemplate = CreateBoundTextTemplate("Role");
                tableView.Columns.RemoveAt(0);
                tableView.Columns.Insert(0, column);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Designer", GetCellText(tableView, 0, 0), "A re-inserted column must keep its pending template change.");
                column.CellTemplate = CreateBoundTextTemplate("DepartmentName");
                tableView.Columns[0] = column;
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
                Verify.AreEqual("Studio", GetCellText(tableView, 0, 0), "A re-assigned column must keep its pending template change."));
        }

        #endregion

        #region 2.4 Live source updates

        [TestMethod]
        [TestProperty("Description", "Verifies an insert into an observable source places the new row at that index.")]
        [TestProperty("data:Position", "{Start, Middle, End}")]
        public void VerifyObservableInsertPlacesRowAtThatPosition()
        {
            var position = ((string)TestContext.DataRow["Position"]).Trim();
            Log.Comment($"Insert position under test: {position}.");

            TableView tableView = null;
            ObservableCollection<ShapedPerson> items = null;
            int index = 0;

            RunOnUIThread.Execute(() =>
            {
                items = new ObservableCollection<ShapedPerson>(MakeShapedPeople());
                tableView = CreateBindingTable(items);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                switch (position)
                {
                    case "Start": index = 0; break;
                    case "Middle": index = 3; break;
                    case "End": index = items.Count; break;
                    default:
                        Verify.Fail($"Unhandled position '{position}'.");
                        return;
                }

                items.Insert(index, new ShapedPerson("Nadia", "Engineer", "Platform"));
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyRowItems(tableView, items, $"after inserting at {position} (index {index})");

                var item = GetProjectedItem(tableView, index) as ShapedPerson;
                Verify.AreEqual("Nadia", item?.Name,
                    $"The inserted row must be at index {index}, was '{item?.Name}'.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies removing an item removes exactly its row and leaves the others in order.")]
        public void VerifyObservableRemoveRemovesOnlyThatRow()
        {
            TableView tableView = null;
            ObservableCollection<ShapedPerson> items = null;
            ShapedPerson removed = null;

            RunOnUIThread.Execute(() =>
            {
                items = new ObservableCollection<ShapedPerson>(MakeShapedPeople());
                tableView = CreateBindingTable(items);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                removed = items[2];
                items.RemoveAt(2);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(5, GetProjectedCount(tableView), "Exactly one row should have gone.");
                VerifyRowItems(tableView, items, "after removing the third item");

                for (var i = 0; i < GetProjectedCount(tableView); i++)
                {
                    Verify.IsFalse(ReferenceEquals(removed, GetProjectedItem(tableView, i)),
                        "The removed item must not still hold a row.");
                }
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies replacing an item updates that row and leaves its neighbours untouched.")]
        public void VerifyObservableReplaceUpdatesRowInPlace()
        {
            TableView tableView = null;
            ObservableCollection<ShapedPerson> items = null;
            ShapedPerson before = null;
            ShapedPerson after = null;

            RunOnUIThread.Execute(() =>
            {
                items = new ObservableCollection<ShapedPerson>(MakeShapedPeople());
                tableView = CreateBindingTable(items);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                before = items[1];
                after = new ShapedPerson("Nadia", "Engineer", "Platform");
                items[1] = after;
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(6, GetProjectedCount(tableView), "A replace must not change the row count.");
                Verify.AreEqual(after, GetProjectedItem(tableView, 1), "Row 1 must carry the replacement item.");
                Verify.IsFalse(ReferenceEquals(before, GetProjectedItem(tableView, 1)),
                    "Row 1 must no longer carry the replaced item.");
                Verify.AreEqual("Nadia", GetCellText(tableView, 1, 0),
                    "The replaced row's cells must re-project against the new item.");

                VerifyRowItems(tableView, items, "after replacing the second item");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a move notification reorders the projected rows.")]
        public void VerifyObservableMoveReordersRows()
        {
            TableView tableView = null;
            ObservableCollection<ShapedPerson> items = null;

            RunOnUIThread.Execute(() =>
            {
                items = new ObservableCollection<ShapedPerson>(MakeShapedPeople());
                tableView = CreateBindingTable(items);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() => items.Move(0, 4));

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyRowItems(tableView, items, "after moving the first item to index 4");

                var moved = GetProjectedItem(tableView, 4) as ShapedPerson;
                Verify.AreEqual("Asha", moved?.Name,
                    $"The moved item should now be at index 4, saw '{moved?.Name}'.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a reset notification discards every stale row and rebuilds from the current contents.")]
        public void VerifyObservableResetRebuildsAllRows()
        {
            TableView tableView = null;
            ObservableCollection<ShapedPerson> items = null;
            List<ShapedPerson> discarded = null;

            RunOnUIThread.Execute(() =>
            {
                items = new ObservableCollection<ShapedPerson>(MakeShapedPeople());
                tableView = CreateBindingTable(items);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                discarded = items.ToList();

                // Clear() raises Reset, which carries no per-item information - the control has to
                // rebuild from the collection rather than from the notification.
                items.Clear();
                items.Add(new ShapedPerson("Nadia", "Engineer", "Platform"));
                items.Add(new ShapedPerson("Owen", "Engineer", "Platform"));
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyRowItems(tableView, items, "after a reset and repopulate");

                for (var i = 0; i < GetProjectedCount(tableView); i++)
                {
                    Verify.IsFalse(discarded.Contains(GetProjectedItem(tableView, i) as ShapedPerson),
                        "No row may survive the reset carrying a discarded item.");
                }
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a burst of mutations in one UI-thread turn settles to the final collection contents.")]
        public void VerifyRapidObservableMutationsSettleToExpectedRows()
        {
            TableView tableView = null;
            ObservableCollection<ShapedPerson> items = null;

            RunOnUIThread.Execute(() =>
            {
                items = new ObservableCollection<ShapedPerson>(MakeShapedPeople());
                tableView = CreateBindingTable(items);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                items.Insert(0, new ShapedPerson("Ada", "Engineer", "Platform"));
                items.RemoveAt(3);
                items[1] = new ShapedPerson("Bea", "Designer", "Studio");
                items.Add(new ShapedPerson("Cy", "Architect", "Research"));
                items.Move(0, 2);
                items.RemoveAt(items.Count - 1);
                items.Insert(2, new ShapedPerson("Dev", "Engineer", "Platform"));
                items[0] = new ShapedPerson("Eve", "Designer", "Studio");
                items.Add(new ShapedPerson("Fay", "Engineer", "Platform"));
                items.RemoveAt(1);
                items.Insert(1, new ShapedPerson("Gus", "Architect", "Research"));
                items.Move(items.Count - 1, 0);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
                VerifyRowItems(tableView, items, "after a burst of twelve mutations"));
        }

        #endregion

        #region 2.5 Item property change notification

        [TestMethod]
        [TestProperty("Description", "Verifies an INotifyPropertyChanged raise on a realized item updates its bound text cell.")]
        public void VerifyItemPropertyChangeUpdatesItsBoundTextCell()
        {
            TableView tableView = null;
            List<ShapedPerson> items = null;

            RunOnUIThread.Execute(() =>
            {
                items = MakeShapedPeople();
                tableView = CreateBindingTable(items);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Diego", GetCellText(tableView, 1, 0), "Precondition: row 1 shows its current name.");
                items[1].Name = "Diego Renamed";
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Diego Renamed", GetCellText(tableView, 1, 0),
                    "A property change on a realized item must reach its bound cell.");
                Verify.AreEqual("Asha", GetCellText(tableView, 0, 0),
                    "Only the changed item's row may change.");
                Verify.AreEqual("Engineer", GetCellText(tableView, 1, 1),
                    "Only the bound column may change.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a property change on an item with no realized row is ignored, and the new value appears once that row realizes.")]
        public void VerifyItemPropertyChangeOnAnUnrealizedItemIsIgnored()
        {
            TableView tableView = null;
            List<ShapedPerson> items = null;

            RunOnUIThread.Execute(() =>
            {
                items = MakeManyShapedPeople(160);
                tableView = CreateBindingTable(items);
                tableView.Height = 300;
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var realized = GetRealizedRows(tableView);
                Verify.IsGreaterThan(realized.Count, 0, "Rows should be realized before scrolling.");
                Verify.IsLessThan(realized.Count, items.Count,
                    "Precondition: the source must be long enough that item 140 is not realized.");
                Verify.IsFalse(realized.Any(row => ReferenceEquals(row.DataContext, items[140])),
                    "Precondition: the item being changed must not have a realized row.");

                // No row exists for this item yet. The raise must be harmless.
                items[140].Name = "Renamed While Offscreen";
            });

            SettleLayout(tableView);

            TableViewSizingTestHelpers.ScrollBodyToItem(tableView, 140);

            RunOnUIThread.Execute(() =>
            {
                var match = GetRealizedRows(tableView)
                    .Select(row => row.DataContext as ShapedPerson)
                    .FirstOrDefault(person => ReferenceEquals(person, items[140]));

                if (match == null)
                {
                    Verify.Fail("The scrolled-to item should have a realized row.");
                    return;
                }

                Verify.AreEqual("Renamed While Offscreen", match.Name,
                    "The item itself should hold the new value.");

                var row = GetRowForItem(tableView, items[140]);
                Verify.AreEqual("Renamed While Offscreen", GetCellText(GetRowCell(row, 0)),
                    "A row realized after the change must show the current value, not a stale one.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies property changes on items of a discarded source do not touch the rows of the current source.")]
        public void VerifyItemPropertyChangeAfterSourceSwapDoesNotTouchNewRows()
        {
            TableView tableView = null;
            List<ShapedPerson> discarded = null;
            List<ShapedPerson> current = null;

            RunOnUIThread.Execute(() =>
            {
                discarded = MakeShapedPeople();
                current = new List<ShapedPerson>
                {
                    new ShapedPerson("Nadia", "Engineer", "Platform"),
                    new ShapedPerson("Owen", "Engineer", "Platform"),
                };

                tableView = CreateBindingTable(discarded);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() => tableView.ItemsSource = current);

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                foreach (var person in discarded)
                {
                    person.Name = "Should Not Appear";
                }
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyRowItems(tableView, current, "after mutating the discarded items");

                Verify.AreEqual("Nadia", GetCellText(tableView, 0, 0),
                    "A discarded item's property change must not write into a current row.");
                Verify.AreEqual("Owen", GetCellText(tableView, 1, 0),
                    "A discarded item's property change must not write into a current row.");
            });
        }

        #endregion

        #region 2.6 Error and edge inputs

        [TestMethod]
        [TestProperty("Description", "Verifies an unsupported ItemsSource fails loudly and leaves the control able to accept a valid source.")]
        public void VerifyUnsupportedItemsSourceThrowsAndLeavesTheControlUsable()
        {
            TableView tableView = null;
            List<ShapedPerson> items = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableViewShell(null, 500, 700);
                tableView.Columns.Add(MakeTextTemplateColumn("Name"));

                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var threw = false;

                try
                {
                    // Not a collection of any kind. TableView's internal projection refuses it
                    // deliberately rather than degrading.
                    tableView.ItemsSource = 42;
                }
                catch (Exception e)
                {
                    threw = true;
                    Log.Comment($"Assigning an unsupported ItemsSource threw {e.GetType().Name}: {e.Message}");
                }

                Verify.IsTrue(threw, "An unsupported ItemsSource must fail loudly rather than silently showing nothing.");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                items = MakeShapedPeople();
                tableView.ItemsSource = items;
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
                VerifyRowItems(tableView, items, "after recovering from an unsupported source"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a source whose enumerator throws does not wedge the control for the next valid source.")]
        public void VerifyThrowingEnumeratorLeavesControlUsable()
        {
            TableView tableView = null;
            List<ShapedPerson> items = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableViewShell(null, 500, 700);
                tableView.Columns.Add(MakeTextTemplateColumn("Name"));

                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                try
                {
                    tableView.ItemsSource = new ThrowingSource();
                }
                catch (Exception e)
                {
                    Log.Comment($"Assigning a throwing source surfaced {e.GetType().Name}: {e.Message}");
                }
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                items = MakeShapedPeople();
                tableView.ItemsSource = items;
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
                VerifyRowItems(tableView, items, "after a throwing source was rejected"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the same item instance appearing twice in an unshaped source produces two independent rows.")]
        public void VerifyDuplicateItemInstancesProduceIndependentRows()
        {
            TableView tableView = null;
            ShapedPerson duplicated = null;

            RunOnUIThread.Execute(() =>
            {
                duplicated = new ShapedPerson("Asha", "Designer", "Studio");

                var items = new List<ShapedPerson>
                {
                    duplicated,
                    new ShapedPerson("Diego", "Engineer", "Platform"),
                    duplicated,
                };

                tableView = CreateBindingTable(items);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(3, GetProjectedCount(tableView),
                    "An unshaped source must project one row per entry, duplicates included.");

                Verify.AreEqual(duplicated, GetProjectedItem(tableView, 0), "Row 0 carries the duplicated instance.");
                Verify.AreEqual(duplicated, GetProjectedItem(tableView, 2), "Row 2 carries the same instance again.");

                var firstRow = GetProjectedRow(tableView, 0);
                var thirdRow = GetProjectedRow(tableView, 2);
                if (firstRow == null || thirdRow == null)
                {
                    return;
                }

                Verify.IsFalse(ReferenceEquals(firstRow, thirdRow),
                    "The two rows must be independent containers, not one container shared by identity.");

                Verify.AreEqual("Asha", GetCellText(tableView, 0, 0), "Both rows render the item's values.");
                Verify.AreEqual("Asha", GetCellText(tableView, 2, 0), "Both rows render the item's values.");
            });
        }

        #endregion

        #region 2.7 CollectionViewSource and ICollectionView

        [TestMethod]
        [TestProperty("Description", "Verifies an ungrouped CollectionViewSource.View renders one row per item in view order, without group headers, and follows changes to its source.")]
        public void VerifyCollectionViewSourceViewRendersFlat()
        {
            TableView tableView = null;
            ObservableCollection<ShapedPerson> items = null;

            RunOnUIThread.Execute(() =>
            {
                items = new ObservableCollection<ShapedPerson>(MakeShapedPeople());
                var cvs = new CollectionViewSource { Source = items };
                Verify.IsNull(cvs.View.CollectionGroups, "An ungrouped CollectionViewSource view has no CollectionGroups.");

                tableView = CreateBindingTable(cvs.View);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyRowItems(tableView, items.ToList(), "ungrouped CollectionViewSource view");
                Verify.AreEqual(0, GroupHeaderCount(tableView), "An ungrouped view must not produce group headers.");

                items.Insert(1, new ShapedPerson("Zoe", "Engineer", "Platform"));
                items.RemoveAt(items.Count - 1);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() => VerifyRowItems(tableView, items.ToList(), "after changes to the view's source"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a grouped CollectionViewSource.View (IsSourceGrouped) renders a header per CollectionGroups entry over its GroupItems, in the view's group order.")]
        public void VerifyGroupedCollectionViewSourceRendersGroupsInViewOrder()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                var cvs = new CollectionViewSource { Source = MakePersonGroups(), IsSourceGrouped = true };
                Verify.AreEqual(3, cvs.View.CollectionGroups.Count, "The grouped view exposes one CollectionGroups entry per group.");

                tableView = CreateBindingTable(cvs.View);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                // Studio before Platform: the view's order, not key order.
                VerifyProjection(tableView,
                    new List<string> { "#Studio(2)", "Asha", "Ines", "#Platform(3)", "Diego", "Rafa", "Owen", "#Research(1)", "Mei" },
                    "grouped CollectionViewSource view");
                Verify.AreEqual(3, GroupHeaderCount(tableView), "One header per group.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a grouped CollectionViewSource.View follows item adds, group adds and group removes.")]
        public void VerifyGroupedCollectionViewSourceFollowsGroupChanges()
        {
            TableView tableView = null;
            ObservableCollection<PersonGroup> groups = null;

            RunOnUIThread.Execute(() =>
            {
                groups = MakePersonGroups();
                var cvs = new CollectionViewSource { Source = groups, IsSourceGrouped = true };
                tableView = CreateBindingTable(cvs.View);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                groups[1].Add(new ShapedPerson("Zoe", "Engineer", "Platform"));
                groups.Add(new PersonGroup("Legal") { new ShapedPerson("Kai", "Counsel", "Legal") });
                groups.RemoveAt(2);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyProjection(tableView,
                    new List<string> { "#Studio(2)", "Asha", "Ines", "#Platform(4)", "Diego", "Rafa", "Owen", "Zoe", "#Legal(1)", "Kai" },
                    "after an item add, a group add and a group remove");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a column sort over an ICollectionView raises Sorting only: the view keeps its order and Sorted is not raised.")]
        public void VerifyColumnSortOnCollectionViewRaisesSortingOnly()
        {
            TableView tableView = null;
            int sorting = 0;
            int sorted = 0;

            RunOnUIThread.Execute(() =>
            {
                var cvs = new CollectionViewSource { Source = MakePersonGroups(), IsSourceGrouped = true };
                tableView = CreateBindingTable(cvs.View);
                tableView.Sorting += (sender, args) => sorting++;
                tableView.Sorted += (sender, args) => sorted++;
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(tableView.SortByColumn(tableView.Columns[0], SortDirection.Descending),
                    "The control does not sort a view it does not own.");
                Verify.IsFalse(tableView.ToggleSortDirection(tableView.Columns[0]),
                    "A header toggle does not sort the view either.");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(2, sorting, "Each request raises Sorting so the app can sort its view.");
                Verify.AreEqual(0, sorted, "Nothing was sorted, so Sorted is not raised.");
                Verify.AreEqual(SortDirection.None, tableView.Columns[0].SortDirection, "No arrow is lit for a sort that did not happen.");
                VerifyProjection(tableView,
                    new List<string> { "#Studio(2)", "Asha", "Ines", "#Platform(3)", "Diego", "Rafa", "Owen", "#Research(1)", "Mei" },
                    "the view's order stands");
            });
        }

        // A CollectionViewSource whose View is shaped (Filter set), over MakeShapedPeople.
        private static CollectionViewSource MakeShapingSource(out ObservableCollection<ShapedPerson> items)
        {
            items = new ObservableCollection<ShapedPerson>(MakeShapedPeople());
            var cvs = new CollectionViewSource { Source = items };
            ((ICollectionViewShaping)cvs.View).Filter = item => true;
            return cvs;
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a header click, SortByColumn and ToggleSortDirection on an ICollectionViewShaping view write the column's SortMemberPath to the view's SortDescriptions, the rows follow the view, and Sorting/Sorted are raised.")]
        public void VerifyHeaderSortOnShapingCollectionViewSortsTheView()
        {
            TableView tableView = null;
            CollectionViewSource cvs = null;
            ICollectionViewShaping shaping = null;
            int sorting = 0;
            int sorted = 0;

            RunOnUIThread.Execute(() =>
            {
                cvs = MakeShapingSource(out _);
                shaping = cvs.View as ICollectionViewShaping;
                Verify.IsNotNull(shaping, "A shaped CollectionViewSource view implements ICollectionViewShaping.");

                tableView = CreateBindingTable(cvs.View);
                tableView.Sorting += (sender, args) => sorting++;
                tableView.Sorted += (sender, args) => sorted++;
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() => TableViewSortingTestHelpers.InvokeHeader(tableView, 0));
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(1, shaping.SortDescriptions.Count, "The header click wrote one SortDescription.");
                Verify.AreEqual("Name", shaping.SortDescriptions[0].PropertyName);
                Verify.AreEqual(CollectionViewSortDirection.Ascending, shaping.SortDescriptions[0].Direction);
                Verify.AreEqual(0, cvs.SortDescriptions.Count, "The header sort is the view's, not the CollectionViewSource's.");
                Verify.AreEqual(SortDirection.Ascending, tableView.Columns[0].SortDirection, "The arrow follows the view's sort.");
                VerifyProjection(tableView, new List<string> { "Asha", "Diego", "Ines", "Mei", "Owen", "Rafa" }, "after the header click");
                Verify.AreEqual(1, sorting);
                Verify.AreEqual(1, sorted);

                Verify.IsTrue(tableView.ToggleSortDirection(tableView.Columns[0]), "The toggle sorts the view.");
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(CollectionViewSortDirection.Descending, shaping.SortDescriptions[0].Direction);
                VerifyProjection(tableView, new List<string> { "Rafa", "Owen", "Mei", "Ines", "Diego", "Asha" }, "after the toggle");

                Verify.IsTrue(tableView.SortByColumn(tableView.Columns[1], SortDirection.Ascending), "SortByColumn sorts the view.");
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(1, shaping.SortDescriptions.Count, "The column's sort replaces the previous one.");
                Verify.AreEqual("Role", shaping.SortDescriptions[0].PropertyName);
                Verify.AreEqual(SortDirection.None, tableView.Columns[0].SortDirection);
                Verify.AreEqual(SortDirection.Ascending, tableView.Columns[1].SortDirection);
                Verify.AreEqual("Architect", Person(GetProjectedItems(tableView).First()).Role);
                Verify.AreEqual(3, sorting);
                Verify.AreEqual(3, sorted);

                // A sort applied to the view by someone else moves the arrow.
                shaping.SortDescriptions.Clear();
                shaping.SortDescriptions.Add(new SortDescription("Name", CollectionViewSortDirection.Descending));
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(SortDirection.Descending, tableView.Columns[0].SortDirection, "The arrow follows a sort applied to the view.");
                Verify.AreEqual(SortDirection.None, tableView.Columns[1].SortDirection);
                VerifyProjection(tableView, new List<string> { "Rafa", "Owen", "Mei", "Ines", "Diego", "Asha" }, "after the view was sorted directly");

                Verify.IsTrue(tableView.ClearSort(), "ClearSort clears the view's sort.");
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(0, shaping.SortDescriptions.Count);
                Verify.AreEqual(SortDirection.None, tableView.Columns[0].SortDirection);
                VerifyProjection(tableView, new List<string> { "Asha", "Diego", "Mei", "Rafa", "Ines", "Owen" }, "after ClearSort");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a CustomSortComparer column sorts an ICollectionViewShaping view through its CustomSort, a path column's sort replaces it, and a comparer fault leaves the view's previous sort.")]
        public void VerifyCustomSortComparerColumnSortsShapingCollectionView()
        {
            TableView tableView = null;
            ICollectionViewShaping shaping = null;

            RunOnUIThread.Execute(() =>
            {
                var cvs = MakeShapingSource(out _);
                shaping = (ICollectionViewShaping)cvs.View;
                tableView = CreateBindingTable(cvs.View);
                tableView.Columns[0].CustomSortComparer = new LengthThenOrdinalComparer();
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() => TableViewSortingTestHelpers.InvokeHeader(tableView, 0));
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNotNull(shaping.CustomSort, "The comparer column sorts the view through its CustomSort.");
                Verify.AreEqual(0, shaping.SortDescriptions.Count);
                Verify.AreEqual(SortDirection.Ascending, tableView.Columns[0].SortDirection);
                VerifyProjection(tableView, new List<string> { "Mei", "Asha", "Ines", "Owen", "Rafa", "Diego" }, "comparer ascending");

                Verify.IsTrue(tableView.ToggleSortDirection(tableView.Columns[0]));
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(SortDirection.Descending, tableView.Columns[0].SortDirection, "The arrow stays on the comparer column.");
                VerifyProjection(tableView, new List<string> { "Diego", "Rafa", "Owen", "Ines", "Asha", "Mei" }, "comparer descending");

                Verify.IsTrue(tableView.SortByColumn(tableView.Columns[1], SortDirection.Ascending));
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(shaping.CustomSort, "A SortDescription replaces the CustomSort.");
                Verify.AreEqual("Role", shaping.SortDescriptions[0].PropertyName);
                Verify.AreEqual(SortDirection.None, tableView.Columns[0].SortDirection);

                tableView.Columns[0].CustomSortComparer = new ThrowingSortComparer();
                var returned = true;
                Verify.AreEqual("no exception", TableViewShapingTestHelpers.ThrownTypeName(
                    () => returned = tableView.SortByColumn(tableView.Columns[0], SortDirection.Ascending)),
                    "A comparer fault must not escape SortByColumn.");
                Verify.IsFalse(returned, "SortByColumn reports that the sort was not applied.");
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(shaping.CustomSort, "The view's previous sort is put back.");
                Verify.AreEqual(1, shaping.SortDescriptions.Count);
                Verify.AreEqual("Role", shaping.SortDescriptions[0].PropertyName);
                Verify.AreEqual(SortDirection.None, tableView.Columns[0].SortDirection);
                Verify.AreEqual(SortDirection.Ascending, tableView.Columns[1].SortDirection, "The previous arrow stays.");
                Verify.AreEqual("Architect", Person(GetProjectedItems(tableView).First()).Role);

                Verify.IsTrue(tableView.ClearSort());
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(shaping.CustomSort);
                Verify.AreEqual(0, shaping.SortDescriptions.Count);
                VerifyProjection(tableView, new List<string> { "Asha", "Diego", "Mei", "Rafa", "Ines", "Owen" }, "after ClearSort");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies source adds, removes and replaces on a sorted, filtered CollectionViewSource reach the TableView as incremental view changes, with no Reset, and the selected row stays selected.")]
        public void VerifyIncrementalShapingCollectionViewChangesUpdateRows()
        {
            TableView tableView = null;
            ObservableCollection<ShapedPerson> items = null;
            var changes = new List<global::Windows.Foundation.Collections.CollectionChange>();

            RunOnUIThread.Execute(() =>
            {
                var cvs = MakeShapingSource(out items);
                cvs.SortDescriptions.Add(new SortDescription("Name", CollectionViewSortDirection.Ascending));
                ((ICollectionViewShaping)cvs.View).Filter = item => ((ShapedPerson)item).Role != "Architect";
                cvs.View.VectorChanged += (sender, args) => changes.Add(args.CollectionChange);
                tableView = CreateBindingTable(cvs.View);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyProjection(tableView, new List<string> { "Asha", "Diego", "Ines", "Owen", "Rafa" }, "sorted, without the architect");
                tableView.Select(3);
                Verify.AreEqual("Owen", Person(tableView.SelectedItem).Name, "Precondition: Owen is selected.");
                items.Add(new ShapedPerson("Bea", "Engineer", "Platform"));
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyProjection(tableView, new List<string> { "Asha", "Bea", "Diego", "Ines", "Owen", "Rafa" }, "after an add");
                Verify.AreEqual("Owen", Person(tableView.SelectedItem).Name, "The selection stays on its row after an add.");
                items.RemoveAt(1); // Diego
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyProjection(tableView, new List<string> { "Asha", "Bea", "Ines", "Owen", "Rafa" }, "after a remove");
                Verify.AreEqual("Owen", Person(tableView.SelectedItem).Name, "The selection stays on its row after a remove.");
                items[0] = new ShapedPerson("Zed", "Designer", "Studio"); // replaces Asha
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyProjection(tableView, new List<string> { "Bea", "Ines", "Owen", "Rafa", "Zed" }, "after a replace");
                Verify.AreEqual("Owen", Person(tableView.SelectedItem).Name, "The selection stays on its row after a replace.");
                Verify.IsFalse(changes.Contains(global::Windows.Foundation.Collections.CollectionChange.Reset), "The view applied every change incrementally.");
                Verify.AreEqual(4, changes.Count, "Insert, remove, then remove and insert for the moved replacement.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that with IsLiveSortingRequested a header sort on a CollectionViewSource view is live: a row whose sort value changes moves with an ItemRemoved and ItemInserted, no Reset, and stays selected without a SelectionChanged.")]
        public void VerifyLiveSortingCollectionViewMovesRow()
        {
            TableView tableView = null;
            ObservableCollection<ShapedPerson> items = null;
            var changes = new List<global::Windows.Foundation.Collections.CollectionChange>();
            int selectionChanged = 0;

            RunOnUIThread.Execute(() =>
            {
                var cvs = MakeShapingSource(out items);
                cvs.IsLiveSortingRequested = true;
                Verify.IsTrue(((ICollectionViewLiveShaping)cvs.View).IsLiveSorting == true, "The CollectionViewSource turns live sorting on in its view.");
                cvs.View.VectorChanged += (sender, args) => changes.Add(args.CollectionChange);
                tableView = CreateBindingTable(cvs.View);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() => TableViewSortingTestHelpers.InvokeHeader(tableView, 0));
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyProjection(tableView, new List<string> { "Asha", "Diego", "Ines", "Mei", "Owen", "Rafa" }, "sorted by name");
                tableView.Select(0);
                Verify.AreEqual("Asha", Person(tableView.SelectedItem).Name, "Precondition: Asha is selected.");
                tableView.SelectionChanged += (sender, args) => selectionChanged++;
                changes.Clear();

                items.First(person => person.Name == "Asha").Name = "Paz";
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyProjection(tableView, new List<string> { "Diego", "Ines", "Mei", "Owen", "Paz", "Rafa" }, "after the live move");
                Verify.AreEqual(2, changes.Count, "The row moved with one remove and one insert.");
                Verify.IsFalse(changes.Contains(global::Windows.Foundation.Collections.CollectionChange.Reset), "A live move is not a Reset.");
                Verify.AreEqual("Paz", Person(tableView.SelectedItem).Name, "The moved row stays selected.");
                Verify.AreEqual(4, tableView.SelectedIndex, "The selection follows the row to its new index.");
                Verify.AreEqual(0, selectionChanged, "The selected item did not change, so SelectionChanged is not raised.");
                Verify.AreEqual(SortDirection.Ascending, tableView.Columns[0].SortDirection, "The arrow stays.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a CollectionViewSource View with no descriptors offers ICollectionViewShaping, so a header click sorts it through SortDescriptions and the TableView keeps the same View.")]
        public void VerifyHeaderSortOnDescriptorlessCollectionViewSourceView()
        {
            TableView tableView = null;
            CollectionViewSource cvs = null;
            ICollectionView view = null;

            RunOnUIThread.Execute(() =>
            {
                cvs = new CollectionViewSource { Source = new ObservableCollection<ShapedPerson>(MakeShapedPeople()) };
                view = cvs.View;
                Verify.IsNotNull(view as ICollectionViewShaping, "A View over a vector is shapeable before any descriptor is set.");
                tableView = CreateBindingTable(view);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() => TableViewSortingTestHelpers.InvokeHeader(tableView, 0));
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(1, ((ICollectionViewShaping)view).SortDescriptions.Count, "The header click wrote a SortDescription.");
                Verify.AreEqual(0, cvs.SortDescriptions.Count, "The header sort is the view's, not the CollectionViewSource's.");
                Verify.IsTrue(ReferenceEquals(view, cvs.View) || view.Equals(cvs.View), "Starting to sort keeps the same View.");
                Verify.AreEqual(SortDirection.Ascending, tableView.Columns[0].SortDirection);
                VerifyProjection(tableView, new List<string> { "Asha", "Diego", "Ines", "Mei", "Owen", "Rafa" }, "after the header click");
            });
        }

        // A table over the groups of MakePersonGroups as flat rows, its ItemsSource bound to the CollectionViewSource
        // (so the binding follows each new View), with one Key column.
        private static TableView CreateGroupKeyTable(CollectionViewSource cvs)
        {
            var tableView = CreateTableView(cvs.View, headers: new[] { "Key" }, width: 500, height: 700);
            tableView.SetBinding(TableView.ItemsSourceProperty, new Binding { Source = cvs });
            return tableView;
        }

        private static List<string> RowKeys(TableView tableView)
            => GetProjectedItems(tableView).Select(item => (item as PersonGroup)?.Key ?? "<not a PersonGroup>").ToList();

        [TestMethod]
        [TestProperty("Description", "Verifies a header sort survives the view rebuilds IsSourceGrouped causes: the grouped view does not throw and shows no arrow, and the next flat view of the same data is sorted again, as the table's sort, without Sorting or Sorted.")]
        public void VerifyHeaderSortSurvivesIsSourceGroupedRebuild()
        {
            TableView tableView = null;
            CollectionViewSource cvs = null;
            int sorting = 0;
            int sorted = 0;

            RunOnUIThread.Execute(() =>
            {
                cvs = new CollectionViewSource { Source = MakePersonGroups() };
                tableView = CreateGroupKeyTable(cvs);
                LoadContent(tableView);
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(tableView.SortByColumn(tableView.Columns[0], SortDirection.Ascending), "Precondition: the Key column sorts.");
                tableView.Sorting += (sender, args) => sorting++;
                tableView.Sorted += (sender, args) => sorted++;
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifySequence(new List<string> { "Platform", "Research", "Studio" }, RowKeys(tableView), "sorted by the header");
                Verify.AreEqual("no exception", ThrownTypeName(() => cvs.IsSourceGrouped = true),
                    "The header sort is the view's, so IsSourceGrouped finds no rule on the CollectionViewSource.");
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreSame(cvs.View, tableView.ItemsSource, "Precondition: the binding shows the grouped View.");
                Verify.IsFalse(cvs.View is ICollectionViewShaping, "Precondition: an IsSourceGrouped view cannot be sorted.");
                Verify.AreEqual(SortDirection.None, tableView.Columns[0].SortDirection, "No arrow over a view the sort is not on.");
                cvs.IsSourceGrouped = false;

                var shaping = (ICollectionViewShaping)cvs.View;
                Verify.AreSame(cvs.View, tableView.ItemsSource, "Precondition: the binding shows the new flat View.");
                Verify.AreEqual(1, shaping.SortDescriptions.Count, "The header sort is written to the new view of the same data.");
                Verify.AreEqual("Key", shaping.SortDescriptions[0].PropertyName);
                Verify.AreEqual(CollectionViewSortDirection.Ascending, shaping.SortDescriptions[0].Direction);
                Verify.AreEqual(0, cvs.SortDescriptions.Count, "The CollectionViewSource keeps only the app's rules.");
                Verify.AreEqual(SortDirection.Ascending, tableView.Columns[0].SortDirection, "The arrow is back at once.");
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifySequence(new List<string> { "Platform", "Research", "Studio" }, RowKeys(tableView), "sorted again");
                Verify.AreEqual(SortDirection.Ascending, tableView.Columns[0].SortDirection, "The arrow stays after the dispatcher turn.");
                Verify.AreEqual(0, sorting, "Re-applying the sort raises no Sorting.");
                Verify.AreEqual(0, sorted, "Re-applying the sort raises no Sorted.");

                // The re-applied sort is the table's, so it toggles like any header sort.
                Verify.IsTrue(tableView.ToggleSortDirection(tableView.Columns[0]));
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(CollectionViewSortDirection.Descending, ((ICollectionViewShaping)cvs.View).SortDescriptions[0].Direction);
                VerifySequence(new List<string> { "Studio", "Research", "Platform" }, RowKeys(tableView), "toggled");
                Verify.AreEqual(1, sorting);
                Verify.AreEqual(1, sorted);
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a header sort is cleared, silently, when the CollectionViewSource's View is rebuilt over a different SourceCollection, as WPF's DataGrid clears its sort for new data.")]
        public void VerifyHeaderSortClearedForNewSourceCollection()
        {
            TableView tableView = null;
            CollectionViewSource cvs = null;
            int sorting = 0;
            int sorted = 0;

            RunOnUIThread.Execute(() =>
            {
                cvs = new CollectionViewSource { Source = new ObservableCollection<ShapedPerson>(MakeShapedPeople()) };
                tableView = CreateBindingTable(cvs.View);
                tableView.SetBinding(TableView.ItemsSourceProperty, new Binding { Source = cvs });
                LoadContent(tableView);
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() => TableViewSortingTestHelpers.InvokeHeader(tableView, 0));
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(SortDirection.Ascending, tableView.Columns[0].SortDirection, "Precondition: the header sorted.");
                tableView.Sorting += (sender, args) => sorting++;
                tableView.Sorted += (sender, args) => sorted++;
                cvs.Source = new ObservableCollection<ShapedPerson>(MakeShapedPeople());
                Verify.AreSame(cvs.View, tableView.ItemsSource, "Precondition: the binding shows the new View.");
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(0, ((ICollectionViewShaping)cvs.View).SortDescriptions.Count, "New data does not get the header sort.");
                Verify.AreEqual(SortDirection.None, tableView.Columns[0].SortDirection);
                VerifyProjection(tableView, new List<string> { "Asha", "Diego", "Mei", "Rafa", "Ines", "Owen" }, "the new data in its own order");
                Verify.AreEqual(0, sorting);
                Verify.AreEqual(0, sorted);
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a sort rule added to the CollectionViewSource replaces the header sort on its view and the arrow follows the rule, and a later rebuild of the view does not bring the header sort back.")]
        public void VerifyCollectionViewSourceSortChangeReplacesHeaderSort()
        {
            TableView tableView = null;
            CollectionViewSource cvs = null;

            RunOnUIThread.Execute(() =>
            {
                cvs = new CollectionViewSource { Source = MakePersonGroups() };
                tableView = CreateGroupKeyTable(cvs);
                LoadContent(tableView);
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() => Verify.IsTrue(tableView.SortByColumn(tableView.Columns[0], SortDirection.Ascending)));
            SettleLayout(tableView);

            RunOnUIThread.Execute(() => cvs.SortDescriptions.Add(new SortDescription("Key", CollectionViewSortDirection.Descending)));
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var shaping = (ICollectionViewShaping)cvs.View;
                Verify.AreEqual(1, shaping.SortDescriptions.Count, "The rule replaces the header sort.");
                Verify.AreEqual(CollectionViewSortDirection.Descending, shaping.SortDescriptions[0].Direction);
                Verify.AreEqual(SortDirection.Descending, tableView.Columns[0].SortDirection, "The arrow follows the rule.");
                VerifySequence(new List<string> { "Studio", "Research", "Platform" }, RowKeys(tableView), "sorted by the rule");

                cvs.SortDescriptions.Clear();
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(0, ((ICollectionViewShaping)cvs.View).SortDescriptions.Count);
                Verify.AreEqual(SortDirection.None, tableView.Columns[0].SortDirection);
                cvs.IsSourceGrouped = true;
                cvs.IsSourceGrouped = false;
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(0, ((ICollectionViewShaping)cvs.View).SortDescriptions.Count, "The replaced header sort is not re-applied.");
                Verify.AreEqual(SortDirection.None, tableView.Columns[0].SortDirection);
                VerifySequence(new List<string> { "Studio", "Platform", "Research" }, RowKeys(tableView), "source order");

                // A comparer column sorts through the view's CustomSort, so a CollectionViewSource CustomSort replaces
                // it with no SortDescriptions change.
                tableView.Columns[0].CustomSortComparer = new GroupSizeComparer();
                Verify.IsTrue(tableView.SortByColumn(tableView.Columns[0], SortDirection.Descending));
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var shaping = (ICollectionViewShaping)cvs.View;
                Verify.IsNotNull(shaping.CustomSort, "Precondition: the comparer column sorts through the view's CustomSort.");
                Verify.AreEqual(0, shaping.SortDescriptions.Count);
                VerifySequence(new List<string> { "Platform", "Studio", "Research" }, RowKeys(tableView), "largest group first");
                cvs.CustomSort = (left, right) => string.CompareOrdinal(((PersonGroup)left).Key, ((PersonGroup)right).Key);
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifySequence(new List<string> { "Platform", "Research", "Studio" }, RowKeys(tableView), "sorted by the CollectionViewSource's comparer");
                Verify.AreEqual(SortDirection.None, tableView.Columns[0].SortDirection, "The arrow follows: the CollectionViewSource's comparer is no column's.");
                cvs.CustomSort = null;
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(((ICollectionViewShaping)cvs.View).CustomSort, "Clearing the CollectionViewSource's comparer clears the one it copied.");
                cvs.IsSourceGrouped = true;
                cvs.IsSourceGrouped = false;
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(((ICollectionViewShaping)cvs.View).CustomSort, "The replaced comparer sort is not re-applied.");
                Verify.AreEqual(SortDirection.None, tableView.Columns[0].SortDirection);
                VerifySequence(new List<string> { "Studio", "Platform", "Research" }, RowKeys(tableView), "source order again");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a header sort survives IsSourceGrouped turned off under a CollectionViewSource DeferRefresh: View is replaced once, when the deferral closes, by a view that has the CollectionViewSource's rules, and the TableView re-applies its sort to it.")]
        public void VerifyHeaderSortSurvivesIsSourceGroupedRebuildUnderDeferral()
        {
            TableView tableView = null;
            CollectionViewSource cvs = null;

            RunOnUIThread.Execute(() =>
            {
                cvs = new CollectionViewSource { Source = MakePersonGroups() };
                tableView = CreateGroupKeyTable(cvs);
                LoadContent(tableView);
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() => Verify.IsTrue(tableView.SortByColumn(tableView.Columns[0], SortDirection.Ascending)));
            SettleLayout(tableView);

            RunOnUIThread.Execute(() => cvs.IsSourceGrouped = true);
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var groupedView = cvs.View;
                using (cvs.DeferRefresh())
                {
                    cvs.IsSourceGrouped = false;
                    Verify.AreSame(groupedView, cvs.View, "Under the deferral, View is still the grouped view.");
                    Verify.AreSame(groupedView, tableView.ItemsSource, "So is the binding's.");
                }

                Verify.AreNotSame(groupedView, cvs.View, "Closing the deferral publishes the new flat View.");
                Verify.AreSame(cvs.View, tableView.ItemsSource, "The binding shows it.");
                var shaping = (ICollectionViewShaping)cvs.View;
                Verify.AreEqual(1, shaping.SortDescriptions.Count, "Closing the deferral keeps the header sort.");
                Verify.AreEqual("Key", shaping.SortDescriptions[0].PropertyName);
                Verify.AreEqual(CollectionViewSortDirection.Ascending, shaping.SortDescriptions[0].Direction);
                Verify.AreEqual(SortDirection.Ascending, tableView.Columns[0].SortDirection);
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifySequence(new List<string> { "Platform", "Research", "Studio" }, RowKeys(tableView), "sorted again");
                Verify.AreEqual(SortDirection.Ascending, tableView.Columns[0].SortDirection, "The arrow stays after the dispatcher turn.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a header sort whose column was removed is not re-applied to a rebuilt view of the same data, whether the column left while the sort was dormant (over an IsSourceGrouped view) or while it was on the view.")]
        public void VerifyHeaderSortOfRemovedColumnNotRestored()
        {
            TableView tableView = null;
            CollectionViewSource cvs = null;
            TableViewColumn keyColumn = null;

            RunOnUIThread.Execute(() =>
            {
                cvs = new CollectionViewSource { Source = MakePersonGroups() };
                tableView = CreateGroupKeyTable(cvs);
                keyColumn = tableView.Columns[0];
                LoadContent(tableView);
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(tableView.SortByColumn(keyColumn, SortDirection.Ascending));
                cvs.IsSourceGrouped = true;
                tableView.Columns.Remove(keyColumn);
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() => cvs.IsSourceGrouped = false);
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(0, ((ICollectionViewShaping)cvs.View).SortDescriptions.Count, "A dormant sort whose column left is not re-applied.");
                Verify.AreEqual(SortDirection.None, keyColumn.SortDirection);
                VerifySequence(new List<string> { "Studio", "Platform", "Research" }, RowKeys(tableView), "source order");

                tableView.Columns.Add(keyColumn);
                Verify.IsTrue(tableView.SortByColumn(keyColumn, SortDirection.Descending));
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                tableView.Columns.Remove(keyColumn);
                cvs.IsSourceGrouped = true;
                cvs.IsSourceGrouped = false;
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(0, ((ICollectionViewShaping)cvs.View).SortDescriptions.Count, "A sort whose column left is not re-applied.");
                Verify.AreEqual(SortDirection.None, keyColumn.SortDirection);
                VerifySequence(new List<string> { "Studio", "Platform", "Research" }, RowKeys(tableView), "source order");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies SortByColumn(column, None) drops that column's dormant header sort over an IsSourceGrouped view, so the next flat view of the same data is not sorted again.")]
        public void VerifySortToNoneDropsDormantHeaderSort()
        {
            TableView tableView = null;
            CollectionViewSource cvs = null;

            RunOnUIThread.Execute(() =>
            {
                cvs = new CollectionViewSource { Source = MakePersonGroups() };
                tableView = CreateGroupKeyTable(cvs);
                LoadContent(tableView);
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(tableView.SortByColumn(tableView.Columns[0], SortDirection.Ascending));
                cvs.IsSourceGrouped = true;
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(SortDirection.None, tableView.Columns[0].SortDirection, "Precondition: no arrow over the grouped view.");
                Verify.IsFalse(tableView.SortByColumn(tableView.Columns[0], SortDirection.None), "Nothing is lit, so nothing is cleared now.");
                cvs.IsSourceGrouped = false;
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(0, ((ICollectionViewShaping)cvs.View).SortDescriptions.Count, "The cleared dormant sort is not re-applied.");
                Verify.AreEqual(SortDirection.None, tableView.Columns[0].SortDirection);
                VerifySequence(new List<string> { "Studio", "Platform", "Research" }, RowKeys(tableView), "source order");
            });
        }

        // Key and Count columns over the CollectionViewSource's View, bound so a rebuilt View is adopted.
        private static TableView CreateGroupKeyCountTable(CollectionViewSource cvs)
        {
            var tableView = CreateTableView(cvs.View, headers: new[] { "Key", "Count" }, width: 500, height: 700);
            tableView.SetBinding(TableView.ItemsSourceProperty, new Binding { Source = cvs });
            return tableView;
        }

        // Sorts Key ascending on the flat View, then groups it, so the header sort is dormant.
        private static void SortKeyThenGroup(TableView tableView, CollectionViewSource cvs)
        {
            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(tableView.SortByColumn(tableView.Columns[0], SortDirection.Ascending), "Precondition: the Key column sorts.");
                cvs.IsSourceGrouped = true;
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(cvs.View is ICollectionViewShaping, "Precondition: an IsSourceGrouped view cannot be sorted.");
                Verify.AreEqual(SortDirection.None, tableView.Columns[0].SortDirection, "Precondition: no arrow over the grouped view.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a Sorting handler that orders the data itself over an IsSourceGrouped view drops the dormant header sort of another column, so the next flat view of the same data keeps the handler's order.")]
        public void VerifySortingHandlerOverGroupedViewDropsDormantHeaderSort()
        {
            VerifySortingHandlerOverGroupedViewDropsDormantHeaderSortCore(
                tableView => tableView.ToggleSortDirection(tableView.Columns[1]), unsubscribeInHandler: false);
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a Sorting handler raised by SortByColumn over an IsSourceGrouped view drops the dormant header sort of another column.")]
        public void VerifySortingHandlerOverGroupedViewDropsDormantHeaderSortOnSortByColumn()
        {
            VerifySortingHandlerOverGroupedViewDropsDormantHeaderSortCore(
                tableView => tableView.SortByColumn(tableView.Columns[1], SortDirection.Ascending), unsubscribeInHandler: false);
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a one-shot Sorting handler that unsubscribes itself over an IsSourceGrouped view still drops the dormant header sort of another column.")]
        public void VerifyOneShotSortingHandlerOverGroupedViewDropsDormantHeaderSort()
        {
            VerifySortingHandlerOverGroupedViewDropsDormantHeaderSortCore(
                tableView => tableView.ToggleSortDirection(tableView.Columns[1]), unsubscribeInHandler: true);
        }

        private void VerifySortingHandlerOverGroupedViewDropsDormantHeaderSortCore(
            Func<TableView, bool> requestSort, bool unsubscribeInHandler)
        {
            TableView tableView = null;
            CollectionViewSource cvs = null;
            ObservableCollection<PersonGroup> groups = null;
            int sorting = 0;

            RunOnUIThread.Execute(() =>
            {
                groups = MakePersonGroups();
                cvs = new CollectionViewSource { Source = groups };
                tableView = CreateGroupKeyCountTable(cvs);
                LoadContent(tableView);
            });
            SettleLayout(tableView);

            SortKeyThenGroup(tableView, cvs);

            RunOnUIThread.Execute(() =>
            {
                TypedEventHandler<TableView, TableViewSortingEventArgs> handler = null;
                handler = (sender, args) =>
                {
                    sorting++;
                    if (unsubscribeInHandler)
                    {
                        sender.Sorting -= handler;
                    }
                    // The app orders the data by Count, descending.
                    var ordered = groups.OrderByDescending(g => g.Count).ToList();
                    for (int i = 0; i < ordered.Count; i++)
                    {
                        groups.Move(groups.IndexOf(ordered[i]), i);
                    }
                };
                tableView.Sorting += handler;
                Verify.IsFalse(requestSort(tableView), "The grouped view takes no header sort.");
                Verify.AreEqual(1, sorting, "Precondition: the handler ran.");
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() => cvs.IsSourceGrouped = false);
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var shaping = (ICollectionViewShaping)cvs.View;
                Verify.AreSame(cvs.View, tableView.ItemsSource, "Precondition: the binding shows the new flat View.");
                Verify.AreEqual(0, shaping.SortDescriptions.Count, "The dormant Key sort is not re-applied.");
                Verify.IsNull(shaping.CustomSort, "No comparer sort is written either.");
                Verify.AreEqual(SortDirection.None, tableView.Columns[0].SortDirection, "No arrow on Key.");
                Verify.AreEqual(SortDirection.None, tableView.Columns[1].SortDirection, "No arrow on Count.");
                VerifySequence(new List<string> { "Platform", "Studio", "Research" }, RowKeys(tableView), "the handler's Count order");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a header click over an IsSourceGrouped view with no Sorting handler keeps another column's dormant header sort, so the next flat view of the same data is sorted by it again.")]
        public void VerifyHeaderClickWithoutHandlerOverGroupedViewKeepsDormantHeaderSort()
        {
            TableView tableView = null;
            CollectionViewSource cvs = null;

            RunOnUIThread.Execute(() =>
            {
                cvs = new CollectionViewSource { Source = MakePersonGroups() };
                tableView = CreateGroupKeyCountTable(cvs);
                LoadContent(tableView);
            });
            SettleLayout(tableView);

            SortKeyThenGroup(tableView, cvs);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(tableView.ToggleSortDirection(tableView.Columns[1]), "The grouped view takes no header sort.");
                cvs.IsSourceGrouped = false;
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var shaping = (ICollectionViewShaping)cvs.View;
                Verify.AreSame(cvs.View, tableView.ItemsSource, "Precondition: the binding shows the new flat View.");
                Verify.AreEqual(1, shaping.SortDescriptions.Count, "The dormant Key sort is re-applied.");
                Verify.AreEqual("Key", shaping.SortDescriptions[0].PropertyName);
                Verify.AreEqual(SortDirection.Ascending, tableView.Columns[0].SortDirection, "The Key arrow is back.");
                Verify.AreEqual(SortDirection.None, tableView.Columns[1].SortDirection, "No arrow on Count.");
                VerifySequence(new List<string> { "Platform", "Research", "Studio" }, RowKeys(tableView), "sorted by Key again");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a header sort on a plain collection survives ItemsSource set to null and back to the same collection, without Sorting or Sorted.")]
        public void VerifyHeaderSortSurvivesItemsSourceNullAndBack()
        {
            TableView tableView = null;
            ObservableCollection<ShapedPerson> items = null;
            int sorting = 0;
            int sorted = 0;

            RunOnUIThread.Execute(() =>
            {
                items = new ObservableCollection<ShapedPerson>(MakeShapedPeople());
                tableView = CreateBindingTable(items);
                LoadContent(tableView);
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(tableView.SortByColumn(tableView.Columns[0], SortDirection.Descending));
                tableView.Sorting += (sender, args) => sorting++;
                tableView.Sorted += (sender, args) => sorted++;
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() => tableView.ItemsSource = null);
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(SortDirection.None, tableView.Columns[0].SortDirection, "No arrow without rows.");
                tableView.ItemsSource = items;
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(SortDirection.Descending, tableView.Columns[0].SortDirection, "The header sort is back.");
                VerifyProjection(tableView, new List<string> { "Rafa", "Owen", "Mei", "Ines", "Diego", "Asha" }, "sorted again");
                Verify.AreEqual(0, sorting);
                Verify.AreEqual(0, sorted);
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a header sort is not kept across a view of other data that cannot be sorted (an IsSourceGrouped view): returning to the first collection shows it unsorted.")]
        public void VerifyHeaderSortNotRestoredAfterOtherUnsortableView()
        {
            TableView tableView = null;
            ObservableCollection<ShapedPerson> items = null;

            RunOnUIThread.Execute(() =>
            {
                items = new ObservableCollection<ShapedPerson>(MakeShapedPeople());
                tableView = CreateBindingTable(items);
                LoadContent(tableView);
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() => Verify.IsTrue(tableView.SortByColumn(tableView.Columns[0], SortDirection.Descending)));
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var other = new CollectionViewSource { Source = MakePersonGroups(), IsSourceGrouped = true };
                Verify.IsFalse(other.View is ICollectionViewShaping, "Precondition: the other view cannot be sorted.");
                tableView.ItemsSource = other.View;
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() => tableView.ItemsSource = items);
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(SortDirection.None, tableView.Columns[0].SortDirection, "The header sort went with the other data.");
                VerifyProjection(tableView, new List<string> { "Asha", "Diego", "Mei", "Rafa", "Ines", "Owen" }, "source order");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies grouping through the CollectionViewSource replaces a header sort on its view, as WPF's ApplyPropertiesToView replaces a DataGrid's: the view takes the CollectionViewSource's empty sort, the arrow goes off with one Sorted and no Sorting, and ungrouping does not bring the sort back.")]
        public void VerifyCollectionViewSourceGroupChangeReplacesHeaderSort()
        {
            TableView tableView = null;
            CollectionViewSource cvs = null;
            ICollectionView view = null;
            int sorting = 0;
            int sorted = 0;
            TableViewColumn sortedColumn = null;
            SortDirection sortedDirection = SortDirection.Ascending;

            RunOnUIThread.Execute(() =>
            {
                cvs = new CollectionViewSource { Source = new ObservableCollection<ShapedPerson>(MakeShapedPeople()) };
                view = cvs.View;
                tableView = CreateBindingTable(view);
                LoadContent(tableView);
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(tableView.SortByColumn(tableView.Columns[0], SortDirection.Ascending));
                tableView.Sorting += (sender, args) => sorting++;
                tableView.Sorted += (sender, args) =>
                {
                    sorted++;
                    sortedColumn = args.Column;
                    sortedDirection = args.Direction;
                };
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() => cvs.GroupDescriptions.Add(new PropertyGroupDescription("DepartmentName")));
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreSame(view, tableView.ItemsSource, "Grouping keeps the View.");
                Verify.AreEqual(0, ((ICollectionViewShaping)view).SortDescriptions.Count, "The group change copied the CollectionViewSource's empty sort over the header sort.");
                Verify.AreEqual(SortDirection.None, tableView.Columns[0].SortDirection, "The arrow follows the view.");
                Verify.AreEqual(0, sorting);
                Verify.AreEqual(1, sorted, "Sorted reports the cleared sort.");
                Verify.IsNull(sortedColumn);
                Verify.AreEqual(SortDirection.None, sortedDirection);
                VerifyProjection(tableView,
                    new List<string> { "#Studio(2)", "Asha", "Ines", "#Platform(3)", "Diego", "Rafa", "Owen", "#Research(1)", "Mei" },
                    "grouped, in source order within the groups");
                cvs.GroupDescriptions.Clear();
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(SortDirection.None, tableView.Columns[0].SortDirection);
                VerifyProjection(tableView, new List<string> { "Asha", "Diego", "Mei", "Rafa", "Ines", "Owen" }, "flat again, in source order");
                Verify.AreEqual(0, sorting);
                Verify.AreEqual(1, sorted);
            });

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(tableView.SortByColumn(tableView.Columns[0], SortDirection.Descending), "The column sorts again.");
                Verify.AreEqual(SortDirection.Descending, tableView.Columns[0].SortDirection);
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyProjection(tableView, new List<string> { "Rafa", "Owen", "Mei", "Ines", "Diego", "Asha" }, "sorted by Name, descending");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a CustomSortComparer header sort is re-applied silently to a rebuilt view of the same data: the view's CustomSort sorts the rows, the comparer column stays lit across the dispatcher turn, and no Sorting or Sorted is raised.")]
        public void VerifyCustomComparerHeaderSortRestoredSilently()
        {
            TableView tableView = null;
            CollectionViewSource cvs = null;
            int sorting = 0;
            int sorted = 0;

            RunOnUIThread.Execute(() =>
            {
                cvs = new CollectionViewSource { Source = MakePersonGroups() };
                tableView = CreateGroupKeyTable(cvs);
                tableView.Columns[0].CustomSortComparer = new GroupSizeComparer();
                LoadContent(tableView);
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(tableView.SortByColumn(tableView.Columns[0], SortDirection.Descending));
                tableView.Sorting += (sender, args) => sorting++;
                tableView.Sorted += (sender, args) => sorted++;
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifySequence(new List<string> { "Platform", "Studio", "Research" }, RowKeys(tableView), "largest group first");
                cvs.IsSourceGrouped = true;
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(SortDirection.None, tableView.Columns[0].SortDirection, "No arrow over the grouped view.");
                cvs.IsSourceGrouped = false;
                var shaping = (ICollectionViewShaping)cvs.View;
                Verify.IsNotNull(shaping.CustomSort, "The comparer sorts the new view again.");
                Verify.AreEqual(0, shaping.SortDescriptions.Count);
                Verify.AreEqual(SortDirection.Descending, tableView.Columns[0].SortDirection, "The comparer column is lit at once.");
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifySequence(new List<string> { "Platform", "Studio", "Research" }, RowKeys(tableView), "sorted again by the comparer");
                Verify.AreEqual(SortDirection.Descending, tableView.Columns[0].SortDirection, "The comparer column stays lit after the dispatcher turn.");
                Verify.AreEqual(0, sorting);
                Verify.AreEqual(0, sorted);

                Verify.IsTrue(tableView.ClearSort(), "The re-applied sort is the table's, so ClearSort clears it.");
                Verify.IsNull(((ICollectionViewShaping)cvs.View).CustomSort);
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a header sort on a plain ObservableCollection sorts the rows through the table's own view: the collection keeps its order, and a later add and remove reach the rows as one Add and one Remove at their sorted positions.")]
        public void VerifyHeaderSortOnPlainCollectionSortsThroughInternalView()
        {
            TableView tableView = null;
            ObservableCollection<ShapedPerson> items = null;
            var actions = new List<string>();

            RunOnUIThread.Execute(() =>
            {
                items = new ObservableCollection<ShapedPerson>(MakeShapedPeople());
                tableView = CreateBindingTable(items);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() => TableViewSortingTestHelpers.InvokeHeader(tableView, 0));
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(SortDirection.Ascending, tableView.Columns[0].SortDirection);
                Verify.IsTrue(ReferenceEquals(items, tableView.ItemsSource), "ItemsSource stays the app's collection.");
                VerifySequence(new List<string> { "Asha", "Diego", "Mei", "Rafa", "Ines", "Owen" }, items.Select(p => p.Name).ToList(),
                    "the app's collection keeps its order");
                VerifyProjection(tableView, new List<string> { "Asha", "Diego", "Ines", "Mei", "Owen", "Rafa" }, "after the header click");

                GetRowsRepeater(tableView).ItemsSourceView.CollectionChanged += (s, e) => actions.Add(e.Action.ToString());
                items.Add(new ShapedPerson("Bea", "Engineer", "Platform"));
                items.Remove(items.First(p => p.Name == "Owen"));
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyProjection(tableView, new List<string> { "Asha", "Bea", "Diego", "Ines", "Mei", "Rafa" }, "after an add and a remove");
                Verify.AreEqual("Add,Remove", string.Join(",", actions), "each change reaches the rows as it happened, not as a Reset");
                Verify.AreEqual(SortDirection.Ascending, tableView.Columns[0].SortDirection, "The arrow stays.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies an app's grouped ICollectionView whose group contains itself loads: the cycle is followed once, so exactly the top group and its one real subgroup are shown, with every leaf row once.")]
        public void VerifyAppViewGroupThatContainsItselfLoads()
        {
            TableView tableView = null;
            List<object> people = null;

            RunOnUIThread.Execute(() =>
            {
                people = MakeShapedPeople().Cast<object>().ToList();
                // A leaf as a platform group is: its Group is its items, so its rows are shown.
                var leaf = AppViewGroup.WithItems(null, people);
                leaf.Group = leaf.GroupItems;
                var cycle = new AppViewGroup { Group = "Cycle" };
                cycle.GroupItems.Add(cycle);
                cycle.GroupItems.Add(leaf);
                // A top-level group whose Group is a group with subgroups: a multi-level view, as CollectionViewSource's.
                var top = AppViewGroup.WithItems(cycle, people);
                var groups = new AppObservableVector<object>();
                groups.Add(top);
                tableView = CreateBindingTable(new AppCollectionView(people, groups));
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var projected = GetProjectedItems(tableView);
                var rows = projected.OfType<ShapedPerson>().ToList();
                var headers = projected.Count - rows.Count;
                Log.Comment($"Projected: {headers} group headers, {rows.Count} rows.");
                // The top group (whose Group is Cycle) and Leaf. Cycle inside itself is skipped as visited; without that
                // check each level repeats Cycle and Leaf until the depth cap.
                Verify.AreEqual(2, headers, "The top group and its one real subgroup are shown.");
                Verify.AreEqual(people.Count, rows.Count, "Every leaf row is shown once.");
                Verify.AreEqual(rows.Count, rows.Distinct().Count(), "No row is shown twice.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies an app's grouped ICollectionView with a chain of distinct groups deeper than 64 levels loads: the walk stops at 64 levels below the top group, which is shown as a leaf, so 65 headers are shown and nothing deeper.")]
        public void VerifyAppViewGroupChainDeeperThanCapIsTruncated()
        {
            const int depth = 70;
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                var people = MakeShapedPeople().Cast<object>().ToList();
                // levels[i]'s only subgroup is levels[i + 1]; the deepest holds the people.
                var levels = Enumerable.Range(0, depth + 1).Select(i => new AppViewGroup { Group = $"Level {i}" }).ToList();
                for (var i = 0; i < depth; i++)
                {
                    levels[i].GroupItems.Add(levels[i + 1]);
                }
                foreach (var person in people)
                {
                    levels[depth].GroupItems.Add(person);
                }
                var top = AppViewGroup.WithItems(levels[0], people);
                var groups = new AppObservableVector<object>();
                groups.Add(top);
                tableView = CreateBindingTable(new AppCollectionView(people, groups));
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var projected = GetProjectedItems(tableView);
                var rows = projected.OfType<ShapedPerson>().Count();
                Log.Comment($"Projected: {projected.Count - rows} group headers, {rows} rows.");
                // The top group (level 0) and levels[1..64]; levels[64] is shown as a leaf (its Group is a string, so it has
                // no rows), and levels[65..70] and the people below them are not reached.
                Verify.AreEqual(65, projected.Count - rows, "The top group and 64 levels of subgroups are shown.");
                Verify.AreEqual(0, rows, "Nothing below the cap is shown.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies an app's multi-level group whose GroupItems hands out a new subgroup object on every GetAt shows every subgroup and every leaf row: a subgroup is never mistaken for one already visited.")]
        public void VerifyAppViewGroupWithProjectedSubgroupsShowsEveryLeaf()
        {
            TableView tableView = null;
            List<object> people = null;

            RunOnUIThread.Execute(() =>
            {
                people = MakeShapedPeople().Cast<object>().ToList();
                var byRole = people.GroupBy(person => ((ShapedPerson)person).Role)
                    .Select(group => (Key: group.Key, Items: group.ToList()))
                    .ToList();
                var top = AppViewGroup.WithItems(new ProjectingAppViewGroup("All", byRole), people);
                var groups = new AppObservableVector<object>();
                groups.Add(top);
                tableView = CreateBindingTable(new AppCollectionView(people, groups));
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                // Collected between the reads, so a freed subgroup's address can be handed to the next one.
                GC.Collect();
                GC.WaitForPendingFinalizers();
                tableView.CollapseAllGroups();
                tableView.ExpandAllGroups();
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var projected = GetProjectedItems(tableView);
                var rows = projected.OfType<ShapedPerson>().ToList();
                Verify.AreEqual(1 + 3, projected.Count - rows.Count, "The top group and one subgroup per role are shown.");
                VerifySequence(people.Cast<ShapedPerson>().OrderBy(person => person.Role == "Designer" ? 0 : person.Role == "Engineer" ? 1 : 2)
                        .Select(person => person.Name).ToList(),
                    rows.Select(person => person.Name).ToList(), "every leaf row, in subgroup order");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies an app's grouped ICollectionView (INotifyPropertyChanged) that swaps its CollectionGroups and raises PropertyChanged(\"CollectionGroups\") from a group getter while TableView reads the groups (ExpandAllGroups, CollapseAllGroups, a group's items changing) does not crash, and the rows end up showing the new groups.")]
        [TestProperty("data:Trigger", "{ExpandAllGroups, CollapseAllGroups, GroupItemsChanged}")]
        public void VerifyAppViewSwappingGroupsWhileTheyAreReadShowsNewGroups()
        {
            var trigger = ((string)TestContext.DataRow["Trigger"]).Trim();
            TableView tableView = null;
            AppCollectionView view = null;
            List<object> people = null;
            var hooks = new List<HookedAppViewGroup>();
            AppViewGroup firstGroup = null;
            var swaps = 0;

            RunOnUIThread.Execute(() =>
            {
                people = MakeShapedPeople().Cast<object>().ToList();
                // One group per department; each group's Group is a group whose GroupItems getter is app code the rows'
                // rebuild calls.
                var groups = new AppObservableVector<object>();
                foreach (var department in people.GroupBy(person => ((ShapedPerson)person).DepartmentName))
                {
                    var hook = new HookedAppViewGroup(department.Key, department);
                    hooks.Add(hook);
                    var group = AppViewGroup.WithItems(hook, department);
                    firstGroup ??= group;
                    groups.Add(group);
                }
                view = new AppCollectionView(people, groups);
                tableView = CreateBindingTable(view);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            if (trigger == "ExpandAllGroups")
            {
                RunOnUIThread.Execute(() => tableView.CollapseAllGroups());
                SettleLayout(tableView);
            }

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(3, GroupHeaderCount(tableView), "Precondition: one header per department.");
                Action swap = () =>
                {
                    // Each old group's hook fires as the walk (over a copy of the old groups) reads it; only the
                    // first read swaps.
                    if (swaps > 0)
                    {
                        return;
                    }
                    swaps++;
                    // New groups, one per role, while the old ones are being walked.
                    var byRole = new AppObservableVector<object>();
                    foreach (var role in people.GroupBy(person => ((ShapedPerson)person).Role))
                    {
                        byRole.Add(AppViewGroup.WithItems(role.Key, role));
                    }
                    view.ReplaceGroups(byRole);
                };
                foreach (var hook in hooks)
                {
                    hook.OnGroupItemsRead = swap;
                }

                switch (trigger)
                {
                    case "ExpandAllGroups":
                        tableView.ExpandAllGroups();
                        break;
                    case "CollapseAllGroups":
                        tableView.CollapseAllGroups();
                        break;
                    default:
                        firstGroup.GroupItems.RemoveAt(0);
                        break;
                }
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(1, swaps, $"{trigger}: the groups were swapped from inside the rows' rebuild.");
                VerifySequence(new[] { "Designer", "Engineer", "Architect" }, GroupKeys(tableView), $"{trigger}: the rows show the new groups");
                var rows = GetProjectedItems(tableView).OfType<ShapedPerson>().Count();
                Verify.AreEqual(trigger == "CollapseAllGroups" ? 0 : people.Count, rows,
                    $"{trigger}: the new groups' rows follow the expansion state");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies an app's ICollectionView that, once TableView listens to it, returns new CollectionGroups on every read and raises PropertyChanged(\"CollectionGroups\") during each read does not hang the UI thread: TableView stops re-reading the groups after a bounded number of attempts and the rows show the groups it read last.")]
        public void VerifyAppViewWhoseGroupsNeverSettleDoesNotHang()
        {
            TableView tableView = null;
            AppCollectionView view = null;
            List<object> people = null;
            var reads = 0;

            RunOnUIThread.Execute(() =>
            {
                people = MakeShapedPeople().Cast<object>().ToList();
                view = new AppCollectionView(people, MakeDepartmentGroups(people));
                tableView = CreateBindingTable(view);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(3, GroupHeaderCount(tableView), "Precondition: one header per department.");
                // TableView subscribed to PropertyChanged when it loaded; every later read changes the groups again.
                view.OnCollectionGroupsRead = () =>
                {
                    reads++;
                    return MakeDepartmentGroups(people);
                };
                view.ReplaceGroups(MakeDepartmentGroups(people));
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                view.OnCollectionGroupsRead = null;
                // Each re-attach loop stops after 8; nested loops (an attach's Update attaching again) stay well under 200.
                Verify.IsTrue(reads >= 8 && reads < 200, $"The groups were re-read until the cap, a bounded number of times ({reads}).");
                Verify.AreEqual(3, GroupHeaderCount(tableView), "The rows show one consistent set of groups: one header per department.");
                Verify.AreEqual(people.Count, GetProjectedItems(tableView).OfType<ShapedPerson>().Count(), "Every person is shown once under the groups read last.");
            });
        }

        private static AppObservableVector<object> MakeDepartmentGroups(List<object> people)
        {
            var groups = new AppObservableVector<object>();
            foreach (var department in people.GroupBy(person => ((ShapedPerson)person).DepartmentName))
            {
                groups.Add(AppViewGroup.WithItems(department.Key, department));
            }
            return groups;
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a header click on an app's own ICollectionView, which has no ICollectionViewShaping, raises Sorting for the app to sort, and neither reorders the rows nor lights the arrow.")]
        public void VerifyHeaderSortOnAppCollectionViewRaisesSortingWithoutReordering()
        {
            TableView tableView = null;
            int sorting = 0;
            int sorted = 0;

            RunOnUIThread.Execute(() =>
            {
                var view = new AppCollectionView(MakeShapedPeople());
                Verify.IsNull((object)view as ICollectionViewShaping, "Precondition: the app's view cannot be sorted through ICollectionViewShaping.");
                tableView = CreateBindingTable(view);
                tableView.Sorting += (sender, args) => sorting++;
                tableView.Sorted += (sender, args) => sorted++;
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() => TableViewSortingTestHelpers.InvokeHeader(tableView, 0));
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(1, sorting, "The header click raises Sorting so the app can sort its view.");
                Verify.AreEqual(0, sorted, "Nothing was sorted, so Sorted is not raised.");
                Verify.AreEqual(SortDirection.None, tableView.Columns[0].SortDirection, "No arrow is lit for a sort that did not happen.");
                VerifyProjection(tableView, new List<string> { "Asha", "Diego", "Mei", "Rafa", "Ines", "Owen" }, "the view's order stands");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a header click on an app's ICollectionViewShaping view whose CanSort is false raises Sorting for the app and writes nothing to the view, as WPF's DataGrid checks CanSort.")]
        public void VerifyHeaderSortOnAppShapingViewThatCannotSortRaisesSortingOnly()
        {
            TableView tableView = null;
            AppShapingView view = null;
            int sorting = 0;

            RunOnUIThread.Execute(() =>
            {
                view = new AppShapingView(MakeShapedPeople()) { CanSortValue = false };
                tableView = CreateBindingTable(view);
                tableView.Sorting += (sender, args) => sorting++;
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() => TableViewSortingTestHelpers.InvokeHeader(tableView, 0));
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(1, sorting, "The header click raises Sorting so the app can sort its view.");
                Verify.AreEqual(0, view.SortDescriptions.Count, "Nothing is written to a view that cannot sort.");
                Verify.AreEqual(SortDirection.None, tableView.Columns[0].SortDirection, "No arrow is lit for a sort that did not happen.");
                VerifyProjection(tableView, new List<string> { "Asha", "Diego", "Mei", "Rafa", "Ines", "Owen" }, "the view's order stands");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies TableView sorts an app's own view that implements ICollectionViewShaping through that view's SortDescriptions, and lights the arrow for a sort the app writes there: the contract is the interface, not the framework's view.")]
        public void VerifyHeaderSortOnAppShapingViewWritesItsSortDescriptions()
        {
            TableView tableView = null;
            AppShapingView view = null;
            int sorted = 0;

            RunOnUIThread.Execute(() =>
            {
                view = new AppShapingView(MakeShapedPeople());
                Verify.IsNotNull((object)view as ICollectionViewShaping, "Precondition: the app's view implements ICollectionViewShaping.");
                tableView = CreateBindingTable(view);
                tableView.Sorted += (sender, args) => sorted++;
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(tableView.SortByColumn(tableView.Columns[0], SortDirection.Descending), "The view can be sorted through ICollectionViewShaping.");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(1, view.SortDescriptions.Count, "TableView wrote the column's sort to the app's view.");
                Verify.AreEqual("Name", view.SortDescriptions[0].PropertyName);
                Verify.AreEqual(CollectionViewSortDirection.Descending, view.SortDescriptions[0].Direction);
                Verify.AreEqual(1, view.DeferredRefreshCount, "TableView wrote the sort under one DeferRefresh.");
                Verify.AreEqual(1, sorted);
                Verify.AreEqual(SortDirection.Descending, tableView.Columns[0].SortDirection);
                VerifyProjection(tableView, new List<string> { "Rafa", "Owen", "Mei", "Ines", "Diego", "Asha" }, "the app's view sorted itself");

                view.SortDescriptions.Clear();
                view.SortDescriptions.Add(new SortDescription("Name", CollectionViewSortDirection.Ascending));
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(SortDirection.Ascending, tableView.Columns[0].SortDirection, "A sort the app writes to its view lights the matching column.");
                VerifyProjection(tableView, new List<string> { "Asha", "Diego", "Ines", "Mei", "Owen", "Rafa" }, "the app's own sort");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the selected row follows its item, not its index, across a header sort and back to source order.")]
        public void VerifySelectionFollowsItemAcrossHeaderSort()
        {
            TableView tableView = null;
            ShapedPerson owen = null;

            RunOnUIThread.Execute(() =>
            {
                var items = new ObservableCollection<ShapedPerson>(MakeShapedPeople());
                owen = items.Last();
                tableView = CreateBindingTable(items);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                tableView.Select(5);
                Verify.IsTrue(ReferenceEquals(owen, tableView.SelectedItem), "Precondition: Owen is selected.");
                Verify.IsTrue(tableView.SortByColumn(tableView.Columns[0], SortDirection.Descending), "Name descending sorts.");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(ReferenceEquals(owen, tableView.SelectedItem), "The selection stays on Owen.");
                Verify.AreEqual(1, tableView.SelectedIndex, "Owen is second in Name descending order.");
                Verify.IsTrue(tableView.ClearSort(), "The sort clears.");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(ReferenceEquals(owen, tableView.SelectedItem), "The selection stays on Owen after the sort clears.");
                Verify.AreEqual(5, tableView.SelectedIndex, "Owen is back at his source index.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a Filter set through ICollectionViewShaping and a Refresh after an item edit update the TableView's rows.")]
        public void VerifyFilterAndRefreshOnShapingCollectionViewUpdateRows()
        {
            TableView tableView = null;
            ICollectionViewShaping shaping = null;
            ObservableCollection<ShapedPerson> items = null;

            RunOnUIThread.Execute(() =>
            {
                var cvs = MakeShapingSource(out items);
                shaping = (ICollectionViewShaping)cvs.View;
                tableView = CreateBindingTable(cvs.View);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyRowItems(tableView, items.ToList(), "unfiltered");
                shaping.Filter = item => ((ShapedPerson)item).Role == "Engineer";
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyProjection(tableView, new List<string> { "Diego", "Rafa", "Owen" }, "filtered to engineers");

                // A property edit is not a collection change; Refresh re-applies the filter.
                items[0].Role = "Engineer";
                shaping.Refresh();
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyProjection(tableView, new List<string> { "Asha", "Diego", "Rafa", "Owen" }, "after Refresh");
                items.Add(new ShapedPerson("Zoe", "Engineer", "Platform"));
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyProjection(tableView, new List<string> { "Asha", "Diego", "Rafa", "Owen", "Zoe" }, "after a source add");
                shaping.Filter = null;
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() => VerifyRowItems(tableView, items.ToList(), "after the filter was cleared"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies GroupDescriptions on a CollectionViewSource render group headers keyed by the group value, in first-appearance order, and sort within them.")]
        public void VerifyGroupDescriptionsOnShapingCollectionViewRenderGroups()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                var cvs = MakeShapingSource(out _);
                cvs.GroupDescriptions.Add(new PropertyGroupDescription("DepartmentName"));
                Verify.IsNotNull(cvs.View.CollectionGroups, "Grouping produces CollectionGroups.");
                Verify.IsNotNull(cvs.View as ICollectionViewShaping, "The grouped view is shapeable too.");

                tableView = CreateBindingTable(cvs.View);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyProjection(tableView,
                    new List<string> { "#Studio(2)", "Asha", "Ines", "#Platform(3)", "Diego", "Rafa", "Owen", "#Research(1)", "Mei" },
                    "grouped by DepartmentName");
                Verify.AreEqual("Studio", GetGroupInfo(tableView, 0).Key, "The header key is the group's value, not the computed group object.");

                TableViewSortingTestHelpers.InvokeHeader(tableView, 0);
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                // Groups follow first appearance in the sorted items: Asha (Studio), Diego (Platform), Mei (Research).
                VerifyProjection(tableView,
                    new List<string> { "#Studio(2)", "Asha", "Ines", "#Platform(3)", "Diego", "Owen", "Rafa", "#Research(1)", "Mei" },
                    "grouped and sorted by Name");
                Verify.AreEqual(SortDirection.Ascending, tableView.Columns[0].SortDirection);
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a collapsed CollectionViewSource group stays collapsed when the view recomputes its groups after a source change or Refresh.")]
        public void VerifyCollapsedCollectionViewGroupSurvivesRecompute()
        {
            TableView tableView = null;
            ICollectionViewShaping shaping = null;
            ObservableCollection<ShapedPerson> items = null;

            RunOnUIThread.Execute(() =>
            {
                var cvs = MakeShapingSource(out items);
                cvs.GroupDescriptions.Add(new PropertyGroupDescription("DepartmentName"));
                shaping = (ICollectionViewShaping)cvs.View;
                tableView = CreateBindingTable(cvs.View);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() => tableView.CollapseGroup(GetGroupInfo(tableView, 0).Key));
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(GetGroupInfo(tableView, 0).IsExpanded, "Precondition: Studio is collapsed.");

                // Only the view is referenced: it owns its shaping, so it regroups even once its CollectionViewSource is collected.
                GC.Collect();
                items.Add(new ShapedPerson("Zoe", "Designer", "Studio"));
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var studio = GetGroupInfo(tableView, 0);
                Verify.AreEqual("Studio", studio.Key);
                Verify.IsFalse(studio.IsExpanded, "The group stays collapsed after the view recomputed its groups.");
                Verify.AreEqual(3, studio.ItemCount, "The collapsed group took the new item.");
                Verify.IsFalse(GetProjectedLabels(tableView, includeCount: false).Contains("Asha"), "A collapsed group's rows stay hidden.");
                Verify.IsTrue(GetGroupInfo(tableView, 1).IsExpanded, "The other groups stay expanded.");

                shaping.Refresh();
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(GetGroupInfo(tableView, 0).IsExpanded, "The group stays collapsed after Refresh.");
                Verify.IsFalse(GetProjectedLabels(tableView, includeCount: false).Contains("Zoe"));
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies two GroupDescriptions render a header per group level, that collapsing a group hides its subgroups, and that a source add reaches a new subgroup.")]
        public void VerifyNestedCollectionViewGroupsRenderSubgroupHeaders()
        {
            TableView tableView = null;
            ObservableCollection<ShapedPerson> items = null;

            RunOnUIThread.Execute(() =>
            {
                var cvs = MakeShapingSource(out items);
                cvs.GroupDescriptions.Add(new PropertyGroupDescription("DepartmentName"));
                cvs.GroupDescriptions.Add(new PropertyGroupDescription("Role"));
                tableView = CreateBindingTable(cvs.View);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyProjection(tableView,
                    new List<string> { "#Studio(2)", "#Designer(2)", "Asha", "Ines", "#Platform(3)", "#Engineer(3)", "Diego", "Rafa", "Owen", "#Research(1)", "#Architect(1)", "Mei" },
                    "grouped by DepartmentName, then Role");
                Verify.AreEqual("Designer", GetGroupInfo(tableView, 1).Key, "A subgroup header's key is the subgroup's value.");

                tableView.CollapseGroup("Studio");
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyProjection(tableView,
                    new List<string> { "#Studio(2)", "#Platform(3)", "#Engineer(3)", "Diego", "Rafa", "Owen", "#Research(1)", "#Architect(1)", "Mei" },
                    "a collapsed group hides its subgroups");

                items.Add(new ShapedPerson("Zoe", "Architect", "Platform"));
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyProjection(tableView,
                    new List<string> { "#Studio(2)", "#Platform(4)", "#Engineer(3)", "Diego", "Rafa", "Owen", "#Architect(1)", "Zoe", "#Research(1)", "#Architect(1)", "Mei" },
                    "a source add starts a subgroup");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a live add that starts a new group followed, in the same UI turn, by GroupDescriptions.Clear() does not crash when the queued group read runs, and the rows are flat afterwards.")]
        public void VerifyNewGroupThenUngroupInOneTurnLeavesFlatRows()
        {
            TableView tableView = null;
            CollectionViewSource cvs = null;
            ObservableCollection<ShapedPerson> items = null;

            RunOnUIThread.Execute(() =>
            {
                cvs = MakeShapingSource(out items);
                cvs.GroupDescriptions.Add(new PropertyGroupDescription("DepartmentName"));
                tableView = CreateBindingTable(cvs.View);
                LoadContent(tableView);
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                items.Add(new ShapedPerson("Kai", "Counsel", "Legal"));
                cvs.GroupDescriptions.Clear();
                Verify.IsNull(cvs.View.CollectionGroups, "Precondition: the view stopped grouping.");
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyRowItems(tableView, items.ToList(), "flat after the add and the ungroup");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a CollectionViewSource view that starts grouping, regroups and stops grouping stays the TableView's ItemsSource, as WPF keeps its view: the rows follow it, a regroup keeps a collapsed group collapsed, and grouping again restores the headers.")]
        public void VerifyCollectionViewGroupingToggleKeepsView()
        {
            TableView tableView = null;
            CollectionViewSource cvs = null;
            ICollectionView view = null;
            ObservableCollection<ShapedPerson> items = null;

            RunOnUIThread.Execute(() =>
            {
                cvs = MakeShapingSource(out items);
                view = cvs.View;
                tableView = CreateBindingTable(view);
                LoadContent(tableView);
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyRowItems(tableView, items.ToList(), "before grouping");
                cvs.GroupDescriptions.Add(new PropertyGroupDescription("DepartmentName"));
                Verify.AreSame(view, cvs.View, "Grouping keeps the CollectionViewSource's View.");
                Verify.IsNotNull(view.CollectionGroups);
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreSame(view, tableView.ItemsSource);
                VerifyProjection(tableView,
                    new List<string> { "#Studio(2)", "Asha", "Ines", "#Platform(3)", "Diego", "Rafa", "Owen", "#Research(1)", "Mei" },
                    "grouped in place");
                tableView.CollapseGroup("Platform");
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(GetGroupInfo(tableView, 1).IsExpanded, "Precondition: Platform is collapsed.");
                var groups = view.CollectionGroups;
                cvs.SortDescriptions.Add(new SortDescription("Name", CollectionViewSortDirection.Descending));
                Verify.AreSame(view, cvs.View, "A regroup keeps the View.");
                Verify.AreSame(groups, view.CollectionGroups, "A regroup keeps the CollectionGroups object.");

                // A shaping view's regroup is read at once, not one dispatcher turn later: Platform (collapsed),
                // Research, Mei, Studio, Ines, Asha.
                Verify.AreEqual(6, GetProjectedCount(tableView), "Rows after the regroup, before the dispatcher runs.");
                Verify.AreEqual("Mei", Person(GetProjectedItem(tableView, 2)).Name, "Row 2 after the regroup, before the dispatcher runs.");
                Verify.AreEqual("Asha", Person(GetProjectedItem(tableView, 5)).Name, "Row 5 after the regroup, before the dispatcher runs.");
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyProjection(tableView,
                    new List<string> { "#Platform(3)", "#Research(1)", "Mei", "#Studio(2)", "Ines", "Asha" },
                    "regrouped and sorted by Name, descending");
            });

            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(GetGroupInfo(tableView, 0).IsExpanded, "The collapsed group stays collapsed across the regroup.");
                cvs.GroupDescriptions.Clear();
                Verify.AreSame(view, cvs.View, "Ungrouping keeps the View.");
                Verify.IsNull(view.CollectionGroups);
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreSame(view, tableView.ItemsSource);
                VerifyRowItems(tableView, items.OrderByDescending(p => p.Name, StringComparer.Ordinal).ToList(), "flat again, sorted by Name, descending");
                cvs.GroupDescriptions.Add(new PropertyGroupDescription("DepartmentName"));
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyProjection(tableView,
                    new List<string> { "#Platform(3)", "#Research(1)", "Mei", "#Studio(2)", "Ines", "Asha" },
                    "grouped again; group expansion is the control's and is kept");
            });
        }

        #endregion
    }

    // A CollectionViewSource group: the group object is itself the item list (no ItemsPath).
    internal sealed class PersonGroup : ObservableCollection<ShapedPerson>
    {
        public PersonGroup(string key)
        {
            Key = key;
        }

        public string Key { get; }

        public override string ToString() => Key;
    }

    // Orders PersonGroup rows by their number of people.
    internal sealed class GroupSizeComparer : ITableViewSortComparer
    {
        public int Compare(object left, object right) => ((left as PersonGroup)?.Count ?? 0).CompareTo((right as PersonGroup)?.Count ?? 0);
    }

    internal static class TableViewBindingTestHelpers
    {
        // MakeShapedPeople bucketed by department, in an order that is not key order.
        internal static ObservableCollection<PersonGroup> MakePersonGroups()
        {
            var groups = new ObservableCollection<PersonGroup>();
            foreach (var person in MakeShapedPeople())
            {
                var group = groups.FirstOrDefault(g => g.Key == person.DepartmentName);
                if (group == null)
                {
                    group = new PersonGroup(person.DepartmentName);
                    groups.Add(group);
                }
                group.Add(person);
            }
            return groups;
        }

        // Two text template columns over Name and Role, tall enough that the six-item fixtures fully realize.
        internal static TableView CreateBindingTable(object itemsSource)
            => CreateTableView(itemsSource, headers: new[] { "Name", "Role" }, width: 500, height: 700);

        internal static List<ShapedPerson> MakeManyShapedPeople(int count) => Enumerable
            .Range(0, count)
            .Select(i => new ShapedPerson($"Person {i:D3}", i % 2 == 0 ? "Designer" : "Engineer", "Studio"))
            .ToList();

        // Asserts the projected rows are exactly these items, in this order. Logs both sequences on
        // failure so an ordering bug is readable without re-running under a debugger.
        internal static void VerifyRowItems(TableView tableView, IList<ShapedPerson> expected, string context)
            => VerifySequence(
                expected.Select(person => person.Name).ToList(),
                GetProjectedItems(tableView).Select(item => (item as ShapedPerson)?.Name ?? "<not a ShapedPerson>").ToList(),
                context);
    }

    // A source that enumerates two items and then fails. Nothing in the IDL or the design notes says
    // what a TableView should do with one; the test only asserts the control survives it.
    internal sealed class ThrowingSource : IEnumerable<ShapedPerson>
    {
        public IEnumerator<ShapedPerson> GetEnumerator()
        {
            yield return new ShapedPerson("Asha", "Designer", "Studio");
            yield return new ShapedPerson("Diego", "Engineer", "Platform");
            throw new InvalidOperationException("This source fails partway through enumeration.");
        }

        IEnumerator IEnumerable.GetEnumerator() => GetEnumerator();
    }

    // An app's own view that implements ICollectionViewShaping (like a toolkit view): it sorts and filters a fixed list
    // itself, by reflection, and announces each recompute as a Reset. It does not group by GroupDescriptions, even when
    // CanGroup is set; it reports the Groups the app gives it.
    internal partial class AppShapingView : ICollectionView, ICollectionViewShaping
    {
        private readonly List<object> m_source;
        private List<object> m_items;
        private int m_current;
        private int m_deferLevel;
        private CollectionViewFilter m_filter;
        private CollectionViewComparer m_customSort;

        public AppShapingView(IEnumerable<object> items)
        {
            m_source = items.ToList();
            m_items = m_source.ToList();
            SortDescriptions.VectorChanged += (sender, args) => RefreshOrDefer();
        }

        public int DeferredRefreshCount { get; private set; }

        // Thrown by DeferRefresh while set (an app view that rejects a change).
        public Exception DeferRefreshException { get; set; }

        // Run once, by the next DeferRefresh, before it defers.
        public Action DeferringRefresh { get; set; }

        public bool IsDeferred => m_deferLevel > 0;

        // When set, Refresh orders the items by CustomSort.
        public bool AppliesCustomSort { get; set; }

        // Runs at the start of the CustomSort setter, before the value is stored; it can throw.
        public Action<CollectionViewComparer> CustomSortSetting { get; set; }

        public event EventHandler<object> CurrentChanged { add { } remove { } }
        public event CurrentChangingEventHandler CurrentChanging { add { } remove { } }
        public event global::Windows.Foundation.Collections.VectorChangedEventHandler<object> VectorChanged;

        // ICollectionViewShaping
        public global::Windows.Foundation.Collections.IObservableVector<SortDescription> SortDescriptions { get; } = new AppObservableVector<SortDescription>();
        public global::Windows.Foundation.Collections.IObservableVector<GroupDescription> GroupDescriptions { get; } = new AppObservableVector<GroupDescription>();
        public CollectionViewFilter Filter { get => m_filter; set { m_filter = value; RefreshOrDefer(); } }
        public CollectionViewComparer CustomSort { get => m_customSort; set { CustomSortSetting?.Invoke(value); m_customSort = value; RefreshOrDefer(); } }
        public object SourceCollection => m_source;
        public string Culture { get; set; } = string.Empty;
        public bool CanSortValue { get; set; } = true;
        public bool CanSort => CanSortValue;
        public bool CanFilterValue { get; set; } = true;
        public bool CanFilter => CanFilterValue;
        public bool CanGroupValue { get; set; }
        public bool CanGroup => CanGroupValue;

        public void Refresh()
        {
            IEnumerable<object> items = m_source.Where(item => m_filter == null || m_filter(item));
            if (SortDescriptions.Count > 0)
            {
                var descriptions = SortDescriptions.ToList();
                var ordered = items.ToList();
                ordered.Sort((x, y) =>
                {
                    foreach (var description in descriptions)
                    {
                        var result = Comparer<object>.Default.Compare(ValueOf(x, description.PropertyName), ValueOf(y, description.PropertyName));
                        if (result != 0)
                        {
                            return description.Direction == CollectionViewSortDirection.Descending ? -result : result;
                        }
                    }
                    return m_source.IndexOf(x) - m_source.IndexOf(y);
                });
                items = ordered;
            }
            if (AppliesCustomSort && m_customSort != null)
            {
                var ordered = items.ToList();
                ordered.Sort((x, y) => m_customSort(x, y));
                items = ordered;
            }

            m_items = items.ToList();
            VectorChanged?.Invoke(this, new AppVectorChangedEventArgs(global::Windows.Foundation.Collections.CollectionChange.Reset, 0));
        }

        public IDisposable DeferRefresh()
        {
            var deferringRefresh = DeferringRefresh;
            DeferringRefresh = null;
            deferringRefresh?.Invoke();
            if (DeferRefreshException != null)
            {
                throw DeferRefreshException;
            }
            m_deferLevel++;
            return new Deferral(this);
        }

        private void RefreshOrDefer()
        {
            if (m_deferLevel == 0)
            {
                Refresh();
            }
        }

        private static object ValueOf(object item, string path) => item?.GetType().GetProperty(path)?.GetValue(item);

        private sealed class Deferral : IDisposable
        {
            private AppShapingView m_owner;

            public Deferral(AppShapingView owner)
            {
                m_owner = owner;
            }

            public void Dispose()
            {
                if (m_owner != null && --m_owner.m_deferLevel == 0)
                {
                    m_owner.DeferredRefreshCount++;
                    m_owner.Refresh();
                }
                m_owner = null;
            }
        }

        // ICollectionView
        // The groups the app supplies (an app view that groups its items itself); none by default.
        public global::Windows.Foundation.Collections.IObservableVector<object> Groups { get; set; }
        public global::Windows.Foundation.Collections.IObservableVector<object> CollectionGroups => Groups;
        public object CurrentItem => m_current >= 0 && m_current < m_items.Count ? m_items[m_current] : null;
        public int CurrentPosition => m_current;
        public bool HasMoreItems => false;
        public bool IsCurrentAfterLast => m_current >= m_items.Count;
        public bool IsCurrentBeforeFirst => m_current < 0;
        public int Count => m_items.Count;
        public bool IsReadOnly => true;

        public object this[int index]
        {
            get => m_items[index];
            set => throw new NotSupportedException();
        }

        public bool MoveCurrentTo(object item) => MoveCurrentToPosition(m_items.IndexOf(item));
        public bool MoveCurrentToFirst() => MoveCurrentToPosition(0);
        public bool MoveCurrentToLast() => MoveCurrentToPosition(m_items.Count - 1);
        public bool MoveCurrentToNext() => MoveCurrentToPosition(m_current + 1);
        public bool MoveCurrentToPrevious() => MoveCurrentToPosition(m_current - 1);

        public bool MoveCurrentToPosition(int index)
        {
            if (index < 0 || index >= m_items.Count)
            {
                return false;
            }
            m_current = index;
            return true;
        }

        public IAsyncOperation<LoadMoreItemsResult> LoadMoreItemsAsync(uint count) => throw new NotSupportedException();

        public int IndexOf(object item) => m_items.IndexOf(item);
        public bool Contains(object item) => m_items.Contains(item);
        public void CopyTo(object[] array, int arrayIndex) => m_items.CopyTo(array, arrayIndex);
        public IEnumerator<object> GetEnumerator() => m_items.GetEnumerator();
        IEnumerator IEnumerable.GetEnumerator() => GetEnumerator();

        public void Insert(int index, object item) => throw new NotSupportedException();
        public void RemoveAt(int index) => throw new NotSupportedException();
        public void Add(object item) => throw new NotSupportedException();
        public void Clear() => throw new NotSupportedException();
        public bool Remove(object item) => throw new NotSupportedException();
    }

    internal sealed partial class AppObservableVector<T> : global::Windows.Foundation.Collections.IObservableVector<T>
    {
        private readonly List<T> m_items = new List<T>();
        private global::Windows.Foundation.Collections.VectorChangedEventHandler<T> m_vectorChanged;

        // Runs after a VectorChanged handler is added (app code in the event's add accessor).
        public Action VectorChangedAdded { get; set; }

        // Runs after a VectorChanged handler is removed (app code in the event's remove accessor).
        public Action VectorChangedRemoved { get; set; }

        public event global::Windows.Foundation.Collections.VectorChangedEventHandler<T> VectorChanged
        {
            add
            {
                m_vectorChanged += value;
                VectorChangedAdded?.Invoke();
            }
            remove
            {
                m_vectorChanged -= value;
                VectorChangedRemoved?.Invoke();
            }
        }

        public T this[int index]
        {
            get => m_items[index];
            set { m_items[index] = value; Raise(global::Windows.Foundation.Collections.CollectionChange.ItemChanged, index); }
        }

        public int Count => m_items.Count;
        public bool IsReadOnly => false;

        public void Add(T item) => Insert(m_items.Count, item);
        public void Insert(int index, T item) { m_items.Insert(index, item); Raise(global::Windows.Foundation.Collections.CollectionChange.ItemInserted, index); }
        public void RemoveAt(int index) { m_items.RemoveAt(index); Raise(global::Windows.Foundation.Collections.CollectionChange.ItemRemoved, index); }
        public bool Remove(T item) { var index = m_items.IndexOf(item); if (index < 0) { return false; } RemoveAt(index); return true; }
        public void Clear() { m_items.Clear(); Raise(global::Windows.Foundation.Collections.CollectionChange.Reset, 0); }
        public bool Contains(T item) => m_items.Contains(item);
        public int IndexOf(T item) => m_items.IndexOf(item);
        public void CopyTo(T[] array, int arrayIndex) => m_items.CopyTo(array, arrayIndex);
        public IEnumerator<T> GetEnumerator() => m_items.GetEnumerator();
        IEnumerator IEnumerable.GetEnumerator() => GetEnumerator();

        private void Raise(global::Windows.Foundation.Collections.CollectionChange change, int index)
            => m_vectorChanged?.Invoke(this, new AppVectorChangedEventArgs(change, (uint)index));
    }

    internal sealed partial class AppVectorChangedEventArgs : global::Windows.Foundation.Collections.IVectorChangedEventArgs
    {
        public AppVectorChangedEventArgs(global::Windows.Foundation.Collections.CollectionChange change, uint index)
        {
            CollectionChange = change;
            Index = index;
        }

        public global::Windows.Foundation.Collections.CollectionChange CollectionChange { get; }
        public uint Index { get; }
    }

    // An app's group (ICollectionViewGroup) whose Group and GroupItems are set by the test, so a group can contain
    // itself.
    internal sealed partial class AppViewGroup : ICollectionViewGroup
    {
        public object Group { get; set; }
        public global::Windows.Foundation.Collections.IObservableVector<object> GroupItems { get; } = new AppObservableVector<object>();

        internal static AppViewGroup WithItems(object group, IEnumerable<object> items)
        {
            var viewGroup = new AppViewGroup { Group = group };
            foreach (var item in items)
            {
                viewGroup.GroupItems.Add(item);
            }
            return viewGroup;
        }
    }

    // An app's group whose GroupItems getter runs app code (OnGroupItemsRead) each time it is read.
    internal sealed partial class HookedAppViewGroup : ICollectionViewGroup
    {
        private readonly global::Windows.Foundation.Collections.IObservableVector<object> m_items = new AppObservableVector<object>();

        public HookedAppViewGroup(string name, IEnumerable<object> items)
        {
            Group = name;
            foreach (var item in items)
            {
                m_items.Add(item);
            }
        }

        public Action OnGroupItemsRead { get; set; }

        public object Group { get; }

        public global::Windows.Foundation.Collections.IObservableVector<object> GroupItems
        {
            get
            {
                OnGroupItemsRead?.Invoke();
                return m_items;
            }
        }

        public override string ToString() => (string)Group;
    }

    // An app's group whose subgroups are projected: GroupItems hands out a new AppViewGroup object on every GetAt (a
    // lazily materializing vector), so no subgroup object outlives the read that made it.
    internal sealed partial class ProjectingAppViewGroup : ICollectionViewGroup
    {
        public ProjectingAppViewGroup(string name, IList<(string Key, List<object> Items)> subgroups)
        {
            Group = name;
            GroupItems = new ProjectingGroupVector(subgroups);
        }

        public object Group { get; }
        public global::Windows.Foundation.Collections.IObservableVector<object> GroupItems { get; }

        private sealed partial class ProjectingGroupVector : global::Windows.Foundation.Collections.IObservableVector<object>
        {
            private readonly IList<(string Key, List<object> Items)> m_subgroups;

            public ProjectingGroupVector(IList<(string Key, List<object> Items)> subgroups)
            {
                m_subgroups = subgroups;
            }

            public event global::Windows.Foundation.Collections.VectorChangedEventHandler<object> VectorChanged { add { } remove { } }

            public object this[int index]
            {
                get
                {
                    // A leaf as a platform group is: its Group is its items.
                    var subgroup = AppViewGroup.WithItems(null, m_subgroups[index].Items);
                    subgroup.Group = subgroup.GroupItems;
                    return subgroup;
                }
                set => throw new NotSupportedException();
            }

            public int Count => m_subgroups.Count;
            public bool IsReadOnly => true;
            public int IndexOf(object item) => -1;
            public bool Contains(object item) => false;
            public void CopyTo(object[] array, int arrayIndex)
            {
                for (var i = 0; i < Count; i++)
                {
                    array[arrayIndex + i] = this[i];
                }
            }
            public IEnumerator<object> GetEnumerator()
            {
                for (var i = 0; i < Count; i++)
                {
                    yield return this[i];
                }
            }
            IEnumerator IEnumerable.GetEnumerator() => GetEnumerator();
            public void Insert(int index, object item) => throw new NotSupportedException();
            public void RemoveAt(int index) => throw new NotSupportedException();
            public void Add(object item) => throw new NotSupportedException();
            public void Clear() => throw new NotSupportedException();
            public bool Remove(object item) => throw new NotSupportedException();
        }
    }

    // An app's own read-only ICollectionView over a fixed list (like a toolkit view): no
    // ICollectionViewShaping, its items never change, and it has the groups it is given (none by default).
    // ReplaceGroups swaps them and raises PropertyChanged("CollectionGroups"), as a view that starts or stops grouping.
    internal sealed partial class AppCollectionView : ICollectionView, global::System.ComponentModel.INotifyPropertyChanged
    {
        private readonly List<object> m_items;
        private global::Windows.Foundation.Collections.IObservableVector<object> m_groups;
        private int m_current;

        public AppCollectionView(IEnumerable<object> items, global::Windows.Foundation.Collections.IObservableVector<object> groups = null)
        {
            m_items = items.ToList();
            m_groups = groups;
        }

        public event global::System.ComponentModel.PropertyChangedEventHandler PropertyChanged;

        // When set, each CollectionGroups read replaces the groups with what it returns and raises
        // PropertyChanged("CollectionGroups") before returning them (a view whose groups never settle).
        public Func<global::Windows.Foundation.Collections.IObservableVector<object>> OnCollectionGroupsRead { get; set; }

        public void ReplaceGroups(global::Windows.Foundation.Collections.IObservableVector<object> groups)
        {
            m_groups = groups;
            PropertyChanged?.Invoke(this, new global::System.ComponentModel.PropertyChangedEventArgs(nameof(CollectionGroups)));
        }

        public event EventHandler<object> CurrentChanged { add { } remove { } }
        public event CurrentChangingEventHandler CurrentChanging { add { } remove { } }
        public event global::Windows.Foundation.Collections.VectorChangedEventHandler<object> VectorChanged { add { } remove { } }

        public global::Windows.Foundation.Collections.IObservableVector<object> CollectionGroups
        {
            get
            {
                if (OnCollectionGroupsRead is { } onRead)
                {
                    ReplaceGroups(onRead());
                }
                return m_groups;
            }
        }
        public object CurrentItem => m_current >= 0 && m_current < m_items.Count ? m_items[m_current] : null;
        public int CurrentPosition => m_current;
        public bool HasMoreItems => false;
        public bool IsCurrentAfterLast => m_current >= m_items.Count;
        public bool IsCurrentBeforeFirst => m_current < 0;
        public int Count => m_items.Count;
        public bool IsReadOnly => true;

        public object this[int index]
        {
            get => m_items[index];
            set => throw new NotSupportedException();
        }

        public bool MoveCurrentTo(object item) => MoveCurrentToPosition(m_items.IndexOf(item));
        public bool MoveCurrentToFirst() => MoveCurrentToPosition(0);
        public bool MoveCurrentToLast() => MoveCurrentToPosition(m_items.Count - 1);
        public bool MoveCurrentToNext() => MoveCurrentToPosition(m_current + 1);
        public bool MoveCurrentToPrevious() => MoveCurrentToPosition(m_current - 1);

        public bool MoveCurrentToPosition(int index)
        {
            if (index < 0 || index >= m_items.Count)
            {
                return false;
            }
            m_current = index;
            return true;
        }

        public IAsyncOperation<LoadMoreItemsResult> LoadMoreItemsAsync(uint count) => throw new NotSupportedException();

        public int IndexOf(object item) => m_items.IndexOf(item);
        public bool Contains(object item) => m_items.Contains(item);
        public void CopyTo(object[] array, int arrayIndex) => m_items.CopyTo(array, arrayIndex);
        public IEnumerator<object> GetEnumerator() => m_items.GetEnumerator();
        IEnumerator IEnumerable.GetEnumerator() => GetEnumerator();

        public void Insert(int index, object item) => throw new NotSupportedException();
        public void RemoveAt(int index) => throw new NotSupportedException();
        public void Add(object item) => throw new NotSupportedException();
        public void Clear() => throw new NotSupportedException();
        public bool Remove(object item) => throw new NotSupportedException();
    }
}
