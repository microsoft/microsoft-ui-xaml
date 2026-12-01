// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation.Provider;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Controls.Tabular;
using Microsoft.UI.Xaml.Data;
using Microsoft.UI.Xaml.Documents;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Markup;
using MUXControlsTestApp.Utilities;
using System;
using System.Collections;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.ComponentModel;
using System.Linq;
using Windows.Foundation;

using WEX.Logging.Interop;
using WEX.TestExecution;
using WEX.TestExecution.Markup;

using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.TableViewTestHelpers;
using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.TableViewEditingTestHelpers;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    // Category 10.1 of the TableView test plan: editing gates.
    //
    // Spec basis: TableView.idl:493-530. IsReadOnly is "[MUX_DEFAULT_VALUE(true)]" and editing is
    // "opt-in: while true (the default) no cell can be edited, whatever the column says". IsEditing is
    // "true while an edit is in flight on a cell", and explicitly "also covers the brief windows where
    // an edit is still opening and where a close is already underway".
    //
    // How these tests reach editing without a gesture: the IDL says there is no programmatic BeginEdit,
    // but TableViewCellAutomationPeer implements IValueProvider and its SetValue drives the real edit
    // lifecycle (BeginEdit -> write -> CommitEdit) precisely so that "a programmatic set must not be
    // able to do what a user cannot". The Value pattern is advertised only when editing is actually
    // possible, so the gates below are observable on the peer without opening an edit at all.
    //
    // NOT IMPLEMENTED HERE:
    //   VerifyEditingDefaultsAreReadOnly - TableViewTests.cs:130-131 asserts IsReadOnly == true and
    //                                   IsEditing == false on a fresh control, :160-161 asserts
    //                                   TableViewColumn.IsReadOnly == false and CellEditingTemplate
    //                                   == null, and :246/:272-273/:323-325/:388-393 cover the DP
    //                                   statics and settable roundtrips.
    //   Gesture-driven editor tests    - double-click, F2, Enter, Esc, focus loss, editor focus and the
    //                                   editor's initial value are all in section 11. SetValue
    //                                   overwrites the initial value inside the same call, so no API
    //                                   test can observe it.
    [TestClass]
    public class TableViewEditingGateTests : TableViewApiTestBase
    {
        [TestMethod]
        [TestProperty("Description", "Verifies a read-only TableView advertises no Value pattern and refuses SetValue, leaving the item untouched.")]
        public void VerifyReadOnlyTableViewOffersNoValuePatternAndRejectsEditing()
        {
            TableView tableView = null;
            List<EditablePerson> items = null;
            AutomationPeer cellPeer = null;

            RunOnUIThread.Execute(() =>
            {
                items = MakeEditableItems();
                tableView = CreateEditableTable(items);

                // Deliberately left at the default. The IDL calls this the opt-in gate.
                Verify.IsTrue(tableView.IsReadOnly, "The test relies on IsReadOnly defaulting to true.");

                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                cellPeer = GetCellPeer(tableView, items[0], columnIndex: 0);

                var pattern = cellPeer.GetPattern(PatternInterface.Value);
                Verify.IsTrue(pattern == null, "A read-only TableView must not advertise the Value pattern on its cells.");

                // The peer still implements IValueProvider; it reports itself read-only and rejects
                // the call. Assistive technology that asks anyway must be told no, not silently fail.
                var provider = (IValueProvider)cellPeer;
                Verify.IsTrue(provider.IsReadOnly, "IValueProvider.IsReadOnly must be true while the TableView is read-only.");

                var error = CaptureSetValue(provider, "Rejected");
                Verify.IsTrue(error != null, "SetValue must throw on a read-only cell rather than editing it.");
                Log.Comment($"SetValue threw as expected: {error.Message}");

                Verify.AreEqual("Asha", items[0].Name, "A rejected SetValue must not change the bound item.");
                Verify.IsFalse(tableView.IsEditing, "A rejected SetValue must not leave an edit open.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a writable TableView with a writable column advertises the Value pattern.")]
        public void VerifyWritableTableViewAndColumnOfferValuePattern()
        {
            TableView tableView = null;
            List<EditablePerson> items = null;

            RunOnUIThread.Execute(() =>
            {
                items = MakeEditableItems();
                tableView = CreateEditableTable(items);
                tableView.IsReadOnly = false;

                Verify.IsFalse(tableView.Columns[0].IsReadOnly, "Columns are writable by default.");

                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var cellPeer = GetCellPeer(tableView, items[0], columnIndex: 0);

                var provider = cellPeer.GetPattern(PatternInterface.Value) as IValueProvider;
                Verify.IsTrue(provider != null, "A writable cell must advertise the Value pattern so assistive technology can edit it.");
                Verify.IsFalse(provider.IsReadOnly, "IValueProvider.IsReadOnly must be false once the app has opted in to editing.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a read-only column blocks only its own cells while sibling columns stay editable.")]
        public void VerifyPerColumnReadOnlyBlocksOnlyThatColumn()
        {
            TableView tableView = null;
            List<EditablePerson> items = null;

            RunOnUIThread.Execute(() =>
            {
                items = MakeEditableItems();
                tableView = CreateEditableTable(items);
                tableView.IsReadOnly = false;
                tableView.Columns[0].IsReadOnly = true;

                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var lockedPeer = GetCellPeer(tableView, items[0], columnIndex: 0);
                Verify.IsTrue(
                    lockedPeer.GetPattern(PatternInterface.Value) == null,
                    "A cell in a read-only column must not advertise the Value pattern.");

                var lockedError = CaptureSetValue((IValueProvider)lockedPeer, "Blocked");
                Verify.IsTrue(lockedError != null, "SetValue on a read-only column must throw.");
                Verify.AreEqual("Asha", items[0].Name, "A read-only column must not let a value reach the item.");

                var openPeer = GetCellPeer(tableView, items[0], columnIndex: 1);
                var openProvider = openPeer.GetPattern(PatternInterface.Value) as IValueProvider;
                Verify.IsTrue(openProvider != null, "A writable sibling column must stay editable when another column is read-only.");

                openProvider.SetValue("Principal");
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Principal", items[0].Role, "The writable column's edit must reach the item.");
                Verify.AreEqual("Asha", items[0].Name, "Editing one column must not disturb another.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a column carrying a CellEditingTemplate does not advertise the text Value pattern.")]
        public void VerifyColumnWithCellEditingTemplateOffersNoValuePattern()
        {
            TableView tableView = null;
            List<EditablePerson> items = null;

            RunOnUIThread.Execute(() =>
            {
                items = MakeEditableItems();
                tableView = CreateEditableTable(items);
                tableView.IsReadOnly = false;

                // A custom editor replaces the built-in TextBox, so a text-valued SetValue has nothing
                // it can reliably write. Advertising the pattern would open an edit on screen and only
                // then fail.
                tableView.Columns[0].CellEditingTemplate = MakeCustomEditorTemplate();

                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var cellPeer = GetCellPeer(tableView, items[0], columnIndex: 0);

                Verify.IsTrue(
                    cellPeer.GetPattern(PatternInterface.Value) == null,
                    "A column with a CellEditingTemplate must not advertise the text Value pattern.");
                Verify.IsTrue(
                    ((IValueProvider)cellPeer).IsReadOnly,
                    "The peer must report itself read-only when it cannot set a text value.");

                // The column is still editable by gesture - only the text-value contract is withheld.
                Verify.IsFalse(tableView.Columns[0].IsReadOnly, "The column itself is still writable.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies IsEditing is false before an edit, true while one is closing, and false once it has closed.")]
        public void VerifyIsEditingIsTrueOnlyWhileAnEditIsOpen()
        {
            TableView tableView = null;
            List<EditablePerson> items = null;
            bool? isEditingInsideHandler = null;

            RunOnUIThread.Execute(() =>
            {
                items = MakeEditableItems();
                tableView = CreateEditableTable(items);
                tableView.IsReadOnly = false;

                tableView.CellEditEnding += (s, e) =>
                {
                    isEditingInsideHandler = tableView.IsEditing;
                };

                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(tableView.IsEditing, "IsEditing must be false before any edit starts.");

                var provider = GetValueProvider(tableView, items[0], columnIndex: 0);
                provider.SetValue("Asha Renamed");
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(isEditingInsideHandler.HasValue, "CellEditEnding must have been raised.");
                Verify.IsTrue(
                    isEditingInsideHandler.Value,
                    "IsEditing must be true inside CellEditEnding - the IDL says it covers the window where a close is already underway.");
                Verify.IsFalse(tableView.IsEditing, "IsEditing must return to false once the edit has closed.");
            });
        }
    }

    // Category 10.3 of the TableView test plan: commit and cancel.
    //
    // Spec basis: TableView.idl:493-530. CommitEdit and CancelEdit are cell-scoped and return Boolean -
    // "False when it did not close: a veto or failed validation leaves the edit open and IsEditing
    // true." There is no post-close event by design.
    [TestClass]
    public class TableViewEditCommitTests : TableViewApiTestBase
    {
        [TestMethod]
        [TestProperty("Description", "Verifies a committed edit reaches the bound item, the peer's Value, and the displayed cell text.")]
        public void VerifySetValueCommitsThroughToTheBoundItem()
        {
            TableView tableView = null;
            List<EditablePerson> items = null;

            RunOnUIThread.Execute(() =>
            {
                items = MakeEditableItems();
                tableView = CreateEditableTable(items);
                tableView.IsReadOnly = false;
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Asha", items[0].Name, "Pre-edit value.");

                var provider = GetValueProvider(tableView, items[0], columnIndex: 0);
                provider.SetValue("Asha Kapoor");
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Asha Kapoor", items[0].Name, "A committed edit must write the new value to the bound item property.");
                Verify.IsFalse(tableView.IsEditing, "A successful commit must close the edit.");

                var provider = GetValueProvider(tableView, items[0], columnIndex: 0);
                Verify.AreEqual("Asha Kapoor", provider.Value, "IValueProvider.Value must report the committed value.");

                var texts = GetCellTexts(tableView, items[0]);
                Verify.IsTrue(
                    texts.Contains("Asha Kapoor"),
                    $"The displayed cell must show the committed value. Saw: {string.Join(" | ", texts)}");

                Verify.AreEqual("Diego", items[1].Name, "Editing one row must not touch another.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies CommitEdit and CancelEdit return false and raise nothing when no edit is open, in both read-only and writable configurations.")]
        public void VerifyCommitAndCancelEditReturnFalseWhenNoEditIsOpen()
        {
            TableView tableView = null;
            List<EditablePerson> items = null;
            int beginningEditCount = 0;
            int cellEditEndingCount = 0;

            RunOnUIThread.Execute(() =>
            {
                items = MakeEditableItems();
                tableView = CreateEditableTable(items);
                tableView.BeginningEdit += (s, e) => beginningEditCount++;
                tableView.CellEditEnding += (s, e) => cellEditEndingCount++;
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                // Read-only configuration.
                Verify.IsFalse(tableView.CommitEdit(), "CommitEdit must return false when no edit is open (read-only).");
                Verify.IsFalse(tableView.CancelEdit(), "CancelEdit must return false when no edit is open (read-only).");

                // Writable configuration - still nothing open.
                tableView.IsReadOnly = false;
                Verify.IsFalse(tableView.CommitEdit(), "CommitEdit must return false when no edit is open (writable).");
                Verify.IsFalse(tableView.CancelEdit(), "CancelEdit must return false when no edit is open (writable).");

                // Calling twice in a row must stay stable - an app may commit defensively before navigating.
                Verify.IsFalse(tableView.CommitEdit(), "A repeated CommitEdit must stay false.");

                Verify.IsFalse(tableView.IsEditing, "Closing nothing must not open anything.");
                Verify.AreEqual(0, beginningEditCount, "No edit was started, so BeginningEdit must not fire.");
                Verify.AreEqual(0, cellEditEndingCount, "No edit was open, so CellEditEnding must not fire.");
                Verify.AreEqual("Asha", items[0].Name, "No item value may change.");
            });
        }
    }

    // Category 10.4 of the TableView test plan: editing events.
    //
    // Spec basis: TableView.idl:274-290. TableViewBeginningEditEventArgs carries Item, Column and a
    // settable Cancel; TableViewCellEditEndingEventArgs carries Item, Column, EditAction and a settable
    // Cancel. TableViewEditAction (:59-63) has exactly two values, Commit = 0 and Cancel = 1. The IDL
    // states that a veto "leaves the edit open and IsEditing true".
    [TestClass]
    public class TableViewEditEventTests : TableViewApiTestBase
    {
        [TestMethod]
        [TestProperty("Description", "Verifies BeginningEdit reports the exact item and column instances being edited.")]
        public void VerifyBeginningEditReportsItemAndColumn()
        {
            TableView tableView = null;
            List<EditablePerson> items = null;
            int callCount = 0;
            object reportedItem = null;
            TableViewColumn reportedColumn = null;
            bool cancelDefault = true;

            RunOnUIThread.Execute(() =>
            {
                items = MakeEditableItems();
                tableView = CreateEditableTable(items);
                tableView.IsReadOnly = false;

                tableView.BeginningEdit += (s, e) =>
                {
                    callCount++;
                    reportedItem = e.Item;
                    reportedColumn = e.Column;
                    cancelDefault = e.Cancel;
                };

                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var provider = GetValueProvider(tableView, items[2], columnIndex: 1);
                provider.SetValue("Lead Architect");
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(1, callCount, "BeginningEdit must fire exactly once for one edit.");
                Verify.IsFalse(cancelDefault, "BeginningEdit.Cancel must default to false, so an app that ignores the event does not block editing.");

                // Reference identity, not equality: the IDL calls SelectedItem "the selected data item",
                // and the same rule applies here. A wrapper would break every app that keys off the item.
                Verify.AreSame(items[2], reportedItem, "BeginningEdit.Item must be the data item itself, not a wrapper.");
                Verify.AreSame(tableView.Columns[1], reportedColumn, "BeginningEdit.Column must be the column object being edited.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies cancelling BeginningEdit blocks the edit entirely: nothing opens, nothing is written, and CellEditEnding does not fire.")]
        public void VerifyBeginningEditCancelPreventsTheEdit()
        {
            TableView tableView = null;
            List<EditablePerson> items = null;
            int endingCount = 0;

            RunOnUIThread.Execute(() =>
            {
                items = MakeEditableItems();
                tableView = CreateEditableTable(items);
                tableView.IsReadOnly = false;

                tableView.BeginningEdit += (s, e) => e.Cancel = true;
                tableView.CellEditEnding += (s, e) => endingCount++;

                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var provider = GetValueProvider(tableView, items[0], columnIndex: 0);

                var error = CaptureSetValue(provider, "Should not stick");
                Verify.IsTrue(error != null, "A vetoed edit must report failure rather than silently succeeding.");
                Log.Comment($"SetValue threw as expected: {error.Message}");

                Verify.AreEqual("Asha", items[0].Name, "A vetoed edit must not write to the item.");
                Verify.IsFalse(tableView.IsEditing, "A vetoed edit must leave nothing open.");
                Verify.AreEqual(0, endingCount, "Nothing opened, so no edit can end: CellEditEnding must not fire.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a successful commit raises CellEditEnding once with the Commit action and the edited item and column.")]
        public void VerifyCellEditEndingReportsCommitAction()
        {
            TableView tableView = null;
            List<EditablePerson> items = null;
            int callCount = 0;
            TableViewEditAction reportedAction = TableViewEditAction.Cancel;
            object reportedItem = null;
            TableViewColumn reportedColumn = null;
            bool cancelDefault = true;

            RunOnUIThread.Execute(() =>
            {
                items = MakeEditableItems();
                tableView = CreateEditableTable(items);
                tableView.IsReadOnly = false;

                tableView.CellEditEnding += (s, e) =>
                {
                    callCount++;
                    reportedAction = e.EditAction;
                    reportedItem = e.Item;
                    reportedColumn = e.Column;
                    cancelDefault = e.Cancel;
                };

                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                GetValueProvider(tableView, items[1], columnIndex: 0).SetValue("Diego Munoz");
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(1, callCount, "CellEditEnding must fire exactly once per closing edit.");
                Verify.AreEqual(TableViewEditAction.Commit, reportedAction, "A commit must be reported as TableViewEditAction.Commit.");
                Verify.IsFalse(cancelDefault, "CellEditEnding.Cancel must default to false.");
                Verify.AreSame(items[1], reportedItem, "CellEditEnding.Item must be the edited data item.");
                Verify.AreSame(tableView.Columns[0], reportedColumn, "CellEditEnding.Column must be the edited column.");
                Verify.AreEqual("Diego Munoz", items[1].Name, "The commit must still reach the item.");
            });
        }

        [TestMethod]
        public void VerifyDensityEditorPreservesRowHeightAndTextInsets()
        {
            var densityCases = TableViewThemingTestHelpers.DensityCases;
            for (var index = 0; index < densityCases.Length; ++index)
            {
                var testCase = densityCases[index];
                var nextCase = densityCases[(index + 1) % densityCases.Length];
                TableView tableView = null;
                List<EditablePerson> items = null;
                bool vetoClose = true;
                Rect displayLine = default;
                Rect editorLine = default;

                Rect VerifyEditorLayout(TableViewRow row, TextBox editor, string context)
                {
                    var tolerance = 1 / row.XamlRoot.RasterizationScale + 0.001;
                    var editorBounds = editor.TransformToVisual(row).TransformBounds(
                        new Rect(0, 0, (float)editor.ActualWidth, (float)editor.ActualHeight));
                    var line = TableViewEditorAlignmentTests.GetEditorLine(row, editor);
                    Log.Comment($"{context}: row height={row.ActualHeight}, editor={editorBounds}, line={line}.");
                    Verify.IsLessThanOrEqual(Math.Abs(editor.ActualHeight - row.ActualHeight), tolerance,
                        $"{context}: the editor must fill the row without growing it.");
                    Verify.IsGreaterThan((double)line.Height, 0.0, context);
                    Verify.IsGreaterThanOrEqual((double)editorBounds.Top, -tolerance, context);
                    Verify.IsLessThanOrEqual((double)editorBounds.Bottom, row.ActualHeight + tolerance, context);
                    Verify.IsGreaterThanOrEqual((double)line.Top, editorBounds.Top - tolerance,
                        $"{context}: the editor's text line must not be clipped at the top.");
                    Verify.IsLessThanOrEqual((double)line.Bottom, editorBounds.Bottom + tolerance,
                        $"{context}: the editor's text line must not be clipped at the bottom.");
                    return line;
                }

                RunOnUIThread.Execute(() =>
                {
                    items = MakeEditableItems();
                    tableView = CreateEditableTable(items);
                    tableView.IsTextScaleFactorEnabled = false;
                    tableView.IsReadOnly = false;
                    tableView.Density = testCase.Density;
                    tableView.CellEditEnding += (s, e) => e.Cancel = vetoClose;
                    LoadContent(tableView);
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    var row = GetRowForItem(tableView, items[0]);
                    displayLine = TableViewEditorAlignmentTests.GetDisplayLine(row,
                        TableViewThemingTestHelpers.RequireFirstCellTextBlock(tableView));
                    var error = CaptureSetValue(GetValueProvider(tableView, items[0], columnIndex: 0), "Editing");
                    Verify.IsNotNull(error, "A vetoed commit must leave the editor open for inspection.");
                    Verify.IsTrue(tableView.IsEditing);
                    tableView.UpdateLayout();
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    var editor = FindVisualChildrenByType<TextBox>(tableView).First();
                    var row = FindVisualChildrenByType<TableViewRow>(tableView).First();
                    Verify.AreEqual(testCase.FontSize, editor.FontSize);
                    Verify.AreEqual(testCase.RowMinHeight, row.ActualHeight, $"Editing must not grow a {testCase.Density} row.");
                    Verify.AreEqual(testCase.CellPadding.Left, editor.Padding.Left + editor.BorderThickness.Left,
                        "Editor text must retain the display cell's horizontal inset.");
                    var line = VerifyEditorLayout(row, editor, testCase.Density.ToString());
                    // TextBlock and TextBox line metrics differ across OS versions; retain the shared start edge.
                    Verify.IsLessThanOrEqual(Math.Abs((double)displayLine.Left - line.Left),
                        1 / row.XamlRoot.RasterizationScale + 0.001, "Opening the editor must preserve the text's start edge.");
                    tableView.Density = nextCase.Density;
                });
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    var editor = FindVisualChildrenByType<TextBox>(tableView).First();
                    var row = FindVisualChildrenByType<TableViewRow>(tableView).First();
                    Verify.IsTrue(tableView.IsEditing, "Changing density must preserve the open editor.");
                    Verify.AreEqual(nextCase.FontSize, editor.FontSize, "The open editor must follow density typography.");
                    Verify.AreEqual(nextCase.RowMinHeight, row.ActualHeight, "The open editor must follow a runtime density change.");
                    Verify.AreEqual(nextCase.CellPadding.Left, editor.Padding.Left + editor.BorderThickness.Left,
                        "The editor inset must follow a runtime density change.");
                    editorLine = VerifyEditorLayout(row, editor, $"Runtime density change to {nextCase.Density}");
                    vetoClose = false;
                    Verify.IsTrue(tableView.CancelEdit());
                });
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    var row = FindVisualChildrenByType<TableViewRow>(tableView).First();
                    Verify.AreEqual(nextCase.RowMinHeight, row.ActualHeight, "Closing the editor must preserve row height.");
                    Verify.AreEqual(nextCase.FontSize, TableViewThemingTestHelpers.RequireFirstCellTextBlock(tableView).FontSize,
                        "The cached display text must pick up the new font size before it is restored.");
                    Verify.AreEqual(TableViewThemingTestHelpers.GetAlignedContentPadding(row, nextCase.TextPadding),
                        TableViewThemingTestHelpers.RequireFirstCellTextBlock(tableView).Padding,
                        "Restoring display text must restore its optical padding without changing editor padding.");
                    var restoredLine = TableViewEditorAlignmentTests.GetDisplayLine(row,
                        TableViewThemingTestHelpers.RequireFirstCellTextBlock(tableView));
                    Verify.IsLessThanOrEqual(Math.Abs((double)restoredLine.Left - editorLine.Left),
                        1 / row.XamlRoot.RasterizationScale + 0.001, "Closing the editor must preserve the text's start edge.");
                });
            }
        }

        [TestMethod]
        public void VerifyDensityPreservesAppDisplayTextBoxBindings()
        {
            TableView table = null;
            AuthoredDisplayTextBoxColumn column = null;
            TextBox display = null;
            BindingExpression fontBinding = null;
            BindingExpression paddingBinding = null;
            RunOnUIThread.Execute(() =>
            {
                var items = MakeEditableItems();
                table = CreateTableViewShell(items, 500, 350);
                column = new AuthoredDisplayTextBoxColumn
                {
                    Header = "Name",
                    Width = new GridLength(200),
                    Binding = new Binding { Path = new PropertyPath("Name"), Mode = BindingMode.OneWay },
                };
                table.Columns.Add(column);
                LoadContent(table);
            });
            SettleLayout(table);
            RunOnUIThread.Execute(() =>
            {
                display = (TextBox)GetCellContent(GetRowCell(GetRealizedRows(table).First(), 0));
                fontBinding = display.GetBindingExpression(Control.FontSizeProperty);
                paddingBinding = display.GetBindingExpression(Control.PaddingProperty);
                Verify.IsNotNull(fontBinding);
                Verify.IsNotNull(paddingBinding);
                Verify.AreEqual(23.0, display.FontSize);
            });
            foreach (var density in TableViewThemingTestHelpers.DensityCases)
            {
                RunOnUIThread.Execute(() => table.Density = density.Density);
                SettleLayout(table);
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsFalse(table.IsEditing);
                    Verify.AreEqual(23.0, display.FontSize, "A display TextBox is not the built-in editor.");
                    Verify.AreEqual(column.Source.Padding, display.Padding);
                    Verify.AreSame(fontBinding, display.GetBindingExpression(Control.FontSizeProperty));
                    Verify.AreSame(paddingBinding, display.GetBindingExpression(Control.PaddingProperty));
                });
            }
            RunOnUIThread.Execute(() => column.Source.FontSize = 29);
            SettleLayout(table);
            RunOnUIThread.Execute(() => Verify.AreEqual(29.0, display.FontSize, "The app's binding must remain live."));
        }

        [TestMethod]
        public void VerifyDensityFontChangeDropsEditingAutoWidthCache()
        {
            foreach (var commit in new[] { false, true })
            {
                TableView table = null;
                var items = MakeEditableItems();
                double oldWidth = 0;
                TextBox editor = null;
                bool allowClose = false;
                RunOnUIThread.Execute(() =>
                {
                    items[0].Name = "A deliberately long display value for Auto width";
                    table = CreateEditableTable(items);
                    table.IsReadOnly = false;
                    table.IsTextScaleFactorEnabled = false;
                    table.Resources["TableViewCellFontSize"] = 26.0;
                    table.Resources["TableViewCellFontSizeSmall"] = 12.0;
                    table.Columns[0].Width = GridLength.Auto;
                    table.CellEditEnding += (s, e) => e.Cancel = !allowClose;
                    LoadContent(table);
                });
                SettleLayout(table);
                RunOnUIThread.Execute(() =>
                {
                    oldWidth = table.Columns[0].ActualWidth;
                    Verify.IsNotNull(CaptureSetValue(GetValueProvider(table, items[0], 0), items[0].Name));
                    editor = FindVisualChildrenByType<TextBox>(table).Single();
                    table.Density = TableViewDensity.Compact;
                });
                SettleLayout(table);
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(table.IsEditing);
                    Verify.AreSame(editor, FindVisualChildrenByType<TextBox>(table).Single(),
                        "Changing typography must not recycle the live editor.");
                    Verify.AreEqual(12.0, editor.FontSize);
                    allowClose = true;
                    Verify.IsTrue(commit ? table.CommitEdit() : table.CancelEdit());
                });
                SettleLayout(table);
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsFalse(table.IsEditing);
                    Verify.IsLessThan(table.Columns[0].ActualWidth, oldWidth - 20,
                        "The smaller font must not inherit the open editor's old-font width maximum.");
                });
            }
        }

        [TestMethod]
        public void VerifyDensityPreservesCustomTextColumnFontsAndCachedDisplay()
        {
            foreach (var mode in new[] { "OwnValue", "BaseValue", "BaseBinding" })
            {
                TableView table = null;
                AuthoredFontTextColumn column = null;
                TextBlock display = null;
                BindingExpression fontBinding = null;
                var items = MakeEditableItems();
                bool vetoClose = true;
                RunOnUIThread.Execute(() =>
                {
                    table = CreateTableViewShell(items, 500, 350);
                    table.IsReadOnly = false;
                    table.IsTextScaleFactorEnabled = false;
                    table.Resources["TableViewCellFontSize"] = 17.0;
                    table.Resources["TableViewCellFontSizeSmall"] = 13.0;
                    table.Density = TableViewDensity.Compact;
                    table.Density = TableViewDensity.Comfortable;
                    column = new AuthoredFontTextColumn(mode)
                    {
                        Header = "Name",
                        Width = new GridLength(200),
                        Binding = new Binding { Path = new PropertyPath("Name"), Mode = BindingMode.OneWay },
                    };
                    table.Columns.Add(column);
                    table.Columns.Add(MakeTextColumn("Role", width: new GridLength(200)));
                    table.CellEditEnding += (s, e) => e.Cancel = vetoClose;
                    LoadContent(table);
                });
                SettleLayout(table);
                RunOnUIThread.Execute(() =>
                {
                    display = (TextBlock)GetCellContent(GetRowCell(GetRealizedRows(table).First(), 0));
                    fontBinding = display.GetBindingExpression(TextBlock.FontSizeProperty);
                    Verify.AreEqual(mode == "BaseBinding" ? 17.0 : 24.0, display.FontSize, mode);
                    table.Density = TableViewDensity.Compact;
                });
                SettleLayout(table);
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(mode == "BaseBinding" ? 17.0 : 24.0, display.FontSize,
                        $"A custom factory's font must survive density restamping: {mode}.");
                    Verify.AreEqual(13.0, ((TextBlock)GetCellContent(GetRowCell(GetRealizedRows(table).First(), 1))).FontSize,
                        "Control-owned text must still follow the density font resource.");
                    table.Density = TableViewDensity.Comfortable;
                });
                SettleLayout(table);
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsNotNull(CaptureSetValue(GetValueProvider(table, items[0], 0), "Pending"),
                        "The vetoed commit leaves an editor open.");
                    Verify.IsTrue(table.IsEditing);
                    table.Density = TableViewDensity.Compact;
                    if (mode == "BaseBinding")
                    {
                        column.FontSource.FontSize = 26;
                    }
                });
                SettleLayout(table);
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(mode == "BaseBinding" ? 26.0 : 24.0, display.FontSize,
                        $"The saved editing display must preserve app typography: {mode}.");
                    if (mode == "BaseBinding")
                    {
                        Verify.AreSame(fontBinding, display.GetBindingExpression(TextBlock.FontSizeProperty),
                            "Restamping must not replace the app's FontSize binding.");
                    }
                    vetoClose = false;
                    Verify.IsTrue(table.CancelEdit());
                });
                SettleLayout(table);
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreSame(display, GetCellContent(GetRowCell(GetRealizedRows(table).First(), 0)));
                    Verify.AreEqual(mode == "BaseBinding" ? 26.0 : 24.0, display.FontSize, mode);
                    Verify.IsFalse(table.IsEditing);
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies cancelling CellEditEnding blocks the value and leaves the edit open, per the IDL's stay-open rule.")]
        public void VerifyCellEditEndingCancelBlocksCommitAndLeavesEditOpen()
        {
            TableView tableView = null;
            List<EditablePerson> items = null;
            bool vetoing = true;
            var actions = new List<TableViewEditAction>();

            RunOnUIThread.Execute(() =>
            {
                items = MakeEditableItems();
                tableView = CreateEditableTable(items);
                tableView.IsReadOnly = false;

                tableView.CellEditEnding += (s, e) =>
                {
                    actions.Add(e.EditAction);
                    e.Cancel = vetoing;
                };

                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var error = CaptureSetValue(GetValueProvider(tableView, items[0], columnIndex: 0), "Vetoed value");
                Verify.IsTrue(error != null, "A vetoed commit must report failure to the caller.");
                Log.Comment($"SetValue threw as expected: {error.Message}");

                Verify.AreEqual("Asha", items[0].Name, "A vetoed commit must not let the value reach the item.");

                // The IDL is explicit: "a veto or failed validation leaves the edit open and IsEditing true".
                Verify.IsTrue(tableView.IsEditing, "A vetoed commit must leave the edit open so the user can correct or discard it.");
                Verify.AreEqual(1, actions.Count, "CellEditEnding must have been raised once for the vetoed commit.");
                Verify.AreEqual(TableViewEditAction.Commit, actions[0], "The vetoed attempt was a commit.");

                // Stop vetoing and close the still-open edit. A normal cancel is itself vetoable, so the
                // handler has to stand down first.
                vetoing = false;
                Verify.IsTrue(tableView.CancelEdit(), "CancelEdit must close an edit that is genuinely open.");
                Verify.IsFalse(tableView.IsEditing, "The edit must be closed afterwards.");
                Verify.AreEqual("Asha", items[0].Name, "The cancel must leave the pre-edit value in place.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a CanSort = false clear queued behind a sort on another column, both requested from CellEditEnding, does not clear that newer sort.")]
        public void VerifyQueuedCanSortClearDoesNotClearNewerSortRequestedDuringEditEnding()
        {
            TableView tableView = null;
            List<EditablePerson> items = null;
            bool requested = false;

            RunOnUIThread.Execute(() =>
            {
                items = MakeEditableItems();
                tableView = CreateEditableTable(items);
                tableView.IsReadOnly = false;
                LoadContent(tableView);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(tableView.SortByColumn(tableView.Columns[0], SortDirection.Ascending), "Precondition: the Name column sorts.");
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var name = tableView.Columns[0];
                var role = tableView.Columns[1];
                tableView.CellEditEnding += (s, e) =>
                {
                    if (requested)
                    {
                        return;
                    }
                    requested = true;
                    tableView.SortByColumn(role, SortDirection.Ascending);
                    name.CanSort = false;
                };

                var error = CaptureSetValue(GetValueProvider(tableView, items[0], columnIndex: 0), "Asha K");
                Verify.IsNull(error, "The commit must succeed.");
                Verify.IsTrue(requested, "Precondition: CellEditEnding requested both changes.");
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(SortDirection.None, tableView.Columns[0].SortDirection, "The opted-out column must not stay sorted.");
                Verify.AreEqual(SortDirection.Ascending, tableView.Columns[1].SortDirection,
                    "The stale opt-out clear must not remove the newer sort on another column.");
                var roles = GetProjectedItems(tableView).Select(item => ((EditablePerson)item).Role).ToList();
                Verify.AreEqual("Architect,Designer,Engineer", string.Join(",", roles), "The rows must stay sorted by Role.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a sort opt-out made from a BeginningEdit handler, cancelled or not, still clears the opted-out sort.")]
        [TestProperty("data:Change", "{CanSortCancel, CanSortContinue, CanUserSortColumnsCancel}")]
        public void VerifySortOptOutDuringBeginningEditClearsSort()
        {
            var change = ((string)TestContext.DataRow["Change"]).Trim();
            TableView tableView = null;
            List<EditablePerson> items = null;
            bool requested = false;
            int clearedCount = 0;

            RunOnUIThread.Execute(() =>
            {
                items = MakeEditableItems();
                tableView = CreateEditableTable(items);
                tableView.IsReadOnly = false;
                LoadContent(tableView);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(tableView.SortByColumn(tableView.Columns[0], SortDirection.Descending), "Precondition: the Name column sorts.");
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var name = tableView.Columns[0];
                tableView.Sorted += (s, e) =>
                {
                    if (e.Direction == SortDirection.None)
                    {
                        clearedCount++;
                    }
                };
                tableView.BeginningEdit += (s, e) =>
                {
                    if (requested)
                    {
                        return;
                    }
                    requested = true;
                    if (change == "CanUserSortColumnsCancel")
                    {
                        tableView.CanUserSortColumns = false;
                    }
                    else
                    {
                        name.CanSort = false;
                    }
                    e.Cancel = change != "CanSortContinue";
                };

                var error = CaptureSetValue(GetValueProvider(tableView, items[0], columnIndex: 1), "Pilot");
                Log.Comment($"SetValue: {error?.Message ?? "succeeded"}");
                Verify.IsTrue(requested, "Precondition: BeginningEdit opted the sort out.");
                if (change == "CanSortContinue")
                {
                    Verify.IsNull(error, "An edit BeginningEdit let continue must accept the value.");
                    Verify.AreEqual("Pilot", items[0].Role, "The value must be committed.");
                    Verify.IsFalse(tableView.IsEditing, "The committed edit must be closed.");
                }
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(SortDirection.None, tableView.Columns[0].SortDirection, $"{change}: the opted-out sort must be cleared.");
                Verify.AreEqual(1, clearedCount, $"{change}: the clear must be reported once.");
                var names = GetProjectedItems(tableView).Select(item => ((EditablePerson)item).Name).ToList();
                Verify.AreEqual("Asha,Diego,Mei", string.Join(",", names), $"{change}: the rows must return to source order.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a sort opt-out made from a BeginningEdit handler that lets the edit open keeps the edit open, and clears the sort when the edit closes.")]
        public void VerifySortOptOutDuringBeginningEditKeepsTheEditOpen()
        {
            TableView tableView = null;
            List<EditablePerson> items = null;
            bool requested = false;
            bool vetoClose = true;
            int clearedCount = 0;

            RunOnUIThread.Execute(() =>
            {
                items = MakeEditableItems();
                tableView = CreateEditableTable(items);
                tableView.IsReadOnly = false;
                LoadContent(tableView);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(tableView.SortByColumn(tableView.Columns[0], SortDirection.Descending), "Precondition: the Name column sorts.");
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var name = tableView.Columns[0];
                tableView.Sorted += (s, e) =>
                {
                    if (e.Direction == SortDirection.None)
                    {
                        clearedCount++;
                    }
                };
                tableView.BeginningEdit += (s, e) =>
                {
                    if (!requested)
                    {
                        requested = true;
                        name.CanSort = false;
                    }
                };
                // Holds the edit open after SetValue so its state can be observed.
                tableView.CellEditEnding += (s, e) => e.Cancel = vetoClose;

                var error = CaptureSetValue(GetValueProvider(tableView, items[0], columnIndex: 1), "Pilot");
                Log.Comment($"SetValue: {error?.Message ?? "succeeded"}");
                Verify.IsTrue(requested, "Precondition: BeginningEdit opted the sort out.");
                Verify.IsNotNull(error, "Precondition: the vetoed commit is reported.");
                Verify.AreEqual(unchecked((int)0x80004005), error.HResult, "The edit must open and only the vetoed commit fail.");
                Verify.IsTrue(tableView.IsEditing, "The opened edit must stay open.");
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(tableView.IsEditing, "The deferred sort clear must not close the open edit.");
                Verify.AreEqual(0, clearedCount, "The sort clear waits for the edit to close.");

                vetoClose = false;
                Verify.IsTrue(tableView.CommitEdit(), "The edit commits.");
                Verify.AreEqual("Pilot", items[0].Role, "The value must be committed.");
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(SortDirection.None, tableView.Columns[0].SortDirection, "The opted-out sort must be cleared once the edit closes.");
                Verify.AreEqual(1, clearedCount, "The clear must be reported once.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a sort opt-out made from BeginningEdit still clears the sort when the edit is then force-closed from a property-change callback (IsReadOnly), which cannot replay it in place, and applies before a newer sort requested in the meantime.")]
        [TestProperty("data:OptOut", "{CanSort, CanUserSortColumns, CanUserSortColumnsThenSort}")]
        public void VerifySortOptOutDuringBeginningEditClearsAfterForcedClose()
        {
            var optOut = ((string)TestContext.DataRow["OptOut"]).Trim();
            TableView tableView = null;
            List<EditablePerson> items = null;
            bool requested = false;
            bool vetoClose = true;
            int clearedCount = 0;

            RunOnUIThread.Execute(() =>
            {
                items = MakeEditableItems();
                tableView = CreateEditableTable(items);
                tableView.IsReadOnly = false;
                LoadContent(tableView);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(tableView.SortByColumn(tableView.Columns[0], SortDirection.Descending), "Precondition: the Name column sorts.");
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var name = tableView.Columns[0];
                tableView.Sorted += (s, e) =>
                {
                    if (e.Direction == SortDirection.None)
                    {
                        clearedCount++;
                    }
                };
                tableView.BeginningEdit += (s, e) =>
                {
                    if (!requested)
                    {
                        requested = true;
                        if (optOut == "CanSort")
                        {
                            name.CanSort = false;
                        }
                        else
                        {
                            tableView.CanUserSortColumns = false;
                        }
                    }
                };

                // Holds the edit open after SetValue so a forced close can end it.
                tableView.CellEditEnding += (s, e) => e.Cancel = vetoClose;

                CaptureSetValue(GetValueProvider(tableView, items[0], columnIndex: 1), "Pilot");
                Verify.IsTrue(requested, "Precondition: BeginningEdit opted the sort out.");
                Verify.IsTrue(tableView.IsEditing, "Precondition: the edit stays open.");
                Verify.AreEqual(0, clearedCount, "Precondition: the sort clear waits for the edit to close.");

                // A forced close from a property-change callback, which must not reshape in place.
                vetoClose = false;
                tableView.IsReadOnly = true;
                Verify.IsFalse(tableView.IsEditing, "Precondition: IsReadOnly closes the edit.");
                if (optOut == "CanUserSortColumnsThenSort")
                {
                    Verify.IsTrue(tableView.SortByColumn(tableView.Columns[1], SortDirection.Ascending), "The newer sort applies.");
                }
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                if (optOut == "CanUserSortColumnsThenSort")
                {
                    Verify.AreEqual(SortDirection.Ascending, tableView.Columns[1].SortDirection, "The older deferred clear must not undo the newer sort.");
                }
                Verify.AreEqual(SortDirection.None, tableView.Columns[0].SortDirection, $"{optOut}: the opted-out sort must be cleared once the edit closes.");
                Verify.AreEqual(1, clearedCount, $"{optOut}: the clear must be reported once.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies sort opt-outs deferred past a forced edit close still run after an earlier one's Sorting handler throws.")]
        public void VerifyDeferredSortOptOutsSurviveThrowingSortingHandler()
        {
            TableView tableView = null;
            List<EditablePerson> items = null;
            bool requested = false;
            bool vetoClose = true;
            bool thrown = false;
            int clearedCount = 0;

            RunOnUIThread.Execute(() =>
            {
                items = MakeEditableItems();
                tableView = CreateEditableTable(items);
                tableView.IsReadOnly = false;
                LoadContent(tableView);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(tableView.SortByColumn(tableView.Columns[0], SortDirection.Descending), "Precondition: the Name column sorts.");
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var name = tableView.Columns[0];
                tableView.Sorting += (s, e) =>
                {
                    if (!thrown)
                    {
                        thrown = true;
                        throw new InvalidOperationException("Sorting handler fault");
                    }
                };
                tableView.Sorted += (s, e) =>
                {
                    if (e.Direction == SortDirection.None)
                    {
                        clearedCount++;
                    }
                };
                tableView.BeginningEdit += (s, e) =>
                {
                    if (!requested)
                    {
                        requested = true;
                        tableView.CanUserSortColumns = false;
                        name.CanSort = false;
                    }
                };
                tableView.CellEditEnding += (s, e) => e.Cancel = vetoClose;

                CaptureSetValue(GetValueProvider(tableView, items[0], columnIndex: 1), "Pilot");
                Verify.IsTrue(requested, "Precondition: BeginningEdit opted the sort out.");
                Verify.IsTrue(tableView.IsEditing, "Precondition: the edit stays open.");

                vetoClose = false;
                tableView.IsReadOnly = true;
                Verify.IsFalse(tableView.IsEditing, "Precondition: IsReadOnly closes the edit.");
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(thrown, "Precondition: the first deferred clear's Sorting handler threw.");
                Verify.AreEqual(SortDirection.None, tableView.Columns[0].SortDirection, "The remaining deferred clear must still run.");
                Verify.AreEqual(1, clearedCount, "The clear must be reported once.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a sort opt-out deferred past an edit force-closed while the table is unloaded is applied by the time the table is back, and is not replayed over a newer sort made after reload or while unloaded.")]
        [TestProperty("data:When", "{AfterReload, WhileUnloaded}")]
        public void VerifyDeferredSortOptOutAppliesBeforeSortAfterReload()
        {
            var sortWhileUnloaded = ((string)TestContext.DataRow["When"]).Trim() == "WhileUnloaded";
            TableView tableView = null;
            List<EditablePerson> items = null;
            bool requested = false;
            bool vetoClose = true;
            int clearedCount = 0;

            RunOnUIThread.Execute(() =>
            {
                items = MakeEditableItems();
                tableView = CreateEditableTable(items);
                tableView.IsReadOnly = false;
                LoadContent(tableView);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(tableView.SortByColumn(tableView.Columns[0], SortDirection.Descending), "Precondition: the Name column sorts.");
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                tableView.Sorted += (s, e) =>
                {
                    if (e.Direction == SortDirection.None)
                    {
                        clearedCount++;
                    }
                };
                tableView.BeginningEdit += (s, e) =>
                {
                    if (!requested)
                    {
                        requested = true;
                        tableView.CanUserSortColumns = false;
                    }
                };
                tableView.CellEditEnding += (s, e) => e.Cancel = vetoClose;

                CaptureSetValue(GetValueProvider(tableView, items[0], columnIndex: 1), "Pilot");
                Verify.IsTrue(tableView.IsEditing, "Precondition: the edit stays open.");
                // Still vetoed, so the focus loss on unload cannot commit it in place.
                Content = null;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                vetoClose = false;
                tableView.IsReadOnly = true;
                Verify.IsFalse(tableView.IsEditing, "Precondition: the edit is closed while unloaded.");
                Log.Comment($"Cleared synchronously by the forced close: {clearedCount}.");
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Log.Comment($"Before reload: Name sort={tableView.Columns[0].SortDirection}, cleared={clearedCount}.");
                if (sortWhileUnloaded)
                {
                    Verify.IsTrue(tableView.SortByColumn(tableView.Columns[1], SortDirection.Ascending), "The app's sort applies while unloaded.");
                }
                tableView.IsReadOnly = false;
                LoadContent(tableView);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                if (sortWhileUnloaded)
                {
                    Verify.AreEqual(SortDirection.Ascending, tableView.Columns[1].SortDirection, "The deferred clear must not undo the sort applied while unloaded.");
                    Verify.AreEqual(1, clearedCount, "The clear must be reported once.");
                    return;
                }
                Verify.AreEqual(SortDirection.None, tableView.Columns[0].SortDirection, "The deferred clear applies by the time the table is back, without a newer request.");
                Verify.AreEqual(1, clearedCount, "The clear must be reported once.");
                Verify.IsTrue(tableView.SortByColumn(tableView.Columns[1], SortDirection.Ascending), "The newer sort applies.");
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(SortDirection.Ascending, tableView.Columns[1].SortDirection, "The older deferred clear must not undo the newer sort.");
                Verify.AreEqual(1, clearedCount, "The clear must be reported once.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a sort opt-out deferred past a forced edit close on grouped data, flushed ahead of a newer CollapseAllGroups, does not drop that collapse.")]
        public void VerifyDeferredSortOptOutKeepsNewerGroupCollapse()
        {
            TableView tableView = null;
            List<EditablePerson> items = null;
            bool requested = false;
            bool vetoClose = true;

            RunOnUIThread.Execute(() =>
            {
                items = MakeEditableItems();
                var source = TableViewSource.From(items);
                source.GroupBy(o => ((EditablePerson)o).Role);
                tableView = CreateEditableTable(items);
                tableView.ItemsSource = source;
                tableView.IsReadOnly = false;
                LoadContent(tableView);
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
                Verify.IsTrue(tableView.SortByColumn(tableView.Columns[0], SortDirection.Descending), "Precondition: the Name column sorts."));
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var name = tableView.Columns[0];
                tableView.BeginningEdit += (s, e) =>
                {
                    if (!requested)
                    {
                        requested = true;
                        name.CanSort = false;
                    }
                };
                tableView.CellEditEnding += (s, e) => e.Cancel = vetoClose;

                CaptureSetValue(GetValueProvider(tableView, items[0], columnIndex: 0), "Ana");
                Verify.IsTrue(tableView.IsEditing, "Precondition: the edit stays open.");
                vetoClose = false;
                tableView.IsReadOnly = true;
                Verify.IsFalse(tableView.IsEditing, "Precondition: IsReadOnly closes the edit.");
                Verify.AreEqual(SortDirection.Descending, name.SortDirection, "Precondition: the clear is still deferred.");

                tableView.CollapseAllGroups();
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(SortDirection.None, tableView.Columns[0].SortDirection, "The deferred clear applies.");
                Verify.AreEqual(0, GetProjectedElements(tableView).OfType<TableViewRow>().Count(), "The newer CollapseAllGroups must still collapse every group.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a column sort opt-out deferred past a forced edit close does not clear a TableViewSource sort the app declared before the opt-out was replayed.")]
        public void VerifyDeferredColumnOptOutKeepsNewerSourceSort()
        {
            TableView tableView = null;
            TableViewSource source = null;
            List<EditablePerson> items = null;
            bool requested = false;
            bool vetoClose = true;

            RunOnUIThread.Execute(() =>
            {
                items = MakeEditableItems();
                source = TableViewSource.From(items);
                tableView = CreateEditableTable(items);
                tableView.ItemsSource = source;
                tableView.IsReadOnly = false;
                LoadContent(tableView);
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
                Verify.IsTrue(tableView.SortByColumn(tableView.Columns[0], SortDirection.Descending), "Precondition: the Name column sorts."));
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var name = tableView.Columns[0];
                tableView.BeginningEdit += (s, e) =>
                {
                    if (!requested)
                    {
                        requested = true;
                        name.CanSort = false;
                    }
                };
                tableView.CellEditEnding += (s, e) => e.Cancel = vetoClose;

                CaptureSetValue(GetValueProvider(tableView, items[0], columnIndex: 1), "Pilot");
                Verify.IsTrue(tableView.IsEditing, "Precondition: the edit stays open.");
                vetoClose = false;
                tableView.IsReadOnly = true;
                Verify.IsFalse(tableView.IsEditing, "Precondition: IsReadOnly closes the edit.");
                Verify.AreEqual(SortDirection.Descending, name.SortDirection, "Precondition: the clear is still deferred.");

                source.Sort("Role", SortDirection.Ascending);
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(SortDirection.None, tableView.Columns[0].SortDirection, "The opted-out column must not stay sorted.");
                Verify.AreEqual(SortDirection.Ascending, tableView.Columns[1].SortDirection, "The app's newer source sort must stay lit.");
                var names = GetProjectedItems(tableView).OfType<EditablePerson>().Select(person => person.Name).ToList();
                VerifySequence(new[] { "Mei", "Diego", "Asha" }, names, "the app's newer source sort must still order the rows");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies an edit a Sorting handler opens while a deferred sort opt-out is flushed ahead of CollapseAllGroups is not force-closed by that collapse.")]
        public void VerifyEditOpenedWhileFlushingBlocksGroupCollapse()
        {
            TableView tableView = null;
            List<EditablePerson> items = null;
            bool requested = false;
            bool reopened = false;
            bool vetoClose = true;

            RunOnUIThread.Execute(() =>
            {
                items = MakeEditableItems();
                var source = TableViewSource.From(items);
                source.GroupBy(o => ((EditablePerson)o).Role);
                tableView = CreateEditableTable(items);
                tableView.ItemsSource = source;
                tableView.IsReadOnly = false;
                LoadContent(tableView);
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
                Verify.IsTrue(tableView.SortByColumn(tableView.Columns[0], SortDirection.Descending), "Precondition: the Name column sorts."));
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                tableView.BeginningEdit += (s, e) =>
                {
                    if (!requested)
                    {
                        requested = true;
                        tableView.CanUserSortColumns = false;
                    }
                };
                tableView.CellEditEnding += (s, e) => e.Cancel = vetoClose;

                CaptureSetValue(GetValueProvider(tableView, items[0], columnIndex: 0), "Ana");
                Verify.IsTrue(tableView.IsEditing, "Precondition: the edit stays open.");
                vetoClose = false;
                tableView.IsReadOnly = true;
                Verify.IsFalse(tableView.IsEditing, "Precondition: IsReadOnly closes the edit.");

                tableView.Sorting += (s, e) =>
                {
                    if (!reopened)
                    {
                        reopened = true;
                        e.Cancel = true;
                        tableView.IsReadOnly = false;
                        vetoClose = true;
                        CaptureSetValue(GetValueProvider(tableView, items[1], columnIndex: 0), "Vetoed");
                    }
                };

                tableView.CollapseAllGroups();
                Verify.IsTrue(reopened, "Precondition: the flushed clear raised Sorting.");
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(tableView.IsEditing, "The vetoed edit must stay open.");
                Verify.AreEqual("Diego", items[1].Name, "The vetoed value must not be committed.");
                Verify.AreEqual(3, GetProjectedElements(tableView).OfType<TableViewRow>().Count(), "The collapse must not run under the open edit.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies an edit a Sorting handler opens while a deferred sort opt-out is flushed ahead of a per-group collapse is not force-closed by that collapse.")]
        public void VerifyEditOpenedWhileFlushingBlocksGroupToggle()
        {
            TableView tableView = null;
            List<EditablePerson> items = null;
            bool requested = false;
            bool reopened = false;
            bool vetoClose = true;

            RunOnUIThread.Execute(() =>
            {
                items = MakeEditableItems();
                var source = TableViewSource.From(items);
                source.GroupBy(o => ((EditablePerson)o).Role);
                tableView = CreateEditableTable(items);
                tableView.ItemsSource = source;
                tableView.IsReadOnly = false;
                LoadContent(tableView);
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
                Verify.IsTrue(tableView.SortByColumn(tableView.Columns[0], SortDirection.Descending), "Precondition: the Name column sorts."));
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                tableView.BeginningEdit += (s, e) =>
                {
                    if (!requested)
                    {
                        requested = true;
                        tableView.CanUserSortColumns = false;
                    }
                };
                tableView.CellEditEnding += (s, e) => e.Cancel = vetoClose;

                CaptureSetValue(GetValueProvider(tableView, items[0], columnIndex: 0), "Ana");
                Verify.IsTrue(tableView.IsEditing, "Precondition: the edit stays open.");

                // Posted ahead of the drain the forced close below posts, so it flushes the deferred clear itself.
                var engineer = GetProjectedElements(tableView).OfType<TableViewGroupHeader>()
                    .First(header => (string)((TableViewGroupInfo)header.Content).Key == "Engineer");
                ((IExpandCollapseProvider)FrameworkElementAutomationPeer.CreatePeerForElement(engineer).GetPattern(PatternInterface.ExpandCollapse)).Collapse();

                vetoClose = false;
                tableView.IsReadOnly = true;
                Verify.IsFalse(tableView.IsEditing, "Precondition: IsReadOnly closes the edit.");

                tableView.Sorting += (s, e) =>
                {
                    if (!reopened)
                    {
                        reopened = true;
                        e.Cancel = true;
                        tableView.IsReadOnly = false;
                        vetoClose = true;
                        CaptureSetValue(GetValueProvider(tableView, items[1], columnIndex: 0), "Vetoed");
                    }
                };
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(reopened, "Precondition: the flushed clear raised Sorting.");
                Verify.IsTrue(tableView.IsEditing, "The vetoed edit must stay open.");
                Verify.AreEqual("Diego", items[1].Name, "The vetoed value must not be committed.");
                Verify.AreEqual(3, GetProjectedElements(tableView).OfType<TableViewRow>().Count(), "The group collapse must not run under the open edit.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a sort opt-out deferred while another table owns the source still waits when this table's reclaim is refused, also once the table unloads again and a sort request flushes deferred work, and clears the sort once the reclaim succeeds.")]
        [TestProperty("data:Unload", "{StayLoaded, UnloadBeforeRelease, SortWhileUnloaded}")]
        public void VerifyDeferredSortOptOutWaitsForRefusedReclaim()
        {
            var mode = ((string)TestContext.DataRow["Unload"]).Trim();
            var unload = mode != "StayLoaded";
            int sortedCount = 0;
            bool countingSorted = false;
            TableView first = null;
            TableView second = null;
            TableViewSource shared = null;
            StackPanel host = null;
            List<EditablePerson> items = null;
            bool requested = false;
            bool vetoClose = true;

            RunOnUIThread.Execute(() =>
            {
                items = MakeEditableItems();
                shared = TableViewSource.From(items);
                first = CreateEditableTable(items);
                first.ItemsSource = shared;
                first.IsReadOnly = false;
                second = CreateEditableTable(items);
                second.ItemsSource = shared;
                host = new StackPanel();
                host.Children.Add(first);
                host.Children.Add(second);
                LoadContent(host);
            });
            SettleLayout(first);
            SettleLayout(second);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(second.IsLoaded, "Precondition: the waiter must be loaded before the owner unloads.");
                Verify.AreEqual(0, GetRowsRepeater(second).ItemsSourceView?.Count ?? 0,
                    "Precondition: the second table must be waiting for the shared source.");
            });

            RunOnUIThread.Execute(() =>
                Verify.IsTrue(first.SortByColumn(first.Columns[0], SortDirection.Descending), "Precondition: the Name column sorts."));
            SettleLayout(first);

            RunOnUIThread.Execute(() =>
            {
                first.BeginningEdit += (s, e) =>
                {
                    if (!requested)
                    {
                        requested = true;
                        first.CanUserSortColumns = false;
                    }
                };
                first.CellEditEnding += (s, e) => e.Cancel = vetoClose;

                CaptureSetValue(GetValueProvider(first, items[0], columnIndex: 1), "Pilot");
                Verify.IsTrue(first.IsEditing, "Precondition: the edit stays open.");
                host.Children.Remove(first);
            });
            SettleLayout(second);

            RunOnUIThread.Execute(() =>
            {
                vetoClose = false;
                first.IsReadOnly = true;
                Verify.IsFalse(first.IsEditing, "Precondition: the edit is closed while another table owns the source.");
            });
            SettleLayout(second);

            RunOnUIThread.Execute(() => host.Children.Insert(0, first));
            SettleLayout(first);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(SortDirection.Descending, first.Columns[0].SortDirection, "The deferred clear must wait while the reclaim is refused.");
                if (unload)
                {
                    host.Children.Remove(first);
                }
            });
            SettleLayout(second);

            // A sort request flushes older deferred work; with no adopted source it must be refused.
            Action requestRefusedSort = () =>
            {
                first.Columns[1].CanSort = mode == "SortWhileUnloaded";
                if (!countingSorted)
                {
                    countingSorted = true;
                    first.Sorted += (s, e) => sortedCount++;
                }
                Verify.IsFalse(first.SortByColumn(first.Columns[1], SortDirection.Ascending), "A sort request must be refused while the source is not adopted.");
                Verify.AreEqual(SortDirection.None, first.Columns[1].SortDirection, "The refused request must not light its column.");
                Verify.AreEqual(SortDirection.Descending, first.Columns[0].SortDirection, "The deferred clear must wait while the source is not adopted.");
                Verify.AreEqual(0, sortedCount, "Neither the request nor the deferred clear may raise Sorted yet.");
            };

            RunOnUIThread.Execute(() =>
            {
                if (unload)
                {
                    requestRefusedSort();
                }
                host.Children.Remove(second);
            });
            SettleLayout(first);

            if (unload)
            {
                RunOnUIThread.Execute(() =>
                {
                    requestRefusedSort();
                    host.Children.Insert(0, first);
                });
                SettleLayout(first);
            }

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(SortDirection.None, first.Columns[0].SortDirection, "The deferred clear applies once the reclaim succeeds.");
                var names = GetProjectedItems(first).OfType<EditablePerson>().Select(person => person.Name).ToList();
                VerifySequence(new[] { "Asha", "Diego", "Mei" }, names, "the cleared sort must leave the source unsorted");
                Verify.IsFalse(first.ClearSort(), "Nothing is left sorted to clear.");
            });
        }
    }

    // Category 10.5 of the TableView test plan: validation, teardown and reentrancy.
    //
    // Spec basis: TableView.idl:493-530 - "False when it did not close: a veto or failed validation
    // leaves the edit open and IsEditing true", and IsEditing covers the opening and closing windows
    // "because the control uses this to reject re-entrant edit operations from inside consumer
    // callbacks".
    //
    // A validation failure is the only API-reachable way to obtain a persistently OPEN edit, since every
    // other route into one is a gesture. The teardown tests below use it for exactly that reason.
    //
    // Spec gap: the IDL does not name INotifyDataErrorInfo, nor state that errors are scoped to the
    // edited property rather than the whole object. Both are asserted here from the product's stated
    // "failed validation" behaviour plus the recovery requirement, and both deserve IDL text.
    [TestClass]
    public class TableViewEditValidationTests : TableViewApiTestBase
    {
        [TestMethod]
        [TestProperty("Description", "Verifies a validation error blocks the commit, holds the edit open, and rolls the item back to its pre-edit value.")]
        public void VerifyValidationErrorBlocksCommitAndLeavesItemUnchanged()
        {
            TableView tableView = null;
            List<EditablePerson> items = null;

            RunOnUIThread.Execute(() =>
            {
                items = MakeEditableItems();
                foreach (var item in items)
                {
                    item.RejectPrefix = InvalidPrefix;
                }

                tableView = CreateEditableTable(items);
                tableView.IsReadOnly = false;
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var error = CaptureSetValue(GetValueProvider(tableView, items[0], columnIndex: 0), InvalidPrefix + "Nope");
                Verify.IsTrue(error != null, "A value the item's own validator rejects must not be reported as applied.");
                Log.Comment($"SetValue threw as expected: {error.Message}");

                Verify.IsTrue(tableView.IsEditing, "Failed validation must leave the edit open so the user can correct the value.");

                // The rollback matters as much as the block: without it the item holds data its own
                // validator rejects while the UI shows something else.
                Verify.AreEqual("Asha", items[0].Name, "A rejected value must be rolled back off the item.");
            });

            // Leave no open edit behind for the next test in the class.
            RunOnUIThread.Execute(() => tableView.CancelEdit());
            IdleSynchronizer.Wait();
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a forced teardown rolls back a pending value that fails validation instead of leaving it on the item.")]
        public void VerifyForcedTeardownRollsBackInvalidPendingValue()
        {
            TableView tableView = null;
            List<EditablePerson> items = null;

            RunOnUIThread.Execute(() =>
            {
                items = MakeEditableItems();
                items[0].RejectPrefix = InvalidPrefix;

                tableView = CreateEditableTable(items);
                tableView.IsReadOnly = false;
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                // A rejected value holds the edit open, so the editor stays in the tree.
                CaptureSetValue(GetValueProvider(tableView, items[0], columnIndex: 0), InvalidPrefix + "Nope");
                Verify.IsTrue(tableView.IsEditing, "Precondition: an edit is open.");
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var editor = GetEditorTextBox(tableView, items[0]);
                editor.Text = InvalidPrefix + "NopeX";

                tableView.ItemsSource = new List<EditablePerson>();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Asha", items[0].Name, "A forced teardown must not leave a rejected value on the item.");
                Verify.IsFalse(tableView.IsEditing, "A forced teardown must close the edit.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a forced teardown that keeps the edited item in the source transfers an invalid pending value, rejects it and leaves the item unchanged.")]
        public void VerifyForcedTeardownWithItemPresentRollsBackInvalidPendingValue()
        {
            var items = MakeEditableItems();
            items[0].RejectPrefix = InvalidPrefix;
            var tableView = LoadEditableTable(items);

            // The vetoed commit wrote nothing, so the only invalid value is the one typed below.
            var actions = OpenEditHoldingValidValue(tableView, items[0], "Zed");

            RunOnUIThread.Execute(() =>
            {
                var editor = GetEditorTextBox(tableView, items[0]);
                editor.Text = InvalidPrefix + "Nope";

                // Forced and outside layout, with the item still in the source: the pending value is
                // transferred, then rejected by validation.
                tableView.IsReadOnly = true;
            });
            IdleSynchronizer.Wait();

            VerifyForcedClose(tableView, actions, TableViewEditAction.Cancel, items[0], "Asha", "an invalid pending value must be rolled back off an item that stays in the source");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies recycling the edited row during layout rolls back a pending value that fails validation.")]
        public void VerifyRecycleDuringLayoutRollsBackInvalidPendingValue()
        {
            TableView tableView = null;
            List<EditablePerson> items = null;
            Button focusSink = null;

            RunOnUIThread.Execute(() =>
            {
                var names = new string[200];
                names[0] = "Asha";
                for (int i = 1; i < names.Length; i++)
                {
                    names[i] = "Person " + i;
                }
                items = MakeEditableItems(names);
                items[0].RejectPrefix = InvalidPrefix;

                tableView = CreateEditableTable(items);
                tableView.IsReadOnly = false;
                focusSink = LoadWithFocusSink(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                CaptureSetValue(GetValueProvider(tableView, items[0], columnIndex: 0), InvalidPrefix + "Nope");
                Verify.IsTrue(tableView.IsEditing, "Precondition: an edit is open.");
            });

            IdleSynchronizer.Wait();

            // ItemsRepeater never recycles the row holding focus, so move focus off the editor. The
            // focus-loss commit of an invalid value is rejected and leaves the edit open.
            RunOnUIThread.Execute(() =>
            {
                var editor = GetEditorTextBox(tableView, items[0]);
                editor.Text = InvalidPrefix + "NopeX";
                focusSink.Focus(FocusState.Programmatic);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreNotEqual(FocusState.Unfocused, focusSink.FocusState, "Precondition: focus left the editor.");
                Verify.IsTrue(tableView.IsEditing, "Precondition: the rejected focus-loss commit keeps the edit open.");

                var editor = GetEditorTextBox(tableView, items[0]);
                editor.Text = InvalidPrefix + "NopeY";
            });

            // Row 0 leaves the realization window, so the repeater recycles it inside measure.
            ScrollBodyTo(tableView, ScrollAxis.Vertical, 3000);
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Asha", items[0].Name, "Recycling the edited row must not leave a rejected value on the item.");
                Verify.IsFalse(tableView.IsEditing, "Recycling the edited row must close the edit.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies focus moving into a flyout the editor owns keeps the edit open, and the edit commits once focus leaves for good.")]
        public void VerifyFocusInEditorOwnedFlyoutKeepsEditOpen()
        {
            TableView tableView = null;
            List<EditablePerson> items = null;
            Button focusSink = null;
            Flyout flyout = null;
            Button flyoutButton = null;

            OpenEditHeldByValidator(out tableView, out items, out focusSink);

            RunOnUIThread.Execute(() =>
            {
                var editor = GetEditorTextBox(tableView, items[0]);
                editor.Text = "Bea";
                flyoutButton = new Button { Content = "Inside" };
                flyout = new Flyout { Content = flyoutButton };
                FlyoutBase.SetAttachedFlyout(editor, flyout);
                FlyoutBase.ShowAttachedFlyout(editor);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() => flyoutButton.Focus(FocusState.Programmatic));
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(flyout.IsOpen, "Precondition: the editor's flyout is open.");
                Verify.AreNotEqual(FocusState.Unfocused, flyoutButton.FocusState, "Precondition: focus is inside the flyout.");
                Verify.IsTrue(tableView.IsEditing, "Focus inside a flyout the editor owns must not commit the edit.");
                Verify.AreEqual("Asha", items[0].Name, "The pending value must not reach the item while the flyout is open.");
                flyout.Hide();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() => focusSink.Focus(FocusState.Programmatic));
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(tableView.IsEditing, "Focus leaving the editor after the flyout closes must commit the edit.");
                Verify.AreEqual("Bea", items[0].Name, "The committed value must reach the item.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies Shift+Tab still attempts a vetoable commit after the editor's selection flyout finishes closing.")]
        [TestProperty("data:CancelCommit", "{False, True}")]
        public void VerifyShiftTabCommitAfterEditorFlyoutCloses()
        {
            bool cancelCommit = bool.Parse(((string)TestContext.DataRow["CancelCommit"]).Trim());
            TableView tableView = null;
            List<EditablePerson> items = null;
            Button focusSink = null;
            TextBox editor = null;
            Grid editingCell = null;
            Flyout flyout = null;
            bool holdClose = true;
            bool moved = false;
            int closingCount = 0;
            int commitAttempts = 0;
            var observedDirection = FocusNavigationDirection.None;

            OpenEditHeldByValidator(out tableView, out items, out focusSink);
            try
            {
                RunOnUIThread.Execute(() =>
                {
                    editor = GetEditorTextBox(tableView, items[0]);
                    editingCell = GetRowCell(GetRowForItem(tableView, items[0]), 0);
                    GetCellPeer(tableView, items[0], columnIndex: 0).SetFocus();
                    editor.Focus(FocusState.Keyboard);
                    editor.Text = "Bea";
                    tableView.CellEditEnding += (s, e) =>
                    {
                        if (e.EditAction == TableViewEditAction.Commit)
                        {
                            commitAttempts++;
                            e.Cancel = cancelCommit;
                        }
                    };
                    flyout = new Flyout { Content = new TextBlock { Text = "Selection" } };
                    editor.SelectionFlyout = flyout;
                    flyout.Closing += (s, e) =>
                    {
                        closingCount++;
                        e.Cancel = holdClose;
                    };
                    flyout.ShowAt(editor, new FlyoutShowOptions { ShowMode = FlyoutShowMode.Transient });
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    // Hold the close pending like a selection-flyout animation, without timing a keystroke.
                    flyout.Hide();
#if CSWINRT3_0
                    global::System.EventHandler<UIElement, LosingFocusEventArgs> observeDirection =
#else
                    TypedEventHandler<UIElement, LosingFocusEventArgs> observeDirection =
#endif
                        (s, e) => observedDirection = e.Direction;
                    editor.LosingFocus += observeDirection;
                    try
                    {
                        moved = FocusManager.TryMoveFocus(FocusNavigationDirection.Previous,
                            new FindNextElementOptions { SearchRoot = tableView.XamlRoot.Content });
                    }
                    finally
                    {
                        editor.LosingFocus -= observeDirection;
                    }
                });
                IdleSynchronizer.Wait();

                var deferred = (Open: false, Editing: false, FocusOnCell: false, Attempts: 0);
                RunOnUIThread.Execute(() => deferred = (
                    flyout.IsOpen, tableView.IsEditing,
                    ReferenceEquals(editingCell, FocusManager.GetFocusedElement(tableView.XamlRoot)),
                    commitAttempts));
                Verify.IsGreaterThan(closingCount, 0, "The flyout must have started closing.");
                Verify.IsTrue(moved, "Shift+Tab must move focus out of the editor.");
                Verify.AreEqual(FocusNavigationDirection.Previous, observedDirection);
                Verify.IsTrue(deferred.Open, "The flyout close must still be pending.");
                Verify.IsTrue(deferred.Editing, "Commit must wait for the flyout to close.");
                Verify.IsTrue(deferred.FocusOnCell, "Shift+Tab must land on the editing cell wrapper.");
                Verify.AreEqual(0, deferred.Attempts, "There must be no commit before Closed.");
                if (!moved || !deferred.Open || !deferred.Editing || !deferred.FocusOnCell || deferred.Attempts != 0)
                {
                    return;
                }

                var flyoutClosed = new global::System.Threading.ManualResetEvent(false);
                RunOnUIThread.Execute(() =>
                {
                    holdClose = false;
                    flyout.Closed += (s, e) => flyoutClosed.Set();
                    flyout.Hide();
                });
                Verify.IsTrue(flyoutClosed.WaitOne(TimeSpan.FromSeconds(5)), "The flyout must finish closing.");
                IdleSynchronizer.Wait();

                var completed = (Open: false, Editing: false, Attempts: 0, Name: (string)null);
                RunOnUIThread.Execute(() => completed = (
                    flyout.IsOpen, tableView.IsEditing, commitAttempts, items[0].Name));
                Verify.IsFalse(completed.Open, "The flyout must finish closing.");
                Verify.AreEqual(1, completed.Attempts, "The Closed retry must retain the Shift+Tab commit intent.");
                Verify.AreEqual(cancelCommit, completed.Editing, "Only a veto must keep the edit open.");
                Verify.AreEqual(cancelCommit ? "Asha" : "Bea", completed.Name,
                    "The pending value must be written only when the commit is accepted.");
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    holdClose = false;
                    flyout?.Hide();
                    tableView.CancelEdit();
                });
                IdleSynchronizer.Wait();
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies focus moving into a popup the editor did not open commits the edit.")]
        public void VerifyFocusInUnrelatedPopupCommitsEdit()
        {
            TableView tableView = null;
            List<EditablePerson> items = null;
            Button focusSink = null;
            Popup popup = null;
            Button popupButton = null;

            OpenEditHeldByValidator(out tableView, out items, out focusSink);

            RunOnUIThread.Execute(() =>
            {
                GetEditorTextBox(tableView, items[0]).Text = "Bea";
                popupButton = new Button { Content = "Elsewhere" };
                popup = new Popup { Child = popupButton, XamlRoot = tableView.XamlRoot };
                popup.IsOpen = true;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() => popupButton.Focus(FocusState.Programmatic));
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreNotEqual(FocusState.Unfocused, popupButton.FocusState, "Precondition: focus is inside the unrelated popup.");
                Verify.IsFalse(tableView.IsEditing, "Focus inside a popup the editor did not open must commit the edit.");
                Verify.AreEqual("Bea", items[0].Name, "The committed value must reach the item.");
                popup.IsOpen = false;
            });
            IdleSynchronizer.Wait();
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a focus-loss commit queued for an edit that ends before it runs does not commit or disturb a replacement edit opened in the same UI turn.")]
        [TestProperty("data:EndAction", "{Cancel, Commit}")]
        public void VerifyStaleFocusLossCommitSkipsReplacementEdit()
        {
            bool commitFirst = ((string)TestContext.DataRow["EndAction"]).Trim() == "Commit";
            TableView tableView = null;
            List<EditablePerson> items = null;
            Button focusSink = null;
            string replacementName = null;
            int replacementCommitAttempts = 0;

            OpenEditHeldByValidator(out tableView, out items, out focusSink);

            RunOnUIThread.Execute(() =>
            {
                GetEditorTextBox(tableView, items[0]).Text = "Bea";
                items[1].RejectPrefix = InvalidPrefix;
                replacementName = items[1].Name;

                // Focus leaving the editor posts the focus-loss commit rather than committing now.
                Verify.IsTrue(focusSink.Focus(FocusState.Programmatic), "Precondition: focus moves off the editor.");
                Verify.IsTrue(tableView.IsEditing, "Precondition: the focus-loss commit is still queued.");

                Verify.IsTrue(commitFirst ? tableView.CommitEdit() : tableView.CancelEdit(), "The first edit must close.");
                CaptureSetValue(GetValueProvider(tableView, items[1], columnIndex: 0), InvalidPrefix + "Held");
                Verify.IsTrue(tableView.IsEditing, "Precondition: the replacement edit is open before the queued commit runs.");

                tableView.CellEditEnding += (s, e) =>
                {
                    if (e.EditAction == TableViewEditAction.Commit)
                    {
                        replacementCommitAttempts++;
                    }
                };
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(0, replacementCommitAttempts, "The first edit's queued commit must not try to commit the replacement edit.");
                Verify.IsTrue(tableView.IsEditing, "The replacement edit must stay open.");
                Verify.AreEqual(1, FindVisualChildrenByType<TextBox>(GetRowForItem(tableView, items[1])).Count,
                    "The replacement editor must stay on the second row.");
                Verify.AreEqual(replacementName, items[1].Name, "The replacement edit must not write to its item.");
                Verify.AreEqual(commitFirst ? "Bea" : "Asha", items[0].Name, "Only the first edit's own close decides its value.");
                tableView.CancelEdit();
            });
            IdleSynchronizer.Wait();
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a Tab that moved focus into an editor-owned flyout is not replayed as a Tab departure when the flyout later closes onto the editing cell.")]
        public void VerifyEditorFlyoutCloseDoesNotReplayEntryTab()
        {
            TableView tableView = null;
            List<EditablePerson> items = null;
            Button focusSink = null;
            TextBox editor = null;
            Flyout flyout = null;
            Button flyoutButton = null;
            bool moved = false;
            bool holdClose = true;
            var closed = new global::System.Threading.ManualResetEvent(false);
            int commitAttempts = 0;

            OpenEditHeldByValidator(out tableView, out items, out focusSink);
            try
            {
                RunOnUIThread.Execute(() =>
                {
                    editor = GetEditorTextBox(tableView, items[0]);
                    editor.Text = "Bea";
                    tableView.CellEditEnding += (s, e) =>
                    {
                        if (e.EditAction == TableViewEditAction.Commit)
                        {
                            commitAttempts++;
                        }
                    };
                    flyoutButton = new Button { Content = "Inside" };
                    flyout = new Flyout { Content = flyoutButton };
                    FlyoutBase.SetAttachedFlyout(editor, flyout);
                    FlyoutBase.ShowAttachedFlyout(editor);
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(editor.Focus(FocusState.Keyboard), "Precondition: the editor takes focus back.");

                    // Model a Tab from the editor that lands in its flyout.
#if CSWINRT3_0
                    global::System.EventHandler<UIElement, LosingFocusEventArgs> redirect = (s, e) =>
#else
                    TypedEventHandler<UIElement, LosingFocusEventArgs> redirect = (s, e) =>
#endif
                    {
                        if (e.Direction == FocusNavigationDirection.Next)
                        {
                            e.TrySetNewFocusedElement(flyoutButton);
                        }
                    };
                    editor.LosingFocus += redirect;
                    try
                    {
                        moved = FocusManager.TryMoveFocus(FocusNavigationDirection.Next,
                            new FindNextElementOptions { SearchRoot = tableView.XamlRoot.Content });
                    }
                    finally
                    {
                        editor.LosingFocus -= redirect;
                    }
                });
                IdleSynchronizer.Wait();

                var entered = (InFlyout: false, Open: false, Editing: false);
                RunOnUIThread.Execute(() => entered = (
                    flyoutButton.FocusState != FocusState.Unfocused, flyout.IsOpen, tableView.IsEditing));
                Verify.IsTrue(moved, "Precondition: Tab must move focus.");
                Verify.IsTrue(entered.InFlyout, "Precondition: the Tab must land inside the editor's flyout.");
                Verify.IsTrue(entered.Open, "Precondition: the flyout stays open.");
                Verify.IsTrue(entered.Editing, "Focus inside the editor's flyout must keep the edit open.");
                if (!moved || !entered.InFlyout || !entered.Open || !entered.Editing)
                {
                    return;
                }

                // Dismissing the flyout drops focus on the editing cell, as Escape or a light dismiss can.
                // Hold the close so focus is on the cell, not handed back to the editor, when it completes.
                RunOnUIThread.Execute(() =>
                {
                    flyout.Closing += (s, e) => e.Cancel = holdClose;
                    flyout.Hide();
                    GetCellPeer(tableView, items[0], columnIndex: 0).SetFocus();
                });
                IdleSynchronizer.Wait();

                var dismissed = (Open: false, FocusOnCell: false, Attempts: 0);
                RunOnUIThread.Execute(() => dismissed = (
                    flyout.IsOpen,
                    ReferenceEquals(GetRowCell(GetRowForItem(tableView, items[0]), 0), FocusManager.GetFocusedElement(tableView.XamlRoot)),
                    commitAttempts));
                Verify.IsTrue(dismissed.Open, "Precondition: the flyout close is still held.");
                Verify.IsTrue(dismissed.FocusOnCell, "Precondition: focus is on the editing cell.");
                Verify.AreEqual(0, dismissed.Attempts, "Leaving the flyout must not commit before it closes.");
                if (!dismissed.Open || !dismissed.FocusOnCell)
                {
                    return;
                }

                // The close finishes after its animation, so wait for Closed rather than idle.
                RunOnUIThread.Execute(() =>
                {
                    holdClose = false;
                    flyout.Closed += (s, e) => closed.Set();
                    flyout.Hide();
                });
                Verify.IsTrue(closed.WaitOne(TimeSpan.FromSeconds(5)), "The flyout must close.");
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(0, commitAttempts, "Closing the flyout must not replay the Tab that entered it as a commit.");
                    Verify.IsTrue(tableView.IsEditing, "The edit must stay open.");
                    Verify.AreNotEqual(FocusState.Unfocused, editor.FocusState, "Focus must return to the editor.");
                    Verify.AreEqual("Asha", items[0].Name, "The pending value must not reach the item.");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    holdClose = false;
                    flyout?.Hide();
                    tableView.CancelEdit();
                });
                IdleSynchronizer.Wait();
            }
        }

        // Opens an edit on the first item that stays open because its value fails validation.
        private void OpenEditHeldByValidator(out TableView tableView, out List<EditablePerson> items, out Button focusSink)
        {
            TableView table = null;
            List<EditablePerson> source = null;
            Button sink = null;

            RunOnUIThread.Execute(() =>
            {
                source = MakeEditableItems();
                source[0].RejectPrefix = InvalidPrefix;

                table = CreateEditableTable(source);
                table.IsReadOnly = false;
                sink = LoadWithFocusSink(table);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                CaptureSetValue(GetValueProvider(table, source[0], columnIndex: 0), InvalidPrefix + "Nope");
                Verify.IsTrue(table.IsEditing, "Precondition: an edit is open.");
                Verify.IsTrue(GetEditorTextBox(table, source[0]).Focus(FocusState.Programmatic), "Precondition: the editor takes focus.");
            });
            IdleSynchronizer.Wait();

            tableView = table;
            items = source;
            focusSink = sink;
        }

        private static TextBox GetEditorTextBox(TableView tableView, object item)
        {
            var editors = FindVisualChildrenByType<TextBox>(GetRowForItem(tableView, item));
            Verify.AreEqual(1, editors.Count, "The edited row must host exactly one editor TextBox.");
            return editors[0];
        }

        // Loads the table after a focusable button, which tests use to move focus off the editor.
        private Button LoadWithFocusSink(TableView tableView)
        {
            var sink = new Button { Content = "Sink" };
            var host = new StackPanel();
            host.Children.Add(sink);
            host.Children.Add(tableView);
            LoadContent(host);
            return sink;
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a rollback posted from a layout pass does not overwrite a value the app wrote before it ran, when the column's value cannot be snapshotted.")]
        public void VerifyPostedRollbackDoesNotOverwriteNewerAppWrite()
        {
            TableView tableView = null;
            List<EditablePerson> items = null;
            Button focusSink = null;
            int appWrites = 0;

            RunOnUIThread.Execute(() =>
            {
                var names = new string[200];
                names[0] = "Asha";
                for (int i = 1; i < names.Length; i++)
                {
                    names[i] = "Person " + i;
                }
                items = MakeEditableItems(names);
                items[0].RejectPrefix = InvalidPrefix;

                // An explicit binding Source leaves the control no editing path, so it cannot compare
                // the item's value at rollback time - the same blind spot as an enum or decimal path.
                tableView = CreateTableViewShell(items, 500, 300);
                tableView.Columns.Add(new TableViewTextColumn
                {
                    Header = "Name",
                    Binding = new Binding { Path = new PropertyPath("Name"), Source = items[0], Mode = BindingMode.OneWay },
                });
                tableView.IsReadOnly = false;

                // A forced close from layout delivers CellEditEnding on the dispatcher ahead of the
                // posted rollback, so this is an app write landing between the two.
                tableView.CellEditEnding += (s, e) =>
                {
                    if (e.EditAction == TableViewEditAction.Cancel && appWrites == 0)
                    {
                        appWrites++;
                        items[0].Name = "Rewritten";
                    }
                };

                focusSink = LoadWithFocusSink(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                CaptureSetValue(GetValueProvider(tableView, items[0], columnIndex: 0), InvalidPrefix + "Nope");
                Verify.IsTrue(tableView.IsEditing, "Precondition: an edit is open.");
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var editor = GetEditorTextBox(tableView, items[0]);
                editor.Text = InvalidPrefix + "NopeX";
                focusSink.Focus(FocusState.Programmatic);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(tableView.IsEditing, "Precondition: the rejected focus-loss commit keeps the edit open.");
                var editor = GetEditorTextBox(tableView, items[0]);
                editor.Text = InvalidPrefix + "NopeY";
            });

            // Recycling row 0 inside measure transfers the invalid value and posts its rollback.
            ScrollBodyTo(tableView, ScrollAxis.Vertical, 3000);
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(tableView.IsEditing, "Recycling the edited row must close the edit.");
                Verify.AreEqual(1, appWrites, "Precondition: the app wrote while the rollback was pending.");
                Verify.AreEqual("Rewritten", items[0].Name, "A posted rollback must not overwrite a newer app write.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the text column's editor TextBox takes its UIA name from the column header text.")]
        public void VerifyTextColumnEditorNameComesFromHeader()
        {
            TableView tableView = null;
            List<EditablePerson> items = null;

            RunOnUIThread.Execute(() =>
            {
                items = MakeEditableItems();
                items[0].RejectPrefix = InvalidPrefix;

                tableView = CreateEditableTable(items);
                tableView.IsReadOnly = false;
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                // A rejected value holds the edit open, so the editor stays in the tree.
                CaptureSetValue(GetValueProvider(tableView, items[0], columnIndex: 0), InvalidPrefix + "Nope");
                Verify.IsTrue(tableView.IsEditing, "Precondition: an edit is open.");
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var editor = GetEditorTextBox(tableView, items[0]);
                Verify.AreEqual("Name", AutomationProperties.GetName(editor), "The editor's UIA name must be the column header text.");
            });

            RunOnUIThread.Execute(() => tableView.CancelEdit());
            IdleSynchronizer.Wait();
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the text column's editor TextBox is named from a templated object header's rendered text.")]
        public void VerifyTextColumnEditorNameComesFromTemplatedObjectHeader()
        {
            TableView tableView = null;
            List<EditablePerson> items = null;

            RunOnUIThread.Execute(() =>
            {
                items = MakeEditableItems();
                items[0].RejectPrefix = InvalidPrefix;

                tableView = CreateTableViewShell(items, 500, 300);
                tableView.Columns.Add(new TableViewTextColumn
                {
                    Header = new TitledColumnHeader { Title = "Full name" },
                    HeaderTemplate = (DataTemplate)XamlReader.Load(
                        @"<DataTemplate xmlns=""http://schemas.microsoft.com/winfx/2006/xaml/presentation"">
                              <TextBlock Text=""{Binding Title}"" />
                          </DataTemplate>"),
                    Binding = new Binding { Path = new PropertyPath("Name"), Mode = BindingMode.OneWay },
                });
                tableView.IsReadOnly = false;
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                CaptureSetValue(GetValueProvider(tableView, items[0], columnIndex: 0), InvalidPrefix + "Nope");
                Verify.IsTrue(tableView.IsEditing, "Precondition: an edit is open.");
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var editor = GetEditorTextBox(tableView, items[0]);
                Verify.AreEqual("Full name", AutomationProperties.GetName(editor),
                    "An object header has no string form; the editor must take the name its rendered header exposes.");
                Verify.AreEqual("Full name", FrameworkElementAutomationPeer.CreatePeerForElement(editor).GetName(),
                    "The editor's peer must report the same name.");
            });

            RunOnUIThread.Execute(() => tableView.CancelEdit());
            IdleSynchronizer.Wait();
        }

        [TestMethod]
        [TestProperty("Description", "Verifies FontWeight set on the TableView reaches the text column's editor TextBox.")]
        public void VerifyTableViewFontWeightReachesTextEditor()
        {
            TableView tableView = null;
            List<EditablePerson> items = null;

            RunOnUIThread.Execute(() =>
            {
                items = MakeEditableItems();
                items[0].RejectPrefix = InvalidPrefix;

                tableView = CreateEditableTable(items);
                tableView.IsReadOnly = false;
                tableView.FontWeight = Microsoft.UI.Text.FontWeights.Bold;
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                CaptureSetValue(GetValueProvider(tableView, items[0], columnIndex: 0), InvalidPrefix + "Nope");
                Verify.IsTrue(tableView.IsEditing, "Precondition: an edit is open.");
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var editor = GetEditorTextBox(tableView, items[0]);
                Verify.AreEqual(Microsoft.UI.Text.FontWeights.Bold.Weight, editor.FontWeight.Weight,
                    "The editor must not set a local FontWeight that blocks the TableView's value.");
            });

            RunOnUIThread.Execute(() => tableView.CancelEdit());
            IdleSynchronizer.Wait();
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a cell blocked by validation recovers: a subsequent acceptable value commits and closes the edit.")]
        public void VerifyClearingValidationErrorAllowsTheCommit()
        {
            TableView tableView = null;
            List<EditablePerson> items = null;
            var actions = new List<TableViewEditAction>();

            RunOnUIThread.Execute(() =>
            {
                items = MakeEditableItems();
                foreach (var item in items)
                {
                    item.RejectPrefix = InvalidPrefix;
                }

                tableView = CreateEditableTable(items);
                tableView.IsReadOnly = false;
                tableView.CellEditEnding += (s, e) => actions.Add(e.EditAction);
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                CaptureSetValue(GetValueProvider(tableView, items[0], columnIndex: 0), InvalidPrefix + "Nope");
                Verify.IsTrue(tableView.IsEditing, "Precondition: the cell is blocked and the edit is open.");
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var error = CaptureSetValue(GetValueProvider(tableView, items[0], columnIndex: 0), "Asha Kapoor");
                Verify.IsTrue(error == null, $"A value the validator accepts must commit. Instead: {error?.Message}");
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Asha Kapoor", items[0].Name, "The accepted value must reach the item.");
                Verify.IsFalse(tableView.IsEditing, "A validation failure must not be terminal - the cell recovers once the value is acceptable.");
                Verify.IsTrue(actions.Count > 0, "CellEditEnding must have been raised.");
                Verify.AreEqual(TableViewEditAction.Commit, actions[actions.Count - 1], "The final close must be reported as a commit.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies CancelEdit closes a validation-blocked edit, reporting the Cancel action and preserving the pre-edit value.")]
        public void VerifyCancelEditClosesAValidationBlockedEditWithCancelAction()
        {
            TableView tableView = null;
            List<EditablePerson> items = null;
            var actions = new List<TableViewEditAction>();

            RunOnUIThread.Execute(() =>
            {
                items = MakeEditableItems();
                foreach (var item in items)
                {
                    item.RejectPrefix = InvalidPrefix;
                }

                tableView = CreateEditableTable(items);
                tableView.IsReadOnly = false;
                tableView.CellEditEnding += (s, e) => actions.Add(e.EditAction);
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                CaptureSetValue(GetValueProvider(tableView, items[0], columnIndex: 0), InvalidPrefix + "Nope");
                Verify.IsTrue(tableView.IsEditing, "Precondition: the edit is held open by the validator.");
                actions.Clear();

                Verify.IsTrue(tableView.CancelEdit(), "CancelEdit must close an open edit and report that it closed.");
                Verify.IsFalse(tableView.IsEditing, "The blocked edit must be gone.");

                Verify.AreEqual(1, actions.Count, "The cancel must raise CellEditEnding exactly once.");
                Verify.AreEqual(TableViewEditAction.Cancel, actions[0], "A cancel must be reported as TableViewEditAction.Cancel.");
                Verify.AreEqual("Asha", items[0].Name, "Discarding the edit must leave the pre-edit value on the item.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies replacing ItemsSource while an edit is open closes the edit and leaves the control usable.")]
        public void VerifyItemsSourceResetWhileEditingClosesEditSafely()
        {
            TableView tableView = null;
            List<EditablePerson> items = null;
            List<EditablePerson> replacement = null;

            RunOnUIThread.Execute(() =>
            {
                items = MakeEditableItems();
                foreach (var item in items)
                {
                    item.RejectPrefix = InvalidPrefix;
                }

                tableView = CreateEditableTable(items);
                tableView.IsReadOnly = false;
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                CaptureSetValue(GetValueProvider(tableView, items[0], columnIndex: 0), InvalidPrefix + "Nope");
                Verify.IsTrue(tableView.IsEditing, "Precondition: an edit is open over the first row.");

                replacement = MakeEditableItems("Nadia", "Omar", "Priya");
                tableView.ItemsSource = replacement;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                // The row the editor sat over no longer exists. Leaving IsEditing true would wedge the
                // control: every later edit is rejected as reentrant, and a recycled row keeps a live
                // editor over unrelated data.
                Verify.IsFalse(tableView.IsEditing, "Replacing the source must close any edit that was open over the old items.");

                var rows = GetRealizedRows(tableView);
                Verify.IsTrue(rows.Count > 0, "The replacement source must render.");

                // The real proof the control is not wedged: it can still edit.
                var error = CaptureSetValue(GetValueProvider(tableView, replacement[0], columnIndex: 0), "Nadia Okoye");
                Verify.IsTrue(error == null, $"Editing must still work after a reset during an edit. Instead: {error?.Message}");
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Nadia Okoye", replacement[0].Name, "The post-reset edit must commit normally.");
                Verify.AreEqual("Asha", items[0].Name, "The abandoned edit must not have written to the discarded item.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies removing the edited item from the source force-closes the edit as a Cancel and writes nothing to the removed item.")]
        public void VerifyForcedCloseCancelsWhenEditedItemIsRemoved()
        {
            var items = new ObservableCollection<EditablePerson>(MakeEditableItems());
            var tableView = LoadEditableTable(items);
            var edited = items[0];
            var actions = OpenEditHoldingValidValue(tableView, edited, "Zed");

            RunOnUIThread.Execute(() => items.Remove(edited));
            IdleSynchronizer.Wait();

            VerifyForcedClose(tableView, actions, TableViewEditAction.Cancel, edited, "Asha", "a removed item must not receive the pending value");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a cell-content change while an edit is open keeps the edit open and regenerates the cells once it closes.")]
        public void VerifyCellContentChangeWaitsForOpenEdit()
        {
            var items = MakeEditableItems();
            var tableView = LoadEditableTable(items);
            var actions = OpenEditHoldingValidValue(tableView, items[0], "Zed");

            RunOnUIThread.Execute(() =>
                ((TableViewTextColumn)tableView.Columns[1]).Binding = new Binding { Path = new PropertyPath("Name"), Mode = BindingMode.OneWay });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(tableView.IsEditing, "A cell-content change must not close the open edit.");
                Verify.AreEqual(0, actions.Count, "A cell-content change must not raise CellEditEnding.");
                Verify.AreEqual("Designer", GetCellText(tableView, 0, 1), "The regeneration must wait for the edit to close.");
                Verify.IsTrue(tableView.CommitEdit(), "The held edit must commit.");
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Zed", items[0].Name, "The commit must write the pending value.");
                Verify.AreEqual("Zed", GetCellText(tableView, 0, 1), "Once the edit closes, the changed column must regenerate.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a cell-content change held by an open edit applies once a forced close ends the edit.")]
        public void VerifyCellContentChangeAppliesAfterForcedClose()
        {
            var items = new ObservableCollection<EditablePerson>(MakeEditableItems());
            var tableView = LoadEditableTable(items);
            var edited = items[0];
            var actions = OpenEditHoldingValidValue(tableView, edited, "Zed");

            RunOnUIThread.Execute(() =>
                ((TableViewTextColumn)tableView.Columns[1]).Binding = new Binding { Path = new PropertyPath("Name"), Mode = BindingMode.OneWay });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(tableView.IsEditing, "Precondition: the change is held by the open edit.");
                Verify.AreEqual("Engineer", GetCellText(tableView, 1, 1), "Precondition: the regeneration waits for the edit to close.");
                items.Remove(edited);
            });
            IdleSynchronizer.Wait();

            VerifyForcedClose(tableView, actions, TableViewEditAction.Cancel, edited, "Asha", "a removed item must not receive the pending value");
            RunOnUIThread.Execute(() =>
                Verify.AreEqual("Diego", GetCellText(tableView, 0, 1), "Once the forced close ends the edit, the held change must apply."));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies changing the Binding of the column being edited ends the edit, as a rebuild of its row does, and regenerates its cells.")]
        public void VerifyBindingChangeOfEditedColumnEndsEdit()
        {
            VerifyContentChangeOfEditedColumnEndsEdit(
                column => column.Binding = new Binding { Path = new PropertyPath("Role"), Mode = BindingMode.OneWay },
                "Designer");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies changing the CellEditingTemplate of the column being edited ends the edit, as a rebuild of its row does.")]
        public void VerifyCellEditingTemplateChangeOfEditedColumnEndsEdit()
        {
            VerifyContentChangeOfEditedColumnEndsEdit(column => column.CellEditingTemplate = MakeCustomEditorTemplate(), null);
        }

        // The open editor was generated from the edited column's previous content, so it cannot wait.
        private void VerifyContentChangeOfEditedColumnEndsEdit(Action<TableViewTextColumn> change, string expectedCellText)
        {
            var items = MakeEditableItems();
            var tableView = LoadEditableTable(items);
            var actions = OpenEditHoldingValidValue(tableView, items[0], "Zed");

            RunOnUIThread.Execute(() =>
            {
                change((TableViewTextColumn)tableView.Columns[0]);
                Verify.IsFalse(tableView.IsEditing, "A change to the edited column must end the edit at once.");
                Verify.AreEqual("Zed", items[0].Name, "The close must commit the pending value through the open editor.");
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(1, actions.Count, "The close must raise CellEditEnding exactly once.");
                Verify.AreEqual(TableViewEditAction.Commit, actions[0], "A valid pending value must be committed.");
                Verify.AreEqual("Zed", items[0].Name, "The committed value must stay on the item.");
                Verify.AreEqual("Designer", items[0].Role, "The close must not write the column's new property.");
                Verify.AreEqual(expectedCellText ?? "Zed", GetCellText(tableView, 0, 0), "The edited column must show its regenerated content.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies an edit opened right after a Binding change, before its posted regeneration runs, stays open with the new editor.")]
        public void VerifyBindingChangeThenBeginEditKeepsEdit()
        {
            var items = MakeEditableItems();
            var tableView = LoadEditableTable(items);
            var actions = new List<TableViewEditAction>();
            bool veto = true;

            RunOnUIThread.Execute(() =>
            {
                tableView.CellEditEnding += (s, e) =>
                {
                    actions.Add(e.EditAction);
                    e.Cancel = veto;
                };
                ((TableViewTextColumn)tableView.Columns[0]).Binding = new Binding { Path = new PropertyPath("Role"), Mode = BindingMode.OneWay };
                CaptureSetValue(GetValueProvider(tableView, items[0], columnIndex: 0), "Lead");
                veto = false;
                Verify.IsTrue(tableView.IsEditing, "Precondition: the vetoed commit keeps the edit open.");
                actions.Clear();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(tableView.IsEditing, "The posted regeneration must not close an edit opened after the change.");
                Verify.AreEqual(0, actions.Count, "No CellEditEnding may be raised.");
                Verify.AreEqual("Diego", GetCellText(tableView, 1, 0), "The regeneration must wait for the edit to close.");
                Verify.IsTrue(tableView.CommitEdit(), "The edit must commit.");
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Lead", items[0].Role, "The editor must write through the new Binding.");
                Verify.AreEqual("Asha", items[0].Name, "The previous Binding's property must be untouched.");
                Verify.AreEqual("Engineer", GetCellText(tableView, 1, 0), "Once the edit closes, the column must regenerate.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies an edit opened after a held change is released, but before the release runs, ends on a newer change and every row shows the newest content.")]
        public void VerifyNewerChangeOfColumnEditedBeforeHeldReleaseApplies()
        {
            var items = MakeEditableItems();
            var tableView = LoadEditableTable(items);
            var actions = new List<TableViewEditAction>();
            bool veto = true;
            TableViewTextColumn role = null;

            RunOnUIThread.Execute(() =>
            {
                role = (TableViewTextColumn)tableView.Columns[1];
                tableView.CellEditEnding += (s, e) =>
                {
                    actions.Add(e.EditAction);
                    e.Cancel = veto;
                };
                CaptureSetValue(GetValueProvider(tableView, items[0], columnIndex: 0), "Zed");
                Verify.IsTrue(tableView.IsEditing, "Precondition: the Name edit stays open.");
                role.Binding = new Binding { Path = new PropertyPath("Name"), Mode = BindingMode.OneWay };
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Engineer", GetCellText(tableView, 1, 1), "Precondition: the change waits for the Name edit.");
                veto = false;
                Verify.IsTrue(tableView.CommitEdit(), "Precondition: the Name edit commits, releasing the held change.");

                // Opened from the held Binding before the release runs, then changed again.
                veto = true;
                CaptureSetValue(GetValueProvider(tableView, items[1], columnIndex: 1), "Ops");
                Verify.IsTrue(tableView.IsEditing, "Precondition: the Role column edit stays open.");
                veto = false;
                actions.Clear();

                role.Binding = new Binding { Path = new PropertyPath("Role"), Mode = BindingMode.OneWay, Converter = new GroupKeyBracketConverter() };
                Verify.IsFalse(tableView.IsEditing, "A change to the edited column must end its edit at once.");
                Verify.AreEqual("Ops", items[1].Name, "The close must commit through the Binding the editor was created from.");
                Verify.AreEqual("Engineer", items[1].Role, "The close must not write the new Binding's property.");
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(1, actions.Count, "The close must raise CellEditEnding exactly once.");
                Verify.AreEqual(TableViewEditAction.Commit, actions[0], "A valid pending value must be committed.");
                Verify.AreEqual("Zed", items[0].Name, "The first edit's commit must stay on the item.");
                Verify.AreEqual("[Designer]", GetCellText(tableView, 0, 1), "The newer change must apply, not the released older one.");
                Verify.AreEqual("[Engineer]", GetCellText(tableView, 1, 1), "The newer change must apply to the edited row too.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a Binding change of the edited column made after its editor is generated abandons the opening edit and writes nothing.")]
        public void VerifyBindingChangeWhileEditorOpensAbandonsEdit()
        {
            var items = MakeEditableItems();
            var tableView = LoadEditableTable(items);
            int beginnings = 0, endings = 0;
            bool armed = false, changed = false;
            TableViewTextColumn name = null;
            Action change = () =>
            {
                if (armed && !changed)
                {
                    changed = true;
                    name.Binding = new Binding { Path = new PropertyPath("Role"), Mode = BindingMode.OneWay };
                }
            };

            RunOnUIThread.Execute(() =>
            {
                name = (TableViewTextColumn)tableView.Columns[0];
                // The editor's binding copies the converter, so it runs while the editor is generated.
                name.Binding = new Binding { Path = new PropertyPath("Name"), Mode = BindingMode.OneWay, Converter = new CallbackConverter(change) };
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Asha", GetCellText(tableView, 0, 0), "Precondition: the column shows Name.");
                tableView.BeginningEdit += (s, e) => { beginnings++; armed = true; };
                tableView.CellEditEnding += (s, e) => endings++;
                tableView.GettingFocus += (s, e) => { if (e.NewFocusedElement is TextBox) { change(); } };

                var error = CaptureSetValue(GetValueProvider(tableView, items[0], columnIndex: 0), "Zed");
                Verify.IsTrue(changed, "Precondition: the Binding changed after BeginningEdit, while the editor was opening.");
                Verify.IsNotNull(error, "The abandoned edit must not accept the value.");
                Verify.IsFalse(tableView.IsEditing, "The opening edit must be abandoned.");
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(tableView.IsEditing, "The edit must stay abandoned.");
                Verify.AreEqual(1, beginnings, "BeginningEdit is raised once for the abandoned open.");
                Verify.AreEqual(0, endings, "An edit that never opened raises no CellEditEnding.");
                Verify.AreEqual(0, FindVisualChildrenByType<TextBox>(GetRowForItem(tableView, items[0])).Count(), "The display cell must return.");
                Verify.AreEqual("Designer", GetCellText(tableView, 0, 0), "The cell must show the new Binding's value.");
                Verify.AreEqual("Asha", items[0].Name, "The old Binding's property must not be written.");
                Verify.AreEqual("Designer", items[0].Role, "The new Binding's property must not be written.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a Binding set by a source PropertyChanged handler during the close a Binding change forces is kept over the older outer request.")]
        public void VerifyBindingSetDuringForcedCloseWins()
        {
            var items = MakeEditableItems();
            var tableView = LoadEditableTable(items);
            var actions = OpenEditHoldingValidValue(tableView, items[0], "Zed");
            Binding newer = null;

            RunOnUIThread.Execute(() =>
            {
                var name = (TableViewTextColumn)tableView.Columns[0];
                newer = new Binding { Path = new PropertyPath("Role"), Mode = BindingMode.OneWay };
                items[0].PropertyChanged += (s, e) =>
                {
                    if (e.PropertyName == nameof(EditablePerson.Name) && name.Binding != newer)
                    {
                        name.Binding = newer;
                    }
                };

                name.Binding = new Binding { Path = new PropertyPath("Name"), Mode = BindingMode.OneWay, Converter = new GroupKeyBracketConverter() };
                Verify.IsFalse(tableView.IsEditing, "A change to the edited column must end the edit at once.");
                Verify.AreEqual("Zed", items[0].Name, "Precondition: the close committed the pending value.");
                Verify.IsTrue(ReferenceEquals(newer, name.Binding), "The Binding set during the close is newer and must be kept.");
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(1, actions.Count, "The close must raise CellEditEnding exactly once.");
                Verify.AreEqual(TableViewEditAction.Commit, actions[0], "A valid pending value must be committed.");
                Verify.AreEqual("Designer", GetCellText(tableView, 0, 0), "The cells must show the newest Binding.");
                Verify.AreEqual("Engineer", GetCellText(tableView, 1, 0), "Every realized row must show the newest Binding.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a Binding set by ConvertBack during the close a Binding change forces does not close the edit again, and the edit is validated against the property it writes.")]
        public void VerifyBindingSetByConvertBackDuringForcedCloseDoesNotRecurse()
        {
            var items = MakeEditableItems();
            var tableView = LoadEditableTable(items);
            TableViewTextColumn name = null;
            Binding newer = null;
            bool armed = false;
            int convertBacks = 0;

            RunOnUIThread.Execute(() =>
            {
                name = (TableViewTextColumn)tableView.Columns[0];
                name.Binding = new Binding
                {
                    Path = new PropertyPath("Name"),
                    Mode = BindingMode.OneWay,
                    Converter = new CallbackConverter(() => { }, () =>
                    {
                        // Without the guard every set starts another close, which calls ConvertBack again.
                        if (armed && tableView.IsEditing)
                        {
                            convertBacks++;
                            newer = new Binding { Path = new PropertyPath("Role"), Mode = BindingMode.OneWay };
                            name.Binding = newer;
                        }
                    }),
                };
            });
            IdleSynchronizer.Wait();
            var actions = OpenEditHoldingValidValue(tableView, items[0], "Zed");

            RunOnUIThread.Execute(() =>
            {
                // Only the edited Name property is rejected, so validating Role would wrongly commit.
                items[0].RejectPrefix = "Z";
                armed = true;
                name.Binding = new Binding { Path = new PropertyPath("Name"), Mode = BindingMode.OneWay, Converter = new GroupKeyBracketConverter() };
                Verify.IsFalse(tableView.IsEditing, "A change to the edited column must end the edit at once.");
                Verify.AreEqual(1, convertBacks, "The close must transfer the value once.");
                Verify.IsTrue(ReferenceEquals(newer, name.Binding), "The Binding set during the close must be kept.");
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(1, actions.Count, "The close must raise CellEditEnding exactly once.");
                Verify.AreEqual(TableViewEditAction.Cancel, actions[0], "The edit must be validated against the Name property it writes.");
                Verify.AreEqual("Asha", items[0].Name, "The rejected value must be rolled back.");
                Verify.AreEqual("Designer", GetCellText(tableView, 0, 0), "The cells must show the Binding set during the close.");
                Verify.AreEqual("Engineer", GetCellText(tableView, 1, 0), "Every realized row must show the Binding set during the close.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a Binding change made by a CellEditEnding handler during CancelEdit lets the cancel finish, writes nothing, and applies the Binding afterwards.")]
        public void VerifyBindingSetByCellEditEndingDuringCancelKeepsCancel()
        {
            VerifyColumnChangeByCellEditEndingKeepsAction(TableViewEditAction.Cancel, changeTemplate: false);
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a CellEditingTemplate change made by a CellEditEnding handler during CancelEdit lets the cancel finish and writes nothing.")]
        public void VerifyEditingTemplateSetByCellEditEndingDuringCancelKeepsCancel()
        {
            VerifyColumnChangeByCellEditEndingKeepsAction(TableViewEditAction.Cancel, changeTemplate: true);
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a Binding change made by a CellEditEnding handler during CommitEdit lets the commit finish once and applies the Binding afterwards.")]
        public void VerifyBindingSetByCellEditEndingDuringCommitCommitsOnce()
        {
            VerifyColumnChangeByCellEditEndingKeepsAction(TableViewEditAction.Commit, changeTemplate: false);
        }

        private void VerifyColumnChangeByCellEditEndingKeepsAction(TableViewEditAction action, bool changeTemplate)
        {
            var items = MakeEditableItems();
            var tableView = LoadEditableTable(items);
            var actions = OpenEditHoldingValidValue(tableView, items[0], "Zed");
            DataTemplate editor = null;

            RunOnUIThread.Execute(() =>
            {
                var name = (TableViewTextColumn)tableView.Columns[0];
                editor = MakeCustomEditorTemplate();
                tableView.CellEditEnding += (s, e) =>
                {
                    if (changeTemplate) { name.CellEditingTemplate = editor; }
                    else { name.Binding = new Binding { Path = new PropertyPath("Role"), Mode = BindingMode.OneWay }; }
                    Verify.IsTrue(tableView.IsEditing, "The change must not close the edit under the handler.");
                };

                Verify.IsTrue(action == TableViewEditAction.Commit ? tableView.CommitEdit() : tableView.CancelEdit(), "The edit must close with its own action.");
                Verify.IsFalse(tableView.IsEditing, "The edit must close.");
                Verify.AreEqual(action == TableViewEditAction.Commit ? "Zed" : "Asha", items[0].Name, "Only a commit may write the pending value.");
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(1, actions.Count, "The close must raise CellEditEnding exactly once.");
                Verify.AreEqual(action, actions[0], "The close must keep its action.");
                Verify.IsFalse(tableView.IsEditing, "No edit may be left open.");
                if (changeTemplate)
                {
                    Verify.IsTrue(ReferenceEquals(editor, tableView.Columns[0].CellEditingTemplate), "The new template must be kept.");
                    Verify.AreEqual(0, FindVisualChildrenByType<ToggleSwitch>(GetProjectedRow(tableView, 0)).Count(), "The display cell must return.");
                    Verify.AreEqual("Asha", GetCellText(tableView, 0, 0), "The display cell must show the item.");
                }
                else
                {
                    Verify.AreEqual("Designer", GetCellText(tableView, 0, 0), "The cells must show the new Binding.");
                    Verify.AreEqual("Engineer", GetCellText(tableView, 1, 0), "Every realized row must show the new Binding.");
                }
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies reassigning a column whose Binding change is held does not end an edit of that column opened after the change.")]
        public void VerifyColumnReassignKeepsEditOpenedAfterHeldChange()
        {
            var items = MakeEditableItems();
            var tableView = LoadEditableTable(items);
            var actions = OpenEditHoldingValidValue(tableView, items[0], "Zed");
            TableViewTextColumn role = null;
            bool veto = false;

            RunOnUIThread.Execute(() =>
            {
                role = (TableViewTextColumn)tableView.Columns[1];
                tableView.CellEditEnding += (s, e) => e.Cancel = e.Cancel || veto;
                role.Binding = new Binding { Path = new PropertyPath("Name"), Mode = BindingMode.OneWay, Converter = new GroupKeyBracketConverter() };
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Engineer", GetCellText(tableView, 1, 1), "Precondition: the change waits for the Name edit.");
                Verify.IsTrue(tableView.CommitEdit(), "Precondition: the Name edit commits.");
                actions.Clear();

                // Opened from the new Binding; the vetoed commit keeps it open.
                veto = true;
                CaptureSetValue(GetValueProvider(tableView, items[1], columnIndex: 1), "Ops");
                Verify.IsTrue(tableView.IsEditing, "Precondition: the Role column edit stays open.");
                actions.Clear();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Designer", GetCellText(tableView, 0, 1), "Precondition: the change still waits for the Role column edit.");
                tableView.Columns[1] = role;
                Verify.IsTrue(tableView.IsEditing, "Reassigning the column must not end an edit opened after its change.");
                Verify.AreEqual(0, actions.Count, "Reassigning the column must not raise CellEditEnding.");
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(tableView.IsEditing, "The edit must stay open after the reassignment settles.");
                Verify.AreEqual(0, actions.Count, "No CellEditEnding may be raised.");
                Verify.AreEqual("Diego", items[1].Name, "Nothing may be committed.");
                veto = false;
                Verify.IsTrue(tableView.CancelEdit(), "The edit must stay cancelable.");
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(tableView.IsEditing, "The edit must close.");
                Verify.AreEqual("Diego", items[1].Name, "The cancel must write nothing.");
                Verify.AreEqual("[Zed]", GetCellText(tableView, 0, 1), "Once the edit closes, the held change must apply.");
                Verify.AreEqual("[Diego]", GetCellText(tableView, 1, 1), "The held change must apply to the edited row too.");
            });
        }

        private sealed class CallbackConverter : IValueConverter
        {
            private readonly Action m_onConvert;
            private readonly Action m_onConvertBack;

            public CallbackConverter(Action onConvert, Action onConvertBack = null)
            {
                m_onConvert = onConvert;
                m_onConvertBack = onConvertBack;
            }

            public object Convert(object value, Type targetType, object parameter, string language)
            {
                m_onConvert();
                return value;
            }

            public object ConvertBack(object value, Type targetType, object parameter, string language)
            {
                m_onConvertBack?.Invoke();
                return value;
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies filtering the edited item out of the projection force-closes the edit as a Cancel and writes nothing to it.")]
        public void VerifyForcedCloseCancelsWhenEditedItemIsFilteredOut()
        {
            var items = MakeEditableItems();
            var source = SourceFrom(items);
            var tableView = LoadEditableTable(source);
            var edited = items[0];
            var actions = OpenEditHoldingValidValue(tableView, edited, "Zed");

            RunOnUIThread.Execute(() => source.Filter(new TableViewPredicate(o => ((EditablePerson)o).Name != "Asha")));
            IdleSynchronizer.Wait();

            VerifyForcedClose(tableView, actions, TableViewEditAction.Cancel, edited, "Asha", "a filtered-out item must not receive the pending value");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies replacing ItemsSource force-closes a valid pending edit as a Cancel and writes nothing to the old item.")]
        public void VerifyForcedCloseCancelsWhenItemsSourceIsReplaced()
        {
            var items = MakeEditableItems();
            var tableView = LoadEditableTable(items);
            var edited = items[0];
            var actions = OpenEditHoldingValidValue(tableView, edited, "Zed");

            RunOnUIThread.Execute(() => tableView.ItemsSource = MakeEditableItems("Nadia", "Omar", "Priya"));
            IdleSynchronizer.Wait();

            VerifyForcedClose(tableView, actions, TableViewEditAction.Cancel, edited, "Asha", "an item from the replaced source must not receive the pending value");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a forced close that keeps the edited item (an app sort on the source) still commits a valid pending value.")]
        public void VerifyForcedCloseCommitsValidValueWhenItemStillPresent()
        {
            var items = MakeEditableItems();
            var source = SourceFrom(items);
            var tableView = LoadEditableTable(source);
            var edited = items[0];
            var actions = OpenEditHoldingValidValue(tableView, edited, "Zed");

            RunOnUIThread.Execute(() => source.Sort("Name", SortDirection.Descending));
            IdleSynchronizer.Wait();

            VerifyForcedClose(tableView, actions, TableViewEditAction.Commit, edited, "Zed", "an item still in the source must receive the valid pending value");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a forced close that leaves the edited item only under a collapsed parent (an app ParentBy) still commits a valid pending value.")]
        public void VerifyForcedCloseCommitsWhenEditedItemIsOnlyCollapsed()
        {
            var items = MakeEditableItems();
            var source = SourceFrom(items);
            var tableView = LoadEditableTable(source);
            var parent = items[0];
            var edited = items[1];
            var actions = OpenEditHoldingValidValue(tableView, edited, "Zed");

            // Nodes start collapsed, so the edited child leaves the visible rows but stays in the tree.
            RunOnUIThread.Execute(() => source.ParentBy(
                new TableViewKeySelector(o => o),
                new TableViewKeySelector(o => ReferenceEquals(o, edited) ? parent : null)));
            IdleSynchronizer.Wait();

            VerifyForcedClose(tableView, actions, TableViewEditAction.Commit, edited, "Zed", "an item only hidden under a collapsed parent must receive the valid pending value");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies removing the edited item from a grouped source force-closes the edit as a Cancel and writes nothing to the removed item.")]
        public void VerifyForcedCloseCancelsWhenEditedItemIsRemovedWhileGrouped()
        {
            var items = new ObservableCollection<EditablePerson>(MakeEditableItems("Asha", "Diego", "Mei", "Ravi"));
            var source = GroupByRole(items);
            var tableView = LoadEditableTable(source);
            var edited = items[0];
            var actions = OpenEditHoldingValidValue(tableView, edited, "Zed");

            RunOnUIThread.Execute(() => items.Remove(edited));
            IdleSynchronizer.Wait();

            VerifyForcedClose(tableView, actions, TableViewEditAction.Cancel, edited, "Asha", "a removed item must not receive the pending value");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies filtering the edited item out of a grouped projection force-closes the edit as a Cancel and writes nothing to it.")]
        public void VerifyForcedCloseCancelsWhenEditedItemIsFilteredOutWhileGrouped()
        {
            var items = MakeEditableItems("Asha", "Diego", "Mei", "Ravi");
            var source = GroupByRole(items);
            var tableView = LoadEditableTable(source);
            var edited = items[0];
            var actions = OpenEditHoldingValidValue(tableView, edited, "Zed");

            RunOnUIThread.Execute(() => source.Filter(new TableViewPredicate(o => ((EditablePerson)o).Name != "Asha")));
            IdleSynchronizer.Wait();

            VerifyForcedClose(tableView, actions, TableViewEditAction.Cancel, edited, "Asha", "a filtered-out item must not receive the pending value");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies clearing the parent relation while editing an item that stays in the flat projection still commits a valid pending value.")]
        public void VerifyForcedCloseCommitsWhenClearParentByKeepsEditedItem()
        {
            var items = MakeEditableItems();
            var parent = items[0];
            var child = items[1];
            var source = SourceFrom(items);
            RunOnUIThread.Execute(() => source.ParentBy(
                new TableViewKeySelector(o => o),
                new TableViewKeySelector(o => ReferenceEquals(o, child) ? parent : null)));
            var tableView = LoadEditableTable(source);
            var actions = OpenEditHoldingValidValue(tableView, parent, "Zed");

            RunOnUIThread.Execute(() => source.ClearParentBy());
            IdleSynchronizer.Wait();

            VerifyForcedClose(tableView, actions, TableViewEditAction.Commit, parent, "Zed", "an item still in the flat projection must receive the valid pending value");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies filtering an edited child out of a ParentBy projection force-closes the edit as a Cancel and writes nothing to it.")]
        public void VerifyForcedCloseCancelsWhenEditedItemIsFilteredOutUnderParentBy()
        {
            var items = MakeEditableItems();
            var parent = items[0];
            var edited = items[1];
            var source = ParentEditedUnder(items, parent, edited, items[2]);
            var tableView = LoadExpandedTable(source);
            var actions = OpenEditHoldingValidValue(tableView, edited, "Zed");

            RunOnUIThread.Execute(() => source.Filter(new TableViewPredicate(o => ((EditablePerson)o).Name != "Diego")));
            IdleSynchronizer.Wait();

            VerifyForcedClose(tableView, actions, TableViewEditAction.Cancel, edited, "Diego", "a filtered-out child must not receive the pending value");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies removing an edited child from a ParentBy source force-closes the edit as a Cancel and writes nothing to it.")]
        public void VerifyForcedCloseCancelsWhenEditedItemIsRemovedUnderParentBy()
        {
            var items = new ObservableCollection<EditablePerson>(MakeEditableItems());
            var parent = items[0];
            var edited = items[1];
            var source = ParentEditedUnder(items, parent, edited, items[2]);
            var tableView = LoadExpandedTable(source);
            var actions = OpenEditHoldingValidValue(tableView, edited, "Zed");

            RunOnUIThread.Execute(() => items.Remove(edited));
            IdleSynchronizer.Wait();

            VerifyForcedClose(tableView, actions, TableViewEditAction.Cancel, edited, "Diego", "a removed child must not receive the pending value");
        }

        // The sibling keeps the parent's child list non-empty once the edited child leaves it.
        private static TableViewSource ParentEditedUnder(IEnumerable<EditablePerson> items, EditablePerson parent, EditablePerson child, EditablePerson sibling)
        {
            var source = SourceFrom(items);
            RunOnUIThread.Execute(() => source.ParentBy(
                new TableViewKeySelector(o => o),
                new TableViewKeySelector(o => ReferenceEquals(o, child) || ReferenceEquals(o, sibling) ? parent : null)));
            return source;
        }

        // Nodes start collapsed, so expand them to give the child a realized row to edit.
        private TableView LoadExpandedTable(TableViewSource source)
        {
            var tableView = LoadEditableTable(source);
            RunOnUIThread.Execute(() => tableView.ExpandAllRows());
            IdleSynchronizer.Wait();
            return tableView;
        }

        // TableViewSource must be created on the UI thread.
        private static TableViewSource SourceFrom(object items)
        {
            TableViewSource source = null;
            RunOnUIThread.Execute(() => source = TableViewSource.From(items));
            return source;
        }

        private static TableViewSource GroupByRole(IEnumerable<EditablePerson> items)
        {
            var source = SourceFrom(items);
            RunOnUIThread.Execute(() => source.GroupBy(o => ((EditablePerson)o).Role));
            return source;
        }

        private TableView LoadEditableTable(object itemsSource)
        {
            TableView tableView = null;
            RunOnUIThread.Execute(() =>
            {
                tableView = CreateTableView(itemsSource, headers: new[] { "Name", "Role" }, width: 500, height: 300);
                tableView.IsReadOnly = false;
                LoadContent(tableView);
            });
            IdleSynchronizer.Wait();
            return tableView;
        }

        // A vetoed commit keeps the editor open holding a valid value that has not reached the item, so
        // only the forced close decides whether it is written.
        private static List<TableViewEditAction> OpenEditHoldingValidValue(TableView tableView, EditablePerson item, string pendingValue)
        {
            var actions = new List<TableViewEditAction>();
            bool veto = true;
            RunOnUIThread.Execute(() =>
            {
                var originalName = item.Name;
                tableView.CellEditEnding += (s, e) =>
                {
                    actions.Add(e.EditAction);
                    e.Cancel = veto;
                };

                CaptureSetValue(GetValueProvider(tableView, item, columnIndex: 0), pendingValue);
                veto = false;

                Verify.IsTrue(tableView.IsEditing, "Precondition: the vetoed commit keeps the edit open.");
                Verify.AreEqual(originalName, item.Name, "Precondition: the vetoed commit wrote nothing.");
                actions.Clear();
            });
            IdleSynchronizer.Wait();
            return actions;
        }

        private static void VerifyForcedClose(TableView tableView, List<TableViewEditAction> actions, TableViewEditAction expected, EditablePerson item, string expectedName, string reason)
        {
            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(tableView.IsEditing, "The forced close must end the edit.");
                Verify.AreEqual(1, actions.Count, "The forced close must raise CellEditEnding exactly once.");
                Verify.AreEqual(expected, actions[0], "The forced close must report " + expected + ".");
                Verify.AreEqual(expectedName, item.Name, "After a forced close " + reason + ".");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies unloading the TableView while an edit is open tears down cleanly and the control edits again after reload.")]
        public void VerifyUnloadWhileEditingClosesEditSafely()
        {
            TableView tableView = null;
            List<EditablePerson> items = null;

            RunOnUIThread.Execute(() =>
            {
                items = MakeEditableItems();
                foreach (var item in items)
                {
                    item.RejectPrefix = InvalidPrefix;
                }

                tableView = CreateEditableTable(items);
                tableView.IsReadOnly = false;
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                CaptureSetValue(GetValueProvider(tableView, items[0], columnIndex: 0), InvalidPrefix + "Nope");
                Verify.IsTrue(tableView.IsEditing, "Precondition: an edit is open.");

                // Navigating away mid-edit is ordinary user behaviour in a paged app.
                Content = null;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(tableView.IsEditing, "A reloaded TableView must not still report an edit from before the unload.");

                var error = CaptureSetValue(GetValueProvider(tableView, items[1], columnIndex: 0), "Diego Munoz");
                Verify.IsTrue(error == null, $"Editing must work again after an unload during an edit. Instead: {error?.Message}");
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Diego Munoz", items[1].Name, "The post-reload edit must commit normally.");
                Verify.AreEqual("Asha", items[0].Name, "The edit abandoned at unload must not have written anything.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies CommitEdit and CancelEdit called from inside BeginningEdit and CellEditEnding are rejected without corrupting edit state.")]
        public void VerifyReentrantEditCallsAreRejectedAndLeaveStateCoherent()
        {
            TableView tableView = null;
            List<EditablePerson> items = null;

            bool? commitFromBeginning = null;
            bool? cancelFromBeginning = null;
            bool? commitFromEnding = null;
            bool? cancelFromEnding = null;

            RunOnUIThread.Execute(() =>
            {
                items = MakeEditableItems();
                tableView = CreateEditableTable(items);
                tableView.IsReadOnly = false;

                tableView.BeginningEdit += (s, e) =>
                {
                    if (commitFromBeginning.HasValue)
                    {
                        return;
                    }

                    // The IDL says IsEditing is true here so the control can reject reentrant calls.
                    commitFromBeginning = tableView.CommitEdit();
                    cancelFromBeginning = tableView.CancelEdit();
                };

                tableView.CellEditEnding += (s, e) =>
                {
                    if (commitFromEnding.HasValue)
                    {
                        return;
                    }

                    commitFromEnding = tableView.CommitEdit();
                    cancelFromEnding = tableView.CancelEdit();
                };

                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var error = CaptureSetValue(GetValueProvider(tableView, items[0], columnIndex: 0), "Asha Kapoor");
                Verify.IsTrue(error == null, $"Reentrant calls from handlers must not derail the outer edit. Instead: {error?.Message}");
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(commitFromBeginning.HasValue, "BeginningEdit must have run.");
                Verify.IsFalse(commitFromBeginning.Value, "CommitEdit from inside BeginningEdit must be rejected - the edit is still opening.");
                Verify.IsFalse(cancelFromBeginning.Value, "CancelEdit from inside BeginningEdit must be rejected.");

                Verify.IsTrue(commitFromEnding.HasValue, "CellEditEnding must have run.");
                Verify.IsFalse(commitFromEnding.Value, "CommitEdit from inside CellEditEnding must be rejected - the close is already underway.");
                Verify.IsFalse(cancelFromEnding.Value, "CancelEdit from inside CellEditEnding must be rejected.");

                Verify.AreEqual("Asha Kapoor", items[0].Name, "The outer edit must still complete on its own terms.");
                Verify.IsFalse(tableView.IsEditing, "The state machine must be back at rest.");
            });

            // An independent edit afterwards is the real coherence check: a corrupted state machine
            // would reject it as reentrant.
            RunOnUIThread.Execute(() =>
            {
                var error = CaptureSetValue(GetValueProvider(tableView, items[1], columnIndex: 1), "Staff Engineer");
                Verify.IsTrue(error == null, $"A later, independent edit must work. Instead: {error?.Message}");
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Staff Engineer", items[1].Role, "The later edit must commit.");
                Verify.IsFalse(tableView.IsEditing, "And must close.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a BeginEdit whose editor creation throws rolls back: no edit is left open, the display cell and focus are restored, and a later edit works.")]
        public void VerifyBeginEditThatThrowsRollsBackAndAllowsALaterEdit()
        {
            TableView tableView = null;
            List<EditablePerson> items = null;
            var converter = new ArmableThrowingConverter();

            RunOnUIThread.Execute(() =>
            {
                items = MakeEditableItems();
                tableView = CreateTableViewShell(items, 500, 300);
                tableView.IsReadOnly = false;

                // An explicit Source makes the editor's binding evaluate inside the editor factory, so
                // an armed converter throws out of BeginEdit itself rather than into a swallowed refresh.
                tableView.Columns.Add(new TableViewTextColumn
                {
                    Header = "Name",
                    Binding = new Binding { Path = new PropertyPath("Name"), Source = items[0], Converter = converter, Mode = BindingMode.OneWay },
                });
                tableView.Columns.Add(MakeTextColumn("Role"));
                LoadContent(tableView);
            });

            IdleSynchronizer.Wait();

            Grid cell = null;
            UIElement displayContent = null;
            RunOnUIThread.Execute(() =>
            {
                cell = GetRowCell(GetRowForItem(tableView, items[0]), 0);
                displayContent = GetCellContent(cell);
                GetCellPeer(tableView, items[0], columnIndex: 0).SetFocus();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(ReferenceEquals(cell, FocusManager.GetFocusedElement(tableView.XamlRoot)),
                    "Precondition: the cell has focus before the edit is attempted.");

                converter.Armed = true;
                var error = CaptureSetValue(GetValueProvider(tableView, items[0], columnIndex: 0), "Asha Kapoor");
                converter.Armed = false;

                Verify.IsTrue(error != null, "The throwing editor factory must surface as a failed edit.");
                Verify.IsFalse(tableView.IsEditing, "A BeginEdit that threw must not leave an edit open.");
                Verify.IsTrue(ReferenceEquals(displayContent, GetCellContent(cell)), "The cell must show its display content again.");
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(ReferenceEquals(cell, FocusManager.GetFocusedElement(tableView.XamlRoot)),
                    "Focus must be back on the cell after the rollback.");

                var error = CaptureSetValue(GetValueProvider(tableView, items[0], columnIndex: 0), "Asha Kapoor");
                Verify.IsTrue(error == null, $"A later edit on the same cell must start and commit. Instead: {error?.Message}");
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Asha Kapoor", items[0].Name, "The later edit must commit.");
                Verify.IsFalse(tableView.IsEditing, "And must close.");
            });
        }

    }

    internal partial class AuthoredDisplayTextBoxColumn : TableViewTextColumn
    {
        public TextBox Source { get; } = new TextBox { FontSize = 23, Padding = new Thickness(20, 8, 20, 8) };

        protected override FrameworkElement GenerateElementCore(object dataItem)
        {
            var text = new TextBox { IsReadOnly = true };
            BindingOperations.SetBinding(text, TextBox.TextProperty, Binding);
            BindingOperations.SetBinding(text, Control.FontSizeProperty,
                new Binding { Source = Source, Path = new PropertyPath("FontSize"), Mode = BindingMode.OneWay });
            BindingOperations.SetBinding(text, Control.PaddingProperty,
                new Binding { Source = Source, Path = new PropertyPath("Padding"), Mode = BindingMode.OneWay });
            return text;
        }
    }

    internal partial class AuthoredFontTextColumn : TableViewTextColumn
    {
        private readonly string _mode;
        public TextBlock FontSource { get; } = new TextBlock { FontSize = 17 };

        public AuthoredFontTextColumn(string mode) => _mode = mode;

        protected override FrameworkElement GenerateElementCore(object dataItem)
        {
            var text = _mode == "OwnValue" ? new TextBlock() : (TextBlock)base.GenerateElementCore(dataItem);
            if (_mode == "OwnValue")
            {
                BindingOperations.SetBinding(text, TextBlock.TextProperty, Binding);
            }
            if (_mode == "BaseBinding")
            {
                BindingOperations.SetBinding(text, TextBlock.FontSizeProperty,
                    new Binding { Source = FontSource, Path = new PropertyPath("FontSize"), Mode = BindingMode.OneWay });
            }
            else
            {
                text.FontSize = 24;
            }
            return text;
        }
    }

    // Throws from Convert only while armed, so the display cells build normally.
    internal sealed class ArmableThrowingConverter : IValueConverter
    {
        public bool Armed { get; set; }
        public Action BeforeThrow { get; set; }

        public object Convert(object value, Type targetType, object parameter, string language)
        {
            if (Armed)
            {
                BeforeThrow?.Invoke();
                throw new InvalidOperationException("Deliberate editor-binding failure.");
            }
            return value;
        }

        public object ConvertBack(object value, Type targetType, object parameter, string language) => value;
    }

    // FocusManager.TryMoveFocus never raises the Tab KeyDown that moves an edit between cells, so these
    // tests inject real key presses. The test app must be the foreground window to receive them.
    internal static class InjectedKeyboard
    {
        private const byte VkShift = 0x10;
        private const byte VkMenu = 0x12;
        private const uint KeyEventKeyUp = 0x2;
        private const int SwRestore = 9;

        [global::System.Runtime.InteropServices.DllImport("user32.dll")]
        private static extern IntPtr GetForegroundWindow();

        [global::System.Runtime.InteropServices.DllImport("user32.dll")]
        private static extern uint GetWindowThreadProcessId(IntPtr hwnd, out uint processId);

        [global::System.Runtime.InteropServices.DllImport("user32.dll")]
        private static extern bool IsIconic(IntPtr hwnd);

        [global::System.Runtime.InteropServices.DllImport("user32.dll")]
        private static extern bool ShowWindow(IntPtr hwnd, int command);

        [global::System.Runtime.InteropServices.DllImport("user32.dll")]
        private static extern bool BringWindowToTop(IntPtr hwnd);

        [global::System.Runtime.InteropServices.DllImport("user32.dll")]
        private static extern bool SetForegroundWindow(IntPtr hwnd);

        [global::System.Runtime.InteropServices.DllImport("user32.dll")]
        private static extern void keybd_event(byte virtualKey, byte scanCode, uint flags, UIntPtr extraInfo);

        internal static void PressTab(bool shift = false) => Press(0x09, shift);

        internal static void PressF2() => Press(0x71, false);

        // Called off the UI thread; waits for idle so the key's handlers have run.
        private static void Press(byte virtualKey, bool shift)
        {
            Verify.IsTrue(TryTakeForeground(), "The test app must be the foreground window to receive injected keys.");
            if (shift)
            {
                keybd_event(VkShift, 0, 0, UIntPtr.Zero);
            }
            keybd_event(virtualKey, 0, 0, UIntPtr.Zero);
            keybd_event(virtualKey, 0, KeyEventKeyUp, UIntPtr.Zero);
            if (shift)
            {
                keybd_event(VkShift, 0, KeyEventKeyUp, UIntPtr.Zero);
            }

            // A Tab move to an off-screen row lands over several layout passes and posted callbacks.
            for (int i = 0; i < 4; i++)
            {
                IdleSynchronizer.Wait();
                global::System.Threading.Thread.Sleep(100);
            }
        }

        private static bool IsForegroundOurs()
        {
            GetWindowThreadProcessId(GetForegroundWindow(), out uint processId);
            return processId == (uint)global::System.Diagnostics.Process.GetCurrentProcess().Id;
        }

        // Windows refuses SetForegroundWindow from a background process; an Alt press lifts that lock.
        internal static bool TryTakeForeground()
        {
            IntPtr window = global::System.Diagnostics.Process.GetCurrentProcess().MainWindowHandle;
            for (int attempt = 0; attempt < 3 && window != IntPtr.Zero && !IsForegroundOurs(); attempt++)
            {
                keybd_event(VkMenu, 0, 0, UIntPtr.Zero);
                keybd_event(VkMenu, 0, KeyEventKeyUp, UIntPtr.Zero);
                global::System.Threading.Thread.Sleep(100);

                if (IsIconic(window))
                {
                    ShowWindow(window, SwRestore);
                }
                BringWindowToTop(window);
                SetForegroundWindow(window);
                global::System.Threading.Thread.Sleep(500);
            }

            if (IsForegroundOurs())
            {
                return true;
            }
            GetWindowThreadProcessId(GetForegroundWindow(), out uint owner);
            Log.Warning($"Could not take the foreground (window 0x{window.ToInt64():X}); process {owner} keeps it.");
            return false;
        }
    }

    [TestClass]
    public class TableViewTabEditMoveTests : TableViewApiTestBase
    {
        private static bool IsSelfOrDescendant(DependencyObject element, DependencyObject ancestor)
        {
            for (var current = element; current != null; current = Microsoft.UI.Xaml.Media.VisualTreeHelper.GetParent(current))
            {
                if (ReferenceEquals(current, ancestor))
                {
                    return true;
                }
            }
            return false;
        }

        // Some lab machines never grant the foreground, or never deliver injected keys to the app;
        // the tests cannot run there.
        private bool CanInjectKeys()
        {
            if (!InjectedKeyboard.TryTakeForeground())
            {
                Log.Result(TestResult.Skipped, "The test app could not take the foreground, so injected keys cannot reach it.");
                return false;
            }

            bool delivered = false;
            RunOnUIThread.Execute(() =>
            {
                var probe = new Button { Content = "Probe" };
                var host = new StackPanel();
                host.Children.Add(probe);
                host.AddHandler(UIElement.KeyDownEvent, new KeyEventHandler((s, e) => delivered |= e.Key == global::Windows.System.VirtualKey.F2), true);
                LoadContent(host);
                probe.Focus(FocusState.Keyboard);
            });
            IdleSynchronizer.Wait();
            InjectedKeyboard.PressF2();
            if (!delivered)
            {
                Log.Result(TestResult.Skipped, "Injected keys do not reach the test app on this machine.");
            }
            return delivered;
        }

        // A Button ahead of the table gives focus somewhere outside the body to go.
        private (TableView Table, List<EditablePerson> Items, Button Outside) CreateTableAfterButton(int count)
        {
            TableView table = null;
            List<EditablePerson> items = null;
            Button outside = null;
            RunOnUIThread.Execute(() =>
            {
                items = MakeEditableItems(Enumerable.Range(0, count).Select(i => "P" + i).ToArray());
                table = CreateEditableTable(items);
                table.IsReadOnly = false;
                outside = new Button { Content = "Outside" };
                var host = new StackPanel();
                host.Children.Add(outside);
                host.Children.Add(table);
                LoadContent(host);
            });
            SettleLayout(table);
            return (table, items, outside);
        }

        private static void OpenEditor(TableView table, object item, int columnIndex)
        {
            RunOnUIThread.Execute(() => GetCellPeer(table, item, columnIndex).SetFocus());
            IdleSynchronizer.Wait();
            InjectedKeyboard.PressF2();
            RunOnUIThread.Execute(() => Verify.IsTrue(table.IsEditing, "Precondition: F2 must open the editor."));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a Shift+Tab move to a realized row above the viewport selects nothing when GettingFocus redirects it out of the table.")]
        [TestProperty("TestPass:IncludeOnlyOn", "Desktop")]
        public void VerifyRedirectedOffscreenTabMoveDoesNotSelectTargetRow()
        {
            if (!CanInjectKeys())
            {
                return;
            }

            var (table, items, outside) = CreateTableAfterButton(60);
            double rowHeight = 0;
            RunOnUIThread.Execute(() => rowHeight = ((FrameworkElement)GetRowsRepeater(table).TryGetElement(0)).ActualHeight);
            // Row 19 sits just above the viewport but stays realized in the repeater's cache, so the move
            // focuses it at once and then waits for it to scroll into view.
            ScrollBodyTo(table, ScrollAxis.Vertical, 20 * rowHeight);
            OpenEditor(table, items[20], 0);

            bool redirected = false;
            int selectedBefore = -2;
            RunOnUIThread.Execute(() =>
            {
                selectedBefore = table.SelectedIndex;
                var targetRow = GetRowsRepeater(table).TryGetElement(19);
                Verify.IsNotNull(targetRow, "Precondition: row 19 must be realized above the viewport.");
                table.GettingFocus += (s, e) =>
                {
                    if (!redirected && e.NewFocusedElement is DependencyObject next && IsSelfOrDescendant(next, targetRow))
                    {
                        redirected = e.TrySetNewFocusedElement(outside);
                    }
                };
            });

            InjectedKeyboard.PressTab(shift: true);

            RunOnUIThread.Execute(() =>
            {
                var focused = FocusManager.GetFocusedElement(table.XamlRoot);
                Log.Comment($"redirected={redirected} selected {selectedBefore} -> {table.SelectedIndex} editing={table.IsEditing}");
                Verify.IsTrue(redirected, "Precondition: the move must try to focus row 19.");
                Verify.IsTrue(ReferenceEquals(focused, outside), "Focus must stay where GettingFocus sent it.");
                Verify.IsFalse(table.IsEditing, "No editor may open once focus leaves the table.");
                Verify.AreEqual(selectedBefore, table.SelectedIndex, "Selection must not move to a row focus never reached.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies Tab keeps focus on the edited cell when a CellEditEnding handler locks the target column, even though a context flyout keeps that cell focusable.")]
        [TestProperty("TestPass:IncludeOnlyOn", "Desktop")]
        public void VerifyTabToColumnLockedDuringCommitStaysOnEditedCell()
        {
            if (!CanInjectKeys())
            {
                return;
            }

            var (table, items, _) = CreateTableAfterButton(3);
            RunOnUIThread.Execute(() =>
            {
                var role = table.Columns[1];
                role.CellContextFlyout = new MenuFlyout { Items = { new MenuFlyoutItem { Text = "Copy" } } };
                table.CellEditEnding += (s, e) =>
                {
                    if (e.EditAction == TableViewEditAction.Commit && ReferenceEquals(e.Column, table.Columns[0]))
                    {
                        role.IsReadOnly = true;
                    }
                };
            });
            OpenEditor(table, items[0], 0);

            InjectedKeyboard.PressTab();

            RunOnUIThread.Execute(() =>
            {
                var focused = FocusManager.GetFocusedElement(table.XamlRoot);
                var row = GetRowForItem(table, items[0]);
                Verify.IsFalse(table.IsEditing, "No editor may open in the locked column.");
                Verify.IsFalse(ReferenceEquals(focused, GetRowCell(row, 1)), "Focus must not move to the locked Role cell.");
                Verify.IsTrue(ReferenceEquals(focused, GetRowCell(row, 0)), "Focus must return to the Name cell that was edited.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies an editor opened by F2 right after a CellEditingTemplate change, before its posted regeneration runs, stays open.")]
        [TestProperty("TestPass:IncludeOnlyOn", "Desktop")]
        public void VerifyCellEditingTemplateChangeThenF2KeepsEdit()
        {
            if (!CanInjectKeys())
            {
                return;
            }

            var (table, items, _) = CreateTableAfterButton(3);
            int endings = 0;
            RunOnUIThread.Execute(() =>
            {
                table.CellEditEnding += (s, e) => endings++;
                // An ancestor sees the key first, so the change and the editor open in one turn.
                ((UIElement)table.Parent).PreviewKeyDown += (s, e) =>
                {
                    if (e.Key == global::Windows.System.VirtualKey.F2 && table.Columns[0].CellEditingTemplate == null)
                    {
                        table.Columns[0].CellEditingTemplate = MakeCustomEditorTemplate();
                    }
                };
            });
            OpenEditor(table, items[0], 0);
            VerifyCustomEditorStaysOpen(table, items, () => endings);
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a BeginningEdit handler can give the column being edited a CellEditingTemplate and the edit opens with it.")]
        [TestProperty("TestPass:IncludeOnlyOn", "Desktop")]
        public void VerifyBeginningEditCanSetEditedColumnTemplate()
        {
            if (!CanInjectKeys())
            {
                return;
            }

            var (table, items, _) = CreateTableAfterButton(3);
            int endings = 0;
            RunOnUIThread.Execute(() =>
            {
                table.CellEditEnding += (s, e) => endings++;
                table.BeginningEdit += (s, e) => e.Column.CellEditingTemplate = MakeCustomEditorTemplate();
            });
            OpenEditor(table, items[0], 0);
            VerifyCustomEditorStaysOpen(table, items, () => endings);
        }

        private static void VerifyCustomEditorStaysOpen(TableView table, List<EditablePerson> items, Func<int> endings)
        {
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(table.IsEditing, "The posted regeneration must not close an edit opened from the new template.");
                Verify.AreEqual(0, endings(), "No CellEditEnding may be raised.");
                Verify.AreEqual(1, FindVisualChildrenByType<ToggleSwitch>(GetRowForItem(table, items[0])).Count(), "The editor must come from the new template.");
                Verify.IsTrue(table.CancelEdit(), "The edit must cancel.");
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(table.IsEditing, "The edit must close.");
                Verify.AreEqual(0, FindVisualChildrenByType<ToggleSwitch>(GetRowForItem(table, items[0])).Count(), "The display cell must return.");
            });
        }
    }

    // GH #12354: swapping the display TextBlock for the built-in TextBox editor must not move the text.
    [TestClass]
    public class TableViewEditorAlignmentTests : TableViewApiTestBase
    {
        [TestMethod]
        [TestProperty("Description", "Verifies the built-in editor's text starts at the display text's position at every density, LTR and RTL.")]
        // Windows 10 places the display TextBlock's line about 1.7px higher than Windows 11 does while the editor's
        // line is unchanged, so the display text is not a stable reference there.
        [TestProperty("TestPass:MinOSVer", MUXControlsTestApp.WindowsOSVersion._22H2)]
        public void VerifyEditorTextDoesNotShiftWhenEditOpens()
        {
            foreach (var layout in new[]
            {
                (GridLines: TableViewGridLinesVisibility.All, Rounding: true),
                (GridLines: TableViewGridLinesVisibility.None, Rounding: true),
                (GridLines: TableViewGridLinesVisibility.All, Rounding: false),
                (GridLines: TableViewGridLinesVisibility.None, Rounding: false)
            })
            {
                foreach (var flowDirection in new[] { FlowDirection.LeftToRight, FlowDirection.RightToLeft })
                {
                    foreach (var density in new[] { TableViewDensity.Comfortable, TableViewDensity.Standard, TableViewDensity.Compact })
                    {
                        var m = OpenEditorAndMeasure(density, flowDirection, "Asha", layout.Rounding, layout.GridLines);
                        VerifyLinesMatch($"{density}/{flowDirection}/{layout.GridLines}/rounding={layout.Rounding}", m.DisplayLine, m.EditorLine);
                    }
                }
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a fallback-font glyph at Standard density neither grows the editor past the cell nor grows the row.")]
        public void VerifyFallbackGlyphKeepsStandardEditorAndRowHeight()
        {
            var m = OpenEditorAndMeasure(TableViewDensity.Standard, FlowDirection.LeftToRight, "Asha \U0001F600");
            Log.Comment($"Fallback glyph: dy(top)={m.EditorLine.Top - m.DisplayLine.Top} dy(bottom)={m.EditorLine.Bottom - m.DisplayLine.Bottom}; " +
                $"cell {m.CellHeightBefore} -> editor {m.EditorHeight}; row {m.RowHeightBefore} -> {m.RowHeightAfter}");

            Verify.IsLessThanOrEqual(Math.Abs(m.EditorHeight - m.CellHeightBefore), 0.5, "The editor must be exactly as tall as the cell it replaces.");
            Verify.IsLessThanOrEqual(Math.Abs(m.RowHeightAfter - m.RowHeightBefore), 0.5, "Opening the editor must not change the row height.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the editor re-centres its line when a taller fallback-font line is replaced by shorter text.")]
        [TestProperty("TestPass:MinOSVer", MUXControlsTestApp.WindowsOSVersion._22H2)]
        public void VerifyEditorRecentresAfterFallbackGlyphIsRemoved()
        {
            // Myanmar Text's line is taller than Segoe UI's, so the editor grows its text view for it first.
            var m = OpenEditorAndMeasure(TableViewDensity.Standard, FlowDirection.LeftToRight, "Asha",
                editorTexts: new[] { "Asha \u1019\u103C\u1014\u103A\u1019\u102C", "Asha" });
            VerifyLinesMatch("Standard, fallback glyph removed", m.DisplayLine, m.EditorLine);
        }

        private sealed class EditorMeasurement
        {
            public Rect DisplayLine;
            public Rect EditorLine;
            public double CellHeightBefore;
            public double RowHeightBefore;
            public double EditorHeight;
            public double RowHeightAfter;
        }

        // Opens an edit on the first row's Name cell, held open by a rejected value, then types each of editorTexts
        // into it in turn (by default the display text).
        private EditorMeasurement OpenEditorAndMeasure(TableViewDensity density, FlowDirection flowDirection, string name,
            bool useLayoutRounding = true, TableViewGridLinesVisibility? gridLines = null, params string[] editorTexts)
        {
            TableView tableView = null;
            List<EditablePerson> items = null;
            var m = new EditorMeasurement();

            RunOnUIThread.Execute(() =>
            {
                items = MakeEditableItems(name, "Diego", "Mei");
                items[0].RejectPrefix = InvalidPrefix;
                tableView = CreateEditableTable(items);
                tableView.IsReadOnly = false;
                tableView.Density = density;
                tableView.FlowDirection = flowDirection;
                tableView.UseLayoutRounding = useLayoutRounding;
                if (gridLines.HasValue) { tableView.GridLinesVisibility = gridLines.Value; }
                LoadContent(tableView);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var row = GetRowForItem(tableView, items[0]);
                var display = FindVisualChildrenByType<TextBlock>(row).Single(t => t.Text == name);
                m.DisplayLine = GetDisplayLine(row, display);
                m.CellHeightBefore = ((FrameworkElement)Microsoft.UI.Xaml.Media.VisualTreeHelper.GetParent(display)).ActualHeight;
                m.RowHeightBefore = row.ActualHeight;

                CaptureSetValue(GetValueProvider(tableView, items[0], columnIndex: 0), InvalidPrefix + "Nope");
                Verify.IsTrue(tableView.IsEditing, "Precondition: an edit is open.");
            });
            IdleSynchronizer.Wait();

            foreach (var text in editorTexts.Length > 0 ? editorTexts : new[] { name })
            {
                RunOnUIThread.Execute(() => FindVisualChildrenByType<TextBox>(GetRowForItem(tableView, items[0])).Single().Text = text);
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    var editor = FindVisualChildrenByType<TextBox>(GetRowForItem(tableView, items[0])).Single();
                    var view = (FrameworkElement)FindVisualChildrenByType<ScrollViewer>(editor).Single(s => s.Name == "ContentElement").Content;
                    Log.Comment($"Editor text '{text}': line {view.DesiredSize.Height}, text view {view.ActualHeight}, padding {editor.Padding}");
                });
            }

            RunOnUIThread.Execute(() =>
            {
                var row = GetRowForItem(tableView, items[0]);
                var editor = FindVisualChildrenByType<TextBox>(row).Single();
                m.EditorLine = GetEditorLine(row, editor);
                m.EditorHeight = editor.ActualHeight;
                m.RowHeightAfter = row.ActualHeight;
            });
            return m;
        }

        // Compares the line's start edge, and its top (or its bottom when the line heights differ). Both rects are
        // in the row's own coordinates, which are mirrored under RTL, so Left is the start edge either way. Under RTL
        // the editor's start edge is its text view's start edge, not a glyph edge (see TableViewPage.EditorLineRect).
        internal static Rect GetDisplayLine(TableViewRow row, TextBlock display)
        {
            var line = display.ContentStart.GetCharacterRect(LogicalDirection.Forward);
            line.Union(display.ContentEnd.GetCharacterRect(LogicalDirection.Backward));
            return display.TransformToVisual(row).TransformBounds(line);
        }

        internal static Rect GetEditorLine(TableViewRow row, TextBox editor)
        {
            var textView = (FrameworkElement)FindVisualChildrenByType<ScrollViewer>(editor).Single(s => s.Name == "ContentElement").Content;
            return textView.TransformToVisual(row).TransformBounds(MUXControlsTestApp.TableViewPage.EditorLineRect(editor, textView));
        }

        internal static void VerifyLinesMatch(string context, Rect display, Rect editor)
        {
            Log.Comment($"{context}: display line {display}, editor line {editor}");
            double dx = editor.Left - display.Left;
            bool sameLineHeight = Math.Abs(editor.Height - display.Height) <= 0.5;
            double dy = sameLineHeight ? editor.Top - display.Top : editor.Bottom - display.Bottom;
            Log.Comment($"{context}: dx={dx} dy={dy} ({(sameLineHeight ? "tops" : "line bottoms")}); line heights display={display.Height} editor={editor.Height}");

            Verify.IsLessThanOrEqual(Math.Abs(dx), 0.5, $"{context}: the editor text must not move horizontally (dx={dx}).");
            Verify.IsLessThanOrEqual(Math.Abs(dy), 0.5, $"{context}: the editor text must not move vertically (dy={dy}).");
        }
    }

    internal static class TableViewEditingTestHelpers
    {
        // Any value starting with this is rejected by EditablePerson's validator once RejectPrefix is set.
        internal const string InvalidPrefix = "!";

        internal static List<EditablePerson> MakeEditableItems(params string[] names)
        {
            if (names == null || names.Length == 0)
            {
                names = new[] { "Asha", "Diego", "Mei" };
            }

            var roles = new[] { "Designer", "Engineer", "Architect" };

            var result = new List<EditablePerson>();
            for (int i = 0; i < names.Length; i++)
            {
                result.Add(new EditablePerson { Name = names[i], Role = roles[i % roles.Length] });
            }

            return result;
        }

        // Two writable text columns. The TableView is left read-only so each test states its own gate.
        internal static TableView CreateEditableTable(IList<EditablePerson> items)
            => CreateTableView(items, headers: new[] { "Name", "Role" }, width: 500, height: 300);

        // A non-TextBox editor, so the column can no longer honour a text-valued SetValue.
        internal static DataTemplate MakeCustomEditorTemplate()
        {
            return (DataTemplate)XamlReader.Load(
                @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                      <ToggleSwitch />
                  </DataTemplate>");
        }

        // Fails the test if the pattern is not advertised - a test that needs to edit has no fallback.
        internal static IValueProvider GetValueProvider(TableView tableView, object item, int columnIndex)
        {
            var peer = GetCellPeer(tableView, item, columnIndex);
            var provider = peer.GetPattern(PatternInterface.Value) as IValueProvider;
            Verify.IsTrue(provider != null, "The cell must advertise the Value pattern for this test to drive an edit.");
            return provider;
        }

        internal static Exception CaptureSetValue(IValueProvider provider, string value)
        {
            try
            {
                provider.SetValue(value);
                return null;
            }
            catch (Exception e)
            {
                return e;
            }
        }

        internal static List<string> GetCellTexts(TableView tableView, object item)
        {
            var row = GetRowForItem(tableView, item);
            return FindVisualChildrenByType<TextBlock>(row).Select(t => t.Text).ToList();
        }
    }

    // A data item that can be edited and can reject values, so the validation path is reachable without
    // any product-internal hook. Implements the XAML INotifyPropertyChanged so a committed value reaches
    // the OneWay display binding, and the XAML INotifyDataErrorInfo so the control's validation gate has
    // something to consult.
#if CSWINRT3_0
    [global::WindowsRuntime.Xaml.GeneratedCustomPropertyProvider]
#endif
    internal sealed partial class EditablePerson : INotifyPropertyChanged, INotifyDataErrorInfo
    {
        private string _name;
        private string _role;

        public event PropertyChangedEventHandler PropertyChanged;

        public event EventHandler<DataErrorsChangedEventArgs> ErrorsChanged;

        // When set, any Name beginning with this prefix is reported as invalid.
        public string RejectPrefix { get; set; }

        public string Name
        {
            get => _name;
            set
            {
                if (_name != value)
                {
                    _name = value;
                    Raise(nameof(Name));
                }
            }
        }

        public string Role
        {
            get => _role;
            set
            {
                if (_role != value)
                {
                    _role = value;
                    Raise(nameof(Role));
                }
            }
        }

        public bool HasErrors => IsNameInvalid;

        public IEnumerable GetErrors(string propertyName)
        {
            if (string.IsNullOrEmpty(propertyName) || propertyName == nameof(Name))
            {
                if (IsNameInvalid)
                {
                    return new object[] { $"'{_name}' is not an acceptable {nameof(Name)}." };
                }
            }

            return null;
        }

        private bool IsNameInvalid =>
            !string.IsNullOrEmpty(RejectPrefix) &&
            _name != null &&
            _name.StartsWith(RejectPrefix, StringComparison.Ordinal);

        private void Raise(string propertyName)
        {
            PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(propertyName));
            ErrorsChanged?.Invoke(this, new DataErrorsChangedEventArgs(propertyName));
        }
    }
}
