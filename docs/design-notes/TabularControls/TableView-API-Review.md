# TableView API review

| | |
|---|---|
| **Status** | Proposal for API review |
| **Surface** | `controls/dev/TableView/TableView.idl`, `controls/dev/TabularShaping/SortDirection.idl`, plus `TabularControlsResources` and `XamlControlsTabularXamlMetaDataProvider` from `controls/dev/dll-tabular/Microsoft.UI.Xaml.Controls.Tabular.idl` |
| **Namespace / binary** | `Microsoft.UI.Xaml.Controls.Tabular`, `Microsoft.UI.Xaml.Controls.Tabular.dll`. Every type is `[MUX_PREVIEW]`. |
| **Companion docs** | [API spec](../../api-specs/TableView/TableView-spec.md), [dev spec](TableView-dev-spec.md), [functional spec](TableView-functional-spec.md), [CollectionViewSource shaping](../CollectionViewSourceShaping.md) |

The IDLs are the source of truth for shape. This document reviews the whole proposed surface, including the TableView members that work with `CollectionViewSource` data shaping (§1.2, §2.1, §2.3, §2.4 `IndexOf`/`StartBringItemIntoView`, §2.6, and the matching rows of §3 to §5). Where a contract depends on implementation that has not landed or been validated at run time, it says so.

## 1. Purpose and scope

TableView is preview API. This review checks whether the proposed surface is ready to stabilize: whether it is complete for the core scenarios, consistent with WinUI conventions, and has precise contracts. Preview-only breaking changes are cheap now and impossible after stabilization, so this proposal makes them now.

**In scope:** every public type in `TableView.idl` and `SortDirection.idl`, and the two Tabular DLL types. `TableViewSource` is removed in favour of `CollectionViewSource` (§1.2, §2.1); the framework shaping surface is specified in [CollectionViewSource shaping](../CollectionViewSourceShaping.md). **Out of scope:** the framework-internal primitives `ResizeGripper` and `SortIndicator` (in `Microsoft.UI.Private.Controls`), the `[MUX_INTERNAL]` `TableViewRowTemplateSelector`, and the implicit template/theme-key surface (see §2.9 and §6).

### 1.1 Non-data cleanups

| | Member | Reason |
|---|---|---|
| Added | `TableViewColumn.NotifyCellContentChanged()` (protected) | Derived columns can regenerate their cells. |
| Added | `TableView.CanUserReorderColumns` (default `false`), `ColumnReordered`, `TableViewColumnReorderedEventArgs` (`Column`, `OldIndex`, `NewIndex`) | User reorder by header drag or <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>Left</kbd>/<kbd>Right</kbd>, and an event so the app can persist the order (Task Manager, ADO 64665234). Opt-in and named after the WCT `DataGrid`; code reorders through `Columns`, so there is no `MoveColumn`. |
| Changed | `TableViewDensity`: `Standard = 0`, `Compact = 1`, `Comfortable = 2` | Zero value now equals the default. Persisted integers change meaning. |
| Changed | `TableViewColumnHeaderAutomationPeer` ctor `(TableView, TableViewColumn)` → `(TableViewColumnHeader owner)` | Owner is the element (WinUI convention); old ctor made the TableView the owner. A header the table has not attached to one of its columns, or one a header rebuild has replaced, throws `E_INVALIDARG`. Stays unsealed. |
| Changed | `TableViewCellAutomationPeer` ctor `(FrameworkElement, TableViewRow, TableViewColumn, Int32)` → `(FrameworkElement owner)` | Owner-only, like every WinUI peer; row, column and index are derived from the cell, and a non-cell owner throws `E_INVALIDARG`. Stays unsealed. |
| Changed | `TableViewColumn.CanResize` → `CanUserResize` | Matches `CanUserResizeColumns` and WPF. Gates user input only (pointer, keyboard, UIA Transform). A Star column with `CanUserResize=false` keeps its authored share whatever `CanUserResizeColumns` is, and toggling `CanUserResizeColumns` moves no column. |
| Removed | `TableViewFrozenEdge.Trailing` | Reserved no-op; appending it later is compatible, changing a shipped no-op is not. |
| Removed | public `TableViewColumn.GenerateElement(Object)` | Only `GenerateElementCore` is an extension point. |

### 1.2 Data operations

Data shaping moves to `CollectionViewSource` (§2.1). These are the TableView members that change with it.

| | Member | Reason |
|---|---|---|
| Added | `TableView.IndexOf(Object)`, `StartBringItemIntoView(Int32, BringIntoViewOptions)` | Map an item to its row index in the table's displayed rows (group header rows included, which the view's own `IndexOf` cannot give) and reveal it; previously no way to select or show "this record" after shaping. |
| Added | `TableView.StartBringItemIntoView(Object, BringIntoViewOptions)` (ABI `StartBringItemIntoViewByItem`, an overload of the index version) | Reveal "this record" without an index: expands the item's collapsed groups first, then brings its row into view, following the item if the rows move. WPF/WCT `ScrollIntoView(item)` precedent (WCT expands collapsed parent groups). |
| Added | `TableView.ExpandGroup(Object)`, `CollapseGroup(Object)`, `GroupExpanding`, `GroupCollapsed` + args (`GroupKey`, `Group`) | Per-group programmatic expansion and a notification for every group state change. |
| Changed | `TableViewColumn.SortDirection` `{ get; }` → `{ get; set; }` | App-owned (e.g. server) sorts can show the arrow. Display only. |
| Changed | A header sort of a `CollectionViewSource` view writes the view's `SortDescriptions` (`CustomSort` for a `CustomSortComparer` column) | The view, not the table, owns the shape; the column arrow follows the view's primary sort description. |
| Changed | `TableViewGroupHeader.IsExpanded`/`IsExpandable` → read-only | Setters changed visuals but not rows, so UI/UIA could disagree with data. |
| Changed | `TableViewColumn.CanSort` → `CanUserSort` | Matches `CanUserSortColumns` and WPF. Gates user input only: programmatic sorts ignore it, and turning it off does not clear the active sort. |
| Removed | `TableViewSource`, `TableViewPredicate`, `TableViewKeySelector`, `TableViewIdentitySelector` | Data shaping is `CollectionViewSource` (`SortDescriptions`, `Filter`, `GroupDescriptions`, `Refresh`; §2.1). A plain collection is shown through a `CollectionViewSource` view the table creates over it, so a header click still sorts it. |
| Removed | `TableViewGroupHeader.ToggleRequested`, `TableViewGroupHeaderToggleRequestedEventArgs` | Internal header→owner wiring; headers are control-created so apps could not subscribe usefully. Replaced by TableView-level events. |
| Added | `TableViewGroupInfo.Group`; `Group` on `TableViewGroupExpandingEventArgs`/`TableViewGroupCollapsedEventArgs`; `ExpandGroup`/`CollapseGroup` accept a group object | A key cannot name one of two subgroups with the same key (Designer under Studio and under Platform), nor a subgroup whose key a top-level group has. The view's group object can: `ExpandGroup(info.Group)` changes exactly that group, and the events report which group changed. Additive; `GroupKey` and key lookup are unchanged. WCT `DataGrid.ExpandRowGroup(ICollectionViewGroup, Boolean)` precedent. |
| Added | `TableViewGroupInfo.Level` (re-added) | It was removed while it was always 0. Nested group headers now ship, so it is the header's 0-based depth (top-level 0, nested 1), for templates that indent or style by depth. UIA still reports depth through the group-header and row peers' 1-based `Level`. |
| Removed | `TableViewSource.ParentBy` (table-owned hierarchy) | The tree is the view's: `CollectionViewSource.HierarchyDescription` (below). TableView has no key paths. |
| Added | Framework (experimental): `CollectionViewSource.HierarchyDescription`, `HierarchyDescription` (not activatable; `INotifyPropertyChanged`), `ChildrenHierarchyDescription { ChildrenPath }` (default and string constructors), `ICollectionViewHierarchy { HierarchyDescription, CanBuildHierarchy, CollectionNodes, NodeFromItem }`, `ICollectionViewNode { Item, Key, Parent, Children, IsFilterContext, HasChildren }` (`HasChildren` lets a tree UI draw its chevron without making `Children`) | Shape roots with existing nested child collections. `ChildrenPath` is explicit/nonempty and simplified binding-like access, not WPF/WinUI 2 API parity. The ordinary view retains full shaped pre-order, not just roots. |
| Added | `TableView.ExpandRow(Object)`/`CollapseRow(Object)`, `ExpandAllRows`/`CollapseAllRows`, `TableViewRow.Level`/`IsExpandable`/`IsExpanded` (read-only DPs), the row peer's `IExpandCollapseProvider` | Present the view's tree: expansion is the control's, so two controls over one view expand independently. Built-in nested input uses surviving item-object identity; custom providers may supply node keys. `Level` is the 0-based tree depth (a root is 0), the same base as `TableViewGroupInfo.Level` and `TreeViewNode.Depth`; a row that is not a tree row is 0 too. It is not the UIA level: the row peer reports `Level + 1` for a tree row, as `TreeViewItem` does, and a row under nested groups has a UIA level but `Level` 0. |

### 1.3 Editing removal

| | Member | Reason |
|---|---|---|
| Added | `TableViewColumn.DisplayMemberBinding` (`Binding`, CLR) | Restores the template-free "bind a collection, render data cleanly" baseline without a new column type, after `TableViewTextColumn` was cut: a read-only `TextBlock` cell bound against the row item, whose `Path` is the sort key when `SortMemberPath` is empty. WPF `GridViewColumn.DisplayMemberBinding` precedent, including its precedence: `DisplayMemberBinding` over `CellTemplate`, so a template column ignores its `CellTemplate` while `DisplayMemberBinding` is set. |
| Removed | The editing surface: `TableView.IsReadOnly`, `IsEditing`, `CommitEdit`, `CancelEdit`, `BeginningEdit`, `CellEditEnding`, their args, `TableViewEditAction`, `TableViewColumn.IsReadOnly`, `CellEditingTemplate` | Not part of TableView (§2.5). TableView is always read-only, as the old default `IsReadOnly = true`. |
| Removed | `TableViewTextColumn` (and `Binding`) | Not part of TableView (§5). A display-only text cell is `TableViewColumn.DisplayMemberBinding`; a styled one is a `TableViewTemplateColumn` whose `CellTemplate` is a bound `TextBlock`, with `SortMemberPath` set. An unrealized row's UIA name comes from the visible columns' `DisplayMemberBinding` values, as its realized cells show them. |
| Removed | `IValueProvider` on `TableViewCellAutomationPeer` (`Value`, `IsReadOnly`, `SetValue`) | On `main` the cell exposed `IValueProvider` only while editing was enabled (`SupportsValuePattern`); with editing removed it has no purpose. A cell's text is its UIA `Name`; screen readers navigate cells through the `Grid`/`Table` patterns. |

## 2. API surface by area

Member semantics live in the [API spec](../../api-specs/TableView/TableView-spec.md) and shape in the IDLs; this section links there and keeps only what the review has to decide: defaults, gates, the index space, and packaging.

### 2.1 Data and shaping: `CollectionViewSource`

TableView has no shaping type of its own. `ItemsSource` takes a plain collection or an `ICollectionView`; to sort, filter or group from code, the app binds a `CollectionViewSource`'s `View`, and TableView renders the rows and groups the view publishes. A plain collection is shown through a `CollectionViewSource` view the table creates over it, so a header click sorts that view and the collection itself is never reordered. TableView uses `SortDescriptions`, `CustomSort`, `Filter`, `GroupDescriptions`, `Refresh()`/`DeferRefresh()` and `HierarchyDescription`: see the API spec's [Using a CollectionViewSource](../../api-specs/TableView/TableView-spec.md#using-a-collectionviewsource) and [Hierarchical rows](../../api-specs/TableView/TableView-spec.md#hierarchical-rows); the framework surface (behind `Feature_ExperimentalApi`) is specified in [CollectionViewSource shaping](../CollectionViewSourceShaping.md).

**`TableViewSource` removed.** The earlier preview shipped a table-specific `TableViewSource` (fluent `Filter`/`Sort`/`ThenSort`/`GroupBy`/`SortGroups`/`ParentBy`, `IsLiveShaping`, `DeferRefresh`). It is removed so that TableView's public data-shaping story is `CollectionViewSource` only. Open items are in §6.

**Confirmed nested hierarchy input.** Use `new ChildrenHierarchyDescription { ChildrenPath = "Children" }`
or `new ChildrenHierarchyDescription("Children")`; the default constructor does not infer a path.
`Source` is roots, with existing nested child collections. Every item type, including leaves, must expose the
configured path; heterogeneous trees need a common path or application-owned model adapters. Missing/invalid paths
and noncollection values are errors; resolved null/empty collections are leaves. Duplicate references, cycles and
null items are rejected by the built-in input. CVS sorts siblings without mutating source child collections and
retains nonmatching ancestors of filter matches. Discovery may be eager; ordinary `ICollectionView` enumeration,
Count/Size, indexing and currency retain all shaped descendants regardless of TableView expansion.
Observable child changes and notified path replacements are followed without enabling live sort/filter; item
properties used in shaping retain the existing live flags. Expansion intent survives refresh/sort/filter for actual
surviving objects, not a new object with an equal application ID. Custom hierarchy providers and their node keys
remain supported. This redesign adds no TableView API/flags, selector, parent-key adapter, asynchronous loading or
application-key restoration.

### 2.2 Columns

Defaults: `Width` 120 px (`GridLength`: `Pixel` exact, `Auto` grows to the widest realized cell, `*` shares the viewport), `MinWidth`/`MaxWidth` 20/∞, `CanUserResize` `true`, `Visibility` `Visible`, `FrozenEdge` `None`; `DisplayMemberBinding` takes precedence over `CellTemplate` (WPF `GridViewColumn`). `TableView.Columns` order is the visual and UIA order. `TableView.CanUserReorderColumns` (default `false`) and `ColumnReordered` (`Column`, `OldIndex`, `NewIndex` in `Columns`) let the user reorder columns and the app persist the order. See the API spec's [TableViewColumn class](../../api-specs/TableView/TableView-spec.md#tableviewcolumn-class), [Resizing columns](../../api-specs/TableView/TableView-spec.md#resizing-columns) and [Reordering columns](../../api-specs/TableView/TableView-spec.md#reordering-columns).

**Nuances.** Auto widths reset on `ItemsSource` assignment, `Columns` replacement, or a column's header/template change, not on in-place `Reset`, refilter or `Density`; re-fit currently needs re-assigning `ItemsSource` (§6). A completed user resize writes local `Pixel` widths to the dragged column and to earlier `*` columns, which replaces bindings on those columns (§6).

### 2.3 Sorting

Defaults: `CanUserSortColumns` and `CanUserSort` `true`, `SortDirection` `None` (display only), `SortCycle` `AscendingDescending`. Member semantics, the comparer contract and key changes: the API spec's [TableViewColumn class](../../api-specs/TableView/TableView-spec.md#tableviewcolumn-class) and [Sort keys](../../api-specs/TableView/TableView-spec.md#sort-keys).

**Gates.**

| Trigger | `CanUserSortColumns` | `CanUserSort` | Raises `Sorting`/`Sorted` | Reshapes data |
|---|---|---|---|---|
| Header click / Enter / Space / UIA Invoke | gates | gates | yes | yes |
| `SortByColumn` / `ToggleSortDirection` | ignored | ignored | yes | yes |
| Setting `TableViewColumn.SortDirection` | ignored | ignored | no | **no** |
| `CollectionViewSource.SortDescriptions` changed by code | — | — | — | yes; lights the column whose path matches the primary level |
| Turning `CanUserSortColumns`/`CanUserSort` off | — | — | no | no; the active sort and arrow stay (WPF parity) |

**Contracts.** One sort axis is in force: a column sort replaces the view's `SortDescriptions` (or `CustomSort`) and an app change to them replaces the column's axis, so the arrow never shows a losing axis. A header sort on grouped data orders rows within each group. Typical server-sort pattern: handle `Sorting`, set `Cancel = true`, fetch, set `Column.SortDirection`. `Sorted(null, None)` means clear-all; a sort the app writes to the view's `SortDescriptions` raises no `Sorting` (§6).

**`ICollectionView` sources.** A view that implements `ICollectionViewShaping` and reports `CanSort` (a `CollectionViewSource` view, except an `IsSourceGrouped` one) is sorted through its `SortDescriptions` or `CustomSort`; an app view that reports `CanSort = false` is treated like a view without the interface, so it can opt out of header sorting (WPF's `DataGrid` checks `CanSort` the same way). For any other `ICollectionView`, including an `IsSourceGrouped` view, a header click, `SortByColumn` or `ToggleSortDirection` checks the gates and raises `Sorting`, then returns `false` without reshaping, lighting an arrow or raising `Sorted`; the app sorts the view in the handler.

### 2.4 Selection and navigation

Defaults: `SelectionMode` `Single` (`TableViewSelectionMode { None = 0, Single = 1 }`), read-only `SelectedItem`/`SelectedIndex` (`-1`), `ItemsView`-named `Select`/`Deselect`/`IsSelected`/`DeselectAll`, plus `IndexOf(Object)` and both `StartBringItemIntoView` overloads. See the API spec's [Selecting rows](../../api-specs/TableView/TableView-spec.md#selecting-rows) and [TableView selection methods](../../api-specs/TableView/TableView-spec.md#tableview-selection-methods).

**Projection index space.** Every index member uses **display-projection indexes**: the displayed rows, where group headers take slots and collapsed descendants are absent. Indexes shift on every expand, collapse, reshape or source change, so apps call `IndexOf` immediately before `Select` or `StartBringItemIntoView`; `StartBringItemIntoView(Object, …)` reveals an item under a collapsed group. This differs from WPF `DataGrid` and grouped `ListView`, whose `SelectedIndex` is a data index into the view; whether TableView should also offer data-index members is open (§6).

### 2.5 Editing (not part of TableView)

TableView is a read-only table: it has no editing API, edit mode or edit gestures, and no `TableViewTextColumn`, and neither is planned (removed members: §1.3, §5). Apps that need editing build it in a `CellTemplate`; editing scenarios belong to a DataGrid-class control. The named scenarios (Task Manager, File Explorer details view, File properties) need at most a one-field rename, which an app owns by swapping the cell template (for example from F2 through a `handledEventsToo` key handler); see [Rename-in-place guidance](../../api-specs/TableView/TableView-spec.md#rename-in-place-guidance). Live controls in a `TableViewTemplateColumn.CellTemplate` are unaffected, and the cell peer has no `Value` pattern (§1.3): a cell's text is its UIA `Name`.

### 2.6 Grouping

`GroupHeaderTemplate` over `TableViewGroupInfo`; read-only `TableViewGroupHeader.IsExpanded`/`IsExpandable`; `ExpandGroup`/`CollapseGroup` by group object or key; `ExpandAllGroups`/`CollapseAllGroups` move the default; `GroupExpanding` (synchronous, not cancellable) and `GroupCollapsed` for every state change from any source, with handler exceptions propagating as `Sorting`'s do. Expansion is intent keyed by the group's key path, so it survives sort, filter and refresh. An `ICollectionView` with `CollectionGroups` is shown as the view groups it; TableView never filters or regroups the view. Not covered: current-item synchronization, and a `CollectionViewSource` object assigned directly (assign its `View`). See the API spec's [Grouping rows](../../api-specs/TableView/TableView-spec.md#grouping-rows) and [TableView grouping members](../../api-specs/TableView/TableView-spec.md#tableview-grouping-members).

### 2.7 Layout and visuals

Defaults: `HeadersVisibility` `Column` (no row headers), `GridLinesVisibility` `All` (WPF names and values), `Density` `Standard` (`Standard = 0`, `Compact = 1`, `Comfortable = 2`), `CanUserResizeColumns` `true`, `RowBackground`/`AlternatingRowBackground` `null`. `TableViewCellsPanel` and `TableViewRow` are unsealed with public ctors; TableView cannot use a derived row today (§6). Template parts and visual states are documented in the API spec; MIDL does not surface `[TemplatePart]`. See the API spec's [TableView properties](../../api-specs/TableView/TableView-spec.md#tableview-properties), [Context menus](../../api-specs/TableView/TableView-spec.md#context-menus) and [Cell tooltips](../../api-specs/TableView/TableView-spec.md#cell-tooltips).

**Nuances.** `Density` renumbering changes persisted integers; switch on names. Frozen columns use `Translation`; only the leading prefix freezes.

### 2.8 Automation peers

`TableViewAutomationPeer`, `TableViewRowAutomationPeer`, `TableViewCellAutomationPeer`, `TableViewColumnHeaderAutomationPeer` and `TableViewGroupHeaderAutomationPeer` are all unsealed, as every WinUI peer is (C++/WinRT composition needs it), and every public ctor takes only the owner element (§1.1). Patterns, control types and the virtualized-row elements: the API spec's [Automation peers](../../api-specs/TableView/TableView-spec.md#automation-peers-tableviewrowcellcolumnheader).

### 2.9 Packaging and resources

| Item | Contract |
|---|---|
| `TabularControlsResources : ResourceDictionary` | **Required.** Apps merge it next to `XamlControlsResources`; without it the factory throws ("You must put an instance of …TabularControlsResources in your Application.Resources.MergedDictionaries"). |
| `XamlControlsTabularXamlMetaDataProvider` (`IXamlMetadataProvider`, `static Initialize()`) | XAML type metadata for the Tabular DLL. |
| `SortDirection` namespace | Declared into `Microsoft.UI.Xaml.Controls.Tabular`, not `Microsoft.UI.Xaml.Data` (C# consumers would hit `CS0234`). |
| xmlns | `using:Microsoft.UI.Xaml.Controls.Tabular` |
| Implicit surface | `TabularSurface*` and `TableView*` theme keys and template parts; which are contract is open (§6). |

## 3. Parity

Classification: **P** = parity, **I** = intentional difference (§4), **G** = gap (§6). Precedent abbreviations: WinUI = this repo; WPF = `DataGrid` + `ICollectionView`/`CollectionViewSource`; WCT = Windows Community Toolkit `DataGrid` / `AdvancedCollectionView` (ACV); 3P = WinUI.TableView (w-ahmad), Syncfusion `SfDataGrid`, Telerik `RadDataGrid`, DevExpress; Other = AG Grid, TanStack, MUI X, Qt, Swing, JavaFX, Apple. "(unv.)" = not verified in the precedent research. Sources: §3.8.

### 3.1 Data and shaping

| Capability | TableView | Precedent | Class |
|---|---|---|---|
| Where shaping lives | `CollectionViewSource` (`SortDescriptions`, `Filter`, `GroupDescriptions`) | WPF `ICollectionView`/`CollectionViewSource`. WCT ACV. 3P: descriptor collections on the grid. Qt proxy model, JavaFX `SortedList`/`FilteredList`. | P (WPF) |
| Index mapping | `TableView.IndexOf` (displayed rows, including group header rows) | WPF `CollectionView.IndexOf`/`GetItemAt`/`Count`; ACV `IndexOf`; `ItemsSourceView.IndexOf`; Swing `convertRowIndexToModel/View`; Qt `mapToSource/FromSource`; JavaFX `getSourceIndex`/`getViewIndex`. | P (item→view); view→item, `Count` G |
| Nested tree presentation | `CollectionViewSource.HierarchyDescription` (`ChildrenHierarchyDescription.ChildrenPath`); existing TableView row expansion methods | Other frameworks offer tree presentations with different input contracts; this simplified binding-like accessor is not WPF or WinUI 2 API parity. | I (nested input shaped by the view); grouping with it G |

### 3.2 Columns

| Capability | TableView | Precedent | Class |
|---|---|---|---|
| Column types | Base column with `DisplayMemberBinding` (read-only text), `TableViewTemplateColumn`, derivable base | WPF `GridViewColumn.DisplayMemberBinding`/`CellTemplate`; WPF/WCT `DataGridTextColumn`, `DataGridTemplateColumn`, plus check-box and combo-box columns (unv.). | P; editable text and more built-ins G |
| Cell factory | `GenerateElementCore` | ItemsRepeater `ElementFactory.GetElement`/`GetElementCore`; WPF `GenerateElement`/`GenerateEditingElement` (unv.). | P |
| Cell refresh hook | `NotifyCellContentChanged()` | WPF `RefreshCellContent` (unv.). | P |
| Width type | `GridLength` (Pixel/Auto/Star) | WPF `DataGridLength` (adds `SizeToHeader`/`SizeToCells`); WCT `ColumnWidth`. | I; auto-fit G |
| Resize gates | `CanUserResize` + `CanUserResizeColumns` | WPF `DataGridColumn.CanUserResize`; WCT `CanUserResizeColumns`. | P |
| Frozen | per-column `FrozenEdge.Leading` (prefix) | WPF/WCT `FrozenColumnCount`. | I; trailing G |
| Reorder | `CanUserReorderColumns` + `ColumnReordered`; `Columns` order is display order (no `DisplayIndex`) | WCT `DisplayIndex`, `CanUserReorderColumns`, `ColumnReordered`; WPF `DisplayIndex`. | P (gesture, event); no `DisplayIndex` I |
| Auto-generate | none | WCT `AutoGenerateColumns`; WPF same (unv.). | G |

### 3.3 Sorting

| Capability | TableView | Precedent | Class |
|---|---|---|---|
| Header sort, cancellable event | `Sorting` (`Cancel`) / `Sorted` | WPF/WCT `Sorting` (`Handled`); w-ahmad `Sorting` (`Handled`). | P (`Cancel` follows the WinUI -ing event idiom) |
| App-owned sort with arrow | settable display-only `SortDirection` | WCT `SortDirection` settable and cosmetic only; WPF settable; w-ahmad settable; AG Grid SSRM, TanStack `manualSorting`, MUI `sortingMode="server"`. | P |
| Gate naming / scope | `CanUserSort`, `CanUserSortColumns`: user input only | WPF `CanUserSort`/`CanUserSortColumns`. | P |
| Sort cycle | `SortCycle` incl. tri-state | WPF/AG Grid cycles (unv.). | P (tri-state is an addition) |
| Multi-column header sort | none (single axis) | WPF Shift+click; w-ahmad Ctrl+click; AG Grid Shift; TanStack/MUI modifier. | G |
| Sort direction enum | `SortDirection { None, Ascending, Descending }` | WPF/WCT/ACV `ListSortDirection { Ascending = 0, Descending = 1 }`, no `None`. | I |
| Clear | `TableView.ClearSort()` (the column sort and the view's `SortDescriptions`) | WPF `SortDescriptions.Clear()`. | P |

### 3.4 Selection and navigation

| Capability | TableView | Precedent | Class |
|---|---|---|---|
| Modes | `None`, `Single` | `ItemsViewSelectionMode` (+ `Multiple`, `Extended`); WPF/WCT `Single`/`Extended`; WPF `SelectionUnit`. | I; multi-select G |
| Selected state | read-only `SelectedItem`/`SelectedIndex`; `Select(Int32)` | ItemsView read-only + `Select`; `Selector`/ListView/WPF/WCT settable. | P (ItemsView) |
| Item → index | `IndexOf(Object)` | `ItemsView.TryGetItemIndex`; `ItemsSourceView.IndexOf`; ListViewBase `IndexFromContainer`. | P |
| Bring into view | `StartBringItemIntoView(Int32, BringIntoViewOptions)`, `StartBringItemIntoView(Object, BringIntoViewOptions)` (expands collapsed groups) | `ItemsView.StartBringItemIntoView`; `ListViewBase.ScrollIntoView(Object)`; WCT `ScrollIntoView(Object, DataGridColumn)` (expands collapsed parent groups); WPF `ScrollIntoView(Object)`. | P; by-column G |
| Current cell | internal only | WCT `CurrentItem`/`CurrentColumn`/`CurrentCellChanged`; ItemsView `CurrentItemIndex`; WPF `CurrentCell` (unv.). | G |
| Selection args | platform `SelectionChangedEventArgs` | ListView/WPF/WCT same type; ItemsView own args. | P |

### 3.5 Editing

| Capability | TableView | Precedent | Class |
|---|---|---|---|
| Cell editing | none; live controls in `CellTemplate` only | WPF/WCT `DataGrid` editing (`IsReadOnly`, `BeginEdit`, `CellEditEnding`, row editing). | G (not part of TableView; DataGrid-class control, §2.5) |

### 3.6 Grouping

| Capability | TableView | Precedent | Class |
|---|---|---|---|
| Per-group expand | `ExpandGroup(Object)`/`CollapseGroup(Object)`: a group object (`ICollectionViewGroup`, `TableViewGroupInfo`) or a key | WCT `ExpandRowGroup`/`CollapseRowGroup(ICollectionViewGroup, Boolean)` (group object only); WPF has no per-group API (an `Expander` in the `GroupStyle` template, bound to app state); TreeView `Expand(node)`. | P (by object); by key is an addition |
| Expand state on element | read-only header DPs | `TreeViewNode.IsExpanded`, `Expander.IsExpanded` settable and drive expansion. | I |
| Expansion events | `GroupExpanding`/`GroupCollapsed` (`GroupKey`, `Group`) | TreeView `Expanding`/`Collapsed` (`Node`, `Item`); Expander `Expanding`/`Collapsed`. | P |
| Group header content | `GroupHeaderTemplate` over `TableViewGroupInfo` | WCT `RowGroupHeaderStyles`, `LoadingRowGroup`; WPF `CollectionViewGroup` (`Name`, `ItemCount`). | P |
| Multi-level grouping | the view's `GroupDescriptions` levels, as nested group headers | WPF `GroupDescriptions`; Syncfusion `GroupColumnDescriptions`; TanStack grouping array. | P (WPF) |

### 3.7 Layout, visuals, automation, packaging

| Capability | TableView | Precedent | Class |
|---|---|---|---|
| Headers / grid lines | `HeadersVisibility` (`None`, `Column`); `GridLinesVisibility` WPF values | WPF `DataGridHeadersVisibility`, `DataGridGridLinesVisibility`. | P (no row headers: I) |
| Density | `TableViewDensity` | WCT `RowHeight`; none in WPF. | I |
| Row/cell styles | `ColumnHeaderStyle`, `HeaderStyle` only | WPF/WCT `RowStyle`, `CellStyle`, `RowHeaderStyle`. | G |
| Row lifecycle | none | WCT `LoadingRow`/`UnloadingRow`; WPF `LoadingRow`; `ItemsRepeater.ElementPrepared`/`ElementClearing` (unv.). | G |
| Context menus | `CellContextFlyout`, `HeaderContextFlyout` | WinUI `UIElement.ContextFlyout`. | P |
| Peer ctors | owner element (`TreeViewItemAutomationPeer(TreeViewItem)`) | in-repo convention; test hooks `[MUX_INTERNAL]` (`ItemsViewTestHooks.idl`). | P |
| Containers unsealed | `TableViewRow`, `TableViewGroupHeader`, panel, columns | `ItemContainer`, `TreeViewItem`, `NavigationViewItem` unsealed with ctors. | P |
| Separate DLL + resources | `TabularControlsResources` | MUXC `XamlControlsResources`. | P (name asymmetry open) |
| Incremental loading | none | WCT `IncrementalLoadingTrigger`/`Threshold`, `DataFetchSize`; ListViewBase `ISupportIncrementalLoading` (unv.). | G |

### 3.8 Sources

- WinUI (this repo): `controls/dev/ItemsView/ItemsView.idl`, `controls/dev/Repeater/ItemsRepeater.idl`, `controls/dev/TreeView/TreeView.idl`, `controls/dev/TreeView/TreeViewAutomationPeers.idl`, `controls/dev/Expander/Expander.idl`, `controls/dev/ItemsView/ItemsViewTestHooks.idl`, `controls/dev/ItemContainer/ItemContainer.idl`, `controls/dev/NavigationView/NavigationView.idl`; `ListViewBase`/`Selector` in `dxaml/.../microsoft.ui.xaml.controls.controls.idl`; `ICollectionView`/`CollectionViewSource` in `coretypes2.idl`.
- WPF: https://learn.microsoft.com/dotnet/api/system.componentmodel.groupdescription.sortdescriptions, https://learn.microsoft.com/dotnet/api/system.componentmodel.icollectionview.sortdescriptions, https://learn.microsoft.com/dotnet/api/system.componentmodel.icollectionview.filter, https://learn.microsoft.com/dotnet/api/system.windows.data.collectionviewsource.filter, https://learn.microsoft.com/dotnet/api/system.componentmodel.icollectionview.deferrefresh, https://learn.microsoft.com/dotnet/api/system.windows.data.collectionviewsource.source, https://learn.microsoft.com/dotnet/api/system.componentmodel.listsortdirection, https://learn.microsoft.com/dotnet/api/system.windows.data.bindingoperations.enablecollectionsynchronization, https://learn.microsoft.com/dotnet/api/system.windows.controls.datagrid.sorting; source https://github.com/dotnet/wpf (`ListCollectionView.cs`, `DataGridColumnHeader.cs`).
- WCT: https://learn.microsoft.com/dotnet/api/microsoft.toolkit.uwp.ui.controls.datagrid, https://learn.microsoft.com/dotnet/api/microsoft.toolkit.uwp.ui.controls.datagridcolumn.sortdirection, https://learn.microsoft.com/windows/communitytoolkit/controls/datagrid_guidance/group_sort_filter; ACV: CommunityToolkit/Windows `components/Collections/src/AdvancedCollectionView/AdvancedCollectionView.cs`.
- 3P: https://w-ahmad.dev/WinUI.TableView/docs/grouping.html, https://w-ahmad.dev/WinUI.TableView/docs/sorting.html, https://w-ahmad.dev/WinUI.TableView/docs/filtering.html; https://help.syncfusion.com/winui/datagrid/grouping, https://help.syncfusion.com/winui/datagrid/filtering, https://help.syncfusion.com/winui/datagrid/sorting. Telerik and DevExpress: WPF documentation only; WinUI editions unverified.
- Other: https://www.ag-grid.com/javascript-data-grid/grouping-sorting/, https://www.ag-grid.com/javascript-data-grid/row-sorting/, https://www.ag-grid.com/javascript-data-grid/row-ids/, https://www.ag-grid.com/javascript-data-grid/tree-data/, https://www.ag-grid.com/javascript-data-grid/tree-data-filtering/, https://www.ag-grid.com/javascript-data-grid/data-update-transactions/, https://www.ag-grid.com/javascript-data-grid/server-side-model-sorting/; https://tanstack.com/table/v8/docs/guide/sorting, https://tanstack.com/table/v8/docs/guide/grouping; https://mui.com/x/react-data-grid/filtering/, https://mui.com/x/react-data-grid/tree-data/, https://mui.com/x/react-data-grid/server-side-data/; https://doc.qt.io/qt-6/qsortfilterproxymodel.html; https://docs.oracle.com/javase/8/docs/api/javax/swing/table/TableRowSorter.html, https://docs.oracle.com/javase/8/docs/api/javax/swing/RowFilter.html; https://openjfx.io/javadoc/21/javafx.base/javafx/collections/transformation/SortedList.html; https://developer.apple.com/documentation/foundation/nssortdescriptor.

## 4. Intentional differences and rationale

| Difference | Rationale |
|---|---|
| Shaping is on `CollectionViewSource`, not a TableView-specific type | One shaping model for every items control, as in WPF. A table-specific `TableViewSource` was removed (§2.1). |
| New `SortDirection` with `None = 0` | `ListSortDirection` has no `None` and is not a WinRT type; `None = 0` follows the WinUI zero-value convention. Shared by the headless `TabularShaping` layer, not TableView-specific. |
| Single selection, `TableViewSelectionMode { None, Single }` | Multi-select needs an anchor/range model and gesture plumbing. A TableView-specific enum keeps `Multiple` from compiling and silently acting as `Single`; values match `ItemsViewSelectionMode`. |
| Read-only `SelectedItem`/`SelectedIndex`, index-based `Select` | `ItemsView` parity; avoids `Selector`'s deferral/coercion layer. `IndexOf` closes the item→index gap. |
| Projection index space includes group headers | Headers are rows in the virtualized list; one index space serves selection, reveal and UIA. WPF `DataGrid` and grouped `ListView` use data indexes (no header slots, collapsed items included) instead; `StartBringItemIntoView(Object)` and `IndexOf` cover the item-based cases (§6). |
| `Width : GridLength` | XAML-native `Pixel`/`Auto`/`*`. Auto semantics differ from `Grid` (grow-only, realized rows); see §6. |
| Per-column `FrozenEdge` instead of `FrozenColumnCount` | Leaves room for trailing pinning per column. |
| `Columns` order is display order, no `DisplayIndex` | One order to keep in sync: a user reorder moves the column in `Columns` and raises `ColumnReordered`; code reorders with ordinary collection operations. |
| Display-only settable `SortDirection` | Separates sort state (arrow) from sort execution, as WCT/AG Grid/TanStack/MUI do. |
| `CanUser*` gate user input only | WPF naming and semantics; programmatic APIs are the app's own decision. |
| No editing | Read-only table; the named scenarios need at most an app-owned rename (§2.5). Editing scenarios belong to a DataGrid-class control. |
| Containers and columns unsealed | WinUI container convention (`ItemContainer`, `TreeViewItem`); sealing later is breaking. |
| No row headers, no column virtualization | Target is ~5–50 columns; row headers out of scope (`HeadersVisibility` has no `Row`). |

## 5. Removed and rejected alternatives

| Proposal | Origin | Decision | Reason |
|---|---|---|---|
| Seal `TableViewColumn`, or add a cell-refresh hook | IDL feedback #6 | Hook added (`NotifyCellContentChanged`); stays unsealed | Derivation is a supported scenario. |
| Seal `TableViewTemplateColumn`, `TableViewRow`, `TableViewCellsPanel` | IDL feedback #7, #8, #29; stability review | Not taken | WinUI keeps containers and panels unsealed (`ItemContainer`, `TreeViewItem`, `NavigationViewItem`, `WrapPanel`). The gap is a row factory, not sealing (§6). |
| `TableViewTextColumn` (`Binding`, built-in `TextBox` editor) | API review 2026-11-11 | Not part of TableView | Overkill: a column type for one property. Display-only text is `TableViewColumn.DisplayMemberBinding` on the base column (WPF `GridViewColumn` precedent), so no new type; a styled text cell is a `TableViewTemplateColumn` with a bound `TextBlock` (TableView has no cell editing, §2.5). Unrealized rows are named from the visible columns' `DisplayMemberBinding` values (with their converters); columns without one contribute nothing, and a row with no such text falls back to the item's `ToString`. An editable text cell is an app-owned editor in a `CellTemplate`. |
| Settable `TableViewGroupHeader.IsExpanded` routed to the owner | TVS feedback (TreeView/Expander precedent); an earlier proposal | Rejected: read-only + `ExpandGroup`/`CollapseGroup` | Headers are pooled and re-created on every reshape; expansion is intent keyed by group identity, so the API takes a key on the owner. |
| Remove `TableViewGroupInfo.ItemCountText` | IDL feedback #23; an earlier proposal | Kept | A localized, culture-formatted string the group header template binds; `{Binding}` cannot reproduce the localized format. |
| Remove `TableViewGroupInfo.IsExpandable` | IDL feedback #24 (optional) | Kept | Not constant: empty groups make it vary; drives the `NotExpandable` state. |
| Cell editing API (`IsReadOnly`, `IsEditing`, `CommitEdit`/`CancelEdit`, edit events and args, `CellEditingTemplate`) | API review 2026-11-11 | Not part of TableView | See §2.5. |
| Rename `SortDirection` → `TableViewSortDirection`; reuse `ListSortDirection` | TVS feedback A12; precedent P14 | Not taken | Shared shaping enum; `None` is required. |
| `Select(Object)` | IDL feedback #4 | Not taken | `IndexOf` + `Select(Int32)` keeps one selection API (ItemsView). |
| Move peer ctors to a TestHooks IDL | Stability review | Not taken; owner-element ctors instead | `(TableViewColumnHeader)` and `(FrameworkElement)` owner ctors follow the WinUI peer convention and validate the owner. |
| Seal `TableViewCellAutomationPeer`/`TableViewColumnHeaderAutomationPeer` | Stability review; an earlier proposal | Rejected | Every WinUI peer is unsealed and C++/WinRT composition requires it; apps deriving a TableView may supply derived peers. |
| Keep `TableViewFrozenEdge.Trailing` as reserved | — | Removed | A shipped no-op cannot later change behaviour. |

## 6. Open questions and future work

| Topic | Problem | Direction |
|---|---|---|
| **Width / auto-fit** | `GridLength` cannot express size-to-header/cells or shrink; no programmatic re-fit; user resize writes `Pixel` to the dragged and earlier `*` columns, replacing bindings; no `ColumnResized`. | Decide before stabilizing: keep `GridLength` + additive `AutoFit()` and stop rewriting other columns, or introduce `TableViewLength`. |
| **`Sorted` origin** | `Sorted(null, None)` means clear-all; an app-declared source sort may need a distinct origin. | Add an origin/`IsCleared` field to `TableViewSortedEventArgs`. |
| **Row lifecycle events** | No prepared/cleared events and no way to supply a derived `TableViewRow`. | `RowPrepared`/`RowClearing` (ItemsRepeater/`LoadingRow` precedent) and/or a container factory. |
| **Current cell** | No `CurrentItem`/`CurrentColumn`/`CurrentCellChanged`. | Add together when a scenario needs them. |
| **Data-index APIs** | Every index API uses display-projection indexes (group-header slots, collapsed rows absent), which shift on any expand, collapse or reshape. | Open for API review: should `SelectedIndex`/`Select`/`IsSelected` use data indexes, as WPF `DataGrid` and grouped `ListView` do, or should data-index members (`GetItemFromDisplayIndex`, a data-index `Select`) be added beside them? `StartBringItemIntoView(Object)` is the item-based reveal. Today: call `IndexOf` immediately before use. |
| **Multi-select** | `Multiple`/`Extended`, `SelectedItems`, anchor model. | Append enum values; add `SelectedItems` with them. |
| **Column reorder: v1 scope** | An earlier API review draft moved reorder to "Not in this release" and asked whether a drag gesture or `MoveColumn` is needed for v1. | Task Manager's request (ADO 64665234) needs the gesture and `ColumnReordered`, not `MoveColumn`; both are in the IDL. |
| **Column reorder: programmatic moves** | Should a change the app makes to `Columns` raise `ColumnReordered`? | Proposed: no, as WCT `DataGrid` raises it for user gestures only. |
| **Column reorder: locked-column holds** | A user reorder keeps the holds a user resize put on locked `*` columns, though a held column may now sit after the resized one. | Keep, or re-derive the holds for the new order. |
| **Column reorder: veto and per-column lock** | No cancellable `ColumnReordering` (and its re-entrancy rules) and no `TableViewColumn.CanReorder`; `ColumnReordered` is raised after the move. | Add later if a scenario needs them; both are additive. |
| **`TableViewSelectionMode` vs reuse** | A third selection-mode enum in the namespace (§4). | Alternative: `ItemsViewSelectionMode`, with `Multiple`/`Extended` rejected by `E_INVALIDARG` until implemented. |
| **`StartBringItemIntoView` overloads** | Same-arity overloads: a C# item that converts implicitly to `Int32` binds to the index overload (cast to `object`). | Project the item version under its ABI name `StartBringItemIntoViewByItem` instead. |
| **Incremental loading** | No `ISupportIncrementalLoading` story. | Define how the shaped projection interacts with partial data. |
| **`CollectionViewSource` interop** | `TableView.ItemsSource` accepts an `ICollectionView` such as `CollectionViewSource.View`; `CollectionGroups` become group header rows (§2.6), and a header sort writes `SortDescriptions` or `CustomSort` through `ICollectionViewShaping` (§2.3). `TableViewSource` is removed. Still open: the `CollectionViewSource` object itself is not a collection (bind its `View`); current-item sync. | Hierarchy on CVS is `CollectionViewSource.HierarchyDescription` (no grouping with it yet). CVS shaping gaps are tracked in [CollectionViewSource shaping: Out of scope](../CollectionViewSourceShaping.md#out-of-scope). |
| **Hierarchy identity scope** | Built-in expansion intent follows surviving objects; re-created equal-ID items are new nodes. | Confirmed scope: no identity selector or application-key restoration. Custom `ICollectionViewHierarchy` providers may continue to supply keys. |
| Peer `ClassName` | Mixed fully qualified vs short names. | Pick one before stabilizing. |
| Theme keys / template parts | Which `TabularSurface*`/`TableView*` keys and parts are contract. | Publish the supported list. |
| `TableViewRowTemplateSelector` | `[MUX_INTERNAL]` type in the public namespace. | Move to `Microsoft.UI.Private.Controls`. |
| Tabular resource/provider names | `TabularControlsResources` vs `XamlControlsTabularXamlMetaDataProvider` vs MUXC names. | Settle before stabilizing. |
