Window placement persistence (MVP)
---

- [Window placement persistence (MVP)](#window-placement-persistence-mvp)
- [1. Background](#1-background)
  - [1.1. Guiding principles](#11-guiding-principles)
  - [1.2. Relationship to the large proposal](#12-relationship-to-the-large-proposal)
- [2. Conceptual pages](#2-conceptual-pages)
  - [2.1. Let WinUI remember and restore your window's placement](#21-let-winui-remember-and-restore-your-windows-placement)
  - [2.2. How WinUI and AppWindow work together](#22-how-winui-and-appwindow-work-together)
- [3. Examples](#3-examples)
  - [3.1. Persist window placement automatically](#31-persist-window-placement-automatically)
  - [3.2. Remember placement separately for each document window](#32-remember-placement-separately-for-each-document-window)
  - [3.3. Open a new window at the size of an existing window](#33-open-a-new-window-at-the-size-of-an-existing-window)
- [4. API reference](#4-api-reference)
  - [4.1. AppWindow.GetCurrentPlacement](#41-appwindowgetcurrentplacement)
  - [4.2. AppWindowPlacementDetails](#42-appwindowplacementdetails)
  - [4.3. AppWindowPlacementState](#43-appwindowplacementstate)
  - [4.4. Window.PlacementId](#44-windowplacementid)
  - [4.5. Window.Activate](#45-windowactivate)
- [5. API details](#5-api-details)
- [6. Future direction](#6-future-direction)
- [Appendix](#appendix)
  - [Relationship to existing experimental APIs](#relationship-to-existing-experimental-apis)
  - [Known limitations and work items](#known-limitations-and-work-items)
  - [Implementation and compatibility notes](#implementation-and-compatibility-notes)
  - [Unpackaged storage dependency](#unpackaged-storage-dependency)

## 1. Background
<!--
This section will not be moved to public docs.  Its purpose is to frame reasons
and context for these APIs.
Audience: folks have a little familiarity with WinUI, they want to understand how it fits
with the WinUI framework and Windows app dev ecosystem.
-->

Users may expect a reopened window to return to its previous position, size, and state.
This is an often-requested WinUI feature.

This spec defines the minimum viable product (MVP) for window placement persistence.
Your app sets one property, `Window.PlacementId`, and WinUI saves and restores the window's
placement. The MVP also adds a read-only way to get a window's current placement from
AppWindow. The MVP does not add an app-callable way to apply placement.

All APIs in this spec are experimental.

### 1.1. Guiding principles

These principles explain the API shape:

- **Enable the common case with one property.** Your app sets `PlacementId` in XAML markup or
  code to let WinUI manage the window's placement.
- **Let `Window.Activate()` still do the work.** Existing WinUI apps already call
  `Window.Activate()` to show their windows. The MVP adds no new method to call.
- **Keep the surface small, and keep it compatible with the full design.** Every MVP API uses
  the name, member names, and values from the
  [large proposal](../../design-notes/large-window-placement-proposal.md). WinUI can add the
  rest of that design later without breaking apps that use the MVP.
- **Preserve existing behavior when apps do not opt in.** Stable WinUI and AppWindow APIs
  keep their behavior when your app does not set `PlacementId`.

### 1.2. Relationship to the large proposal

The [large window placement proposal](../../design-notes/large-window-placement-proposal.md)
describes a fuller design: applying placement from app code, cascading, launch and restart
handling, full-screen restore, and explicit load and save. We are keeping that proposal as a
possible future direction.

The MVP ships first. It is a subset of the proposal. It also keeps two behaviors that WinUI
has today, where the proposal differs. See [6. Future direction](#6-future-direction).

## 2. Conceptual pages
<!--
This section WILL be moved to public docs.  Its purpose is to clearly explain to app authors
how to approach these APIs.  It is high-level, don't discuss corner cases yet.
Audience: App developers with a basic understanding of WinUI and no understanding of this feature area.
-->

When users reopen a window, they often expect it to appear where they left it. The window
placement persistence APIs let your app save and restore the window's position, size, and
state, even when the display layout or scaling changes.

### 2.1. Let WinUI remember and restore your window's placement

To opt a WinUI window in to placement persistence, set `Window.PlacementId` in XAML or code.
Then call `Window.Activate()` to show the window, as you do today.

- WinUI saves the window's position, size, and state when the window closes.
- WinUI restores them the next time your app opens a window with the same `PlacementId` and
  calls `Window.Activate()`.

WinUI adapts the saved placement to keep the window visible and usable. WinUI can choose
another display if the original display is disconnected, adjust the size for a DPI change,
and move the window to fit within a display's work area.

Reuse the same `PlacementId` when your app recreates a window that the user expects to open
where it was last closed. Use different IDs for windows whose positions your app should
remember separately.

WinUI does not reopen a window minimized or full screen. A window that the user closed
minimized reopens in the state it would restore to. A window that the user closed in full
screen reopens at its windowed position and size.

Both packaged and unpackaged apps support placement persistence. If your app is unpackaged,
initialize its ApplicationData context at startup, as shown in
[section 3.1](#31-persist-window-placement-automatically).

### 2.2. How WinUI and AppWindow work together

A WinUI `Window` and its underlying `AppWindow`, available through the `Window.AppWindow`
property, refer to the same native window. Each one has a different job:

| Layer | Responsibility |
| --- | --- |
| WinUI `Window` | Saves and restores placement for windows that set `PlacementId`. |
| `AppWindow` | Reports the window's current placement through `GetCurrentPlacement`. |

`AppWindow.GetCurrentPlacement` returns an `AppWindowPlacementDetails` object. This object is
a read-only snapshot of the window's position, size, state, and display information. When the
window is full screen or in compact overlay, the snapshot describes the windowed placement
underneath. WinUI uses this method to save a window that is full screen or in compact overlay.

## 3. Examples

### 3.1. Persist window placement automatically

Set `PlacementId` in XAML to let WinUI save the window's position, size, and state, and
restore them when your app reopens the window:

```xaml
<Window
    x:Class="MyApp.MainWindow"
    xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
    xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml"
    PlacementId="Contoso.Editor">
    <Grid />
</Window>
```

Then call `Activate` as usual to show your window:

```csharp
Window window = new MainWindow();
window.Activate();
```

Or set the ID in code:

```csharp
Window window = new MainWindow
{
    PlacementId = "Contoso.Editor",
};
window.Activate();
```

If your app is unpackaged, first initialize ApplicationData once during startup, before you
activate any window that has a `PlacementId`:

```csharp
// Unpackaged only.
Microsoft.Windows.Storage.ApplicationData.SetContextForUnpackaged("Contoso", "Editor");
```

See [the storage requirements](#44-windowplacementid).
The remaining examples assume unpackaged apps have completed this initialization.

### 3.2. Remember placement separately for each document window

This example opens one window per document. Each window uses its own `PlacementId`, so
WinUI remembers each document window's placement separately.

Use a stable, app-defined ID for each document, not a file path. A path can be longer than
the 260-character limit, and the same file can have more than one path.

```csharp
using Microsoft.UI.Xaml;

public void OpenDocumentWindow(Document document)
{
    Window window = new DocumentWindow(document)
    {
        // document.Id is an app-defined ID that stays the same across sessions.
        PlacementId = "Contoso.Editor.Document." + document.Id,
    };
    window.Activate();
}
```

### 3.3. Open a new window at the size of an existing window

This example opens a new window with the same normal size as an existing window, offset down
and to the right. It uses `GetCurrentPlacement`, so it works even when the existing window is
maximized, snapped, full screen, or in compact overlay. In each of those cases, `NormalRect`
is the window's position and size in the normal state, not maximized or snapped.

```csharp
using Microsoft.UI.Windowing;
using Microsoft.UI.Xaml;
using Windows.Graphics;

AppWindowPlacementDetails placement = existingWindow.AppWindow.GetCurrentPlacement();
RectInt32 normal = placement.NormalRect;

// The new window does not set PlacementId. If it did, and WinUI had saved placement for that
// ID, WinUI would restore the saved placement on Activate() and replace these bounds.
Window newWindow = new MainWindow();

// NormalRect and MoveAndResize both use physical pixels in screen coordinates.
const int offsetInPixels = 32;
newWindow.AppWindow.MoveAndResize(new RectInt32(
    normal.X + offsetInPixels,
    normal.Y + offsetInPixels,
    normal.Width,
    normal.Height));
newWindow.Activate();
```

## 4. API reference

The signatures in this section use MIDL3, an API-definition language, not C# application
code. See section 3 for C# usage and section 5 for the combined API definitions.

All APIs in this section are experimental.

**AppWindow APIs (`Microsoft.UI.Windowing`)**

### 4.1. AppWindow.GetCurrentPlacement

Returns an independent snapshot of the window's position, size, state, and display information.

```cs but actually midl3
AppWindowPlacementDetails GetCurrentPlacement();
```

Call this method on the AppWindow's owning UI thread before the window is destroyed.
The window can be hidden, including before you first show it or after you hide it.

**Returned placement**

| Presenter | Returned placement |
| --- | --- |
| Overlapped | The current state and normal restore bounds: the outer position and size when the window is not maximized, minimized, or snapped. |
| FullScreen | The windowed state and bounds the window used before it entered full screen. |
| CompactOverlay | The overlapped placement the window used before it entered compact overlay, not the overlay position or size. |

- The result does not say whether the window is full screen or in compact overlay.
  To find out, read `AppWindow.Presenter.Kind`.
- If the window moves directly between FullScreen and CompactOverlay, `GetCurrentPlacement`
  still returns the overlapped placement from before the window first left
  `OverlappedPresenter`.
- If the window has never used `OverlappedPresenter`, `GetCurrentPlacement` returns the
  window's placement from before AppWindow first applied the FullScreen or CompactOverlay
  presenter. For example, these can be the bounds the window was created with.

**Capture behavior**

AppWindow does not capture visibility, activation, Z-order, presenter kind, or presenter
configuration.

**Errors**

If AppWindow cannot obtain usable placement data, this method throws an exception.

### 4.2. AppWindowPlacementDetails

A read-only snapshot of a window's position, size, state, and saved display information.

```cs but actually midl3
runtimeclass AppWindowPlacementDetails
{
    Windows.Graphics.RectInt32 NormalRect { get; };
    Windows.Graphics.RectInt32 WorkArea { get; };
    Int32 Dpi { get; };
    AppWindowPlacementState State { get; };
    Windows.Graphics.RectInt32 SnappedRect { get; };
    String DeviceName { get; };
};
```

| Property | Meaning |
| --- | --- |
| `NormalRect` | Outer position and size to use when the window is not maximized, minimized, or snapped, including title bar and borders. Under FullScreen or CompactOverlay, these are the windowed bounds underneath. |
| `WorkArea` | The display's usable bounds, excluding reserved areas such as the taskbar. |
| `Dpi` | The display's dots per inch (DPI). At least 96. |
| `State` | Windowed state, including whether the window is minimized and the state to use when restored. See [AppWindowPlacementState](#43-appwindowplacementstate). |
| `SnappedRect` | Snapped visible-frame bounds, excluding invisible resize borders. Set when `State` is `Snapped` or `MinimizedFromSnapped`. All fields are zero otherwise. For a snapped window that is minimized, `State` can be `Minimized` and `SnappedRect` can be all zero. See [AppWindowPlacementState](#43-appwindowplacementstate). |
| `DeviceName` | GDI display name, for example `\\.\DISPLAY2`. This is not a permanent physical-device ID. |

- Your app cannot create an instance. `AppWindow.GetCurrentPlacement` returns one.
- All properties are get-only. The object does not change after AppWindow returns it.
- Rectangles use physical pixels in screen coordinates that span all displays.
  Negative screen coordinates are valid.
- `WorkArea`, `Dpi`, and `DeviceName` describe the display the window was on when
  AppWindow captured the placement.

**Threading**

You can read the object on any thread.

### 4.3. AppWindowPlacementState

Use one value to describe the window's state and, when minimized, the state to use when restored.

```cs but actually midl3
enum AppWindowPlacementState
{
    Normal = 0,
    Maximized = 1,
    Minimized = 2,
    Snapped = 3,
    MinimizedFromMaximized = 4,
    MinimizedFromSnapped = 5,
};
```

| Value | Minimized | Restore or visible state |
| --- | --- | --- |
| `Normal` | No | Normal |
| `Maximized` | No | Maximized |
| `Minimized` | Yes | Normal |
| `Snapped` | No | Snapped |
| `MinimizedFromMaximized` | Yes | Maximized |
| `MinimizedFromSnapped` | Yes | Snapped |

AppWindow reports `MinimizedFromSnapped` on a best-effort basis. Windows does not reliably
report that a minimized window restores to snapped. For a snapped window that is minimized,
AppWindow can report `Minimized` with an all-zero `SnappedRect`.

The MVP ships all six values. Adding values to an enum later can break app code that switches
over it.

**WinUI APIs (`Microsoft.UI.Xaml`)**

### 4.4. Window.PlacementId

Set `PlacementId` to opt the window in to automatic placement persistence.

```cs but actually midl3
String PlacementId;
```

The default value is empty, which means WinUI does not save or restore the window's placement.
IDs are case-sensitive and app-scoped. The setter throws `E_INVALIDARG` if the ID is longer
than 260 characters.

Setting this property does not move the window. When the ID is not empty, WinUI:

- Restores saved placement on the window's
  [first `Window.Activate()`, if eligible](#45-windowactivate).
- [Saves placement automatically](#automatic-saving) when the window closes.

If you change the ID after the first `Window.Activate()`, WinUI uses the new ID for later
saves, but does not restore again. If two windows share an ID, WinUI does not offset one from
the other, and WinUI keeps the last successfully saved placement.

**Storage**

An **unpackaged** app has no package identity; see
[Package identity](https://learn.microsoft.com/windows/apps/desktop/modernize/package-identity-overview).

- **Packaged apps:** WinUI saves placement in per-user app settings. Windows removes these
  settings when you uninstall the app.
- **Unpackaged apps:** Initialize the process-wide publisher and product context with
  `ApplicationData.SetContextForUnpackaged` before you activate a window that has a
  `PlacementId`. WinUI saves placement in per-user settings scoped to that context. Use the
  same context across processes and app versions that should share placement data. Your
  app's uninstaller is responsible for removing the settings.

If your unpackaged app does not initialize the context, WinUI does not restore or save
placement, and writes a message to the debugger output.

WinUI may evict older placement entries. Treat saved placement as a preference, not as the
only copy of application state.

<a id="automatic-saving"></a>

**Automatic saving**

WinUI saves the window's placement for its `PlacementId`:

- Once, after the window's close is accepted. If your app cancels the close by setting
  `Handled` in a `Window.Closed` handler, WinUI does not save.
- When Windows ends the user session. A canceled session end does not trigger a save.

Saving requires all of these conditions:

- `PlacementId` is not empty.
- Your app presented the window through `Window.Activate()`, and the first `Activate()` call
  returned with the window still open. If your app closes the window during that call, for
  example from an `Activated` handler, WinUI does not save. Showing the window only through
  `AppWindow.Show()` does not make it eligible for saving.
- If the window is in FullScreen or CompactOverlay, WinUI has usable windowed bounds for it.
  WinUI has them if it restored the window's placement, or if the window used
  `OverlappedPresenter` after your app activated it.

**Saving behavior**

- For a window that uses `OverlappedPresenter`, WinUI saves its current placement.
- For a window in FullScreen or CompactOverlay, WinUI calls `AppWindow.GetCurrentPlacement`
  and saves the windowed placement underneath.
- WinUI does not record whether the window was full screen or in compact overlay.
- Automatic saving is best effort. If a save fails, WinUI keeps the previous saved placement.
- WinUI does not recreate windows or guarantee that saved placement survives a crash,
  forced termination, or power loss.

### 4.5. Window.Activate

Call this existing method to present a window. The MVP does not change its signature.

```cs but actually midl3
void Activate(); // existing
```

**First call**

On the first call to `Activate`, WinUI restores the window's saved position, size, and state,
if all of these conditions are met:

- `PlacementId` is not empty.
- WinUI has valid saved placement for that `PlacementId`.
- The window's underlying AppWindow uses `OverlappedPresenter`.

This is called **automatic placement**. In this case:

- If the window is not visible yet, WinUI applies the placement before it shows the window.
- If your app already showed the window through `AppWindow.Show()`, WinUI still applies the
  placement, and the visible window moves.
- WinUI adapts the saved placement to the current displays. See
  [Display adaptation](#display-adaptation).

WinUI restores each saved state as follows:

| Saved `State` | Restored state |
| --- | --- |
| `Normal` | Normal, at `NormalRect`. |
| `Maximized` | Maximized. `NormalRect` is the restore bounds. |
| `Minimized` | Normal, at `NormalRect`. |
| `Snapped` | Snapped, at `SnappedRect`. |
| `MinimizedFromMaximized` | Maximized. `NormalRect` is the restore bounds. |
| `MinimizedFromSnapped` | Snapped, at `SnappedRect`. |

- WinUI saves `MinimizedFromSnapped` on a best-effort basis. If your app's window is snapped,
  minimized, and then closed, it can reopen normal at `NormalRect` instead of snapped. A window
  that was maximized, minimized, and then closed does reopen maximized. See
  [Known limitations and work items](#known-limitations-and-work-items).
- WinUI does not restore a window as minimized.
- WinUI does not restore full screen or compact overlay. A window saved while full screen
  or in compact overlay restores to the windowed placement underneath.
- If your app sets the FullScreen or CompactOverlay presenter before the first `Activate()`,
  the window keeps that presenter. WinUI does not restore placement over it.
- WinUI does not apply startup hints from the process's `STARTUPINFO`, such as a request to
  start maximized or minimized.
- Some results differ by Windows version. See
  [Known limitations and work items](#known-limitations-and-work-items).

If the window does not meet the conditions above, WinUI does not change the window's
placement.

<a id="display-adaptation"></a>

**Display adaptation**

WinUI uses the saved `WorkArea`, `Dpi`, and `DeviceName` to adapt saved bounds to the
current displays:

| Display configuration when WinUI restores the placement | How WinUI adjusts saved bounds |
| --- | --- |
| The display configuration is unchanged | Keep the saved bounds, if they fit in the work area. |
| Displays are rearranged | Find the saved display by `DeviceName`, then move the bounds to that display's current position. |
| The saved display is disconnected | Choose the connected display with the largest intersection with the saved normal bounds, or the nearest display if none intersects. |
| Display scaling changes | Adjust the normal size to keep approximately the same size in device-independent pixels (DIPs). |
| The taskbar or another reserved area changes | Adjust the bounds to the current work area. |
| The saved bounds do not fit in the selected display's work area | Move the window into the work area. If the window is resizable, also reduce its size to fit. |

**Later calls**

After the first call, WinUI does not restore placement again. Later calls behave as they do
today.

**Errors**

Automatic placement is best effort. If WinUI cannot read or apply the saved placement,
WinUI shows the window at its current placement.

## 5. API details

All APIs are experimental. When they are approved as stable, the AppWindow APIs move to
`WindowsAppSDKContract 2.8` and `Window.PlacementId` moves to `WinUIContract 12`.

```cs but actually midl3
namespace Microsoft.UI.Windowing
{
    [experimental]
    enum AppWindowPlacementState
    {
        Normal = 0,
        Maximized = 1,
        Minimized = 2,               // Minimized; restores to Normal.
        Snapped = 3,
        MinimizedFromMaximized = 4,  // Minimized; restores to Maximized.
        MinimizedFromSnapped = 5,    // Minimized; restores to Snapped.
    };

    // A read-only snapshot. Only AppWindow.GetCurrentPlacement creates instances.
    [experimental]
    [marshaling_behavior(agile)]
    runtimeclass AppWindowPlacementDetails
    {
        Windows.Graphics.RectInt32 NormalRect { get; };
        Windows.Graphics.RectInt32 WorkArea { get; };
        Int32 Dpi { get; };
        AppWindowPlacementState State { get; };
        Windows.Graphics.RectInt32 SnappedRect { get; };
        String DeviceName { get; };
    };

    runtimeclass AppWindow
    {
        [experimental]
        {
            AppWindowPlacementDetails GetCurrentPlacement();
        }
    };
}

namespace Microsoft.UI.Xaml
{
    [webhosthidden]
    unsealed runtimeclass Window
    {
        void Activate(); // EXISTING-STABLE

        [experimental]
        {
            String PlacementId;
        }
    };
}
```

## 6. Future direction
<!--
This section will not be moved to public docs.
-->

The [large window placement proposal](../../design-notes/large-window-placement-proposal.md)
is a possible future direction. WinUI can add its pieces later. Each addition below is
additive to the ABI. MIDL3 lets a later interface add `{ set; }` to a property that shipped
get-only.

| Later addition | Effect on apps that use the MVP |
| --- | --- |
| `AppWindowPlacementDetails` constructor `(normalRect, workArea, dpi)` | None. A new factory interface adds it. |
| `AppWindowPlacementDetails` property setters | None. A new interface adds `{ set; }`. |
| `IsFullScreen`, `VirtualDesktopId` on `AppWindowPlacementDetails` | None by itself. WinUI needs a new saved-data version to store `IsFullScreen`. |
| `TryGetDisplayArea`, `MoveToDisplayArea`, `TryCreateCascadedFrom` | None. |
| `AppWindow.ApplyPlacement`, `PlacementReason` | None, if WinUI's automatic restore keeps the MVP rules. |
| `AppWindow.PlacementRestorationBehavior` | None for WinUI's automatic placement. The existing experimental property defaults to `All`, and the proposal's default is `AllowShowMaximized` and `AllowShowSnapped`. Reconcile the defaults before the property leaves experimental. |
| `Window.Activate(PlacementReason)` | None. Parameterless `Activate()` means `WindowOpen`. |
| `Window.PlacementMode`, `WindowPlacementMode` | None, if the default is `RestoreAndSave`. |
| `Window.TryLoadPlacementDetails`, `Window.SavePlacementDetails`, `Window.TryGetCascadedPlacementDetails` | None. They read the saved data that the MVP writes. |
| Automatic cascading in `RestoreAndSave` | **Changes behavior.** Windows that share a `PlacementId` start to cascade. Make it opt-in, or accept the behavior change. |

The MVP differs from the proposal in these behaviors. The first two rows keep current WinUI
behavior. The other rows are proposal features that the MVP leaves out.

| Behavior | MVP | Proposal |
| --- | --- | --- |
| Restore after `AppWindow.Show()` | WinUI restores on the first `Window.Activate()` even if your app already called `AppWindow.Show()`. This matches current WinUI behavior. | WinUI skips automatic placement. |
| Save after `AppWindow.Show()` only | WinUI does not save. Saving requires `Window.Activate()`. This matches current WinUI behavior. | WinUI saves. |
| Full screen | Never restored. | Restored when `PlacementRestorationBehavior` allows it. |
| Cascading | None. | Default in `RestoreAndSave`. |
| Startup hints | Ignored. | Applied with `PlacementReason.WindowOpenForAppLaunch`. |
| Virtual desktop | Not captured or restored. | `VirtualDesktopId`. |

If WinUI adds the proposal's APIs, the proposal's `Window.PlacementId` and `Window.Activate`
docs need to match the MVP's `AppWindow.Show()` behavior, or document it as an exception.

## Appendix

### Relationship to existing experimental APIs

Earlier experimental Windows App SDK releases include a different `AppWindowPlacementDetails`
shape and other experimental placement members on AppWindow. This spec reshapes
`AppWindowPlacementDetails` to the MVP shape. All of these APIs stay experimental.

| Existing experimental API | With this spec |
| --- | --- |
| `AppWindowPlacementDetails.Create` | Removed. Your app cannot create an instance in the MVP. The proposal's constructor can be added later. |
| `AppWindowPlacementDetails.ShowCmd` | Replaced by `State`. |
| `AppWindowPlacementDetails.ArrangeRect` | Replaced by `SnappedRect`. |
| `AppWindowPlacementDetails.Flags` (`PlacementInfo`) | Replaced by `State`. The full screen flag maps to an experimental `IsFullScreen` property, which is not part of the MVP. |
| `AppWindowPlacementDetails.NormalRect`, `WorkArea`, `Dpi`, `DeviceName` | Kept, with the meanings in [4.2](#42-appwindowplacementdetails). |
| `AppWindow.GetCurrentPlacement` | Kept. Returns the reshaped `AppWindowPlacementDetails`. |
| `AppWindow.PersistedStateId`, `SaveCurrentPlacement`, `SaveCurrentPlacementForAllPersistedStateIds` | Still experimental. Not part of this spec. |
| `AppWindow.SetCurrentPlacement` | Still experimental. Not part of this spec. It takes the reshaped `AppWindowPlacementDetails`. Its behavior is unchanged, including the switch to the FullScreen presenter for a full screen placement. |
| `AppWindow.PlacementRestorationBehavior` | Still experimental. Not part of this spec. The default stays `All`. |
| `PlacementRestorationBehavior.AllowShowArranged` | Renamed to `AllowShowSnapped`, to match the proposal. The value stays 4. |

The existing experimental `PlacementRestorationBehavior` enum has the same flag values as the
proposal's enum: 1 for maximized (`AllowShowMaximized`), 2 for full screen
(`AllowShowFullScreen`), and 4 for snapped (`AllowShowSnapped`). The existing enum also has
`UseStartupInfoForFirstWindow` and `All`, which the proposal does not have. The existing
property's default, `All`, differs from the proposal's default. Future work needs to reconcile
these differences.

### Known limitations and work items

| Item | Type | Detail |
| --- | --- | --- |
| Windowed placement under FullScreen and CompactOverlay | Work item, in progress | Current Windows App SDK builds can return the full screen or overlay bounds from `GetCurrentPlacement`, unless the window uses `PersistedStateId`. A pending Windows App SDK change records the overlapped placement when the window leaves `OverlappedPresenter`, and returns it under FullScreen and CompactOverlay, including after the window moves between them. |
| Saving under FullScreen and CompactOverlay | Work item, in progress | Current WinUI builds skip the save when the window is full screen. A pending WinUI change saves the windowed placement underneath. It depends on the Windows App SDK change above. Both changes ship in the same Windows App SDK release. |
| Unpackaged apps | Work item | Current WinUI builds require package identity. See [Unpackaged storage dependency](#unpackaged-storage-dependency). |
| Minimized from snapped | Limitation | `MinimizedFromSnapped` is best effort. Win32 has no reliable signal that a minimized window restores to snapped, because `IsWindowArranged` returns false while the window is minimized. `AppWindow.GetCurrentPlacement` can report `Minimized` with an all-zero `SnappedRect`. On Windows 10, the reported bounds are offscreen, so WinUI does not save and keeps the previous saved placement. On Windows 11, Windows reports the window as minimized from normal, so WinUI saves `Minimized` with the normal bounds and replaces the previous saved placement. The window then reopens normal, not snapped. |
| `AppInstance.Restart` | Limitation | Restart does not close windows first, so WinUI does not save. Call `Window.Close()` before `Restart`. |
| Windows that share a `PlacementId` | Limitation | WinUI does not cascade them, so they open on top of each other. The last successful save wins. |
| Startup hints | Limitation | WinUI ignores `STARTUPINFO` hints, such as a launch request to start maximized or minimized. |
| Full screen | By design | WinUI does not restore full screen. The window restores to its windowed placement underneath. |
| Borderless window that covers a display | Limitation | If a window uses `OverlappedPresenter` with no border or title bar and covers a whole display, Windows reports it as full screen. Its normal bounds are not reliable, so WinUI does not save and keeps the previous saved placement. Use the FullScreen presenter instead. |
| Snapping turned off | Limitation | When the Windows snap setting is off, Windows 10 restores a saved snapped window at its normal bounds. Windows 11 restores the snap. |
| Windows that are not resizable | Limitation | On Windows 11, WinUI keeps the window's current size. On Windows 10, WinUI can apply the saved size, so the window can extend beyond the work area. |

### Implementation and compatibility notes

- For packaged apps, WinUI uses `ApplicationData.GetDefault().LocalSettings`.
- For unpackaged apps, WinUI uses parameterless
  `Microsoft.Windows.Storage.ApplicationData.GetForUnpackaged().LocalSettings`, scoped to the
  process-wide publisher and product context.
- WinUI saves before it destroys the native window, while AppWindow still has its presenter.
  If the native window is destroyed without WinUI's shutdown path, WinUI saves from
  `AppWindow.Destroying`. WinUI saves at most once per close.
- WinUI stores each placement as a versioned record. The MVP writes version 1, the format
  WinUI uses today. A later version can add fields such as full-screen intent. A reader that
  supports a later version fills missing fields with defaults: `IsFullScreen = false` and
  `VirtualDesktopId = null`.
- WinUI versions that support only version 1 skip restore for a record with a later version.
  They do not fail.

### Unpackaged storage dependency

Unpackaged placement persistence depends on the proposed parameterless
`ApplicationData.GetForUnpackaged()` and `ApplicationData.SetContextForUnpackaged` APIs in
the [unpackaged storage API spec PR](https://github.com/microsoft/WindowsAppSDK/pull/6946).
These APIs must be available when unpackaged placement persistence ships.
The existing overload that takes publisher and product arguments does not initialize the
process-wide context WinUI needs.
