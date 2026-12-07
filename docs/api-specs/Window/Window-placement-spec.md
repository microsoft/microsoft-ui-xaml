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
  - [3.3. Reopen a window in full screen](#33-reopen-a-window-in-full-screen)
  - [3.4. Save placement in your own settings](#34-save-placement-in-your-own-settings)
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

WinUI does not restore a window minimized or full screen. See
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
[`AppWindowPlacementDetails`](#42-appwindowplacementdetails) object. When the window is full
screen or in compact overlay, the object describes the window's underlying windowed placement.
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
        PlacementId = "Contoso.Editor.Document." + document.Id,
    };
    window.Activate();
}
```

### 3.3. Reopen a window in full screen

WinUI does not restore full screen. To reopen a window in full screen, your app records
whether the window was full screen, and switches to the FullScreen presenter after
`Activate`.

This example is a video player. When the window closes, the app stores its own
`WasFullScreen` flag. When the app launches, it calls `Activate`, so WinUI restores the
windowed placement. Then, if the flag is set, the app switches to full screen.

```csharp
using Microsoft.UI.Windowing;
using Microsoft.UI.Xaml;

public sealed partial class PlayerWindow : Window
{
    public PlayerWindow()
    {
        InitializeComponent();
        PlacementId = "Contoso.VideoPlayer.Main";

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

// WinUI restores the saved windowed placement, such as normal or maximized.
window.Activate();

if (AppSettings.WasFullScreen)
{
    window.AppWindow.SetPresenter(AppWindowPresenterKind.FullScreen);
}
```

The window can briefly appear at its windowed placement before it switches to full screen.

When the window closes in full screen, WinUI saves its underlying windowed placement. After
your app reopens the window in full screen, the user can leave full screen and return to that
placement, such as maximized or at its normal bounds.

Switch to the FullScreen presenter after `Activate`, not before. If your app sets the
FullScreen presenter before the first `Activate`, WinUI does not restore placement.

### 3.4. Save placement in your own settings

Your app can save placement itself instead of setting `PlacementId`. For example, your app
might keep each window's placement with its other per-document data.

Call `AppWindow.GetCurrentPlacement` when the window closes, and store the fields you need.
When the window is full screen, `NormalRect` and `State` still describe the windowed
placement, not the full screen bounds. So your app stores the placement that the user returns
to when they leave full screen.

```csharp
using Microsoft.UI.Windowing;
using Microsoft.UI.Xaml;

public sealed partial class EditorWindow : Window
{
    public EditorWindow()
    {
        InitializeComponent();

        Closed += (sender, args) =>
        {
            AppWindowPlacementDetails placement = AppWindow.GetCurrentPlacement();

            // AppSettings is your app's own settings store.
            // NormalRect is the windowed bounds, even if the window is full screen.
            AppSettings.NormalRect = placement.NormalRect;
            AppSettings.WasMaximized =
                placement.State == AppWindowPlacementState.Maximized ||
                placement.State == AppWindowPlacementState.MinimizedFromMaximized;
        };
    }
}
```

When your app opens the window again, it applies the stored bounds before it calls
`Activate`. This example skips bounds that don't overlap any current display.

```csharp
using Microsoft.UI.Windowing;
using Windows.Graphics;

var window = new EditorWindow();

if (AppSettings.NormalRect is RectInt32 rect &&
    DisplayArea.GetFromRect(rect, DisplayAreaFallback.None) != null)
{
    window.AppWindow.MoveAndResize(rect);

    if (AppSettings.WasMaximized &&
        window.AppWindow.Presenter is OverlappedPresenter presenter)
    {
        presenter.Maximize();
    }
}

window.Activate();
```

## 4. API reference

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
| Overlapped (the default) | The window's current state and normal bounds. |
| FullScreen | The windowed state and bounds the window used before it entered full screen. |
| CompactOverlay | The windowed state and bounds the window used before it entered compact overlay. |

- The result does not say whether the window is full screen or in compact overlay.
  To find out, read `AppWindow.Presenter.Kind`.
- If the window moves directly between FullScreen and CompactOverlay, `GetCurrentPlacement`
  returns the placement from before the window first left
  `OverlappedPresenter`.
- If the window has never used `OverlappedPresenter`, `GetCurrentPlacement` returns the
  window's placement from before AppWindow first applied the FullScreen or CompactOverlay
  presenter.
- If the AppWindow is using a `FullScreenPresenter` or `CompactOverlayPresenter`, AppWindow
  fits the returned windowed placement to the display the window is on. If the windowed
  placement was on a different display, AppWindow moves it to the window's display, and can
  resize it to fit.

**Errors**

If AppWindow cannot obtain usable placement data, for example because the window has been
destroyed, this method throws an exception.

### 4.2. AppWindowPlacementDetails

A read-only snapshot of a window's position, size, state, and display information.

```cs but actually midl3
runtimeclass AppWindowPlacementDetails
{
    Windows.Graphics.RectInt32 NormalRect { get; };
    Windows.Graphics.RectInt32 WorkArea { get; };
    Int32 Dpi { get; };
    AppWindowPlacementState State { get; };
    Windows.Graphics.RectInt32 SnappedRect { get; };
};
```

| Property | Meaning |
| --- | --- |
| `NormalRect` | The window's position and size, including the title bar and borders, for when it is not maximized, minimized, or snapped. Under FullScreen or CompactOverlay, these are the underlying windowed bounds, fitted to the display the window is on. |
| `WorkArea` | The display's usable bounds, excluding reserved areas such as the taskbar. |
| `Dpi` | The display's dots per inch (DPI). At least 96. |
| `State` | Whether the window is normal, maximized, minimized, or snapped. When the window is minimized, also the state it restores to. See [AppWindowPlacementState](#43-appwindowplacementstate). |
| `SnappedRect` | The snapped window's position and size, not counting invisible resize borders. Set when `State` is `Snapped` or `MinimizedFromSnapped`. All fields are zero otherwise. |

- `AppWindow.GetCurrentPlacement` returns instances. The object does not change after
  AppWindow returns it.
- You can read the object on any thread.
- Rectangles use physical pixels in screen coordinates that span all displays.
  Negative screen coordinates are valid.
- `WorkArea` and `Dpi` describe the display that `NormalRect` is on. If the AppWindow is
  using a `FullScreenPresenter` or `CompactOverlayPresenter`, that's the display the window
  is on.

### 4.3. AppWindowPlacementState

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

AppWindow cannot always tell that a minimized window was snapped. For a snapped window that is
minimized, AppWindow can report `Minimized` with an all-zero `SnappedRect`.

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

<a id="automatic-saving"></a>

**Automatic saving**

WinUI saves the window's placement for its `PlacementId`:

- Once, after the window's close is accepted. If your app cancels the close by setting
  `Handled` in a `Window.Closed` handler, WinUI does not save.
- When the user signs out, or Windows shuts down or restarts. If the sign-out, shutdown, or
  restart is canceled, WinUI does not save.

WinUI saves only after a call to `Window.Activate()` completes with the window still open.
Showing the window only through `AppWindow.Show()` is not enough. WinUI saves even if it did
not restore placement during the first `Activate()`.

WinUI saves the window's position, size, and state. If the window is in FullScreen or
CompactOverlay, WinUI saves the underlying windowed position, size, and state instead. WinUI
saves them only if it restored the window's placement, or if the window used
`OverlappedPresenter` at any point after your app first called `Window.Activate()`.
Otherwise, WinUI keeps the previous saved placement.

WinUI does not guarantee that a save succeeds. If WinUI can't read the window's placement
(for example, if `AppWindow.GetCurrentPlacement` throws) or can't write it, WinUI keeps the
previous saved placement.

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

WinUI may delete older saved placements. Treat saved placement as a preference, not as the
only copy of application state.

For more about package identity, see
[Package identity](https://learn.microsoft.com/windows/apps/desktop/modernize/package-identity-overview).

### 4.5. Window.Activate

```cs but actually midl3
void Activate();
```

If the window has a [`PlacementId`](#44-windowplacementid), the first call to `Activate` can
restore the window's saved position, size, and state. WinUI restores them when all of these
are true:

- Your app calls `Window.Activate()` for the first time, and the window is not visible.
- WinUI has saved placement for the window's `PlacementId`.
- The window's underlying AppWindow uses `OverlappedPresenter`, which is the default.

WinUI adapts the saved placement to the current displays and applies it as part of showing
the window.

WinUI does not move a window that is already visible. If your app shows the window before
the first `Activate()`, for example with `AppWindow.Show()`, WinUI does not apply the saved
placement. If your app hides the window again before the first `Activate()`, WinUI restores
as usual.

| Saved `State` | Restored state |
| --- | --- |
| `Normal` | Normal, at `NormalRect`. |
| `Maximized` | Maximized. `NormalRect` is the restore bounds. |
| `Minimized` | Normal, at `NormalRect`. |
| `Snapped` | Snapped, at `SnappedRect`, if Windows snaps the window. Otherwise normal, at `NormalRect`. |
| `MinimizedFromMaximized` | Maximized. `NormalRect` is the restore bounds. |
| `MinimizedFromSnapped` | Snapped, at `SnappedRect`, if Windows snaps the window. Otherwise normal, at `NormalRect`. |

- WinUI does not restore a minimized, FullScreen, or CompactOverlay state. If the window
  closed full screen or in compact overlay, WinUI restores its underlying windowed placement.
- Whether Windows snaps the window can depend on the Windows version and the user's snap
  settings.

WinUI does not guarantee that a restore succeeds. If WinUI can't use the saved values, or
can't apply the saved placement, WinUI shows the window at its current placement.

<a id="display-adaptation"></a>

**Display adaptation**

WinUI adjusts the restored placement to fit the current displays. For example, WinUI can:

- Move the window to another display if the original display is disconnected.
- Adjust the window's size when display scaling changes.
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
        Normal = 0,
        Maximized = 1,
        Minimized = 2,               // Minimized; restores to Normal.
        Snapped = 3,
        MinimizedFromMaximized = 4,  // Minimized; restores to Maximized.
        MinimizedFromSnapped = 5,    // Minimized; restores to Snapped.
    };

    // A read-only snapshot. AppWindow.GetCurrentPlacement returns instances.
    [contract(Microsoft.Foundation.WindowsAppSDKContract, 2.8)]
    [marshaling_behavior(agile)]
    runtimeclass AppWindowPlacementDetails
    {
        Windows.Graphics.RectInt32 NormalRect { get; };
        Windows.Graphics.RectInt32 WorkArea { get; };
        Int32 Dpi { get; };
        AppWindowPlacementState State { get; };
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
| `AppWindowPlacementDetails.NormalRect`, `WorkArea`, `Dpi` | Kept, with the meanings in [4.2](#42-appwindowplacementdetails). |
| `AppWindowPlacementDetails.ShowCmd` | Replaced by `State`. |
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
| Minimized from snapped | Limitation | `MinimizedFromSnapped` is best effort. Win32 has no reliable signal that a minimized window restores to snapped, because `IsWindowArranged` returns false while the window is minimized. `AppWindow.GetCurrentPlacement` can report `Minimized` with an all-zero `SnappedRect`. On Windows 10, the reported bounds are offscreen, so WinUI does not save and keeps the previous saved placement. On Windows 11, Windows reports the window as minimized from normal, so WinUI saves `Minimized` with the normal bounds and replaces the previous saved placement. The window then reopens normal, not snapped. |
| `AppInstance.Restart` | Limitation | Restart does not close windows first, so WinUI does not save. Call `Window.Close()` before `Restart`. |
| Windows that share a `PlacementId` | Limitation | WinUI does not cascade them, so they open on top of each other. The last successful save wins. |
| Startup hints | Limitation | WinUI ignores `STARTUPINFO` hints, such as a launch request to start maximized or minimized. |
| Full screen | By design | WinUI does not restore full screen. The window restores to its windowed placement underneath. |
| Borderless window that covers a display | Limitation | If a window uses `OverlappedPresenter` with no border or title bar and covers a whole display, Windows reports it as full screen. Its normal bounds are not reliable, so WinUI does not save and keeps the previous saved placement. Use the FullScreen presenter instead. |
| Snapping turned off | Limitation | When the Windows snap setting is off, Windows 10 restores a snapped saved placement at its normal bounds. Windows 11 restores the snap. |
| Windows that are not resizable | Limitation | On Windows 11, WinUI keeps the window's current size. On Windows 10, WinUI can apply the saved size, so the window can extend beyond the work area. |

### Implementation and compatibility notes

- For apps with package identity, WinUI uses `ApplicationData.GetDefault().LocalSettings`.
- For apps without package identity, WinUI uses parameterless
  `Microsoft.Windows.Storage.ApplicationData.GetForUnpackaged().LocalSettings`, scoped to the
  process-wide publisher and product context.
- WinUI saves before it destroys the native window, while AppWindow still has its presenter.
  If the native window is destroyed without WinUI's shutdown path, WinUI saves from
  `AppWindow.Destroying`. WinUI saves at most once per close.
- WinUI stores each placement as a versioned record. WinUI writes version 1, the format
  WinUI uses today. A later version can add fields such as full-screen intent. A reader that
  supports a later version fills missing fields with defaults: `IsFullScreen = false` and
  `VirtualDesktopId = null`.
- WinUI versions that support only version 1 skip restore for a record with a later version.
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
