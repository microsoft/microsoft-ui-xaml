<!-- The purpose of this document is to describe the design and implementation of a new WinUI control.
     This document contains architectural and implementation details that do not appear in the functional spec. -->

# Description

`TableView` is a virtualized tabular control that ships in `Microsoft.UI.Xaml.Controls.Tabular.dll`. It renders an `ItemsSource` as rows and generates one cell per realized row and column from `Columns`. It is read-only: cell editing is deferred to V2 / a future DataGrid (see [Editing](#editing)).

It provides column width sizing, row virtualization, leading frozen columns, single-row selection, single-column, control-driven sorting, filtering, grouping (nested when the view has several `GroupDescriptions`), column resize, opt-in user column reorder (proposed, pending API review), cell-level keyboard navigation and a UIA grid/table model.

# Design considerations

`TableView` is a flat table renderer, not a full data grid. It targets many rows and a small-to-medium column count.

**WPF migration.** The API keeps WPF `DataGrid` concepts where they help:

- `TableViewColumn.CellToolTipBinding` is a plain CLR property, like `DataGridBoundColumn.Binding`.
- `TableViewHeadersVisibility` has only `None` and `Column`; row headers are out of scope.
- `TableViewGridLinesVisibility` keeps WPF's names and values, so persisted casts round-trip.
- `Width` is a `GridLength`, so XAML can express `Pixel`, `Auto` and `*`.

**Frozen columns** are a contiguous leading prefix.

**Groups are a separate container kind.** A group header is a `TableViewGroupHeader` interleaved into the flat row list, not a nesting level, so `TableViewRow` never needs an "am I a header?" branch.

**`TableViewRow` is public and unsealed** although its properties are read-only. It is the realized row container (like `ListViewItem`), and the public row automation peer constructor takes it.

**One built-in column type.** `TableViewTemplateColumn` hosts any visual through `CellTemplate`; a text cell is `TableViewColumn.DisplayMemberBinding` text or a template whose root is a bound `TextBlock`. A built-in text column is deferred to V2 (API spec, TableViewTextColumn (deferred)). Without a `CellTemplate` or `DisplayMemberBinding` it renders an empty cell, not `ToString()`, as in WPF, so type names never leak into cells. Zero-configuration display belongs to a future `AutoGenerateColumns`.

# Functional spec link

- [Functional spec](TableView-functional-spec.md) and [API spec](../../api-specs/TableView/TableView-spec.md)

# Architectural overview

`TableView` owns columns, row realization, the header band, scroll sync, frozen columns, sort, selection, keyboard navigation and the UIA root. Data shaping has one engine, the framework `CollectionViewSource` view; TableView only turns the view's items into rows:

```text
TableView / RowMetadataProvider                    consume visible rows and metadata
    ↑
TableViewRowFlattener (internal)                   publishes flat or grouped rows over the view
    ↑
ICollectionView                                    sorts, filters and groups (an internal CollectionViewSource
                                                   over a plain collection, or the app's view)
```

Arrows show data flow, not ownership. Like WPF's `ItemsControl`, `TableView` shows every `ItemsSource` through a view: an `ICollectionView` is used as it is, and any other collection is wrapped in an internal `CollectionViewSource` whose `View` `TableView` shows. Header sorts write the column's sort to the view's `ICollectionViewShaping` (`SortDescriptions`, or `CustomSort` for a `CustomSortComparer` column); a view without it (an app's own view, an `IsSourceGrouped` view) gets `Sorting` only and sorts itself. Flat rows are the view itself, so its fine-grained changes reach the repeater; `TableViewRowFlattener` reads a grouped view's `CollectionGroups` into header and data rows. `TabularShaping` (`RowExpansionModel`, value keys, the group contract, `SortDirection`) has no dependency on the control. There is no public shaping type: apps shape data with `CollectionViewSource` (there is no public `TableViewSource`). See [One engine](#one-engine-every-itemssource-goes-through-a-view).

## Key public components

| Type | Kind | Role |
|---|---|---|
| `TableView` | unsealed `Control` | The table. Content property is `Columns`. |
| `TableViewColumn` | unsealed `DependencyObject` | Width, header, sort, freeze, read-only, cell factory (`GenerateElementCore`). |
| `TableViewTemplateColumn` | unsealed column | Templated cells, including text cells. |
| `TableViewRow` | unsealed `Control` | Realized data row. `IsSelected` is read-only. |
| `TableViewGroupHeader` | unsealed `ContentControl` | Realized group band. `IsExpanded`/`IsExpandable` are read-only; activation calls the owning `TableView`, which raises `GroupExpanding`/`GroupCollapsed`. |
| `TableViewColumnHeader` | sealed `ContentControl` | One per column, created only by `TableView`. |
| `TableViewCellsPanel` | unsealed `Panel` | Hosts header and row cells and keeps columns aligned. |
| `TableViewGroupInfo` | `INotifyPropertyChanged` | Group-header content. |
| Five automation peers | unsealed; each public constructor takes only the owner element (the cell peer validates that its `FrameworkElement` is a TableView cell) | See [Accessibility](#accessibility). |

The full surface, including event args and enums, is in `TableView.idl` and `TabularShaping/SortDirection.idl`, and in the [API spec](../../api-specs/TableView/TableView-spec.md). The proposed stable surface, its contracts and parity are reviewed in the [API review](TableView-API-Review.md).

## Key internal components

| Component | Role |
|---|---|
| `TableViewCell` | Cell wrapper: a single-child `Grid` (`Border` is sealed) whose `Tag` is the column. The cell's keyboard and UIA focus target. |
| `TableViewRowTemplateSelector` | `[MUX_INTERNAL]`. Picks the row or group-header template, so `ItemsRepeater` keeps one recycle pool per kind. |
| `TableViewRowInfo`, `RowMetadataProvider` | Row kind, level and position metadata, and the row and group identity contract. |
| `GridCoordinateHelper` | Row/column ↔ index math for keyboard navigation. Not projected. |
| `TableView_ContextMenu.cpp`, `TableViewToolTipHelpers.h` | Context-flyout resolution and cell tooltips. |
| `TableViewRowFlattener` | Non-projected row generator over the view `TableView` shows: flat rows (the view itself) or grouped rows, read from the view's `CollectionGroups` and their subgroups with a group identity by key value, following their changes. Never sorts, filters or groups. |
| `ResizeGripper` | Framework-internal drag primitive (see [Column resize](#column-resize)). |
| `RowExpansionModel` | Expand/collapse intent for groups. |

## Visual tree

```text
TableView
└─ Border (chrome; CornerRadius = ControlCornerRadius)
   └─ Grid: Row 0 = Auto (header band), Row 1 = * (body band)
      ├─ Border PART_HeaderRow                    header background; contains overlaid PART_HeaderGridLine
      │  └─ ScrollViewer PART_HeaderScroller      no user scrolling; H offset driven from the body
      │     └─ TableViewCellsPanel PART_HeaderHost   one TableViewColumnHeader per column
      └─ ScrollViewer PART_BodyScroller           H + V, auto scrollbars
         └─ Grid PART_BodyContent
            ├─ ItemsRepeater PART_RowsRepeater    vertical StackLayout, VerticalCacheLength 2.0
            └─ ContentControl PART_EmptyStatePresenter   overlay, Collapsed unless empty

TableViewRow
└─ Grid
   ├─ Border PART_RootBorder                      rounded background, same separator inset as PART_RowChrome
   ├─ Border (layout padding)
   │  └─ Grid
   │     └─ ContentPresenter PART_CellForegroundPresenter   foreground for Selected* states
   │        └─ Grid
   │           └─ TableViewCellsPanel PART_CellsHost         one TableViewCell per column
   ├─ Border PART_GridLineBorder                  1px bottom gridline, not hit-testable
   └─ Grid PART_RowChrome                         native-focus target, excludes horizontal separators
      └─ Border PART_SelectionIndicator           rounded whole-row outline, Opacity 0 unless Selected*
```

`RebuildHeaders` and `RebuildCells` create one header or cell per non-null column, in `Columns` order. A cell hosts the element from the column's `GenerateElementCore(dataItem)`. `TableView` sets `PART_RowsRepeater.ItemTemplate` (the selector needs an owner XAML cannot supply) and owns its `ItemsSource`.

**Header focus survives a rebuild.** `RebuildHeaders` restores header focus by column identity through `RestoreHeaderFocus`. If the focused column was removed, focus falls back to the first visible header, else to the body. Separately, hiding the focused column is handled by `OnColumnVisibilityChanged`, which moves focus to the next visible header, or to the previous one when it was last.
# Performance considerations

- **No column virtualization.** Each realized row renders a cell per non-null column, which suits tables of about 5 to 50 columns, not spreadsheet scale (100+).
- **Row virtualization.** Rows in the viewport plus one viewport of cache above and below (`VerticalCacheLength` 2.0) are realized. `StackLayout` handles variable row heights.
- **Grouping** rebuilds the projection on each source change, O(N).
- **Live shaping** coalesces to one reshape per dispatcher turn; each reshape re-reads every item.
- The functional spec targets at least 30 FPS scrolling at about 500 rows.

# Debugging and telemetry considerations

- **Trace keyword:** `KEYWORD_TABLEVIEW` (`0x0000000000020000`) in `Telemetry/MuxcTraceLogging.h`. Under `MUXCONTROLS_TABULAR`, Tabular uses its own provider names (`Microsoft.UI.Xaml.Controls.Tabular`, `.Perf`, `.Debug`).
- **Telemetry:** `TableViewTelemetry.cpp` writes one `TableView_SessionSummary` per loaded session (operation counts, at `Unloaded`) and a local-only `TableView_Error`.
- **RuntimeProfiler:** `ProfId_TableView`, marked in the constructor.
- **Test in production:** `TableViewTip.h`/`TableViewTipTests.h` define a setup test per template application and a test per key operation. `TableView.TestInProduction.props` picks the TiP library or a stub.

## Gesture recognizer handling

- **`ResizeGripper`** reads manipulation events, so touch, pen and multi-pointer arbitration come from the gesture recognizer. `ManipulationMode` (one translate axis) is set in the constructor, so a failed style load cannot disable resize. Because the gripper moves with the edge it drags, deltas are measured in `ManipulationContainer`, which `TableView` sets to itself (the primitive falls back to the `XamlRoot` content), not the gripper. Only the mouse is captured, so touch can still pan an ancestor `ScrollViewer`.

# Implementation details

## Column layout and width sizing

Width resolution is a **table-level** decision, made once per layout pass in `TableView::MeasureOverride` (engine in `TableView_Layout.cpp`):

1. **Measure and cache.** Each realized `TableViewCellsPanel` measures its `Auto` cells unconstrained and caches the width per column (`MeasuredWidthForColumn`). If the column is narrower, the cell is re-measured at the column width so ellipsized content and the right gridline stay in the slot. `Pixel` and `*` cells are measured once at the resolved width, and collapsed columns at zero.
2. **Resolve.** `ResolveColumnWidths` takes the largest cached width per column across the header and realized rows and writes `ActualWidth`. `*` columns share the viewport left after fixed columns, with `MinWidth`/`MaxWidth` clamping and re-division (WPF's `ComputeStarColumnWidths` shape).
3. **Share.** If a width changed, `TableView` invalidates the header and row panels directly.
4. **Arrange.** Each panel places cells at `ActualWidth`. Cells have no `Width` binding.

Cells only measure and cache; they never push a width. Every panel reads the same `ActualWidth`, so columns stay aligned without cross-row coordination. The default `Width` is 120 px, `MinWidth` 20 and `MaxWidth` unbounded.

**`Auto` rows are grow-only.** For an `Auto` column, `ActualWidth` is the maximum of the current header measurement and a grow-only maximum measured across realized row cells. The row maximum resets only at a data-set boundary, so scrolling never narrows a column; the header measurement remains current and is zero while headers are hidden, so a shorter header or turning off sorting can narrow it.

**Data-set boundaries** reset the row maximum: an `ItemsSource` change or a `Reset` of `Columns` for every column, and a `CellTemplate` or `Header` change for that column. Filtering, an in-place items `Reset`, `Density`, `MinWidth`/`MaxWidth` and adding or removing a column are not boundaries.

**`*` needs a finite width.** The body is measured at infinite width, so the engine reads `ScrollViewer.ViewportWidth` and re-resolves on the body scroller's `SizeChanged`.

## Column resize

Resize is split between a primitive and the table. **The primitive owns** the gesture: hit target, cursor, visual states, `IsDragging`, a 0.5 DIP deadband, rejection of non-finite deltas, re-entrancy guards and cancel. It reports a logical delta (positive grows in reading order; only the horizontal axis mirrors under RTL). **The table owns** every policy: whether a column gets a gripper (`CanUserResizeColumns` and `CanUserResize`, both default `true`), its width (`TableViewResizeGripperWidth`, 8), the anchor, clamping, writing `Width`, reverting on cancel and the UIA announcement. The gripper owns no width state, because `TableViewColumn` already does.

**Protocol.** `BeginDrag()`, `DragDelta` (`Delta`, `TotalDelta`), then `EndDrag(canceled)`. `DragCompleted.Canceled` marks a torn-down gesture (Escape, lost capture, disabled, unloaded); the table then restores the authored `GridLength`, so a canceled drag never pins an `Auto` or `*` column. The drag methods are public so keyboard resize raises the same events.

**Naming.** `DragOrientation` is the axis the drag is measured along, the opposite of the Windows Community Toolkit's `SizerBase.Orientation`, hence the distinct name. `OwnerName` qualifies the peer's name ("Price, Resize gripper") and is declared rather than read from `Tag`, which a host may already use.

**Keyboard.** The column header is the keyboard target; the gripper is not a tab stop. `Alt+Left`/`Alt+Right` on a header call `TryKeyboardStep`, which owns direction, the RTL mirror, `KeyboardIncrement` (8) and the `Shift` multiplier (4×). `Alt` is the only resize modifier, as in WPF.

**Double-click to fit.** A mouse double-click on a gripper (counted by the table from `PointerPressed`, handled events too, with press positions compared relative to the `XamlRoot` content, the space of the system double-click rectangle, so the tolerance holds under an ancestor scale) sets the column's `Width` in pixels, even when that leaves an `Auto` or `*` column's size unchanged, to the widest of its header and realized cells measured unconstrained, through the same `BeginDrag`/`TryDrag`/`EndDrag` path, so the gates, announcement and bounds match a drag: `MinWidth`/`MaxWidth` and `ResizeBoundsForColumn` (shrink-only with no donor, capped by the donor), so the result can be narrower than the content.

**Bounds.** `ResizeBoundsForColumn` applies three rules derived by measuring WPF `DataGrid`:

1. **Donor.** Only a resizable `*` column after the dragged one can give width, because only `*` columns are re-divided.
2. **Direction.** `*` columns before the divider are frozen at their rendered width (`FreezeColumnsBeforeResize`).
3. **Ownership.** A `*` column can only take from another `*` column. A `Pixel` or `Auto` column may still shrink with no donor.

| Condition | Outcome |
|---|---|
| No `*` column | Unbounded; the body scrolls |
| A donor exists | Capped at viewport minus reserved widths |
| No donor, dragged column is `*` | Pinned: no gripper |
| No donor, dragged column is `Pixel`/`Auto` | Shrink-only |

A column with `MinWidth` ≥ `MaxWidth` is also pinned. `IsColumnResizePinned` is shared by the bounds and gripper visibility. It is re-evaluated when `Width`, `MinWidth`, `MaxWidth`, `Visibility` or `CanUserResize` changes; size changes apply on `DragCompleted`, not mid-drag.

**Locked `*` columns.** A `*` column with `CanUserResize="False"` is sized from its *authored share* (its factor in the layout with every column at its authored `Width`) while that fits. It cannot take a `Pixel` `Width` without being counted twice, so rule 2 gives it a *resize hold* (`m_lockedColumnHolds`) instead:

- **Start.** The first write of a resize (pointer, keyboard, UIA or double-click fit) holds every locked `*` column before the resized one at its `ActualWidth`, recording the `Auto` columns' total width and `LockedColumnHoldsSignature()`. Resizing an `Auto` column drops its width from the recorded `Auto` total, because it turns `Pixel`.
- **End.** `ExpireLockedColumnHolds` runs when a column's `MinWidth`, `MaxWidth`, authored `Width`, `Visibility` or `CanUserResize`, the `Columns` collection or `ItemsSource` changes. `ResolveColumnWidths` also drops the holds when the signature (viewport width plus those inputs) no longer matches, or when the `Auto` columns have grown past the recorded total and the held layout no longer fits.
- **Cancel.** A canceled drag puts back the holds that were in place before its first write.

## Column reorder

Reorder is opt-in (`CanUserReorderColumns`, default `false`) and lives in `TableView_ColumnReorder.cpp`. The public contract, and what was deferred, is in the API spec's [Reordering columns](../../api-specs/TableView/TableView-spec.md#reordering-columns).

**One apply path.** Pointer and keyboard both end in `TryReorderColumn(column, slot)`, which validates the slot, and applies `Columns.RemoveAt` + `InsertAt` of the same column, the programmatic path apps already use. While that runs, `OnColumnsVectorChanged` treats the moving column's own remove and insert as a move: its `Auto` accumulator is kept, its header cell is not released, so focus is not pushed to a neighbor in between, and the locked-column holds of a user resize are kept (their signature sums per-column hashes, so it does not depend on order). Any other change in between is handled as usual. Sort state follows through the existing `RestoreSortOfMovedColumn`. The column cursor and the remembered body focus are visible indexes, so they are moved to their column's new index, and a focused body cell that was in the moved column, or lost focus in the move, is refocused through `BeginPendingBodyFocus` in its original focus state once its row has laid out the cell. The headers are then rebuilt synchronously, which restores focus to the moved header, cancels the queued rebuild, and lets the next key press read the new order. The UIA notification (through `RaiseTableViewNotification`, shared with the width and sort announcements) and then `ColumnReordered` follow. `VectorChanged` handlers run between the two calls and can change `Columns`: if after `RemoveAt` the vector was replaced or the column is back in it, the move stops there and raises nothing; otherwise the column is inserted at the target index, clamped to the vector's size. An app vector can throw after applying a change, so after a throwing `RemoveAt` or `InsertAt` the column is put back at its old index only if it is missing from the same vector. Every bail-out is reported to telemetry (`ColumnReorder`), and no fault escapes the input handler. A failed synchronous header rebuild queues another.

**Frozen boundary.** A target is allowed only if every column's membership in the frozen prefix is the same before and after the move, checked by simulating the new order (`IsColumnMoveAllowed`). That rule covers the boundary in both directions and the non-prefix `Leading` columns that the prefix rule ignores, without special cases.

**Slots, not indexes.** The gesture picks a slot among the *visible* columns other than the dragged one; slot `k` maps to "directly before visible column `k`", or "after the last visible column". Collapsed columns therefore never become drop targets and keep their place. The allowed slots are contiguous around the column's own slot, so a drag computes the range `[min, max]` once when it starts and clamps to it; a header with no allowed neighbouring slot is not actionable.

**Pointer.**

- **Input.** The drag is the header host's manipulation, as the resize gripper's is. While `CanUserReorderColumns` is true, `PART_HeaderHost` has `ManipulationMode = System | TranslateX` (its own local value is restored on unhook), so the gesture recognizer owns the threshold, mouse, touch and pen take one path, and an ancestor vertical `ScrollViewer` still takes vertical pans.
- **Press.** A `PointerPressed` handler (handled events too, so it can clear a stale press) records the pressed header unless the press was handled, so gripper and interactive-content presses stay theirs; the gripper's own manipulation is handled before it reaches the host.
- **Start.** `ManipulationStarted` begins the drag. It snapshots the allowed slots and the other headers' edges in the header row's logical coordinates (RTL needs no case; the manipulation's physical translation is mirrored). It is refused while the body is panned or the header offset has not caught up with the body, because the band is then placed by compositor `Translation`, which `TransformToVisual` does not see. It captures a mouse pointer on the host and attaches the `Esc` hook.
- **Frozen band.** When a scrolling column moves and the band is scrolled, the pointer and the dragged header are clamped to the frozen band's trailing edge, and columns hidden under it are skipped.
- **Move and drop.** `ManipulationDelta` updates the preview; `ManipulationCompleted` drops.
- **Cancel.** `Esc` uses `DragEscapeHook` (`controls/dev/ResizeGripper`), the handled-events-too `KeyDown` hook on the `XamlRoot` content that the resize gripper also uses. A change to `Columns`, a column's `Visibility` or `FrozenEdge`, `CanUserReorderColumns`, unloading, a new template, a cancel of the drag's own pointer or the host losing its capture cancels. A header scroll, a body pan, starting the header scroll animation, a header rebuild (`RebuildHeadersCore`: `Density`, sort/resize switches, header content or style) and a layout change seen by `RefreshFrozenColumns` (`ColumnReorderLayoutChanged`: any measured header's column `ActualWidth`, the frozen width or the body offset moving by 0.5 px or more) also cancel; all but the scroll animation can arrive inside layout, where releasing capture fail-fasts, so they mark the drag stale and cancel on the next tick (matched by a drag generation). Later manipulation events are ignored.
- **Tap.** A drag suppresses the header's next `Tapped`, so the drop does not also sort.

**Visuals.** As in File Explorer and Task Manager, the source header follows the pointer by its own `Translation` at `Canvas.ZIndex` 2, kept `Pressed`, clamped to the header row and to its side of the frozen band; a header is passed once the pointer enters it and slides by the source's width with `ListView`'s DragBetween timing (200 ms, cubic-bezier(0.1, 0.9, 0.2, 1)), retargeting from its current value. Every write adds to the header's pre-drag `Translation`, so frozen headers keep their pin, and while the drag lasts `RefreshFrozenColumns` leaves the header cells alone; a change to the widths, the frozen band, the scroll offset or the header cells cancels the drag. Every end of the drag re-runs `ApplyFrozenColumnLayout` on the header cells, which restores each pin, clip and ZIndex before a drop's remove and insert; the body never moves.

**Keyboard.** `Ctrl+Shift+Left/Right` on a header moves it by one visible position, mirrored under RTL. It runs after the resize chord and before header navigation, which ignores `Ctrl`. While reorder is enabled, the chord is consumed on any header, moved or not, so it cannot fall through to focus navigation.

**Testing.** `TableViewTestHooks` (private namespace, `MUX_INTERNAL`) runs the press, `ManipulationDelta` and `ManipulationCompleted` steps without a pointer, as a touch drag does (nothing is captured), so API tests can move, preview and cancel a drag deterministically. Tests that need the real pointer or keyboard path inject input and report Skipped where it cannot reach the test window.

## Row virtualization and recycling

On recycle, `ItemsRepeater` re-points a row's `DataContext`, and cells update **reactively** through inheritance and bindings. Cells are never re-stamped, because changing a live cell during the repeater's measure re-enters layout and fails fast.

- `TableViewTemplateColumn` binds `ContentPresenter.Content` to the cell wrapper's inherited `DataContext`, because a `ContentPresenter` sets its own `DataContext` to its `Content`.
- **Custom columns** must bind to the inherited `DataContext` and not set a local one. `dataItem` is for initial setup only; content that bakes it in (or initializes once, in `Loaded` or with `x:Bind` `OneTime`) shows the previous item after a scroll.

`RebuildCells` runs only for structural changes (columns, templates, density). A column content change (`NotifyCellContentChanged`, `DisplayMemberBinding`, `CellTemplate`, `CellToolTipBinding`) regenerates that column's realized cells through `TableView::RegenerateColumnCells`, posted once per dispatcher turn on a live table. A throw from `GenerateElementCore` there is caught and logged after the other rows are regenerated, and the change stays pending. A column re-attached with a change still pending (`Columns.SetAt(i, column)`, or a move to another table) reschedules it through `ScheduleColumnCellRegeneration` once `OnColumnsVectorChanged` has tracked the change, so `GenerateElementCore` never runs inside the `Columns` change. A normal recycle keeps the existing cells (they update through bindings) and refreshes per-row chrome (frozen pinning, gridlines, banding, tooltips, the lead-cell offset under group headers and selection state). Exception: when cell automation peers exist and the row is re-bound to a different item, the cells are cleared and rebuilt.

## Scrolling: sticky headers and frozen leading columns

**Sticky headers.** `PART_HeaderScroller` has user scrolling disabled. `TableView` calls `ChangeView` on it from `PART_BodyScroller.ViewChanged`. The sync is one-way and skips differences under 0.5 px. That offset is what hit-testing, UIA and `TransformToVisual` see. Touch and precision-touchpad pans move the body on the compositor before `ViewChanged` reaches the UI thread, so an `ExpressionAnimation` on `PART_HeaderHost.Translation` adds the difference in the same frame: the body manipulation property set's `Translation.X` plus the header offset last applied (fed from the UI thread). It is 0 at rest. The animation restarts when the scrollers are resolved again (template re-apply, reload). Frozen cells keep the UI-thread pin below in header and rows alike, so the two frozen bands stay aligned with each other.

**Frozen leading columns.** Frozen cells are counter-translated against the horizontal offset through `UIElement.Translation` (enabled with `ElementCompositionPreview.SetIsTranslationEnabled`), and non-frozen cells are clipped out of the pinned band. Only the contiguous prefix from column 0 freezes. Column reorder does not depend on this approach: it reads the header cells' rendered positions only to lay out the drag preview, and keeps columns on their side of the boundary.

## Shaping: sort, filter and group

Shaping is declared on the **data**, never on the control: apps sort, filter and group with `CollectionViewSource` and bind its `View`; `TableView` renders what the view publishes. A plain collection is shown through an internal `CollectionViewSource` view, so the column headers sort it through that view; the collection itself is never reordered.

**Row identity** is the item's object identity (under a parent-key relation, its node key). Selection, and `Tab` re-entry into the body from outside the table, follow the item across a reshape. Focus already in the body stays at its row index (see [Keyboard navigation](#keyboard-navigation)). A null item or one object on two rows displays and sorts (a null item has a null key, which sorts first); with a relation in force, the same data throws `E_INVALIDARG`.

**One sort axis in force.**

- `TableView.SortByColumn`, `ToggleSortDirection` and header clicks declare the control's axis, keyed on column identity so columns sharing a `SortMemberPath` stay separate. The column's `SortDirection` draws the chevron. It is settable but display only: an app write moves the chevron (clearing it on other columns) and never reshapes, and a later change to that column's sort key does not re-sort (the sort is the app's: `IsInstalledSortKeyFor` is false while `m_sortDisplaySetByApp`). The control writes it with `SetValue` (no `SetCurrentValue` in WinUI), so a `TwoWay` binding survives and a `OneWay` binding is replaced. A column moved by a drag or by `RemoveAt`+`Insert` keeps whose sort it was: `RestoreSortOfMovedColumn` restores `m_sortDisplaySetByApp` as it was at the removal, and `AdoptColumnSortDirection` skips a column already lit. A key change re-sorts only while the view still holds what the table wrote (its `CustomSort`, or one `SortDescription` on the installed path), so a `CustomSort` the app set on the view itself is never overwritten.
- A control sort replaces the view's `SortDescriptions` with the column's path (the internal view over a plain collection, or a `CollectionViewSource` view), and an app change to `SortDescriptions` lights the column whose path matches the primary level (`ReconcileSortStateWithSource`). A `CustomSortComparer` column sorts the view through its `CustomSort`. A `SortDirection` preset in XAML or before attach is applied when the column joins `Columns` (last added wins).
- The header sort is the view's: a `CollectionViewSource` copies its own rules into its view and never sees the table's. So that a new view of the same data keeps it (a deliberate deviation: WPF's `DataGrid` clears its sort on any `ItemsSource` change; see the [TableView spec](../../api-specs/TableView/TableView-spec.md)), a successful control sort records `m_tableSortIntent` (column, direction, weak `SourceCollection`; a source that cannot be weakly referenced only turns this off). On an `ItemsSource` change, `TakeTableSortIntent` keeps it only while the old view still sorts with what the table wrote (`IsInstalledSortKeyFor`), and `AdoptItemsSource` writes it to the new view silently (no `Sorting`/`Sorted`; the arrow is lit directly, for a path or a comparer column) when the view `CanSort`, has no sort or `CustomSort` of its own, the column is still in `Columns` with a sort key, and `SourceCollection` is the same object. A different `SourceCollection` drops it, as WPF's `DataGrid` does. No view (`ItemsSource` null) keeps it dormant with the arrow off, and so does a view without `ICollectionViewShaping` only when it is provably an `IsSourceGrouped` view of the same `SourceCollection` (`IsGroupedViewOf`: one `CollectionGroups` entry per source item, in order, whose `Group` is that item); any other such view drops it. Any change to the view's `SortDescriptions` that is not the table's (a `CollectionViewSource` rule, which is cleared and then appended, or the app's), `ClearSort` and a sort to `None` (of that column, even while it is dormant) drop it, and so does another `CustomSort` on the view (a `CollectionViewSource` comparer copied over a comparer column raises no `SortDescriptions` change, so the rows' `Reset` is where `ForgetReplacedTableComparerSort` finds it and the arrow follows). A `CollectionViewSource` rule change of any kind (sort, group, filter, `Culture`, live shaping) copies all its rules into the view, as WPF's does, so it replaces a header sort with its own sort: the `SortDescriptions` change drops the intent and the arrow follows. A comparer column's `CustomSort` is replaced only when the `CollectionViewSource` has a sort or `CustomSort` of its own, as a WPF view's `CustomSort` survives an empty `SortDescriptions` copy. A header click, `SortByColumn` or `ToggleSortDirection` over a view the table cannot sort (`IsSourceGrouped`) drops a dormant header sort when a `Sorting` handler runs and does not cancel (`ForgetDormantSortIntentForHandledSort`): the handler is taken to order the data, so a restore would write the dormant column's order over it. With no handler attached when `Sorting` would be raised, or when the handler cancels, the request changes nothing and the dormant sort stays.
- A view without `ICollectionViewShaping` is not sorted by the control: `Sorting` is raised and the app sorts.

Group order follows the view. Filtering runs first, and an emptied group disappears. `Refresh()` on the view reshapes on demand.

**Expansion is intent keyed by group key.** `RowExpansionModel` stores only exceptions to a default, outside the groups, so `ExpandAllGroups`/`CollapseAllGroups` just move the default, `ExpandGroup`/`CollapseGroup` record one exception by group key, new groups take the current default, and a collapse survives a re-sort, filter or refresh. Each such move still runs a synchronous projection rebuild over all groups and rows on the UI thread. `RetainOnly` prunes identities that no longer exist. `GroupExpanding` is raised synchronously before the state change, and the direction is pinned once it is raised: nested requests for the same identity are no-ops, bulk requests made during a raise are queued, and after the handler the state and source generation are re-checked; a request during layout posts the whole operation (weak ref, alive check); the group is re-resolved by key after the handler. Group-event handler exceptions propagate, as Sorting's and Sorted's do (`TableViewTip::RethrowAppFault`); the scope guards restore focus and end the view deferral first.

**Toggle.** The whole group band is the toggle target. Re-publishing destroys the realized header, so `TableView` queues the expansion by identity with a generation stamp, and restores focus by identity so a collapse does not drop focus to the top. A header's `Content` is a `TableViewGroupInfo` updated in place.

**Hierarchy.** TableView shows no tree rows; hierarchy is a separate change, in the `CollectionViewSource` view.

### CollectionViewSource views

#### End to end

The app gives TableView `cvs.View` as `ItemsSource`:

```csharp
var cvs = new CollectionViewSource { Source = processes };
cvs.GroupDescriptions.Add(new PropertyGroupDescription("Category"));
table.ItemsSource = cvs.View;                       // grouped, shapeable view

cvs.Filter += (s, e) => e.Accepted = ((ProcessItem)e.Item).Name.Contains(query);   // rows follow the view
cvs.Refresh();                                                                    // after edits or a new query
```

- **Rows and groups.** TableView projects the view read-only. `CollectionGroups` become group rows, read directly
  from each `ICollectionViewGroup` (`Group`, `GroupItems`) by `TableViewRowFlattener`, in the view's order. TableView
  never reorders, filters or groups the rows itself.
- **Header sort.** When `ItemsSource` implements `ICollectionViewShaping`, a header click, `SortByColumn`,
  `ToggleSortDirection` and `ClearSort` write the column's `SortMemberPath` to the view's `SortDescriptions` (the
  column's sort replaces the previous one), and `Sorting` / `Sorted` are raised. A `CustomSortComparer` column
  (with or without a `SortMemberPath`; the comparer wins, as in the control's own sort) sorts the view through its
  `CustomSort` instead: TableView wraps the column's comparer, negated for descending, and installs it under one
  `DeferRefresh`, which also clears `SortDescriptions`. If the comparer throws, TableView puts the view's previous
  `SortDescriptions` / `CustomSort` back, so the previous order and arrow stay.
- **Sort-key changes.** Changing the key of the column TableView sorted the view by (`CustomSortComparer`,
  `SortMemberPath`, `DisplayMemberBinding`) is reconciled against the key that sort was written with (TableView's
  sort-key reconcile, kept on the view): outside a sort it re-writes the view's sort in place with one
  `Sorting`/`Sorted` pair, or clears it when the column has no key left; a change made from a `Sorting` or `Sorted`
  handler, or while the column was out of `Columns`, is applied on the next dispatcher turn; a key a cancelled
  `Sorting` declined is not applied until it changes again. A sort the app wrote to the view itself is not keyed on
  a column and is left alone. The table does not re-rank a sort when a source is reclaimed: the view, not the table, owns the
  sort and keeps applying it while the table is unloaded, and there is no owning table to hand it back to. See the
  API spec's "Sort keys".
- **Sort arrow.** The arrow follows the view's primary `SortDescription`, including a sort the app or another
  consumer applies to the view directly (`TableView` listens to `SortDescriptions.VectorChanged`). While the view
  still sorts with the `CustomSort` TableView installed, the comparer column stays lit. A `CustomSort` the app
  sets directly is not reflected by an arrow (there is no change event for it); when one (the app's, or a CVS's
  copied into the view) replaces the comparer TableView installed, the view's `Reset` turns that column's arrow off.
- **Row updates.** A source add, remove or replace on a flat shaped view reaches TableView as a fine-grained vector
  change, so selection and realized rows follow the item (Task Manager's periodic edits do not tear the table
  down). Grouped views still `Reset`; TableView keeps expansion and selection across it by key and identity.
- **Live shaping.** TableView never turns live shaping on; the app does, on its CVS (`IsLiveSortingRequested`, ...)
  or on the view (`ICollectionViewLiveShaping`). Collection changes must be raised on the UI thread. With empty
  `LiveSortingProperties` the view observes whatever the header sort wrote, so a header-sorted column stays sorted as
  its values change. A `CustomSortComparer` column sorts
  through `CustomSort`, which names no property: list the column's properties in `LiveSortingProperties` to keep it
  live. A live move arrives as a remove and an insert of the row; when the selected row moves, TableView re-selects it
  at its new index without raising `SelectionChanged` (the item is still in the view's `SourceCollection`, so it was
  moved, not deleted). Keyboard focus follows the item too: when the focused row is removed and its item is still in
  the source, or the view raises a `Reset` on its own (a mass live restore, an app's rule change), focus is put back
  on the item's new row at the end of the turn. The focused row is found where it is when the change arrives (rows
  inserted, removed or moved above it shift it), and a removal of several rows counts if it contains it. Focus does
  not follow when the row was scrolled out of view before the change (the viewport is not moved for it), or when the
  app or user moved focus elsewhere in the same turn (ItemsRepeater's own move of focus off the recycled row does not
  count). When the focused row was in view and the change moves it out of view, the viewport follows it (the row is
  realized and focused, which brings it into view); restoring focus without moving the viewport is not done (see "View consumption: remaining work" below). TableView's own header sort keeps focus at the same row index.
- **Plain collection.** TableView wraps it in an internal `CollectionViewSource` and shows that `View` (see "One
  engine" below), so a header click on a plain collection takes exactly the path above.
- **`ICollectionView` without `ICollectionViewShaping`.** An app's own view (for example the Toolkit's
  `AdvancedCollectionView`) or an `IsSourceGrouped` CVS view is not wrapped. The header click raises `Sorting` only,
  and the app sorts the view; TableView neither reorders the rows nor lights the arrow, as WPF's `DataGrid` sorts only
  a view that `CanSort`. A descriptor-less CVS `View` over a vector is not such a view: it is shapeable, so
  `table.ItemsSource = new CollectionViewSource { Source = items }.View` header-sorts with no opt-in, and the table
  keeps that `View` when the sort starts.
- **Group identity.** A CVS recomputes its group objects on every `Refresh` or source change, so TableView keys a
  group by its key **value** (the group's `Key` property, else `ICollectionViewGroup.Group`; scalars compare by type
  and value, losslessly: floating-point keys at round-trip precision, strings length-prefixed, so distinct keys and subgroup paths never share an identity), not by the group object's address. Expansion state therefore survives a recompute: a collapsed group
  stays collapsed after a source change or `Refresh()`.
- **Sample.** `Samples\TableViewSampleApp`, page "CollectionViewSource shaping" (`CollectionViewShapingPage`):
  Task Manager-style flat data; the `CollectionViewSource`, its `PropertyGroupDescription` and its `Filter` handler
  are declared in the page's markup, the filter box calls `Refresh()`, and a header click sorts through the view. The "Task Manager" page (`TaskManagerPage`) sets
  `IsLiveSortingRequested`, `IsLiveGroupingRequested` and `IsLiveFilteringRequested` (with `LiveFilteringProperties`
  for the searched properties) instead, so its timer only writes values and the sorted rows move by themselves.

### Sort direction type

- **TableView's `SortDirection`** (`None`, `Ascending`, `Descending`; `MUX_PREVIEW`) stays separate. It is a column's
  sort *state*, which needs a "not sorted" value; a `SortDescription` always has a direction. WPF models the state as
  `ListSortDirection?`; the WinRT equivalent, an `IReference<CollectionViewSortDirection>` dependency property, has
  no precedent in the controls, whose metadata provider would have to parse a nullable enum from markup, and
  `TableViewColumn.SortDirection` is set in markup. TableView maps between the two in one place
  (`TableView_Sort.cpp`).

### No public shaping type

There is no public `TableViewSource` (nor `TableViewPredicate`, `TableViewKeySelector` or
`TableViewGroupIdentitySelector` delegates). Apps shape data with `CollectionViewSource` and hand
TableView its `View`. A plain collection is wrapped in a `CollectionViewSource` of TableView's own, so it is sorted by
the same view code on a header click (see "One engine").

### One engine: every ItemsSource goes through a view

TableView has one data-shaping engine: the framework `CollectionViewSource` view. Like WPF, where every
`ItemsControl` shows its `ItemsSource` through a view, TableView routes every `ItemsSource` through an
`ICollectionView`, and only the view sorts, filters and groups.

| `ItemsSource` | View TableView shows | Header sort |
|---|---|---|
| Plain collection (`IVector`, `IBindableVector`, `ObservableCollection<T>`, `List<T>`) | An internal `CollectionViewSource { Source = list }.View`. An enumerable-only source is read once into a vector first. | Writes the view's `SortDescriptions`, or its `CustomSort` for a `CustomSortComparer` column, under one `DeferRefresh`. |
| `cvs.View` (answers `ICollectionViewShaping`) | That view, unwrapped. | The same, on the app's view: the sort is the view's (`((ICollectionViewShaping)cvs.View).SortDescriptions`); `cvs.SortDescriptions` holds only the app's rules. |
| `ICollectionView` without `ICollectionViewShaping` (an app's own view, an `IsSourceGrouped` view) | That view, unwrapped. | Raises `Sorting` only. The app sorts the view; TableView does not reorder the rows or light the arrow. |

The rows come from the view as follows (`TableViewRowFlattener`, TableView's one row flattener, in the role of WPF's
`ItemContainerGenerator`: it turns the view into the flat row list of the single `ItemsRepeater` and never sorts,
filters or groups; the view never flattens, because expansion state is per control and header rows are not items):

- **Flat view:** the repeater is bound to the view itself, so a flat view's fine-grained `Add` / `Remove` / `Replace`
  reach the rows unchanged. After a header sort on a plain `ObservableCollection`, an `Add` arrives as one `Add` at
  its sorted position, not a `Reset`.
- **Grouped view** (`CollectionGroups` is not null): the flattener reads each view group's `GroupItems` as they are
  and emits a header row (`GroupedEntry`) plus the group's data rows. A shaping view's regroup (one `Reset` of
  complete groups) is read at once; a group added or removed one at a time, and any other view's group changes
  (an `IsSourceGrouped` view clears and refills its groups), are read one dispatcher turn later, once the view has
  finished. When the view starts or stops grouping (`PropertyChanged("CollectionGroups")`), the same flattener
  switches between flat and grouped rows; `ItemsSource` is not reassigned. Expansion is keyed by the group's key
  value, so a collapsed group stays collapsed across a regroup and across grouping off and on.
- **App groups:** a top-level group named by its `Group` whose `GroupItems` are subgroups (not
  `ICollectionViewGroup2.IsBottomLevel`) shows its subgroups' headers and leaves, as a multi-level view's group does;
  its count is its `ICollectionViewGroup2.ItemCount`, else the items of its bottom-level groups. For a view without
  `ICollectionViewShaping`, the subgroup and leaf vectors are observed as well as the top-level groups' items (a shaping
  view raises every change on those); each is observed before it is read. A group object replaced over the same key
  and items vector is updated in place, without a `Reset`; a replaced `CollectionGroups` vector, even an empty one,
  rebuilds the rows. Once the view is flat, the grouped rows are released.

Row identity is the item's COM identity. A header sort keeps the selection on its item (the selected item is found
again after the view reorders) and restores body focus; `Sorting` / `Sorted`, the arrow reconcile and
`TableViewGroupInfo` / `ExpandGroup` / `CollapseGroup` work over the view's rows. A `GroupExpanding` handler that changes the
source runs inside the view's `DeferRefresh`, so the view regroups once, after the expansion.

#### Internal components

None of these are in public IDL or the XAML metadata provider.

| Component | Role |
|---|---|
| `CollectionViewSource` view / `ICollectionViewShaping` (framework) | The one engine, owned by the view (`VectorCollectionView`; the CVS copies its rules into it): sort, filter, group, `CustomSort`, `DeferRefresh`, incremental flat updates. |
| `TableViewRowFlattener` | The one row flattener (WPF `ItemContainerGenerator`'s role): turns the view's items and `CollectionGroups` into flat or grouped rows, and owns group expansion state. No shaping. |
| `GroupedEntry` | A group header row: the group's identity, key, counts and expansion. |
| `TrackedRowsVector` | The grouped rows the flattener publishes: an observable vector whose references to the rows are tracker references (reused across rebuilds), with one `Reset` per rebuild. |
| `RowMetadataProvider` | Per-row kind, level, identity and expansion for grouped rows. |

TableView has no shaping engine of its own: no sort, filter, group or live-shaping pipeline, and no comparer rank
adapter (a `CustomSortComparer` column sorts through the view's `CustomSort`). `TableViewRowFlattener` reads the
view's groups directly; there is no separate grouped or hierarchical source adapter, group bridge or group object.

#### Sorting and grouping through the view

- A list that holds one object twice, or a `null` item, sorts (a `null` item has a `null` key, which sorts first).
- Values compare as the view compares them (`CompareStringEx` with the user locale; numbers, `DateTime`, `TimeSpan`
  and `Boolean` by value; anything else, enums included, equal).
- An edit to a sorted row's sort key moves the row only when the app turns live sorting on
  (`IsLiveSortingRequested`); otherwise the row moves on `Refresh()` (or a source `Reset`), as with any CVS view.
- An item of an app's grouped view that no group holds is not shown.

### Dependency on the experimental CVS shaping API

TableView V1 requires the CVS shaping API. Its own header sort on a plain collection works only because the internal
view answers `ICollectionViewShaping`. That API is `Feature_ExperimentalApi`, which is compiled in for prerelease
builds (`MUX_PRERELEASE`, the default for dev and test builds, so every test configuration has it) and compiled out
of final-release builds. Only the CVS members are gated (`ICollectionViewSourceFeature_ExperimentalApi`); a
CVS's `View` answers `ICollectionViewShaping` in every configuration, so TableView sorts either way. If the view
interface is gated too, or the API does not ship, a header click on a plain collection degrades to raising `Sorting`
only. TableView and the CVS shaping API therefore have to leave experimental together.

### View consumption: known risks

- **Lifetime of the app's groups and rows.** The flattener keeps the view's `CollectionGroups`, its groups, their keys
  and items vectors, the live groups and its subscriptions through tracker references owned by the table, and
  publishes the grouped rows in a `TrackedRowsVector` (one reference tracker, one tracker handle per row, reused across
  rebuilds). `GroupedEntry` and `TableViewGroupInfo` hold the key and the group object weakly when they support weak
  references (strongly otherwise); the live groups keep the objects the rows were built with alive while their group
  is shown, and a header's `TableViewGroupInfo` takes the current key on every update (a view can re-box an equal key). The GC sees every edge from the table into the app's groups, so a group key,
  group or row that refers back to the page holding the table (or is that page) does not keep the page alive.
  `RowMetadataProvider` reads the grouped rows from the flattener and holds no strong reference to them.
- **App groups are app objects.** TableView reads an app view's nested groups (`GroupItems` that are
  groups) with an explicit stack: a group seen before (a group that contains itself, or a cycle) is skipped, and
  levels below 64 are shown as leaves, so a malformed group graph cannot overflow the stack.
- **TableView reads app groups while app code can change them.** Reading an app view's groups calls
  app code (`GroupItems`, `Group`, a group's enumerator), which can swap the view's `CollectionGroups` and raise
  `PropertyChanged("CollectionGroups")`. The walks over the read groups iterate a copy, and the re-attach that event
  asks for is deferred while the groups are being attached, read or published or the rows updated, and runs once they
  unwind (then the rows update for the new groups). Group cycle detection holds each visited group for the walk, so
  a vector that hands out a new group object per `GetAt` cannot reuse a freed group's address.
- **Sort containment.** Only a column `CustomSortComparer` that throws is contained when TableView
  sorts through a view (logged; the previous sort and arrow stay). Any other failure of the view, whatever its
  `HRESULT` (an app view's `DeferRefresh`, `CustomSort` setter or `Refresh`, a `Filter` or group converter that throws
  `ArgumentException`), propagates: the platform view does not fail an inconsistent comparer, so no
  `E_INVALIDARG` is attributed to the comparer.
- **Direction flipped on the view.** A sort TableView wrote is keyed on its column only while the
  view still holds what it wrote, including its direction: an app that flips the description's `Direction` in place
  makes the sort the app's, and a later key change on the column does not re-sort. A direction written to the
  column itself (by the app, a style or a binding) already makes the sort display-only (`m_sortDisplaySetByApp`), so
  key changes do not re-sort it either.

### View consumption: tests

`TableView_DataBinding_APITests` (`controls\dev\TableView\APITests`) covers the end-to-end story:

- `VerifyHeaderSortOnShapingCollectionViewSortsTheView`: header click, `ToggleSortDirection`, `SortByColumn` and
  `ClearSort` write `SortDescriptions`; the arrow follows a sort applied to the view; `Sorting` / `Sorted` are raised.
- `VerifyFilterAndRefreshOnShapingCollectionViewUpdateRows`: `Filter`, `Refresh()` after an edit, source add.
- `VerifyGroupDescriptionsOnShapingCollectionViewRenderGroups`: group rows keyed by value, sort within groups.
- `VerifyCollapsedCollectionViewGroupSurvivesRecompute`: a collapsed group stays collapsed after a source change and
  after `Refresh()`.
- `VerifyNestedCollectionViewGroupsRenderSubgroupHeaders`: two descriptions render a header per level (`Level` 0 and
  1); collapsing a group hides its subgroups; an add starts a subgroup.
- `VerifyCustomSortComparerColumnSortsShapingCollectionView`: a `CustomSortComparer` column sorts the view through
  `CustomSort` in both directions; a path column's sort replaces it; a throwing comparer leaves the previous sort,
  rows and arrow; `ClearSort` clears both.
- `VerifyHeaderSortOnDescriptorlessCollectionViewSourceView`: a header click on a plain CVS `View` writes
  `SortDescriptions` and the `View` stays the same object.
- `VerifyHeaderSortSurvivesIsSourceGroupedRebuild`, `VerifyCustomComparerHeaderSortRestoredSilently`: with
  `ItemsSource` bound to the CVS, `IsSourceGrouped` on (no throw, no arrow) and off again re-applies a path or
  comparer header sort to the new view of the same data, with no `Sorting` / `Sorted`, across the dispatcher turn.
- `VerifyHeaderSortClearedForNewSourceCollection`: a new `Source` drops the header sort silently.
- `VerifyCollectionViewSourceSortChangeReplacesHeaderSort`, `VerifyCollectionViewSourceGroupChangeReplacesHeaderSort`: a
  CVS sort rule replaces the header sort (the arrow follows it, and a later rebuild does not bring it back), also a
  CVS `CustomSort` over a comparer column's sort (the arrow goes off); a CVS group change replaces it with the CVS's
  empty sort (the arrow goes off with one `Sorted`, and ungrouping does not bring it back).
- `VerifyHeaderSortSurvivesIsSourceGroupedRebuildUnderDeferral`: `IsSourceGrouped` turned off under a CVS
  `DeferRefresh` keeps the previous view until the close, which publishes the new view once, with the CVS's rules,
  and the header sort is re-applied to it.
- `VerifyHeaderSortOfRemovedColumnNotRestored`: a header sort whose column left (dormant over an `IsSourceGrouped`
  view, or on the view) is not re-applied to a rebuilt view of the same data.
- `VerifySortToNoneDropsDormantHeaderSort`: `SortByColumn(column, None)` over an `IsSourceGrouped` view drops that
  column's dormant sort.
- `VerifySortingHandlerOverGroupedViewDropsDormantHeaderSort`, `VerifyHeaderClickWithoutHandlerOverGroupedViewKeepsDormantHeaderSort`:
  a header click on another column over an `IsSourceGrouped` view drops the dormant sort when a `Sorting` handler
  orders the data, and keeps it when there is no handler.
- `VerifyHeaderSortSurvivesItemsSourceNullAndBack`, `VerifyHeaderSortNotRestoredAfterOtherUnsortableView`: `ItemsSource`
  set to null and back to the same list keeps the header sort; a view of other data that cannot be sorted in between
  drops it.
- `VerifyIncrementalShapingCollectionViewChangesUpdateRows`: add, remove and replace on a sorted, filtered view reach
  the rows with no `Reset`, and the selection stays on its item.
- `VerifyLiveSortingCollectionViewMovesRow`: with `IsLiveSortingRequested`, a header-sorted row whose sort value
  changes moves with one remove and one insert, no `Reset`, keeps its selection without `SelectionChanged`, and the
  arrow stays.
- `VerifyHeaderSortOnPlainCollectionSortsThroughInternalView`: a header click on a plain `ObservableCollection`
  sorts the rows, leaves the collection's order alone, and a later add and remove arrive as one `Add` and one
  `Remove` at their sorted positions.
- `VerifyHeaderSortOnAppCollectionViewRaisesSortingWithoutReordering`: an app's own `ICollectionView` gets `Sorting`
  and keeps its order and an unlit arrow.
- `VerifySelectionFollowsItemAcrossHeaderSort`: the selection follows its item through a sort and a clear.
- `VerifyHeaderSortOnAppShapingViewWritesItsSortDescriptions`: TableView over a C# view that sorts itself (see "Extensibility" in the
  [CollectionViewSource shaping note](../CollectionViewSourceShaping.md)).
- `VerifyCollectionViewGroupingToggleKeepsView` (see "Grouping keeps the view" in the [CollectionViewSource shaping note](../CollectionViewSourceShaping.md)): TableView keeps the view as
  `ItemsSource`, shows group rows after grouping on, shows a regroup before the dispatcher runs with a collapsed group
  kept collapsed, shows flat rows after grouping off and groups again with the expansion kept.
- `TableView_ViewEngine_APITests` also runs TableView over live sort, filter and group, and a large live tick that
  keeps its rows and selection.

### View consumption: remaining work

- Restoring focus on a row a live change moved out of view without moving the viewport (see "End to end" above).
- An auto-load throttle for incremental loading through a filtered view, a consumer concern (see "Out of scope" in the [CollectionViewSource shaping note](../CollectionViewSourceShaping.md)).
- TableView and the CVS shaping API leave experimental together (see "Dependency on the experimental CVS shaping
  API" above).

## Selection

Selection is single, row-scoped, and follows keyboard focus. Pointer selection applies on release over the pressed row; a right press never selects. Group headers share the row index space but are not selectable: `Select` on a header index is rejected and selection-follows-focus skips headers. Under grouping, `SelectedIndex` therefore counts headers and is not an `ItemsSource` index. Future `Multiple`/`Extended` modes will append enum values and a separate `MultiSelectStates` group, so existing templates stay valid.

## Editing

Deferred to V2 / a future DataGrid. TableView has no edit mode, no editing API (`IsReadOnly`, `IsEditing`, `CommitEdit`/`CancelEdit`, `BeginningEdit`/`CellEditEnding`/`CellEditEnded`, `TableViewEditAction`, `CellEditingTemplate`, `CommitCellEditCore`) and no built-in `TextBox` editor. The removed implementation (edit state machine, gesture layer, menu suppression while editing, live-shaping hold, and the settable cell `IValueProvider`) is recoverable from history when V2 revisits editing. Controls in a `CellTemplate` are always live and app-bound. The rename-in-place pattern is guidance in the API spec's [Rename-in-place guidance](../../api-specs/TableView/TableView-spec.md#rename-in-place-guidance); deferred editing features are listed under [Deferred to V2 / future DataGrid](../../api-specs/TableView/TableView-spec.md#deferred-to-v2--future-datagrid).

## Keyboard navigation

Keyboard handling follows the WAI-ARIA treegrid model. `TableView` handles bubbling `KeyDown`, so hosted controls see keys first. The table has **two tab stops**, the header band and the body, which share one column cursor. Horizontal keys mirror under RTL.

| Where | Key | Behavior |
|---|---|---|
| Header | `Left`/`Right` | Move between visible headers, no wrap. |
| Header | `Down` / `Up` | First row / stay. |
| Header | `Enter`, `Space` | Sort. `Space` fires on key-up, so auto-repeat cannot re-sort. |
| Header | `Alt+Left`/`Alt+Right` | Resize. |
| Header | `Ctrl+Shift+Left`/`Ctrl+Shift+Right` | Reorder by one visible position, when `CanUserReorderColumns`. |
| Row | `Up`/`Down`, `PageUp`/`PageDown` | Move at the same level (row or cell); `Up` from row 0 enters the header. Paging works like `ListView`. |
| Row | `Home`/`End` | First or last row. |
| Row | `Right`/`Left` | Drill into the first cell / nothing. |
| Group header | `Enter`, `Space` / `Right`/`Left` | Toggle / expand / collapse. |
| Cell | `Left`/`Right`, `Home`/`End` | Move within the row, no wrap; `Left` on the first cell returns to the row. |
| Cell | `Ctrl+Home`/`Ctrl+End` | First or last cell of the table. |
| Cell | `Enter` / `Escape` | Into the cell's control / back out. |
| Row, cell | `Space` / `Ctrl+Space` | Select / toggle the row. `Ctrl` with a navigation key moves without selecting. |

- **Re-entry.** `Tab`/`Shift+Tab` into the body from outside the table returns to the item that last had focus, even after a sort or filter, at the same level. If it is not available, entry lands on the first or last enabled row in the viewport, never a cache row. From the header band, entry lands on the first or last row (or group header) in the viewport.
- **Re-shape while focused.** When a sort or filter reshapes rows while focus is in the body, focus stays at the same row index. Focus elsewhere, including on the header that triggered the sort, stays put.
- **Focus scrolling.** A keyboard-focused row scrolls fully into view. `OnBodyBringIntoViewRequested` drops XAML's 20 DIP vertical padding, so a visible row does not nudge the viewport.
- Gamepad and XY focus navigation are not supported.

## Accessibility

| Peer | Control type | Patterns |
|---|---|---|
| Table | `DataGrid` | `Grid`, `Table`, `ItemContainer`; `Selection` unless `SelectionMode` is `None`; `Scroll` from the body scroller. Bounds exclude cache rows. |
| Row | `DataItem` | `SelectionItem` unless `SelectionMode` is `None`; `ScrollItem`; `VirtualizedItem` while virtualized. |
| Cell | `DataItem` ("cell") | `GridItem`, `TableItem`; `VirtualizedItem`. The peer implements `IValueProvider` read-only but does not offer `Value`. |
| Column header | `HeaderItem` | `Invoke` (sort) when sortable; `Transform` (resize) when resizable, with the pattern's `CanResize` false while pinned. |
| Group header | `Group` | `ExpandCollapse` always (empty groups report `LeafNode`), `GridItem`, `ScrollItem`. |

The column-header peer implements `ITransformProvider`, though the IDL lists only `IInvokeProvider`.

- **Visible-column model.** UIA counts only columns with `Visibility.Visible` in `ColumnCount`, `GetItem`, header sets and column indices, unlike WPF, so a collapsed column is never an addressable cell; a visible zero-width column still counts.
- **Header context from one source.** A cell's header comes from `GetColumnHeaderItems` or its name, never both, so it is not announced twice. With headers hidden, the name becomes "{header}, {value}". An empty cell is "blank". Exception: a cell holding a focusable control (e.g. a Delete `Button`) is named after its column header even while headers are shown, since the control names itself.
- **Header names** come from a string `Header` or the realized content, never the gridline, glyph or gripper.
- **Unknown values.** `PositionInSet`, `SizeOfSet` and `Level` report `0` when unknown, and app-set `AutomationProperties` win. With single-level grouping the group-header and row peers compute no `Level`; with nested groups (more than one `GroupDescription`) they report the 1-based depth: a top-level header 1, a subgroup header 2, and a data row one deeper than its header. A nested group header also reports `PositionInSet`/`SizeOfSet` among the headers under the same parent (top-level headers among each other), and an unrealized row's data-item peer reports its `Level`, `PositionInSet` and `SizeOfSet` without realizing it (a stale one throws, as below).
- **Stale items.** A `GridItem` whose row, item or column is gone throws `UIA_E_ELEMENTNOTAVAILABLE` rather than reporting a wrong coordinate.
- **Row element per binding.** UIA sees a realized row through `TableViewRowItemAutomationPeer`, not `TableViewRowAutomationPeer`. `TableViewRow::SyncItemAutomationPeer` creates one each time the row is bound to an item (`OnCreateAutomationPeer`, owner change, recycle to another item) and installs it as the row peer's `EventsSource`; it clears it when the row goes to the recycle pool and never replaces a source the app installed. The binding holds only weak references. Every member first checks that the row's peer still has this binding as its `EventsSource` and the row is still in the repeater (`BoundRow()`), and throws `UIA_E_ELEMENTNOTAVAILABLE` otherwise, so a held element and its pattern objects go stale instead of retargeting to the row's next item. The shared members forward to the row's peer through `TableViewBindingAutomationPeerT` (`TableViewAutomationHelpers.h`); `SelectionItem` and `ScrollItem` are served by the binding itself; a data row offers no `ExpandCollapse`.
- **Group element per group.** UIA sees a realized group header through `TableViewGroupBindingAutomationPeer` (`TableViewGroupHeader.cpp`), installed as the header peer's `EventsSource` by `SyncGroupAutomationPeerInternal`. Unlike rows, the element is keyed by group identity in `TableView::m_groupAutomationElements`: when another header shows the group, `Retarget` points the same element at it, and `PrepareGroupHeaderElement` creates the header peer early if a client still holds the group's element. The map holds elements strongly (a client's hold does not keep one alive while no header exposes it), past 256 entries prunes those whose group no header shows any more, and is cleared with `m_rowMetadataGeneration` when the projection's row metadata provider is replaced, since identities are only meaningful within one projection. Every member checks that the header's peer still has this element as its `EventsSource` and the header is still in the repeater (`HeaderPeer()`), and throws `UIA_E_ELEMENTNOTAVAILABLE` otherwise. Shared members forward through `TableViewBindingAutomationPeerT`; `ExpandCollapse`, `GridItem` and `ScrollItem` are served by the element.
- **Selected-item peer.** When the selected row is not realized, `GetSelection` returns the same class in its unbound mode: it tracks the item (or, for a boxed value, the row index) and degrades instead of throwing while its row is unrealized. It offers `VirtualizedItem` until the row is realized.
- **Resolving a binding.** `ITableViewBindingAutomationPeerAccess` is a private COM tag on the binding base. `TryGetBoundContainer` uses it to type-test an arbitrary peer and read the row or group header it currently speaks for, so `FindItemByProperty` resolves a `startAfter` binding without scanning the repeater or creating peers.
- **Reorder.** Header and cell coordinates are computed from `Columns`, so they follow a move with no extra bookkeeping. A user reorder adds a notification, raised on the table peer because the header peers are replaced by the rebuild.

Strings come from the `Microsoft.UI.Xaml.Controls.Tabular/Resources` PRI subtree; a missing resource falls back safely.

## Styling, theming and template contracts

| v1 knob | Effect |
|---|---|
| `RowBackground`, `AlternatingRowBackground` | Opt-in banding; both null means unbanded. |
| `BandedTableViewStyle` | Named style from `TabularControlsResources`: sets only `AlternatingRowBackground` to `TableViewRowBackgroundAlternatingBrush` (Subtle/Tertiary in Light/Dark, window background in High Contrast). Gridlines and header styling remain independent. |
| Outer border / `BorderlessTableViewStyle` | The default 1px frame uses `TableViewOuterBorderBrush` (DividerStrokeColorDefault in Light/Dark, GrayText in High Contrast). The named borderless style sets only `BorderBrush` to `TableViewBorderlessOuterBorderBrush`, transparent in Light/Dark but still GrayText in High Contrast. Both retain the 1px layout inset; the opt-out composes with banding through a derived style. |
| `GridLinesVisibility` | Body gridlines, independent of header lines. |
| Column-header gridlines | Dividers and bottom rule are always present, independent of body lines. Both use `TableViewHeaderSeparatorBrush`; the trailing column divider is suppressed at the viewport edge even with a hidden outer frame. |
| `BorderBrush`, `BorderThickness` | Outer frame. DividerStrokeColorDefault in Light/Dark; system-color in High Contrast. The default 1px inset is retained by the borderless style for stable layout. |
| `Density` | `Standard = 0` (the default) / `Compact = 1` / `Comfortable = 2`. `Compact` / `Standard` / `Comfortable` give 24/32/40px minimum row/header content heights and 14px text; default templates reserve a separate 1px separator strip. Cell/header control padding is 12,2,12,2 / 12,6,12,6 / 12,10,12,10; section-host padding is 4,2,12,2 / 4,6,12,6 / 4,10,12,10. Metric keys use Small / Medium / Large suffixes respectively. App metric overrides win. Auto widths persist unless font resources change. |
| Density styles | `DefaultTableViewStyle` selects Standard, `CompactTableViewStyle` selects Compact, and `ComfortableTableViewStyle` selects Comfortable. Each sets only `Density`; the density variants derive from the named default preset and retain the shared template. Local values and bindings take precedence; clearing a local value restores the style selection. Density composes with banded/borderless appearance through the property or a derived style. |
| `ColumnHeaderStyle`, `TableViewColumn.HeaderStyle` | Header `Style`; the column's wins; no `BasedOn` needed. |
| `StrongTableViewColumnHeaderStyle` | Named style from `TabularControlsResources`: semibold primary text, sharing the default header template. Omit a header style for the regular secondary-text default. |
| `StrongTableViewGroupHeaderStyle` | Named style from `TabularControlsResources`: semibold section title/count text only. Apply through an implicit `TableViewGroupHeader` style scoped to the table. Omit it for regular text; foreground and count opacity are unchanged. Independent of column-header styling. |
| Theme keys | Cell/header font resources default to 14; `TableViewHeaderFontWeight` defaults to Normal. Cell/header text-padding resources are literal `12,9,12,11` / `12,5,12,7` / `12,1,12,3`; section text uses the same vertical padding with zero horizontal edges, without separator-driven compensation. Brushes use `TableView*` keys. |

TableView brushes and metrics live together in `controls/dev/TableView/TableView_themeresources.xaml` and re-resolve on theme changes. Light/Dark surface keys redirect to shared `TextFillColor*Brush`, `SubtleFillColor*Brush`, and `DividerStrokeColorDefaultBrush` resources rather than duplicating their palette values. Selection indicators reuse `AccentFillColorDefaultBrush` and `AccentFillColorDisabledBrush`; High Contrast tokens reuse shared `SystemColor*ColorBrush` resources. `ResizeGripperSeparatorBrush` remains in its own component dictionary and redirects to `ControlStrongStrokeColorDefaultBrush` in Light/Dark and `SystemColorHighlightColorBrush` in High Contrast. `TableView.xaml` does not redeclare these resources, which would shadow their High Contrast values.

Apps using the former `TabularSurface*` keys must rename those overrides to `TableView*`, preserving the suffix (for example, `TabularSurfaceGridLineBrush` becomes `TableViewGridLineBrush`). No compatibility aliases are provided. Existing TableView metric keys and `ResizeGripperSeparatorBrush` are unchanged. Merge `XamlControlsResources` before the compiled `TabularControlsResources` bundle so shared brush dependencies are available. The individual authoring dictionaries are build inputs, not standalone resource entry points.

Light/Dark alias tests resolve `{ThemeResource}` bindings on loaded elements, covering both Light -> Dark -> Light and Dark -> Light -> Dark. High Contrast dictionary checks verify shared system-brush mappings only; they do not establish active-High-Contrast runtime lookup or rendering. That requires separate validation with High Contrast enabled. Explicitly reading an inactive theme dictionary is not equivalent to resolving a `{ThemeResource}` from a control.

Native body-gridline lookup uses `SetThemeResourceBinding` on an internal attached property of the TableView, so XAML supplies the element's theme context and resource precedence. App overrides retain precedence even when they reference the same shared brush object as a component default. The resolved brush is cached until the existing density, theme, High Contrast, or template invalidation paths request a refresh.

XAML owns row and group-header `FocusVisualMargin`: default styles use the unsuffixed theme resource, and the control never installs a local value or binding on that public property. Effective-value changes update the private `PART_RowChrome` native-focus target and generated cell focus margins. The private target combines the styled public margin with `TableViewFocusMarginAdjustment[Small]` (zero normally, `0,-1,0,-1` in Compact). This preserves the Compact outline without changing layout or tracking app-property ownership. Same-value local sets and clears need no notification because they do not change the derived geometry. Group-header size/padding/font style inspection remains cached for unchanged, sealed styles.

XAML resources are authoritative for visual metrics. `TableViewFallbackMetrics.h` centralizes native density, typography and header-size defaults used when resources are missing or unusable. A `DisplayMemberBinding` column without an owning table uses Standard density's Medium fallback metrics for its generated text. The High Contrast gridline fallback honors the system-color resource first and otherwise reads the current system GrayText color, never a fixed palette color.

Density padding resources must have finite, non-negative edges; invalid values are logged and replaced with the matching fallback metrics before optical alignment. Generated column-header padding and group-header density metrics use bindings with boxed scalar sources, without a back-reference to the header. Ownership is determined by binding identity rather than value equality, so an app local value or binding wins even when it equals the current density value. Group-header text padding receives the optical adjustment only while density still owns its padding. Column headers recheck ownership during measure because replacing a binding with an equal effective value does not raise a property-change notification or invalidate layout; the presenter reflects that override on the next measure pass.

Unsuffixed sizing keys are intentionally unsupported; Standard density reads the explicit Medium keys, not unsuffixed aliases. Apps must migrate existing overrides using the [API spec's density metric migration table](../../api-specs/TableView/TableView-spec.md#migrating-density-metric-overrides). The unsuffixed cell/header font-size keys remain supported for Standard and Comfortable.

The built-in section count uses `TableViewGroupHeaderCountOpacity` while enabled and opacity 1 while disabled, since its inherited disabled foreground already supplies the disabled appearance. This applies when loaded disabled and after template replacement, independently of count-visibility tracking. Custom content templates retain their own opacity.

Column-header hover has no additional backplate in Light/Dark. Enabled, sortable, unsorted headers show the
ascending sort affordance on hover, keyboard focus, or press without changing sorting or UIA
sort help. Sorted headers retain their actual direction indicator. Pressed retains the existing
theme-aware backplate; High Contrast keeps ButtonFace/ButtonText at rest and with keyboard focus,
and uses Highlight/HighlightText on hover and while pressed.
The reserved sort space is unchanged, so revealing the icon does not move text or resize columns.
Unsorted pointer-hover entry/exit uses an 83ms linear opacity fade. Keep the inner glyph rendered
until fade-out finishes; VSM owns interruption/reversal. Keyboard focus, pressed/sorted states,
High Contrast, disabled/non-sortable headers and disabled Windows animations bypass the fade.

Automated layout regressions check resource-driven padding, density heights, text containment,
and inherited typography with rasterization-scale-aware layout tolerances, not exact glyph-ink
centering across OS/font versions.
Fade tests inspect the transition configuration and wait for settled visibility/opacity, including
rapid state changes and sorting during a fade; they do not require CI to observe intermediate
frames of an 83ms animation. Collapsed headers need not realize their templates until shown.

Section-header backplates are transparent at rest in Light/Dark and use the unselected row
hover/pressed brushes. Their background border binds the same `CornerRadius` as row backplates.
High Contrast pairs ButtonText with ButtonFace at rest, including the matching interaction border,
and retains Highlight/HighlightText during hover/pressed. Disabled sections use GrayText on ButtonFace.
Do not substitute Window for ButtonFace: custom High Contrast schemes can give them different colors.

The `DisplayMemberBinding` text factory records font ownership on the element. An app FontSize change or
binding relinquishes it; custom factory elements are unstamped. Reentrant density changes replay
after the current restamp; changed font metrics
invalidate both column and cell-panel width caches.

Section-header bottom dividers use `TableViewGroupHeaderBorderBrush`, matching the body's
gridline colors by default, and are visible for every body
`GridLinesVisibility` value except `None`, including `Vertical`. `RefreshGridLines` updates the
separator strip on preparation and live body-gridline changes; terminal-edge suppression still avoids
doubling the outer border. The content border does not consume divider thickness in layout.
High Contrast uses the system disabled color and a bottom-only `0,0,0,1` divider,
without an extra top rule.

| Key | Used for | Fluent | High Contrast |
|---|---|---|---|
| `TableViewGridLineBrush` | Body gridlines | `DividerStrokeColorDefault` | `SystemColorGrayTextColorBrush` |
| `TableViewHeaderSeparatorBrush` | Header lines | `DividerStrokeColorDefault` | `SystemColorGrayTextColorBrush` |
| `TableViewGroupHeaderBorderBrush` | Section dividers | `DividerStrokeColorDefault` | `SystemColorGrayTextColorBrush` |
| `TableViewOuterBorderBrush` | Control border | `DividerStrokeColorDefault` | `SystemColorGrayTextColorBrush` |
| `TableViewBorderlessOuterBorderBrush` | Borderless-style control border | Transparent | `SystemColorGrayTextColorBrush` |

A sortable header's `CommonStates` change only the fill, so a `ColumnHeaderStyle`/`HeaderStyle` foreground survives hover; in High Contrast, `HighContrastStates` also swap the foreground. Headers default to secondary regular text over a transparent band. `HeaderEdgeStates` round only exposed top corners on the separate `PART_Background`; corners touching header gridlines stay square, including the bottom corners. The `TableViewHeaderLeftCornerRadius`, `TableViewHeaderRightCornerRadius`, and `TableViewHeaderSingleCornerRadius` tokens control those shapes. Row `CornerRadius` feeds the background, whole-row selection outline, and focus visual without rounding the content container.

Horizontal separators occupy a separate, always-reserved 1px strip below the density-sized content in body rows, column headers, and section headers. `PART_RowChrome` excludes that strip from the backplate, selection outline, and native-focus target; section headers use the same part for their backplate and focus. Template roots retain a transparent hit surface across the entire slot. Row and section-header styled focus margins remain `0,-1,0,-1`; their private native-focus targets use `0,-2,0,-2` in Compact. Generated cell focus margins include the same Compact adjustment and account for row padding and fractional-DPI rounding so row and cell focus cover the same vertical area. Templates without `PART_RowChrome` retain full-row focus geometry without the template-specific adjustment. Hiding or suppressing a terminal separator leaves the strip and chrome geometry unchanged.

The default template's `PART_LayoutRoot` exposes the arranged inner frame, including fractional-DPI border rounding. Terminal separators compare against that actual edge instead of subtracting the unrounded public thickness. At the vertical scroll limit, the comparison allows one pixel of combined viewport/content rounding; larger empty areas retain the final data separator. A transparent or absent outer brush does not replace a bottom separator. Trailing column dividers at the viewport edge remain suppressed regardless of outer-brush visibility; columns ending before that edge retain their dividers. Border-style changes and settled scrolling refresh this state without changing row heights or padding. Older/custom templates without `PART_LayoutRoot` retain the nominal border-inset comparison.

The selection outline uses `TableViewSelectionIndicatorMargin` (`3,2,3,2`), or `TableViewSelectionIndicatorMarginSmall` (`3,1,3,1`) in Compact, relative to this visual area. It abuts the inner native focus stroke along straight edges without covering either native 2px + 1px stroke. The contrasting secondary focus stroke supplies visual separation; curved corners leave additional space. Toggling gridlines does not change content height or the reserved separator strip. Cells and the header `PART_Root` are `Grid`s, which clip when rounded, so `AttachFocusCornerRadius` rounds them only while the keyboard focus rect shows.

Text and section-header content retain their authored density padding without separator-driven offsets. Larger text and custom content can grow the content area. TableView has no built-in editors; apps implementing editing in a cell template own editor sizing, padding, and focus treatment, and must allow rows to grow rather than clipping or shrinking the editor.

**Later:** per-element `RowStyle` (on `TableViewRow`) and `CellStyle` (on the `TableViewCell` wrapper), as in WPF, rather than a monolithic `TableStyle`, so standard `Style` machinery applies without a property explosion.

**Template contracts.** MIDL3 does not surface `[TemplatePart]`. "Resolved" parts are looked up in code. "State" parts are targeted by the default visual states, so a re-template that removes one must remove its setters.

| Template | Parts |
|---|---|
| `TableView` | Resolved: `PART_HeaderHost` (`Panel`, required), `PART_RowsRepeater` (`ItemsRepeater`, required, do not bind `ItemsSource`), `PART_HeaderRow` (collapsed when headers hide), `PART_EmptyStatePresenter` (`ContentControl`, optional), `PART_LayoutRoot` (`FrameworkElement`, optional, arranged inner frame for terminal separator comparison). |
| `TableViewRow` | Resolved: `PART_CellsHost` (`Panel`, required), `PART_GridLineBorder` (optional). State: `PART_RootBorder`, `PART_CellForegroundPresenter`, `PART_SelectionIndicator`. |
| `TableViewColumnHeader` | Resolved, optional: `PART_ContentPresenter`, `PART_GridLine`, `PART_SortIndicatorHost`, `PART_ResizeGripperHost`. State: `PART_Background`, `PART_ContentPresenter`, `PART_SortIndicatorHost`. |
| `TableViewGroupHeader` | Resolved, optional: `PART_GridLineBorder`, `PART_ExpanderGutter` (`Border`; content padding, and filtered from UIA children). State: `PART_Root`, `PART_ExpanderIcon`, `PART_ContentPresenter`. |

The scrollers are found as the nearest `ScrollViewer` ancestors of the header host and repeater, not by name. Row states are `CommonStates` (including four `Selected*` states).

## Lifetime, threading and re-entrancy

- Columns and rows hold weak back-pointers to their `TableView`; cross-object events use `auto_revoke`.
- `Unloaded` clears `PART_RowsRepeater.ItemsSource` so queued repeater work cannot run on a detached subtree; `Loaded` restores it and the selection.
- `ThemeSettings` is released on `Unloaded`, or earlier on `AppWindow.Destroying`, because removing its handler after the window is destroyed fails fast. Hosts with no `AppWindow`, or one on another thread, use `Unloaded`.
- `TableView` is UI-thread-affine.

## Build, namespace and ABI notes

Code comments link here; keep the reasons intact.

- **`SortDirection` namespace.** `TabularShaping/SortDirection.idl` declares it into `Microsoft.UI.Xaml.Controls.Tabular`. It must not go into `Microsoft.UI.Xaml.Data`, which the Windows App SDK also owns: a C# consumer of both winmds binds that namespace to the SDK's copy and fails with `CS0234`.
- **Tabular metadata IDL.** `Microsoft.UI.Xaml.Controls.Tabular.idl` is a renamed copy of MUXC's metadata IDL that produces `XamlControlsTabularXamlMetaDataProvider` and `TabularControlsResources`, avoiding duplicate runtime classes. It does not redeclare `Microsoft.UI.Xaml.CustomAttributes`, which come from MUXC's winmd (see `Tabular.ProjectImports.targets`), and must stay the first `@(Midl)` entry so its `MUX_*` macros reach every later IDL.
- **Private namespace.** `MU_PRIVATE_CONTROLS_NAMESPACE` equals MUXC's value (`Microsoft.UI.Private.Controls`); a Tabular child namespace breaks cppwinrt, which includes a parent that is never generated. It is safe because this build never references MUXC's private winmd. That namespace, not `[MUX_INTERNAL]`, keeps `ResizeGripper` and its peer out of shipped winmds.
- **`TableView` is unsealed** so apps can derive from it, consistent with other MUXC controls such as `ItemsView`, `ItemsRepeater`, `NavigationView` and `TabView`. (`ReferenceTracker` does not require it: the sealed `TableViewColumnHeader` uses it too.) `TableViewColumn` has a public constructor so apps can derive columns.
- **`TableViewRowTemplateSelector`** is projected only because `ItemTemplateWrapper` is in another DLL. It is `[MUX_INTERNAL]`, and unsealed with a constructor because MIDL requires that for a member-less class.

# Telemetry and TiP

TableView reports whether its own work succeeded (four TiP tests) and how it is used (three events), on the
Tabular providers. It collects no item data and no per-row or per-cell counts (see *Not collected* under
*Events*), and it blames the app only when app code decided an outcome (see *Who is blamed*).

On success an operation with a TiP test pays for its TiP start and stop and for reading the flow direction and the
source's row counts for its metrics; a sort or filter, or a request to expand or collapse one group,
also sets a used-feature bit. Each shaping verb resets and reads a count of app delegates that threw,
each call into `SelectionModel` clears a one-entry note, and while a loaded session is active an expansion request
first looks up whether it changes its group. Shaping also keeps a count for the metrics: the rows the last refresh
read. Attribution work runs only when something throws.

## TiP tests

| Test | Runs | Fails when TableView's own code throws (the HRESULT is included) |
|---|---|---|
| `TableViewInitializationTest` (64477764) | Once per template application, from the template applied with a source attached (whichever comes later) to the layout pass of the first row or group header, or at once for an empty view | `template_setup_failed` in `OnApplyTemplate`, `source_attach_failed` while attaching the source |
| `TableViewSortTest` (64745033) | An accepted sort (column header, `SortByColumn`, `ClearSort`, or an app change to a view's `SortDescriptions`), until the sorted rows are published and TableView has finished reacting on that turn (for a column sort, restoring selection, raising `Sorted` and the announcement) | `sort_failed` |
| `TableViewFilterTest` (64745036) | A filter change on the table's internal shaping source (no public trigger in V1), until the rows are published and TableView has finished reacting on that turn | `filter_failed` |
| `TableViewGroupExpansionTest` (64745037) | Expanding or collapsing one group, on the turn TableView applies the request | `group_expansion_failed` |

The operation tests share one implementation and report under their own measures (`OperationTestIdentity` in
`TableViewTipTests.h`). Measures 64745034 and 64745035 belonged to the retired edit tests and are not reused. Initialize closes Ignored with `app_template_incomplete` when a custom template lacks
`PART_RowsRepeater`, `PART_HeaderRow` or `PART_HeaderHost`, and with `unloaded_before_render` when the table is
unloaded while Initialize waits on rows to show and a non-zero body viewport (a realization fault, or a navigation
faster than the first layout); any other unload closes a running test with `unloaded`. Every test's metrics bucket is the
flow direction and size when it started: 0 left-to-right, 1 left-to-right with a source of at least 1,000 rows
before the filter, 2 right-to-left, 3 right-to-left with at least 1,000; the result's metrics
carry `rightToLeft`, `largeData`, and the `SourceRowsBucket` and `DataRowsBucket` counts as `sourceRowsBucket` and
`dataRowsBucket`. A source swap before Initialize has its verdict is part of Initialize.

A source swap after Initialize's verdict, selection, group configuration and an
expansion request that changes nothing (its group is already in that state, or is gone) run no TiP test; a
failure in one still writes `TableView_Error` while a loaded session is active (a source swap also before the first
`Loaded`). Measure/arrange, cell realization, and expanding or collapsing all groups are not tracked. A clear
verb, or a `Sort` with `SortDirection.None`, that has nothing to remove is not measured either. Scrolling is not
measured in the field; scroll performance is left to a lab benchmark.
Internal pipeline builds (`IsInternalWinUIBuild` and `TF_BUILD`) fail when Tabular falls back to the public TiP stub;
`UseTestInProductionStub=true` chooses the stub on purpose.

A process exit while a test runs is reported by TiP as that test's failure (`process_shutdown`). On Windows builds
whose Error Reporting recovers TiP results, so is a crash or hang (`crash_observed`, `hang_observed`; these come from
the OS runtime, not the TiP package TableView builds with). These bypass the test's rules, so TableView cannot
reclassify them. `Unloaded` and the destructor close a running test when they run before the exit.

## Who is blamed

- App code is blamed only when it decided the outcome: its exception left the operation, or its write
  stopped it. The test closes Ignored with `application_fault`; the `TableView_Error` diagnostic carries
  the category (callback, validation, write, factory or data).
- An app fault TableView recovers from (for example a throwing display factory) is reported, and the outcome
  stays TableView's.
- A deferred sort or expansion replayed from a `DispatcherQueue` callback has no caller to see an app handler's
  exception. TableView does not catch it there: it leaves the callback and ends the app, as any `DispatcherQueue`
  callback's exception does (WinUI does not raise it as `Application.UnhandledException`, and controls have no path
  to). A header `Style`'s `ContentTemplateSelector` that throws is swallowed and reported as a recovered app fault
  under the header refresh, and the header falls back to its text.
- The exception carries the blame. Each call into app code rethrows the app's exception tagged with the category,
  as a `CallerError` with the same HRESULT and error info (running out of memory stays a `std::bad_alloc`), and
  reading the app's collection throws its failures the same way; the catch that decides an outcome
  reads the type. A swallowed app exception, or another exception with the same HRESULT, is never blamed on the app.
  `SelectionModel` calls TableView back across the ABI, which keeps an exception's error object but not its C++
  type, so the call into `SelectionModel` tags the exception again when its error object is the one that left
  TableView's handler.
- A column's display factory and sort member path are the app's code only when the app derived the column class
  (it can override `GenerateElementCore` and `GetSortMemberPathCore`).
- An app filter predicate, sort or group key selector, or custom comparer that throws is contained by design: the
  row is filtered out, the key is null, the pair compares equal. The verb's outcome stands, and `TableView_Error`
  reports a recovered callback fault with the first HRESULT and how many threw, also when the verb then fails. A verb
  that a delegate starts inside another counts only its own.
- An app fault never overrides TableView's own failure in the same operation; each is reported, subject to
  the diagnostic's once-per-session limit.
- An app-supplied collection that throws when read, and broken caller contracts (one object on two rows, a
  row without an identity, invalid group or parent identities), are data faults. TableView's own invalid
  arguments, and failures reading collections TableView builds (such as the group list), stay TableView's.

Known gaps: app code TableView calls without tagging it (for example a header's `ToString`) counts as
TableView's if it throws inside a measured operation, and so does an element from a column factory that
XAML refuses because a container outside the visual tree holds it. An app exception that reaches TableView
back across any other ABI call loses its tag and counts as TableView's, and so does an app `SelectionChanged`
handler that runs out of memory inside a `SelectionModel` call, since that failure has no error object to match. For
the display factory and the sort member path the column class decides, so a built-in method that throws on an
app-derived column without an override counts as the app's. Running out of memory
while walking an enumeration-only source counts as TableView's, because
TableView's own allocation may be what failed. App delegates that throw outside a shaping verb (live shaping, a
source change) are not reported.
A source setter that throws during a `{Binding}` write never reaches TableView (`UpdateSource` returns normally),
so that commit counts as completed although the value did not land.

## Events

| Event | When | Contents |
|---|---|---|
| `TableView_Loaded` | First `Loaded` in a process while a listener is enabled (a later `Loaded` retries) | `LoadedVersion`, control version, `UTCReplace_AppSessionGuid` |
| `TableView_Instance` | Unloaded or destruction, once per loaded session, at most 64 per process | `InstanceVersion` and the fields below, `UTCReplace_AppSessionGuid` |
| `TableView_Error` | A TableView failure, an app fault, or a caught header-rebuild error | Operation, stage, attribution, category, `HResult` with `HResultAvailable`, `FaultCount` (more than 1 only for contained app delegates), `IsRecoverable` (true when TableView carried on). Logging provider, VERBOSE, `KEYWORD_TABLEVIEW`, no telemetry keyword; the first per operation, attribution and recoverability in a session (within a selection, an app fault that decided the outcome comes first) |

Every event also carries `SchemaVersion`.

`TableView_Instance` fields:

| Field | Values |
|---|---|
| `IsFirstLoad` | True for the instance's first loaded session |
| `ContentShown` | Across the instance's loads: 0 nothing yet; 1 a row or group header was shown; 2 no row was shown and a sample saw a source with no data rows |
| `EnabledFeatures`, `UsedFeatures` | Sorting 1, filtering 4, grouping 8 (2 was editing, 16 hierarchy and 32 live shaping; retired, not reused) |
| `SourceRowsBucket` | Rows before the filter: every source row |
| `DataRowsBucket` | Data rows after the filter, without group headers and whatever is expanded |
| `PeakRealizedRowsBucket` | Containers the rows repeater has created since the template was applied. It creates one only when none is free and keeps them across loads, so this is the most rows realized at once, plus the most group headers, over the instance's loads |
| `ColumnKinds` | Template 2, app-derived 4 (a column class that is not TableView's), `DisplayMemberBinding` set 8; 1 (text) is retired |
| `SourceKinds` | A collection TableView projected 1 (2, an app-supplied `TableViewSource`, is retired) |
| `IsRightToLeft` | The table flows right to left |
| `TemplateIncomplete` | The applied template lacks `PART_RowsRepeater`, `PART_HeaderRow` or `PART_HeaderHost` |

TableView samples at `Loaded` and `Unloaded` while the event can still be written. An event carries the union of
the bits and the larger count, as a bucket: 0 for none, k for 2^(k-1) up to 2^k - 1. A session that ends by
destruction without `Unloaded` carries the `Loaded` sample alone.

Enabled means allowed by the table for sorting (`CanUserSortColumns` and a column that can sort), and declared on
the internal shaping source for the other two. Used counts only after the instance has shown rows: a sort or filter that ran, or a request to expand or collapse one
group (expand-all requests do not count). A used feature is always reported enabled.

Three counts answer different questions and are never divided into one another: constructions
(RuntimeProfiler), instances (`TableView_Instance` with `IsFirstLoad`), and TiP results.

Not collected: action counts, cosmetic settings (density, grid lines, header visibility, row height),
tooltips, keyboard paging, column add or remove, automation peers, whether an `EmptyTemplate` is set, and
per-row or per-cell counters.

## Versions

Each starts at 1, the first release.

- A TiP test's data version: when its outcome rules or its data change.
- `InstanceVersion` and `LoadedVersion`: when that event's fields or their meaning change.
- `SchemaVersion`: when any TableView event changes.

# Appendix

## API notes not in the API spec

These contracts are documented only here; they belong in the [API spec](../../api-specs/TableView/TableView-spec.md).

- **Sort methods.** `SortByColumn` and `ToggleSortDirection` ignore `CanUserSort` and `CanUserSortColumns`, which gate user input only (pointer, keyboard, UIA Invoke). Turning any `CanUser*` flag off, column or table level, does not clear the active sort (WPF parity). `SortByColumn(column, None)` clears. `ToggleSortDirection` walks the column's `SortCycle`. Both return `false`, changing nothing, when `Sorting` is canceled, the column cannot sort (no sort path and no `CustomSortComparer`), rows lack identity, or the source is refused. `TableView.ClearSort()` clears column sorts (and a view's `SortDescriptions`) and returns `true` if anything was cleared.
- **Sort events.** `Sorting` is raised first and is cancellable, letting the app own the order (for example by writing a view's `SortDescriptions`, which lights the matching column). `Sorted` follows. A null `Column` means clear-all. An app that owns the order can instead set the column's display-only `SortDirection`.
- **`SortCycle`** is per column. Its first direction is the opening one; the `*None` variants add a step back to source order.
- **`SortMemberPath`.** When empty, an app-derived column can supply a path through the overridable `GetSortMemberPathCore()`; otherwise the column sorts only through `CustomSortComparer`. `CustomSortComparer` wins over the path and must be a pure function. An exception from it aborts a header sort or `SortByColumn` before commit: the previous sort and chevron stay, `Sorting` was raised and `Sorted` is not, and the fault is reported. A comparer that is not a strict order (for example one that never returns 0, `a > b ? 1 : -1`) is not an error: the view sorts with it, ties in some order. Any other failure of the view during the sort (an app view's `DeferRefresh` or `Refresh`, a `Filter` or group converter), whatever its type, propagates to the caller, `ArgumentException` included.
- **`ItemsSource`** accepts `IVector<Object>`, `IBindableVector`, `IIterable<Object>`, `IBindableIterable` or an `ICollectionView`.
- **Context flyouts.** First match wins. Cell: a `ContextFlyout` in the cell content, `CellContextFlyout`, the row's `ContextFlyout`, `TableView.ContextFlyout`. Header: a `ContextFlyout` in the header content, `HeaderContextFlyout`, `TableView.ContextFlyout`. Opening one focuses its target and does not change selection. When the table resolves the request (keyboard, or pointer on padding), a text control inside the content counts only with a locally set `ContextFlyout` (not a Style setter), and nested `TableView`s and items inside a nested items host are skipped.

## Known limitations

- **`*` needs a bounded width.** In a width-to-content host, `*` columns keep their provisional width.
- **Fixed columns wider than the viewport** collapse `*` columns to `MinWidth`, as in WPF.
- **Width-dependent height.** An `Auto` cell that fits its column is not re-measured at the final width.
- **Resize differs from WPF** next to `Pixel`/`Auto` neighbors: WPF assigns the neighbor a width, while `TableView` only redistributes `*` space, so those layouts pin rather than overflow.
- **Nested groups are not indented.** A subgroup header and its rows use the same lead offset as a top-level group; UIA `Level` carries the depth.

## Non-goals and deferred work

- **Not implemented:** trailing frozen columns, multi-select, `RowStyle`/`CellStyle`.
- **Deferred:** `Auto` shrink, multi-column sort, clipboard, incremental loading.
- **Deferred to V2 / future DataGrid:** cell editing (see [Editing](#editing)).
- **Non-goals:** column virtualization, row headers, marquee selection, spreadsheet-style interaction.
