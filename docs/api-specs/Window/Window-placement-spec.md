Window placement persistence
---

- [Window placement persistence](#window-placement-persistence)
- [1. Background](#1-background)
  - [1.1. Guiding principles](#11-guiding-principles)
- [2. Conceptual pages](#2-conceptual-pages)
  - [2.1. Let WinUI remember and restore your window's placement](#21-let-winui-remember-and-restore-your-windows-placement)
  - [2.2. How WinUI and AppWindow work together](#22-how-winui-and-appwindow-work-together)
- [3. Examples](#3-examples)
  - [3.1. Persist window placement automatically](#31-persist-window-placement-automatically)
  - [3.2. Remember placement separately for each document window](#32-remember-placement-separately-for-each-document-window)
  - [3.3. Reopen a full-screen window](#33-reopen-a-full-screen-window)
  - [3.4. Save and restore placement yourself](#34-save-and-restore-placement-yourself)
- [4. API reference](#4-api-reference)
  - [4.1. AppWindow.GetCurrentPlacement](#41-appwindowgetcurrentplacement)
  - [4.2. AppWindowPlacementDetails](#42-appwindowplacementdetails)
  - [4.3. AppWindowPlacementState](#43-appwindowplacementstate)
  - [4.4. Window.PlacementId](#44-windowplacementid)
  - [4.5. Window.Activate](#45-windowactivate)
- [5. API details](#5-api-details)
- [Appendix](#appendix)
  - [Possible additions](#possible-additions)
  - [Relationship to existing experimental APIs](#relationship-to-existing-experimental-apis)
  - [Known limitations](#known-limitations)
  - [Implementation and compatibility notes](#implementation-and-compatibility-notes)
  - [Storage dependency for apps without package identity](#storage-dependency-for-apps-without-package-identity)

## 1. Background
<!--
This section will not be moved to public docs.  Its purpose is to frame reasons
and context for these APIs.
Audience: folks have a little familiarity with WinUI, they want to understand how it fits
with the WinUI framework and Windows app dev ecosystem.
-->

Users may expect a reopened window to return to its previous position, size, and state.
This is an often-requested WinUI feature.

This spec defines window placement persistence. Your app sets one property,
`Window.PlacementId`, and WinUI saves and restores the window's placement. This spec also
defines a read-only way to get a window's current placement from AppWindow. It does not define
an app-callable way to apply placement.

The AppWindow APIs in this spec are in `WindowsAppSDKContract` 2.8. `Window.PlacementId` is
in `WinUIContract` 12. This spec calls this set of APIs **Window-Placement-v1**. Until they
ship as stable, preview releases mark these APIs experimental. Other experimental placement
APIs are not part of Window-Placement-v1, and they stay experimental. See
[Relationship to existing experimental APIs](#relationship-to-existing-experimental-apis).

### 1.1. Guiding principles

These principles explain the API shape:

- **Enable the common case with one property.** Your app sets `PlacementId` in XAML markup or
  code to let WinUI manage the window's placement.
- **Let `Window.Activate()` do the work.** WinUI apps call `Window.Activate()` to show their
  windows. Your app does not call another method to restore placement.
- **Keep the surface small and extensible.** Other placement APIs, such as a way to apply
  placement from app code, can extend this surface without breaking apps that use these APIs.
  See [Possible additions](#possible-additions).
- **Preserve existing behavior when apps do not opt in.** When your app does not set
  `PlacementId`, WinUI does not save or restore the window's placement, and existing WinUI and
  AppWindow APIs keep their behavior.
- **WinUI Window and AppWindow work together.** AppWindow wraps the HWND, and WinUI's `Window`
  builds on AppWindow. When the AppWindow is using a `FullScreenPresenter` or
  `CompactOverlayPresenter`, only AppWindow knows the placement that the window returns to when
  it switches back to `OverlappedPresenter`. `AppWindow.GetCurrentPlacement` lets WinUI, and
  other frameworks, read that placement.

## 2. Conceptual pages
<!--
This section WILL be moved to public docs.  Its purpose is to clearly explain to app authors
how to approach these APIs.  It is high-level, don't discuss corner cases yet.
Audience: App developers with a basic understanding of WinUI and no understanding of this feature area.
-->

When users reopen a window, they often expect it to appear where they left it. The window
placement persistence APIs let WinUI save and restore the window's position, size, and
state, even when the display layout or scaling changes.

### 2.1. Let WinUI remember and restore your window's placement

To opt a WinUI window in to placement persistence, set `Window.PlacementId` in XAML or code.
Then call `Window.Activate()` to show the window.

- WinUI saves the window's position, size, and state when the window closes.
- WinUI restores the placement the next time your app opens a window with the same `PlacementId` and
  calls `Window.Activate()`.

WinUI adapts saved placement to the current displays. See
[Display adaptation](#display-adaptation).

Reuse the same `PlacementId` when your app recreates a window that the user expects to open
where it was last closed. Use a different ID for each window whose placement WinUI should
save separately.

WinUI does not reopen a window minimized or with a `FullScreenPresenter`. See
[`Window.Activate`](#45-windowactivate).

Apps with and without package identity support placement persistence. If your app has no
package identity, initialize its ApplicationData context at startup, as shown in
[section 3.1](#31-persist-window-placement-automatically).

### 2.2. How WinUI and AppWindow work together

A WinUI `Window` and its underlying `AppWindow`, available through the `Window.AppWindow`
property, refer to the same native window. Each one has a different job:

| Layer | Responsibility |
| --- | --- |
| WinUI `Window` | Saves and restores placement for windows that set `PlacementId`. |
| `AppWindow` | Reports the window's current placement through `GetCurrentPlacement`. |

`AppWindow.GetCurrentPlacement` returns an
[`AppWindowPlacementDetails`](#42-appwindowplacementdetails) object. When the AppWindow is
using a `FullScreenPresenter` or `CompactOverlayPresenter`, the object describes the window's
placement from when it last used `OverlappedPresenter` (the default presenter). The
`IsMinimized` property reflects the window's current minimized state, no matter which
presenter is in use.
WinUI uses this method to save that placement.

## 3. Examples

### 3.1. Persist window placement automatically

Set `PlacementId` in XAML to let WinUI save the window's position, size, and state, and
restore them when your app reopens the window:

```xaml
<Window
    x:Class="MyApp.MainWindow"
    xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
    xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml"
    PlacementId="Editor">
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
    PlacementId = "Editor",
};
window.Activate();
```

If your app has no package identity, first initialize ApplicationData once during startup,
before you activate any window that has a `PlacementId`:

```csharp
// Apps without package identity only.
Microsoft.Windows.Storage.ApplicationData.SetContextForUnpackaged("Contoso", "Editor");
```

Your app can instead define the context in its executable's resources, so it doesn't need
to call `SetContextForUnpackaged`. See [the storage requirements](#storage).
The remaining examples assume apps without package identity have initialized this context.

### 3.2. Remember placement separately for each document window

This example opens one window per document. Each window uses its own `PlacementId`, so
WinUI remembers each document window's placement separately.

Use a stable, app-defined ID for each document, not a file path. A file's path can change,
and the same file can have more than one path.

```csharp
using Microsoft.UI.Xaml;

public void OpenDocumentWindow(Document document)
{
    Window window = new DocumentWindow(document)
    {
        // document.Id is an app-defined ID that stays the same across sessions.
        PlacementId = "Editor.Document." + document.Id,
    };
    window.Activate();
}
```

### 3.3. Reopen a full-screen window

When WinUI applies a saved placement, it never sets the `AppWindow` presenter to a
`FullScreenPresenter`, even if the `AppWindow` was using `FullScreenPresenter` when it closed.

This example is a video player. When the window closes, the app stores its own
`WasFullScreen` flag. When the app launches, it calls `Activate`, so WinUI applies the saved
windowed placement. Then, if the flag is set, the app switches the AppWindow to a
`FullScreenPresenter`.

```csharp
using Microsoft.UI.Windowing;
using Microsoft.UI.Xaml;

public sealed partial class PlayerWindow : Window
{
    public PlayerWindow()
    {
        InitializeComponent();
        PlacementId = "VideoPlayer.Main";

        Closed += (sender, args) =>
        {
            // AppSettings is your app's own settings store.
            AppSettings.WasFullScreen =
                AppWindow.Presenter.Kind == AppWindowPresenterKind.FullScreen;
        };
    }
}
```

```csharp
var window = new PlayerWindow();

// WinUI applies the saved windowed placement, such as Restored or Maximized.
window.Activate();

if (AppSettings.WasFullScreen)
{
    window.AppWindow.SetPresenter(AppWindowPresenterKind.FullScreen);
}
```

The window may briefly appear at its windowed placement before your app switches it to a
`FullScreenPresenter`.

If the AppWindow is using a `FullScreenPresenter` when the window closes, WinUI saves its
underlying windowed placement. After your app switches the reopened window to a
`FullScreenPresenter`, the user can exit full-screen mode and return to that placement, such
as maximized or at its restored bounds.

Switch to a `FullScreenPresenter` after `Activate`, not before. If your app switches to a
`FullScreenPresenter` before the first `Activate`, WinUI does not apply the saved placement.

### 3.4. Save and restore placement yourself

This example shows how you can use `AppWindow.GetCurrentPlacement` to reopen a window
where the user last closed it. This is not a complete implementation of window placement
persistence. If you're using the WinUI `Window` class, see
[`Window.PlacementId`](#44-windowplacementid) to understand how WinUI can preserve your
window's placement automatically.

```csharp
using System;
using Microsoft.UI.Windowing;
using Windows.Graphics;

public void OpenEditorWindow(Document document)
{
    var appWindow = AppWindow.Create();
    var settings = document.Settings;

    appWindow.Closing += (sender, args) =>
    {
        AppWindowPlacementDetails placement = sender.GetCurrentPlacement();
        settings.RestoredRect = placement.RestoredRect;
        settings.Scale = placement.Scale;
        settings.WasMaximized = placement.State == AppWindowPlacementState.Maximized;
    };

    // Use saved bounds only if they overlap a current display.
    if (settings.RestoredRect is RectInt32 rect &&
        settings.Scale > 0 &&
        DisplayArea.GetFromRect(rect, DisplayAreaFallback.None) != null)
    {
        // Move first to read the window's scale on the target display.
        appWindow.MoveAndResize(rect);
        double savedScale = settings.Scale;
        double currentScale = appWindow.GetCurrentPlacement().Scale;

        // Convert pixels to DIPs: 1,200 pixels / 1.5 = 800 DIPs.
        double widthInDips = rect.Width / savedScale;
        double heightInDips = rect.Height / savedScale;

        // Round only the final size: 800 DIPs * 1.25 = 1,000 pixels.
        appWindow.Resize(new SizeInt32
        {
            Width = (int)Math.Round(widthInDips * currentScale),
            Height = (int)Math.Round(heightInDips * currentScale)
        });

        if (settings.WasMaximized &&
            appWindow.Presenter is OverlappedPresenter presenter)
        {
            presenter.Maximize();
        }
    }

    appWindow.Show();
}
```

## 4. API reference

**AppWindow APIs (`Microsoft.UI.Windowing`)**

### 4.1. AppWindow.GetCurrentPlacement

Returns an independent snapshot of the window's position, size, state, and display information.

```cs but actually midl3
AppWindowPlacementDetails GetCurrentPlacement();
```

Call this method on the thread that created the AppWindow, before the window is destroyed.
The window doesn't need to be visible. For example, you can call this method before you first
show the window.

**Returned placement**

| Presenter | Returned placement |
| --- | --- |
| Overlapped (the default) | The window's current placement. |
| FullScreen | The windowed state and bounds from before the window last left `OverlappedPresenter`. |
| CompactOverlay | The windowed state and bounds from before the window last left `OverlappedPresenter`. |

- The result does not say which presenter the AppWindow is using.
  To find out, read `AppWindow.Presenter.Kind`.
- `IsMinimized` reports whether the window is minimized now, for every presenter.
- If the window moves directly between FullScreen and CompactOverlay, `GetCurrentPlacement`
  returns the placement from before the window last left
  `OverlappedPresenter`.
- If the `AppWindow` was created with a presenter other than `OverlappedPresenter` and has not since
  used `OverlappedPresenter`, `GetCurrentPlacement` returns a placement that represents the default
  windowed position and size chosen by Windows.
- If the AppWindow is using a `FullScreenPresenter` or `CompactOverlayPresenter`, AppWindow
  fits the returned windowed placement to the display the window is on. If the windowed
  placement was on a different display, AppWindow moves the returned placement to the window's
  display, and might resize it to fit. The window itself doesn't move.

**Errors**

- If you call this method on a different thread, it throws an exception with HRESULT
  `RPC_E_WRONG_THREAD`.
- If you call this method after the window is destroyed, it throws an exception with HRESULT
  `E_ILLEGAL_METHOD_CALL`.

### 4.2. AppWindowPlacementDetails

A read-only snapshot of a window's position, size, state, and display information.

```cs but actually midl3
runtimeclass AppWindowPlacementDetails
{
    Windows.Graphics.RectInt32 RestoredRect { get; };
    Windows.Graphics.RectInt32 DisplayWorkArea { get; };
    Single Scale { get; };
    AppWindowPlacementState State { get; };
    Boolean IsMinimized { get; };
    Windows.Graphics.RectInt32 SnappedRect { get; };
};
```

| Property | Meaning |
| --- | --- |
| `RestoredRect` | The window's position and size, including the title bar and borders, when it is not maximized, minimized, or snapped. If the AppWindow is using a `FullScreenPresenter` or `CompactOverlayPresenter`, these are the underlying windowed bounds, fitted to the display the window is on. |
| `DisplayWorkArea` | The display's usable bounds, excluding reserved areas such as the taskbar. |
| `Scale` | The window's DPI divided by 96. For example, at 144 DPI, `Scale` is 1.5. |
| `State` | The window's [placement state](#43-appwindowplacementstate). When the window is minimized, `IsMinimized` is `true` and `State` is the state the window returns to when it's no longer minimized. |
| `IsMinimized` | `true` if the window is minimized; otherwise, `false`. This is the window's current minimized state, even if the AppWindow is using a `FullScreenPresenter` or `CompactOverlayPresenter`. |
| `SnappedRect` | The snapped window's position and size, not counting invisible resize borders. Set when `State` is `Snapped`. All fields are zero otherwise. |

- `AppWindow.GetCurrentPlacement` returns snapshots. The object does not change after
  AppWindow returns it.
- You can read the `AppWindowPlacementDetails` object on any thread.
- Rectangles use screen coordinates that span all displays.
  Negative screen coordinates are valid.
- `DisplayWorkArea` describes the display that `RestoredRect` is on. The `DisplayWorkArea` rectangle
  is helpful context for understanding the location of `RestoredRect` as the user sees it on their monitor.
- The rectangles and `Scale` use the DPI awareness of the thread that calls
  `AppWindow.GetCurrentPlacement`. If Windows virtualizes DPI for that thread, AppWindow
  reports the virtualized values rather than physical values.

### 4.3. AppWindowPlacementState

```cs but actually midl3
enum AppWindowPlacementState
{
    Restored = 0,
    Maximized = 1,
    Snapped = 2,
};
```

Describes a window's placement state. The
[`AppWindowPlacementDetails.State`](#42-appwindowplacementdetails) property uses this enum.

When the window is minimized, `AppWindowPlacementDetails.State` is the state the window
returns to when it's no longer minimized. If the AppWindow is using a `FullScreenPresenter` or
`CompactOverlayPresenter`, it's the windowed state from before the window last left
`OverlappedPresenter`. See [AppWindow.GetCurrentPlacement](#41-appwindowgetcurrentplacement).

| Value | Meaning |
| --- | --- |
| `Restored` | The window uses its restored position and size, `AppWindowPlacementDetails.RestoredRect`. |
| `Maximized` | The window is maximized. |
| `Snapped` | The window is snapped at `AppWindowPlacementDetails.SnappedRect`. |

AppWindow might not be able to tell that a minimized window was snapped before it was
minimized. In that case, `AppWindowPlacementDetails.State` is `Restored`.

**WinUI APIs (`Microsoft.UI.Xaml`)**

### 4.4. Window.PlacementId

```cs but actually midl3
String PlacementId;
```

The default value is empty, so WinUI does not save or restore placement for the window.
IDs are case-sensitive and app-scoped.

Setting this property does not move the window. When the ID is not empty, WinUI can restore
the window's saved placement during the first [`Window.Activate()`](#45-windowactivate), and
[saves the placement](#automatic-saving) when the window closes.

If you change the ID after the first `Window.Activate()`, WinUI uses that ID for subsequent
saves, but does not restore again.

More than one window can use the same `PlacementId`. Each of those windows opens at the same
saved placement, so the windows can appear on top of each other.

<a id="automatic-saving"></a>

**Automatic saving**

WinUI saves the window's placement for its `PlacementId`:

- Once, after the window's close is accepted. If your app cancels the close by setting
  `Handled` in a `Window.Closed` handler, WinUI does not save. If multiple windows have the
  same `PlacementId`, the last successful save wins.
- When the user signs out, or Windows shuts down or restarts. If multiple windows have the
  same `PlacementId`, it is unspecified which placement WinUI saves. If the sign-out, shutdown,
  or restart is canceled without closing the window, WinUI does not save.

WinUI saves placement data only when the window was presented earlier with a call to
`Window.Activate()`. If you only use `AppWindow.Show()` to show the window, WinUI won't save
the window placement data.

WinUI saves the window's position, size, and state. If the AppWindow is using a
`FullScreenPresenter` or `CompactOverlayPresenter`, WinUI saves the underlying windowed
position, size, and state instead. WinUI saves them only if it restored the window's
placement, or if the window used
`OverlappedPresenter` at any point after your app first called `Window.Activate()`.
Otherwise, WinUI keeps the previous saved placement.

WinUI does not guarantee that a save succeeds. If WinUI can't read the window's placement or
can't write it, WinUI keeps the previous saved placement.

<a id="storage"></a>

**Storage**

- **Apps with package identity:** WinUI saves placement in per-user app settings. Windows
  removes these settings when you uninstall the app.
- **Apps without package identity:** Initialize the process-wide publisher and product
  context before you activate a window that has a `PlacementId`. Your app can do this in
  either of these ways:
  - Call `ApplicationData.SetContextForUnpackaged`.
  - Define two resources in your app's executable: `ApplicationData.Publisher` and
    `ApplicationData.Product`, both of resource type `ApplicationDataContext`. Then your app
    doesn't need to call `SetContextForUnpackaged`.

  WinUI saves placement in per-user settings scoped to that context. Use the same context
  across processes and app versions that should share placement data. Your app's
  uninstaller is responsible for removing the settings.

If your app has no package identity and initializes the context in neither of these ways,
WinUI does not restore or save placement, and writes a message to the debugger output.

WinUI may delete previously-saved placements. For example, it may do so to avoid excessive
storage consumption.

For more about package identity, see
[Package identity](https://learn.microsoft.com/windows/apps/desktop/modernize/package-identity-overview).

<a id="errors-and-constraints"></a>

**Errors and constraints**

- A `PlacementId` can be up to 4,020 characters long. If you set a longer ID, the setter
  throws an exception with HRESULT `E_INVALIDARG`.

### 4.5. Window.Activate

```cs but actually midl3
void Activate();
```

Call `Window.Activate()` to present and activate the window.

Each call to `Activate()` shows the window, activates it, and gives it input focus. If your app
is in the background, the window doesn't come to the foreground. This matches the behavior of
the Win32
[`SetActiveWindow`](https://learn.microsoft.com/windows/win32/api/winuser/nf-winuser-setactivewindow)
function. If the window is minimized, `Activate()` restores it.

**Restoring a saved window placement**

If the window has a [`PlacementId`](#44-windowplacementid), the first call to `Activate` for that window can
restore the window's saved position, size, and state. WinUI restores them when all of these
are true:

- Your app calls `Window.Activate()` for the first time on this window, and the window is not visible.
- WinUI has saved placement for the window's `PlacementId`.
- The window's underlying AppWindow uses `OverlappedPresenter`, which is the default.

WinUI adapts the saved placement to the current displays and applies it as part of showing
the window.

If your app sets the window's bounds before the first `Activate()`, for example
with `AppWindow.MoveAndResize`, WinUI replaces them when it restores a saved placement. If
WinUI doesn't restore, the window keeps the bounds your app set.

WinUI does not move a window that is already visible. If your app shows the window before
the first `Activate()`, for example with `AppWindow.Show()`, WinUI does not apply the saved
placement. If your app hides the window again before the first `Activate()`, WinUI restores
as usual.

`Window.Activate()` never reopens a window minimized. WinUI uses the saved `State` to choose
how to reopen the window, and ignores `IsMinimized`.

| Saved `State` | How WinUI reopens the window |
| --- | --- |
| `Restored` | At `RestoredRect`. |
| `Maximized` | Maximized. The window returns to `RestoredRect` when the user restores it. |
| `Snapped` | At `SnappedRect` if Windows snaps the window. Otherwise, at `RestoredRect`. |

- WinUI does not switch to a `FullScreenPresenter` or `CompactOverlayPresenter`. If the
  window closed while using one, WinUI applies its underlying windowed placement.
- Whether Windows snaps the window can depend on the Windows version and the user's snap
  settings.

WinUI does not guarantee that applying a saved placement succeeds. If WinUI can't use the
saved values, or can't apply the saved placement, WinUI shows the window at its current
placement.

<a id="display-adaptation"></a>

**Display adaptation**

WinUI adjusts the saved placement to fit the current displays. For example, WinUI can:

- Move the window to another display if the original display is disconnected.
- Adjust the window's size when the window's scale is different from the scale of the saved
  placement.
- Move or resize the window so that it fits in the display's work area.

The exact result depends on the display configuration and the Windows version.

## 5. API details

The AppWindow APIs are in `WindowsAppSDKContract` 2.8. `GetCurrentPlacement` is on a separate
AppWindow interface for that contract. `Window.PlacementId` is in `WinUIContract` 12.

```cs but actually midl3
namespace Microsoft.UI.Windowing
{
    [contract(Microsoft.Foundation.WindowsAppSDKContract, 2.8)]
    enum AppWindowPlacementState
    {
        Restored = 0,
        Maximized = 1,
        Snapped = 2,
    };

    // A read-only snapshot. AppWindow.GetCurrentPlacement returns a snapshot.
    [contract(Microsoft.Foundation.WindowsAppSDKContract, 2.8)]
    [marshaling_behavior(agile)]
    runtimeclass AppWindowPlacementDetails
    {
        Windows.Graphics.RectInt32 RestoredRect { get; };
        Windows.Graphics.RectInt32 DisplayWorkArea { get; };
        Single Scale { get; };
        AppWindowPlacementState State { get; };
        Boolean IsMinimized { get; };
        Windows.Graphics.RectInt32 SnappedRect { get; };
    };

    runtimeclass AppWindow
    {
        // (existing APIs...)

        // MIDL3 generates a separate AppWindow interface for the contract 2.8 members.
        [contract(Microsoft.Foundation.WindowsAppSDKContract, 2.8)]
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

        [contract(Microsoft.UI.Xaml.WinUIContract, 12)]
        {
            String PlacementId;
        }
    };
}
```

## Appendix

### Possible additions

For possible additions to these APIs, see
the draft design note
[Window placement: future ideas](https://github.com/microsoft/microsoft-ui-xaml/pull/13027).

### Relationship to existing experimental APIs

Earlier experimental Windows App SDK releases include a different `AppWindowPlacementDetails`
shape and other experimental placement members on AppWindow. These APIs fall into two groups:

- **Part of Window-Placement-v1.** These APIs are experimental in preview releases. They
  become stable when Window-Placement-v1 ships, with the shape in [section 5](#5-api-details).
- **Not part of Window-Placement-v1.** These APIs stay experimental. They do not become stable
  when Window-Placement-v1 ships.

**Part of Window-Placement-v1: becomes stable**

| Experimental API | Stable shape |
| --- | --- |
| `AppWindow.GetCurrentPlacement` | Kept. Returns the reshaped `AppWindowPlacementDetails`. |
| `AppWindowPlacementDetails.NormalRect` | Renamed to `RestoredRect`. |
| `AppWindowPlacementDetails.WorkArea` | Renamed to `DisplayWorkArea`. |
| `AppWindowPlacementDetails.Dpi` | Replaced by `Single Scale`, the window's DPI divided by 96. |
| `AppWindowPlacementDetails.ShowCmd` | Replaced by `State` and `IsMinimized`. |
| `AppWindowPlacementDetails.Flags` (`PlacementInfo`) | Replaced by `State`. |
| `AppWindowPlacementDetails.ArrangeRect` | Replaced by `SnappedRect`. |

`AppWindowPlacementState` and `Window.PlacementId` are new in this spec.

**Not part of Window-Placement-v1: stays experimental**

| Experimental API | Notes |
| --- | --- |
| `AppWindowPlacementDetails.Create` | Creates an `AppWindowPlacementDetails`. The stable class has no public constructor. |
| `AppWindowPlacementDetails.DeviceName` | The device name of the display, for example `\\.\DISPLAY1`. `SetCurrentPlacement` uses it to find the same display. |
| `AppWindowPlacementDetails.IsFullScreen` | Reports the full screen flag that `Flags` carried. |
| `AppWindow.PersistedStateId`, `SaveCurrentPlacement`, `SaveCurrentPlacementForAllPersistedStateIds` | |
| `AppWindow.SetCurrentPlacement` | Takes the reshaped `AppWindowPlacementDetails`. Its behavior is unchanged, including the switch to the FullScreen presenter for a full screen placement. |
| `AppWindow.PlacementRestorationBehavior` | The default stays `All`. |
| `PlacementRestorationBehavior.AllowShowArranged` | Renamed to `AllowShowSnapped`, to match the `Snapped` naming in this spec. The value stays 4. |

### Known limitations

| Item | Type | Detail |
| --- | --- | --- |
| Minimized from snapped | Limitation | AppWindow might not detect that a window was snapped before it was minimized. WinUI might then reopen the window at `RestoredRect` instead of snapped. |
| `AppInstance.Restart` | Limitation | Restart does not close windows first, so WinUI does not save. Call `Window.Close()` before `Restart`. |
| Windows that share a `PlacementId` | Limitation | WinUI does not cascade them, so they open on top of each other. The last successful save wins. |
| Startup hints | Limitation | WinUI ignores `STARTUPINFO` hints, such as a launch request to start maximized or minimized. |
| Full screen | By design | WinUI does not switch the AppWindow to a FullScreenPresenter or CompactOverlayPresenter, even if it was using one when the window closed. WinUI reopens the window at its windowed placement. |
| Borderless window that covers a display | Limitation | If a window uses `OverlappedPresenter` with no border or title bar and covers a whole display, Windows reports it as full screen. Its restored bounds are not reliable, so WinUI does not save and keeps the previous saved placement. Use a `FullScreenPresenter` instead. |
| Snapping turned off | Limitation | When the Windows snap setting is off and the saved state is `Snapped`, whether the window reopens snapped depends on the Windows version. If Windows doesn't snap it, WinUI reopens the window at `RestoredRect`. |
| Windows that are not resizable | Limitation | Whether WinUI applies the saved size depends on the Windows version. If WinUI applies it, the window might extend beyond the display's work area. |

### Implementation and compatibility notes

- For apps with package identity, WinUI uses `ApplicationData.GetDefault().LocalSettings`.
- For apps without package identity, WinUI uses parameterless
  `Microsoft.Windows.Storage.ApplicationData.GetForUnpackaged().LocalSettings`, scoped to the
  process-wide publisher and product context.
- WinUI saves before it destroys the native window, while AppWindow still has its presenter.
  If the native window is destroyed without WinUI's shutdown path, WinUI saves from
  `AppWindow.Destroying`. WinUI saves at most once per close.
- WinUI stores each saved placement with a version number. WinUI writes version 1, the format
  WinUI uses today. A later version can add fields such as full-screen intent. When a WinUI
  version that supports a later format reads an older saved placement, it fills missing fields
  with defaults: `IsFullScreen = false` and `VirtualDesktopId = null`.
- WinUI versions that support only version 1 don't apply a saved placement with a later version.
  They do not fail.

### Storage dependency for apps without package identity

Placement persistence for apps without package identity depends on ApplicationData APIs
proposed in the
[storage API spec PR for apps without package identity](https://github.com/microsoft/WindowsAppSDK/pull/6946):
the parameterless `ApplicationData.GetForUnpackaged()`, `ApplicationData.SetContextForUnpackaged`,
and the `ApplicationData.Publisher` and `ApplicationData.Product` executable resources of type
`ApplicationDataContext`. These ApplicationData APIs are experimental only for now.
These APIs must be available when placement persistence ships for apps without package identity.
The existing overload that takes publisher and product arguments does not initialize the
process-wide context WinUI needs.
