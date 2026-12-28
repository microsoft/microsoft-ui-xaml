# TableView sample

A WinUI 3 desktop app with one page per `Microsoft.UI.Xaml.Controls.Tabular.TableView` feature. It
is an ordinary package consumer, like the [ChartApp](../ChartApp) samples: it references
`Microsoft.WindowsAppSDK.WinUI` and nothing else. The control's API and behaviour are documented in
the [TableView API spec](../../docs/api-specs/TableView/TableView-spec.md); this file covers building
and running the sample.

## Prerequisites

- Visual Studio 2022 with the **Desktop development with C++** and **.NET Desktop** workloads.
- A full repo initialization has been run once from the repo root:

  ```
  .\init.cmd
  ```

## Build

`TableView` is not in any published `Microsoft.WindowsAppSDK.WinUI` package yet, so this sample can
only build against a **locally packed** component. Building the project on its own resolves the
package from the feed and fails with `CS0234: The type or namespace name 'Tabular' does not exist`.

The supported flow packs the component and passes the matching version for you:

```
.\Build.cmd product
.\Build.cmd samples
```

To iterate on just this app, pack once and point the build at that version:

```
.\pack.component.cmd /version 3.0.0-mylocal
.\initrun.ps1 msb /q /restore Samples\TableViewSampleApp\TableViewSampleApp.csproj /p:Platform=x64 /p:WinUIVersion=3.0.0-mylocal
```

Re-run `pack.component.cmd` after every control change. NuGet caches by version, so use a fresh
version string, or delete `packages\microsoft.windowsappsdk.winui\` first.

`TableView` is `[MUX_PREVIEW]`: C# usage raises `CS8305` (suppressed through `NoWarn` in the project
file) and XAML usage raises `WMC1501` (left visible on purpose).

## Run

```
BuildOutput\obj\amd64chk\Samples\TableViewSampleApp\TableViewSampleApp.exe
```

Launch arguments:

- `--page=<tag>` opens a page directly; the tags are listed under [Pages](#pages).
- `--show-dev-info` shows a developer status bar with the loaded Tabular controls assembly path,
  size and timestamp.
- `--verify-groups` / `--verify-selection` run a local UIA verification log harness. They do nothing
  unless the app was built with `/p:TableViewSampleEnableVerificationLogs=true`; a normal build
  writes no log files.

## Using TableView in your own app

Reference `Microsoft.WindowsAppSDK.WinUI` and, in `App.xaml`, merge `TabularControlsResources` after
`XamlControlsResources`; without it the column-header style fails to resolve on the first layout
pass. See the API spec's
[Setting up TabularControlsResources](../../docs/api-specs/TableView/TableView-spec.md#setting-up-tabularcontrolsresources)
and [basic usage](../../docs/api-specs/TableView/TableView-spec.md#basic-usage-text-cells-with-displaymemberbinding).

## Pages

The navigation pane groups the pages as below. Every page except Home, Settings and About shows its
source (XAML and C#) in a **Source code** expander. The pages are code-behind on purpose (no view
models): each one demonstrates TableView API calls, not app architecture.

| Group | Page (`--page=` tag) | Shows |
|---|---|---|
| Top | Home (`Home`) | Overview |
| Quick start | Showcase (`Showcase`) | A people directory combining the features in one table |
| Scenarios | Task Manager (`TaskManager`) | A process list built from template cells |
| | File Explorer (`FileExplorer`) | A folder listing read on a background thread |
| | File properties (`FileProperties`) | A Properties dialog for the sample's own binaries |
| Basics | Selection (`Selection`) | `SelectionMode`, index-based selection from code |
| | Sorting (`Sort`) | Header-click sort and the sort methods |
| | Filtering (`Filter`) | `CollectionViewSource.Filter` |
| | CollectionViewSource shaping (`CollectionViewShaping`) | Grouping, filtering and sorting through one `CollectionViewSource` |
| | Keyboard navigation + accessibility (`KeyboardNav`) | Keyboard model and UI Automation |
| Columns | Column layout &amp; sizing (`ColumnLayout`) | Pixel, Auto and Star widths, Min/Max clamps, drag-to-resize |
| | Column lifecycle (`ColumnLifecycle`) | Adding, removing, moving and hiding columns at run time |
| | Column reordering (`ColumnReorder`) | `CanUserReorderColumns`: drag or Ctrl+Shift+Left/Right on a header |
| | Headers visibility (`HeadersVisibility`) | `HeadersVisibility` |
| Rows &amp; cells | Tooltips (`ToolTips`) | `HeaderToolTip` and `CellToolTipBinding` |
| | Context menus (`ContextMenus`) | Cell, row, header and group-header menus (see below) |
| | Grouped rows (`Groups`) | Grouping through `PropertyGroupDescription` |
| | Hierarchy (`Hierarchy`) | A process tree (see below) |
| | Grid lines visibility (`GridLinesVisibility`) | `GridLinesVisibility`, including the header lines |
| | Text wrap + row height (`TextWrap`) | Wrapping template cells; each row sizes to its tallest cell |
| | Cell templating (`CellTemplating`) | `TableViewTemplateColumn` cells |
| | Empty state (`EmptyState`) | `EmptyTemplate` |
| | Density (`Density`) | Compact, Standard and Comfortable |
| Power user | Right-to-left layout (`RightToLeft`) | `FlowDirection="RightToLeft"` |
| | Virtualization (`Virtualization`) | Row virtualization with 50,000 rows |
| | Performance (`Performance`) | Timed bind, sort, filter and group workloads |
| Footer | Theme &amp; settings (`Settings`) | App theme |
| | About (`About`) | Build details |

**Context menus.** The page demonstrates per-column cell and header flyouts and row fallback with
the shared people data: a **Name** cell menu whose items bind to the row item, a shared row menu
(**Copy row**, **Move to next department**, **Remove from list**) set through an implicit
`TableViewRow` style, per-column header menus that hide columns, a group header menu set through an
implicit `TableViewGroupHeader` style, and the table's own `ContextFlyout` as the final fallback. The
rail switches the cell, row and header menus off. The row menu varies per row kind: its `Opening`
handler reads `MenuFlyout.Target` (the row, also for a cell request) and keeps the items tagged for
that kind, so managers (people with reports) also get **Email team**; **Deactivate** /
**Reactivate** bind `Visibility` to the person's `IsActive`. For resolution order, targeting and
focus, see the API spec's [Context menus](../../docs/api-specs/TableView/TableView-spec.md#context-menus).

**Hierarchy.** A Task Manager style process tree supplied as roots with existing nested `Children`
collections. Configure the `CollectionViewSource` with
`new ChildrenHierarchyDescription { ChildrenPath = "Children" }` or
`new ChildrenHierarchyDescription("Children")`. The default constructor supports markup/property
initialization, but the path must be explicitly set and nonempty. Every item type, including leaves,
must expose the path; heterogeneous trees need a common path or application-owned model adapters.
A missing/invalid path or noncollection value is an error; a resolved null or empty child collection
is a leaf. Duplicate references, cycles and null items are rejected.

CVS filters with ancestor retention and sorts each sibling list without reordering source child
collections. Observable child changes and notified path replacements are followed even without live
sort/filter enabled; ordinary item-property shaping still follows the live flags. Discovery may be
eager. `TableView` only presents the tree (`ExpandRow`, `ExpandAllRows`); its expansion changes displayed
rows, not the underlying view's full shaped pre-order, Count/indexes or currency. A `ListView` in the
rail shows that full pre-order, including descendants collapsed in the table. Expansion intent
survives refresh/sort/filter for surviving item objects, not a new object with an equal application ID.
Custom hierarchy providers may still supply node keys. There is no new TableView API/flag, selector,
parent-key adapter, asynchronous child loading or application-key restoration. `ChildrenPath` is a
simplified binding-like accessor, not WPF or WinUI 2 API parity. See the API spec's
[Hierarchical rows](../../docs/api-specs/TableView/TableView-spec.md#hierarchical-rows).

## Maintaining the sample

See [AGENTS.md](AGENTS.md) for the sample's conventions: page structure, source snippets
(`tools\Update-Snippets.ps1`), and accessibility rules.
