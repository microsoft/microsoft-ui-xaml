# TableView — Functional Spec

> Engineering-relevant requirements and scope. Business and compete analysis is owned by the feature team.

## Purpose

`TableView` is a lightweight, production-grade tabular control for WinUI 3 that modernizes
Windows Shell surfaces (DUI → WinUI 3) and targets parity with **Task Manager** and
**File Explorer** details view. It is a **read-only-first** presentation control — **not** a
full `DataGrid` replacement.

## Goals

- Row/column layout over an `ObservableCollection`-backed model with live, incremental
  updates (add/remove/update) without a full re-render.
- Row virtualization with smooth scrolling: **≥30 FPS at ~500 rows**, low input latency.
- Accessibility: UIA Grid/Table/Selection patterns + Narrator, keyboard parity.
- Light / Dark / High Contrast theming.

## Functional requirements

Status is **v1** (in this release), **deferred** (may come later) or **out of scope**. Behaviour
is specified in the [API spec](../../api-specs/TableView/TableView-spec.md); this list links there.

### Core control & data model
- Explicit column model (no auto-generation). — **v1**
- `ObservableCollection`-backed `ItemsSource`, or an `ICollectionView` such as `CollectionViewSource.View`,
  shown as the view shapes it; incremental add/remove/update. See
  [Using a CollectionViewSource](../../api-specs/TableView/TableView-spec.md#using-a-collectionviewsource). — **v1**
- Read-only: cells are display-only and there is no edit mode (see [Editing](#editing)). — **v1**
- Custom cell templates (`TableViewTemplateColumn`) and template-free text cells
  (`TableViewColumn.DisplayMemberBinding`). — **v1**
- Built-in text column (`TableViewTextColumn`). — **out of scope**:
  [not part of TableView](../../api-specs/TableView/TableView-spec.md#tableviewtextcolumn-is-not-part-of-tableview)

### Column capabilities
- Width + `MinWidth`/`MaxWidth` (`Pixel`, `Auto`, `*`) and user resize. See
  [Resizing columns](../../api-specs/TableView/TableView-spec.md#resizing-columns). — **v1**
- User reorder, opt-in through `CanUserReorderColumns` (header drag or
  <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>Left</kbd>/<kbd>Right</kbd>), with `ColumnReordered` so the app
  can persist the order. See [Reordering columns](../../api-specs/TableView/TableView-spec.md#reordering-columns). — **v1**
- Show/hide via `Visibility`. — **v1**
- Sticky (always-visible) header. — **v1**
- Single-column sort (`SortByColumn` / header invoke). See
  [Sort keys](../../api-specs/TableView/TableView-spec.md#sort-keys). — **v1**
- Gridlines via `GridLinesVisibility` (theme-resource driven). — **v1**
- Leading-prefix frozen columns. — **v1**; trailing frozen columns — **deferred**
- Multi-column sort. — **deferred**

### Rows
- Single selection (`TableViewSelectionMode` `None`/`Single`). — **v1**; multiple/extended selection — **deferred**
- Checkbox selection (File Explorer). — **deferred** (no API; needs multiple selection)
- Grouping with expand/collapse group headers, declared on the view. See [Grouping](#grouping). — **v1**
- Tree rows: a view with `CollectionViewSource.HierarchyDescription` is shown as expandable rows
  (`ExpandRow`/`CollapseRow`/`ExpandAllRows`/`CollapseAllRows`, `TableViewRow.Level`); a view cannot group and
  build a hierarchy at once. See [Hierarchical rows](../../api-specs/TableView/TableView-spec.md#hierarchical-rows). — **v1**
- Live shaping (a `PropertyChanged` that moves a sort, filter or group value) through the view's
  `IsLiveSortingRequested`/`IsLiveFilteringRequested`/`IsLiveGroupingRequested`; TableView follows the view's
  moves. Without it, call `Refresh()`. — **v1**
- Per-row/cell context menus, column-header menus, and table fallback. See [Context menus](#context-menus). — **v1**
- Row drag-drop, marquee selection. — **out of scope**

### Grouping

Grouping is declared on the data, not on the control: the control renders the groups a
`CollectionViewSource` view publishes. See
[Grouping rows](../../api-specs/TableView/TableView-spec.md#grouping-rows) and
[Using a CollectionViewSource](../../api-specs/TableView/TableView-spec.md#using-a-collectionviewsource).

- `GroupDescriptions` levels (nested group headers) or a pre-grouped `IsSourceGrouped` view; the view owns
  filter, sort and group order. — **v1**
- Expand/collapse by pointer, keyboard, UIA `ExpandCollapse`, `ExpandGroup`/`CollapseGroup` and
  `ExpandAllGroups`/`CollapseAllGroups`; expansion is intent keyed by group key, so it survives a re-sort,
  re-filter or refresh. — **v1**
- `GroupHeaderTemplate` over `TableViewGroupInfo`. — **v1**
- A column sort reshapes a view that implements `ICollectionViewShaping`; for any other view, including an
  `IsSourceGrouped` view, it raises `Sorting` only. Current-item synchronization — **out of scope**
- Group-level aggregates/summaries; incremental (non-rebuild) maintenance of grouped rows. — **deferred**

### Editing

TableView has no editing API, edit mode or built-in editors; editing belongs to a DataGrid-class control. See
[Editing is not part of TableView](../../api-specs/TableView/TableView-spec.md#editing-is-not-part-of-tableview).

- Live controls inside a `CellTemplate` (check box, picker, combo box), bound by the app. — **v1**
- App-owned rename of one field. See
  [Rename-in-place guidance](../../api-specs/TableView/TableView-spec.md#rename-in-place-guidance). — **v1**
- Cell editing (edit gestures, `BeginEdit`, edit events, validation, row transactions). — **out of scope**

### Virtualization & performance
- Row virtualization (realize only visible rows + cache). — **v1**
- ≥30 FPS smooth scroll at 400–500 rows; high-frequency updates (Task Manager metrics); low latency. — **v1**
- Column virtualization intentionally omitted (typical ~5–50 columns).

### Styling & theming
- Light / Dark / High Contrast theme resources. See
  [Theme customization](../../api-specs/TableView/TableView-spec.md#theme-customization). — **v1**
- Cell-level styling through `TableViewTemplateColumn`. — **v1**; a per-column alignment/weight API — **deferred**

### Tooltips
- Cell tooltips, opt-in via `TableViewColumn.CellToolTipBinding`; needed because text cells trim with an
  ellipsis. See [Cell tooltips](../../api-specs/TableView/TableView-spec.md#cell-tooltips). — **v1**
- Column header tooltips via `TableViewColumn.HeaderToolTip`. See
  [Column header tooltips](../../api-specs/TableView/TableView-spec.md#column-header-tooltips). — **v1**
- String tooltip content is reported to UIA as help text, without repeating the cell's own text. — **v1**
- Group-header tooltips. — **deferred**: an app puts a tooltip in its `GroupHeaderTemplate`.

> Tooltips are **not** gated on text truncation. No WinUI control keys tooltips off `IsTextTrimmed`; the shipped pattern is to gate on a cheap content predicate (non-empty string) or an explicit opt-in.

### Context menus

- `TableViewColumn.CellContextFlyout` and `HeaderContextFlyout`, with fallback to row and table
  `ContextFlyout`. — **v1**
- Cell menu items inherit the requested row's item; group-header menus inherit `TableViewGroupInfo`. — **v1**
- Right-click, press-and-hold, <kbd>Shift</kbd>+<kbd>F10</kbd>, Menu key and UIA `ShowContextMenu`; opening a
  menu focuses its target without changing selection. — **v1**
- Resolution order, data context and targeting:
  [Context menus](../../api-specs/TableView/TableView-spec.md#context-menus).

### Accessibility (UIA)
- Grid/Table/Selection peers; row `SelectionItem` (+ `ExpandCollapse` on tree rows); column header `Invoke`
  (sort); group header `ExpandCollapse`. See
  [Automation peers](../../api-specs/TableView/TableView-spec.md#automation-peers-tableviewrowcellcolumnheader). — **v1**
- Narrator, keyboard navigation parity, sort and column-reorder announcements. — **v1**

### Keyboard focus and accessibility model

The whole `TableView` is one tab stop: the column header row. `Tab` and `Shift+Tab` land on the
header in the current column, else the first actionable one; the next `Tab` leaves the table.
`Down` moves into the rows (the remembered row if in view, else the selected row, else the first row
in view; a row selected after the remembered one wins), and `Up` from the first row returns to the
header row. When no header is actionable or headers are hidden, the rows are the stop, entered in
the same order; an empty table's `EmptyTemplate` content is the stop instead (its last control for
`Shift+Tab`).

Takes keyboard focus:

- Actionable headers: sort (with a sort key), resize (while the column can actually be resized),
  reorder (while `CanUserReorderColumns` is true and the column has a position it may move to), context menu,
  tooltip, or interactive content.
- Rows.
- Actionable cells: interactive content (a control, an inline `Hyperlink`, or a nested
  `TableView`), context menu, or tooltip. A plain text cell is not actionable.

Nothing else: `Focus()` on an inactive header or cell does not move focus there, and UIA `SetFocus`
fails with `UIA_E_INVALIDOPERATION`.

Controls in a cell: `Enter` moves into them, `Esc` returns to the cell.

Tree rows add `Right`/`Left` (expand/collapse) and `*` (expand the subtree); see
[Hierarchical rows](../../api-specs/TableView/TableView-spec.md#hierarchical-rows).

Screen readers still reach inactive headers and cells: they stay in the UIA grid (`GridItem`,
`TableItem`, header association), so the row name, scan mode, and Narrator table navigation
(`Ctrl+Alt+Arrow`) read them.

Why: Windows guidance asks for one tab stop per collection and tab stops only for actionable items
([Keyboard interactions](https://learn.microsoft.com/windows/apps/design/input/keyboard-interactions)),
and APG lets header cells that don't sort or filter stay unfocusable
([APG grid pattern](https://www.w3.org/WAI/ARIA/apg/patterns/grid/)). Making inactive data cells
unfocusable deliberately departs from APG's focusable-cell advice; screen readers reach them
through table navigation instead.

### Reliability & servicing
- Deterministic behavior, unit-test coverage, SFI/security compliance, post-adoption API stability.

## References

- API surface + samples: [`TableView-spec.md`](../../api-specs/TableView/TableView-spec.md)
- Design (layout + implementation): [`TableView-dev-spec.md`](./TableView-dev-spec.md)
- API review record: [`TableView-API-Review.md`](./TableView-API-Review.md)
- Data shaping and hierarchy: [`CollectionViewSourceShaping.md`](../CollectionViewSourceShaping.md)

Planning material that is not in this repository — the v1 scope and API-parity document, the
functional 1-pager, and the MLP requirements matrix — is owned by the feature team.
