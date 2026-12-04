Window placement persistence
---

- [Window placement persistence](#window-placement-persistence)
- [1. Background](#1-background)
  - [1.1. Guiding principles](#11-guiding-principles)
- [2. Conceptual pages](#2-conceptual-pages)
  - [2.1. Let WinUI remember and restore your window's placement](#21-let-winui-remember-and-restore-your-windows-placement)
  - [2.2. How WinUI and AppWindow work together](#22-how-winui-and-appwindow-work-together)
  - [2.3. Customize window placement](#23-customize-window-placement)
  - [2.4. Special considerations for app launch and restart](#24-special-considerations-for-app-launch-and-restart)
- [3. Examples](#3-examples)
  - [3.1. Persist window placement automatically](#31-persist-window-placement-automatically)
  - [3.2. Tell WinUI your window is part of the app's launch process](#32-tell-winui-your-window-is-part-of-the-apps-launch-process)
  - [3.3. Center a window in the work area of its last-used display using AppWindow APIs](#33-center-a-window-in-the-work-area-of-its-last-used-display-using-appwindow-apis)
  - [3.4. Move saved placement to another display](#34-move-saved-placement-to-another-display)
  - [3.5. Recreate windows after an app or system restart](#35-recreate-windows-after-an-app-or-system-restart)
  - [3.6. Restore a window's saved full-screen mode](#36-restore-a-windows-saved-full-screen-mode)
- [4. API reference](#4-api-reference)
  - [4.1. AppWindow.GetCurrentPlacement](#41-appwindowgetcurrentplacement)
  - [4.2. AppWindow.ApplyPlacement](#42-appwindowapplyplacement)
  - [4.3. AppWindow.PlacementRestorationBehavior](#43-appwindowplacementrestorationbehavior)
  - [4.4. AppWindowPlacementDetails](#44-appwindowplacementdetails)
  - [4.5. AppWindowPlacementDetails.TryGetDisplayArea](#45-appwindowplacementdetailstrygetdisplayarea)
  - [4.6. AppWindowPlacementDetails.MoveToDisplayArea](#46-appwindowplacementdetailsmovetodisplayarea)
  - [4.7. AppWindowPlacementDetails.TryCreateCascadedFrom](#47-appwindowplacementdetailstrycreatecascadedfrom)
  - [4.8. AppWindowPlacementState](#48-appwindowplacementstate)
  - [4.9. PlacementReason](#49-placementreason)
  - [4.10. PlacementRestorationBehavior](#410-placementrestorationbehavior)
  - [4.11. Window.PlacementId](#411-windowplacementid)
  - [4.12. Window.Activate](#412-windowactivate)
  - [4.13. Window.PlacementMode](#413-windowplacementmode)
  - [4.14. WindowPlacementMode](#414-windowplacementmode)
  - [4.15. Window.TryLoadPlacementDetails](#415-windowtryloadplacementdetails)
  - [4.16. Window.TryGetCascadedPlacementDetails](#416-windowtrygetcascadedplacementdetails)
  - [4.17. Window.SavePlacementDetails](#417-windowsaveplacementdetails)
- [5. API details](#5-api-details)
- [6. MVP cut](#6-mvp-cut)
  - [6.1. MVP cut API surface](#61-mvp-cut-api-surface)
  - [6.2. MVP cut behavior](#62-mvp-cut-behavior)
  - [6.3. Differences from the full design](#63-differences-from-the-full-design)
  - [6.4. Adding the rest of the design later](#64-adding-the-rest-of-the-design-later)
- [Appendix](#appendix)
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
This is an often-requested WinUI feature. The proposal adds automatic placement persistence
to WinUI and app-callable placement operations to the Windows App SDK's AppWindow APIs.

### 1.1. Guiding principles

These principles explain the API shape:

- **Enable the common case with one property.** Apps can just set `PlacementId` in XAML markup or
  code to let WinUI manage the window placement automatically.
- **Let `Window.Activate()` still do the work.** Existing WinUI apps already call `Window.Activate()`
  to show their windows.  For the common case, don't make app devs write more code.
- **Layer automatic placement on top of explicit APIs.** Setting `PlacementId` and calling
  `Activate()` builds directly on `AppWindowPlacementDetails` and `AppWindow.ApplyPlacement`, so apps
  can dip down to the explicit APIs whenever they need custom behavior.
- **Let apps adjust the window before showing it.** Apps can load and edit saved placement,
  then apply it without showing or activating the window.
- **Let apps capture and apply placement.** Apps can capture placement data and supply it
  when placing a new or existing window.
- **Support apps with and without package identity.**
- **Preserve existing behavior when apps do not opt in.** Stable WinUI and AppWindow APIs
  retain their behavior when apps do not use the proposed placement feature.

## 2. Conceptual pages
<!--
This section WILL be moved to public docs.  Its purpose is to clearly explain to app authors
how to approach these APIs.  It is high-level, don't discuss corner cases yet.
Audience: App developers with a basic understanding of WinUI and no understanding of this feature area.
-->

When users reopen a window, they often expect it to appear where they left it. These
window placement persistence APIs make it easy for your app to save and restore the
window's position, size, and state, even when the display layout or scaling changes.

### 2.1. Let WinUI remember and restore your window's placement

To opt a WinUI window into placement persistence, set `Window.PlacementId` in XAML or code
and continue calling `Window.Activate()` to show it. By default, WinUI saves the window's
position, size, and state when it closes and restores them when your app reopens the window.
WinUI also adapts the saved placement to keep the window visible and usable. It can choose
another display if the original is disconnected, adjust for DPI changes, or move and resize
the window to fit within a display's work area.

Reuse the same `PlacementId` when your app recreates a window that the user expects to
open where it was last closed. Use different IDs for windows whose positions your app
should remember separately.

Both packaged and unpackaged apps support placement persistence. If your app is unpackaged,
initialize its ApplicationData context at startup as shown in
[section 3.1](#31-persist-window-placement-automatically).
See [Window.PlacementId](#411-windowplacementid) for storage requirements.

<a id="22-how-winui-applies-window-placement-data"></a>

### 2.2. How WinUI and AppWindow work together

Both the `AppWindow` and WinUI `Window` classes participate in placement persistence,
with different responsibilities:

| Layer | Responsibility |
| --- | --- |
| WinUI `Window` | Automatically saves and restores window placement using `PlacementId` and finds related windows for cascading. |
| `AppWindow` | Captures and applies placement, adapts it to display changes, and calculates cascaded placement from an existing window your app specifies. |

A WinUI `Window` and its underlying `AppWindow`, available through the `Window.AppWindow`
property, refer to the same native window.

Both layers use `AppWindowPlacementDetails` to represent placement data: bounds,
state, and saved display information. You can edit this data without moving a live window.
AppWindow applies it without showing or activating the window; `Window.Activate()` presents
the WinUI window.

<a id="23-customize-placement-before-showing-the-window"></a>

### 2.3. Customize window placement

To customize WinUI's saved placement, set `PlacementMode` to `SaveOnly`. Your app chooses
the window's initial position, size, and state instead of WinUI restoring them automatically.
Load the saved placement data, adjust it, apply it through AppWindow, then show the window.
WinUI still saves placement when the window closes. You can also query WinUI for cascaded
placement. See [the centering example](#33-center-a-window-in-the-work-area-of-its-last-used-display-using-appwindow-apis)
for an example that opens a window at a custom position and size.

<a id="24-capture-and-apply-placement-yourself"></a>

You can also manage placement without WinUI's storage, including in apps that do not use
WinUI. Capture placement with `GetCurrentPlacement`, or reconstruct
[AppWindowPlacementDetails](#44-appwindowplacementdetails) from your own saved data, then call
[ApplyPlacement](#42-appwindowapplyplacement). Your app chooses the storage format and when
to load and save. In a WinUI app, set [PlacementMode](#413-windowplacementmode) to `None` to
disable automatic restoration and saving; explicit operations remain available.
`Window.SavePlacementDetails` writes to WinUI's store, not to your custom store.

<a id="25-special-considerations-for-app-launch-and-restart"></a>

### 2.4. Special considerations for app launch and restart

Opening a new window, responding to app launch, and recreating windows after a restart
can require different placement behavior. Your app supplies a `PlacementReason` when that
context matters; WinUI does not infer the launch window or recreate an app session.

Pass `WindowOpenForAppLaunch` to have AppWindow use OS startup preferences.
Pass `WindowOpenForAppRestart` to preserve saved state and let WinUI present recreated
windows without requesting activation.

See [PlacementReason](#49-placementreason) for the policies and
[the restart example](#35-recreate-windows-after-an-app-or-system-restart) for app-owned
session recreation.

## 3. Examples

### 3.1. Persist window placement automatically

For a packaged app, set `PlacementId` in XAML or code to let WinUI save the window's position,
size, and state and restore them when your app reopens the window:

```xaml
<Window
    x:Class="MyApp.MainWindow"
    xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
    xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml"
    PlacementId="Contoso.Editor">
    <Grid />
</Window>
```

And then call `Activate` as normal to show your window:

```csharp
Window window = new MainWindow();
window.Activate();
```

Or do it only with code:

```csharp
Window window = new MainWindow
{
    PlacementId = "Contoso.Editor",
};
window.Activate();
```

For an unpackaged app, use the same window code, but first initialize ApplicationData once
during startup, before automatic placement or any explicit WinUI placement load, cascade
query, or placement save:

```csharp
// Unpackaged only.
Microsoft.Windows.Storage.ApplicationData.SetContextForUnpackaged("Contoso", "Editor");
```

WinUI then obtains the store through `ApplicationData.GetForUnpackaged().LocalSettings`.
See [the storage requirements](#411-windowplacementid).
The remaining examples assume unpackaged apps have completed this initialization.

### 3.2. Tell WinUI your window is part of the app's launch process

Pass `PlacementReason.WindowOpenForAppLaunch` to tell AppWindow to use extra startup information from the OS when
determining how to place the window (this is in the Win32 `STARTUPINFO` struct).

Windows can specify which display your window should open on. It may also request that
the window open maximized or minimized. Your app chooses which window receives this context;
WinUI does not infer the launch window.

> **Spec note - New-app templates:** We should update the WinUI new-app templates to call
> `Window.Activate(PlacementReason.WindowOpenForAppLaunch)` for the window opened at app launch.

```csharp
private Window? _window;

protected override void OnLaunched(LaunchActivatedEventArgs args)
{
    _window = new MainWindow { PlacementId = "Contoso.Editor" };
    _window.Activate(Microsoft.UI.Windowing.PlacementReason.WindowOpenForAppLaunch);
}
```

### 3.3. Center a window in the work area of its last-used display using AppWindow APIs

This example opens a normal window centered in the work area of its last-used display.
It uses only the saved display information, not the saved position, size, or state.
If no saved placement data is available or the saved display cannot be found, it uses
the primary display.
This example chooses a 600-by-600 physical-pixel window, not a fixed 600-DIP size at every
display scale.

```csharp
using Microsoft.UI.Windowing;
using Microsoft.UI.Xaml;
using Windows.Graphics;

Window window = new MainWindow
{
    PlacementId = "Contoso.Editor",
    PlacementMode = WindowPlacementMode.SaveOnly,
};

AppWindowPlacementDetails? placement = Window.TryLoadPlacementDetails(window.PlacementId);

DisplayArea display = placement?.TryGetDisplayArea() ?? DisplayArea.Primary;

// WorkArea and AppWindow APIs use physical pixels
RectInt32 workArea = display.WorkArea;
int widthInPixels = 600;
int heightInPixels = 600;

window.AppWindow.MoveAndResize(new RectInt32(
    workArea.X + (workArea.Width - widthInPixels) / 2,
    workArea.Y + (workArea.Height - heightInPixels) / 2,
    widthInPixels,
    heightInPixels));

// We set window.PlacementMode to SaveOnly, so Activate() won't run WinUI's
// automatic placement logic and replace the position and size we chose.
window.Activate();
```

### 3.4. Move saved placement to another display

This example uses the saved display when it is connected. If the saved display is not
connected, it re-targets the placement data to the primary display before applying it:

```csharp
using Microsoft.UI.Windowing;
using Microsoft.UI.Xaml;

Window window = new MainWindow
{
    PlacementId = "Contoso.Editor",
    PlacementMode = WindowPlacementMode.SaveOnly,
};

AppWindowPlacementDetails? placement = Window.TryLoadPlacementDetails(window.PlacementId);

if (placement is not null)
{
    // Override AppWindow's intersection/nearest-display fallback with the primary display.
    DisplayArea? savedDisplay = placement.TryGetDisplayArea();
    if (savedDisplay is null)
    {
        placement.MoveToDisplayArea(DisplayArea.Primary);
    }
}

// If placement is null, ApplyPlacement uses the window's current placement.
window.AppWindow.ApplyPlacement(placement, PlacementReason.WindowOpen);
window.Activate(); // SaveOnly prevents automatic load or cascade.
```

### 3.5. Recreate windows after an app or system restart

Your app can recreate its windows after a restart and ask WinUI to apply their saved
position, size, and state. Unlike an ordinary launch, a restart should:

- Keep minimized windows minimized.
- Return windows to their saved virtual desktops when possible, without switching the
  user's active virtual desktop.
- Avoid requesting activation as your app recreates its windows.
- Use each window's saved placement rather than cascading from another open, visible window or
  preferring the display associated with the original launch.

Set each window's `PlacementId`, then call `Activate(PlacementReason.WindowOpenForAppRestart)`.
In the default `RestoreAndSave` mode, WinUI loads its saved placement without looking
for another open window to cascade from.
Your app must detect the restart and load its own list of open windows and their contents. This example
registers for Windows restart and recognizes the relaunched process through an app-defined argument.

The example assumes WinUI has already saved placement data; see
[automatic saving](#automatic-saving). Registering for restart does not save placement
or document contents. Your app must persist its document list and contents separately.
`LoadSavedDocuments` is a placeholder for loading that list, not a list WinUI maintains.
Each entry supplies a stable app-defined `PlacementId`, distinct from a possibly long
or ambiguous file name.

```csharp
using System;
using System.Collections.Generic;
using Microsoft.UI.Windowing;
using Microsoft.UI.Xaml;
using Windows.Win32; // Use CsWin32: https://microsoft.github.io/CsWin32/docs/getting-started.html

namespace MyApp;

public partial class App : Application
{
    // App-defined argument, not a Windows or WinUI option.
    private const string RestoreSessionArgument = "--restore-session";

    private static void RegisterForSystemRestart()
    {
        PInvoke.RegisterApplicationRestart(RestoreSessionArgument, 0).ThrowOnFailure();
    }

    private bool TryRestoreSessionAfterRestart()
    {
        // Check the arguments Windows supplied when starting this process.
        if (Array.IndexOf(Environment.GetCommandLineArgs(), RestoreSessionArgument) < 0)
        {
            return false;
        }

        foreach (SavedDocument savedDocument in LoadSavedDocuments())
        {
            Window window = new MainWindow
            {
                PlacementId = savedDocument.PlacementId,
                Title = savedDocument.Title,
            };

            // Load document contents or other app state here, before showing.
            window.Activate(PlacementReason.WindowOpenForAppRestart);
        }

        return true;
    }

    protected override void OnLaunched(LaunchActivatedEventArgs args)
    {
        if (TryRestoreSessionAfterRestart())
        {
            // App restore successful.
        }
        else
        {
            // Do normal window launch...
        }
        RegisterForSystemRestart();
    }

    private sealed record SavedDocument(string Title, string PlacementId);
    // Replace this placeholder with a load from your app's saved document list.
    private List<SavedDocument> LoadSavedDocuments() => new();

}
```

For more information about how to properly support restart scenarios:

- See [Windows restart registration](https://learn.microsoft.com/windows/win32/recovery/registering-for-application-restart)
- See [AppInstance.Restart](https://learn.microsoft.com/windows/apps/windows-app-sdk/applifecycle/applifecycle-restart)

<a id="36-start-a-new-window-in-full-screen-mode"></a>

### 3.6. Restore a window's saved full-screen mode

If the user closes a window in full-screen mode, you may want it to reopen in
full-screen mode. By default, WinUI does not reopen the window in full-screen mode,
even if the user closed it that way. WinUI saves `IsFullScreen` with the underlying
windowed placement. Enable `AllowShowFullScreen` before the first `Activate` to
allow AppWindow to restore full-screen mode.

Leave the flag off (the default), or clear it if previously enabled, to use windowed
placement instead. You do not need custom storage, an edit to the placement data, or an explicit `ApplyPlacement` call.

```csharp
using Microsoft.UI.Windowing;
using Microsoft.UI.Xaml;

Window window = new MainWindow
{
    PlacementId = "Contoso.Editor",
};
window.AppWindow.PlacementRestorationBehavior |=
    PlacementRestorationBehavior.AllowShowFullScreen;
window.Activate();
```

AppWindow can restore full-screen mode when you enable this flag, but does not do so when
the selected details have `IsFullScreen = false`. If WinUI successfully cascades from an
open window, it keeps the new window windowed and uses cascaded placement instead of saved placement.
When your app selects AppWindow's `OverlappedPresenter` (windowed mode) again, the window returns to its prepared
windowed placement. Windows may still override the prepared placement when showing the window.

## 4. API reference

The signatures in this section use MIDL3, an API-definition language, not C# application
code. See section 3 for C# usage and section 5 for the combined API definitions.

**AppWindow APIs (`Microsoft.UI.Windowing`)**

<a id="44-appwindowgetcurrentplacement"></a>

### 4.1. AppWindow.GetCurrentPlacement

Returns an independent snapshot of the window's position, size, state, and display information.
You can edit it and pass it to `ApplyPlacement`.

```cs but actually midl3
AppWindowPlacementDetails GetCurrentPlacement();
```

Call this method on the AppWindow's owning UI thread before the window is destroyed.
The window can be hidden, including before you first show it or after you hide it.

**Returned placement**

| Presenter | Placement data |
| --- | --- |
| Overlapped | The current state and normal restore bounds: the outer position and size when the window is not maximized, minimized, or snapped. |
| FullScreen | `IsFullScreen = true`, with the windowed state and bounds to return to when leaving full screen. |
| CompactOverlay | The underlying overlapped placement with `IsFullScreen = false`, not the overlay position, size, or mode. |

**Capture behavior**

- AppWindow captures the state regardless of whether `PlacementRestorationBehavior` allows
  restoring it.
- If AppWindow cannot obtain the virtual desktop ID, it returns the other placement data
  with `VirtualDesktopId = null`.
- AppWindow does not capture visibility, activation, Z-order, or general presenter configuration.

**Errors**

If AppWindow cannot obtain usable underlying placement data, this method throws an exception.

### 4.2. AppWindow.ApplyPlacement

Call this method to set the window's position, size, and state before or after showing it.

```cs but actually midl3
void ApplyPlacement(AppWindowPlacementDetails placementDetails, PlacementReason reason);
```

- **`placementDetails`:** The position, size, state, and display information to apply.
  Pass null to adjust the window's current placement according to `reason`.
- **`reason`:** Why you are applying placement. AppWindow uses this to choose adjustments,
  such as applying startup hints for `WindowOpenForAppLaunch`. See
  [PlacementReason](#49-placementreason).

When you call this method, AppWindow:

- Validates the input before changing the window.
  It does not modify the supplied placement data.
- Does not request activation. If the window starts hidden, it remains invisible to the
  user while AppWindow applies placement. If the method succeeds, AppWindow leaves the
  window's visibility state unchanged.
- Adjusts placement according to `PlacementReason`. When you supply placement data,
  adapts it to current displays and uses `PlacementRestorationBehavior`
  to determine whether to restore a maximized, snapped or full-screen window.
  These flags do not prevent AppWindow from minimizing the window.
- For supplied placement data, enters full screen only when `IsFullScreen` is true and
  `AllowShowFullScreen` is enabled.
  Otherwise, it applies the underlying windowed placement. See
  [PlacementReason](#49-placementreason) for startup overrides.
- Does not search for other windows to cascade from, load or save placement, show, or activate.

You can call the method multiple times before or after showing the window.
Windows may later override the prepared state through startup or Shell presentation
policy, even one restricted during `ApplyPlacement`.

If you pass null for `placementDetails`, AppWindow preserves the window's current position,
size, state, and presenter mode except for changes required by `reason`. A full-screen or
CompactOverlay window stays in that mode unless an adjustment selected by `reason` requires
leaving it. `PlacementRestorationBehavior` does not restrict the current state or
these adjustments when you pass null.

**Display adaptation**

Rectangles use physical screen pixels. When you supply placement data, AppWindow adapts
bounds using the saved work area and DPI:

| Display configuration when your app applies the placement | How AppWindow adjusts saved bounds |
| --- | --- |
| The display configuration is unchanged | Keep the saved normal bounds; apply state according to the `reason` parameter and `PlacementRestorationBehavior`. |
| The saved position would be off-screen | Move the window and reduce its normal size to fit the selected display's work area. |
| Display scaling changes | Adjust normal size to preserve approximately the same size in device-independent pixels (DIPs), and adapt position to the selected display's work area. |
| The taskbar or another reserved area changes | Adjust bounds to the current work area. |
| Displays are rearranged | Try to find the saved display by name, then adapt bounds to its current position, work area, and scale. |
| The saved display is disconnected | Choose the connected display with the largest intersection with saved normal bounds, or the nearest display if none intersects. |

**Errors**

Call on the AppWindow's owning UI thread.

- **Invalid input:** Throws before changing the window if you supply invalid arguments,
  including undefined reasons (`E_INVALIDARG`), or invalid edited placement data.
- **Reentrant call:** If an event handler calls `ApplyPlacement` on the same AppWindow
  before an earlier call returns, the nested call throws before making changes.
- **Placement failure:** AppWindow attempts the documented adjustments and supported
  fallbacks, including monitor fallback. If placement cannot complete, it throws without
  rolling back partial changes.

- If the method returns without throwing, AppWindow applied the adjustments selected by `reason`
  and, for supplied placement data, the display adaptation and restoration rules.
  The result may differ from the supplied placement.
- Adjusting for current displays, choosing another display, or restricting restoration
  according to `PlacementRestorationBehavior` does not count as a failure.
- If AppWindow cannot move the window to the saved virtual desktop, it still applies the
  remaining placement.

<a id="414-appwindowplacementrestorationbehavior"></a>

<a id="412-appwindowplacementrestorationbehavior"></a>

### 4.3. AppWindow.PlacementRestorationBehavior

Gets or sets which states `ApplyPlacement` is allowed to restore when you supply placement data.

```cs but actually midl3
PlacementRestorationBehavior PlacementRestorationBehavior;
```

For the available flags, see [PlacementRestorationBehavior](#410-placementrestorationbehavior).
The default is `AllowShowMaximized | AllowShowSnapped`. Full-screen restoration
is off by default.

| State to restore | When the corresponding permission is off |
| --- | --- |
| Maximized | Use `Normal` state with the adapted `NormalRect` bounds. |
| Snapped | Use `Normal` state with the adapted `NormalRect` bounds. |
| Full screen | Use the underlying windowed placement. |
| Minimized with underlying Maximized or Snapped intent | Remain minimized, but restore to Normal. |

The window can still be minimized when this property is `None`; minimization follows
[PlacementReason](#49-placementreason). `None` does not disable virtual desktop restoration,
the maximize button, other presenter APIs, or later Windows presentation policy.

The property setter throws if you specify undefined flags.

<a id="47-appwindowplacementdetails"></a>

<a id="46-appwindowplacementdetails"></a>

### 4.4. AppWindowPlacementDetails

You can capture, load, construct, and edit data describing a window's position, size, state,
and saved display information:

```cs but actually midl3
runtimeclass AppWindowPlacementDetails
{
    AppWindowPlacementDetails(
        Windows.Graphics.RectInt32 normalRect,
        Windows.Graphics.RectInt32 workArea,
        Int32 dpi);
    static AppWindowPlacementDetails TryCreateCascadedFrom(Microsoft.UI.WindowId sourceWindow);

    DisplayArea TryGetDisplayArea();
    void MoveToDisplayArea(DisplayArea displayArea);

    Windows.Graphics.RectInt32 NormalRect;
    Windows.Graphics.RectInt32 WorkArea;
    Int32 Dpi;
    AppWindowPlacementState State;
    Boolean IsFullScreen;
    Windows.Graphics.RectInt32 SnappedRect;
    String DeviceName;
    Windows.Foundation.IReference<Guid> VirtualDesktopId;
};
```

| Property | Initial value | Meaning |
| --- | --- | --- |
| `NormalRect` | Constructor argument | Outer position and size to use when the window is not maximized, minimized, or snapped, including title bar and borders. |
| `WorkArea` | Constructor argument | Saved display's usable bounds, excluding reserved areas. |
| `Dpi` | Constructor argument | Saved display's dots per inch (DPI). |
| `State` | `Normal` | Windowed state, including whether the window is minimized and the state to use when restored. |
| `IsFullScreen` | `false` | Whether to request full-screen restoration. The other fields retain the placement to use in windowed mode. Does not represent CompactOverlay. |
| `SnappedRect` | All fields zero | Snapped visible-frame bounds, excluding invisible resize borders. Required when State uses snapping. |
| `DeviceName` | Empty | GDI display name, not a permanent physical-device ID. |
| `VirtualDesktopId` | `null` | Optional ID of a Windows virtual desktop, a separate workspace accessible through Task View. |

- You can edit all properties. Editing this object does not move a window or change saved data.
- Specify rectangles in physical pixels, using screen coordinates that span all displays.
  Negative screen coordinates are valid.
- If you set `VirtualDesktopId` to an empty GUID, the property stores null.

When reconstructing saved placement, preserve all eight properties. AppWindow uses the
saved `WorkArea` and `Dpi` to adapt placement to current displays.

**Validation**

The constructor throws if its arguments do not meet all of these conditions:

- `NormalRect` and `WorkArea` have positive dimensions.
- Their right and bottom endpoints fit in signed 32-bit integers.
- `NormalRect` and `WorkArea` overlap.
- `Dpi` is at least 96.

**Editing and use**

- You can use saved placement even if the original display is no longer connected.
- If `DeviceName` is empty, AppWindow chooses a display based on the saved window position
  and size.
- Property setters reject invalid values, but you can update related properties in either
  order. For example, you can set `State` to `Snapped` before setting `SnappedRect`.
- Before calling `ApplyPlacement` or `MoveToDisplayArea`, finish updating the related
  properties. These methods check that the values work together, including that snapped
  placement has the required `SnappedRect`.

**Threading**

- You can read and edit the detached object on any thread. If multiple threads use the
  same object, your app must coordinate reads and writes so they do not happen at the same time.

<a id="410-appwindowplacementdetailstrygetdisplayarea"></a>

<a id="48-appwindowplacementdetailstrygetdisplayarea"></a>

### 4.5. AppWindowPlacementDetails.TryGetDisplayArea

Finds the currently connected display that matches the saved `DeviceName`.

```cs but actually midl3
Microsoft.UI.Windowing.DisplayArea TryGetDisplayArea();
```

You can call this method from any thread. Your app must prevent other threads from
changing the same placement data while the method runs.

This method returns the connected `DisplayArea` whose device name matches
`DeviceName`. It returns null when the saved display name is empty or no connected
display matches.

Names such as `\\.\DISPLAY1` are not persistent physical monitor identities. A matching name
can identify a different monitor after docking or rearrangement. This method does not
identify the fallback display `ApplyPlacement` would choose when the saved name is unavailable.

<a id="411-appwindowplacementdetailsmovetodisplayarea"></a>

<a id="49-appwindowplacementdetailsmovetodisplayarea"></a>

### 4.6. AppWindowPlacementDetails.MoveToDisplayArea

Adjusts this placement data for a display that is currently connected.

```cs but actually midl3
void MoveToDisplayArea(Microsoft.UI.Windowing.DisplayArea displayArea);
```

You can call this method from any thread. Your app must prevent other threads from
reading or changing the same placement data while the method runs.

This method updates the placement data for the target display:

- Adjusts `NormalRect` for the display's work area and DPI.
- Updates `WorkArea`, `Dpi`, and `DeviceName` to describe the target display.
- If `State` is `Snapped` or `MinimizedFromSnapped`, adjusts `SnappedRect` while preserving
  the snapped edges. Otherwise, it may reset `SnappedRect` to all zeros.
- Preserves `State`, `IsFullScreen`, and `VirtualDesktopId`.

This method changes only the placement data. It does not move a live window or save data.
To apply the updated placement data to a new or existing window, pass it to
`AppWindow.ApplyPlacement` with a `PlacementReason` value.

Pass a non-null, connected display. If the required bounds are invalid or cannot be represented,
the method throws before changing the placement data.

<a id="417-appwindowplacementdetailstrycreatecascadedfrom"></a>

<a id="414-appwindowplacementdetailstrycreatecascadedfrom"></a>

### 4.7. AppWindowPlacementDetails.TryCreateCascadedFrom

Creates placement data for a normal window positioned slightly below and to the right of
the specified open window.

```cs but actually midl3
static AppWindowPlacementDetails TryCreateCascadedFrom(Microsoft.UI.WindowId sourceWindow);
```

You can call this method from any thread.

The method uses the window identified by `sourceWindow` without searching for other windows.
It offsets that window's normal position down and to the right, preserving its normal size,
display information and optional virtual desktop ID. It returns placement for a normal, windowed state.

- If the specified window is maximized or snapped, the method uses the position and size it
  would return to when restored to its normal state.
- The specified window does not need to belong to a placement group or be on the current virtual desktop.

**Errors and return value**

- Returns null if a nonzero ID no longer identifies a window, or if the specified window is unavailable
  or ineligible. Ineligible windows include child, hidden, cloaked, minimized, full-screen
  and CompactOverlay windows.
- Throws `E_INVALIDARG` if the ID is zero.
- Throws if it encounters an unexpected platform failure, rather than returning null.

<a id="412-appwindowplacementstate"></a>

<a id="410-appwindowplacementstate"></a>

### 4.8. AppWindowPlacementState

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

<a id="413-placementreason"></a>

<a id="411-placementreason"></a>

### 4.9. PlacementReason

Use `PlacementReason` to tell AppWindow why you are placing a window.

```cs but actually midl3
enum PlacementReason
{
    WindowOpen = 0,
    WindowOpenForAppLaunch = 1,
    WindowOpenForAppRestart = 2,
    NoReasonAdjustment = 3,
};
```

Pass a `PlacementReason` value to `AppWindow.ApplyPlacement`:

| Value | Behavior |
| --- | --- |
| `WindowOpen` | If the placement describes a minimized window, restore it to its normal, maximized or snapped state. Ignore startup hints and the virtual desktop ID. |
| `WindowOpenForAppLaunch` | Start with the same adjustments as `WindowOpen`, then apply the process's startup show-state and valid display hints. Ignore the virtual desktop ID. Windows can request minimization regardless of the restoration permissions. |
| `WindowOpenForAppRestart` | Preserve the supplied or current state, ignore startup hints, and attempt best-effort movement to the optional virtual desktop ID. |
| `NoReasonAdjustment` | Same ApplyPlacement rules as `WindowOpenForAppRestart`, without declaring restart context. |

For every `PlacementReason` value, AppWindow validates the input. When you supply placement data, it also
applies the display adaptation and restoration permissions described under
[ApplyPlacement](#42-appwindowapplyplacement).
AppWindow does not switch the user's active virtual desktop. If Windows cannot find or
access the saved virtual desktop, AppWindow still applies the remaining placement.
See [GetCurrentPlacement](#41-appwindowgetcurrentplacement) for capturing virtual desktop identity.

AppWindow reads the process's startup hints every time you explicitly call `ApplyPlacement`
with `WindowOpenForAppLaunch`.

- A startup minimize/maximize request overrides the prepared state, including full-screen
  intent; an ordinary show/default request keeps it.
- A valid startup monitor hint can override the saved display choice.
- AppWindow does not use startup position or size hints.

Windows can change the result when showing the window.

<a id="415-placementrestorationbehavior"></a>

### 4.10. PlacementRestorationBehavior

Use these flags to permit restoration of maximized, full-screen or snapped placement
from supplied placement data.

```cs but actually midl3
[flags]
enum PlacementRestorationBehavior
{
    None = 0,
    AllowShowMaximized = 1,
    AllowShowFullScreen = 2,
    AllowShowSnapped = 4,
};
```

Combine named flags with bitwise OR. Set
[AppWindow.PlacementRestorationBehavior](#43-appwindowplacementrestorationbehavior)
to choose the permissions for a window; that property defines the default and how
permissions restrict prepared placement.

**WinUI APIs (`Microsoft.UI.Xaml`)**

<a id="41-windowplacementid"></a>

### 4.11. Window.PlacementId

Set `PlacementId` to group windows that should share saved placement and cascading behavior.
In default mode, this also enables automatic placement persistence for the window.

```cs but actually midl3
String PlacementId;
```

The default value is empty. A non-empty ID identifies both the saved placement and the
live cascade group. IDs are case-sensitive, app-scoped, and limited to 260 characters.

In default `RestoreAndSave` mode, setting this property lets WinUI:

- Choose cascaded or saved placement on the window's
  [first activation, if eligible](#412-windowactivate).
- Save placement when the window closes.

After activation, WinUI can position new windows relative to this window if its underlying
AppWindow uses `OverlappedPresenter` and it meets the other cascading conditions, regardless
of its placement mode.

If you change the ID after first activation, WinUI uses the new ID for later saves and
cascade-group membership, but does not restore again. If two windows share an ID,
WinUI keeps the last successfully saved placement data.

If you show the window through `AppWindow.Show()` instead, WinUI does not apply automatic
placement. Use `AppWindow.ApplyPlacement` explicitly when your app controls placement.
Showing through `AppWindow.Show`, including `Show(false)`, still makes the window eligible
for saving; WinUI does not require a call to `Window.Activate` or input activation.

**Storage**

An **unpackaged** app has no package identity; see
[Package identity](https://learn.microsoft.com/windows/apps/desktop/modernize/package-identity-overview).

- **Packaged apps:** WinUI saves placement in per-user app settings. Windows removes these
  settings when you uninstall the app.
- **Unpackaged apps:** Initialize the process-wide publisher/product context with
  `ApplicationData.SetContextForUnpackaged` before any placement-storage access,
  including explicit helpers. WinUI saves placement in per-user settings scoped to that
  context. Use the same context across processes and app versions that should share
  placement data. Your app's uninstaller is responsible for removing the settings.

WinUI may evict older placement entries. Treat saved placement as a preference, not as the
only copy of application state.

<a id="automatic-saving"></a>

**Automatic saving**

In `RestoreAndSave` and `SaveOnly`, WinUI attempts to save placement:

- When the window closes normally.
- When Windows ends the user session. A canceled session end does not trigger a save.

Saving requires all of the following:

- The window has been presented through `Window.Activate` or `AppWindow.Show`.
- `PlacementId` is nonempty.
- For a full-screen window, usable underlying windowed bounds are available because WinUI
  applied placement, the window used an overlapped presenter, or it restored from a saved
  placement.

**Saving behavior**

- WinUI can save the underlying placement of a CompactOverlay window.
- Automatic saving is best effort. If a save fails, WinUI leaves the previous saved placement
  data unchanged.
- WinUI does not recreate windows or guarantee that saved placement survives a crash,
  forced termination or power loss.

<a id="43-windowactivate"></a>

### 4.12. Window.Activate

Call this method to present a window.

```cs but actually midl3
void Activate(); // existing
void Activate(Microsoft.UI.Windowing.PlacementReason reason);
```

Call on the window's UI thread while the window is open. Parameterless `Activate()` uses
`PlacementReason.WindowOpen`.

**First call**

On the first call to `Activate`, WinUI automatically sets the window's position, size,
and state before showing it, if all of these conditions are met:

- `PlacementMode` is `RestoreAndSave`.
- `PlacementId` is nonempty.
- The window's underlying AppWindow uses `OverlappedPresenter`.
- Your app has not already shown the window through another API.

This is called **automatic placement**. In this case:

- WinUI first tries to cascade from another open window with the same `PlacementId`,
  then tries saved placement. For `WindowOpenForAppRestart`, it skips cascading.
- WinUI applies the selected placement according to the `reason` parameter and the
  [`ApplyPlacement` rules](#42-appwindowapplyplacement). If neither is available, it uses
  the window's current placement.

If the window does not meet the conditions above, WinUI does not load saved placement
or cascade from another window.
If you pass `WindowOpenForAppLaunch`, WinUI applies startup hints on the first call, even
in `SaveOnly` or `None` mode or without a `PlacementId`. WinUI uses the current placement
when no placement is selected. These adjustments follow the `ApplyPlacement` rules.
When using the current placement, WinUI preserves it and the presenter mode except for
adjustments selected by the `reason` parameter.

If your app already applied placement, set `PlacementMode` to `SaveOnly` or `None` and
call parameterless `Activate()` to avoid replacing it or applying launch adjustments twice.

**Later calls**

- After the first successful activation, WinUI does not repeat automatic placement or
  startup adjustments.
- Parameterless `Activate()` shows the window if hidden, restores it if minimized, and
  requests activation.

**Showing and activating the window**

- WinUI normally asks Windows to activate the window. Windows does not guarantee that
  the window will become the foreground window.
- If you pass `WindowOpenForAppRestart`, WinUI shows the window without asking Windows
  to activate it. This applies on every call, in every placement mode, with or without
  saved placement. If the window is already active, WinUI does not deactivate it.
- Windows may override the window's position, size, or state when it is shown.

**Errors**

- If automatic `ApplyPlacement` fails with an operational error, WinUI continues trying
  to show the window at its current placement, including any partial changes.
- WinUI can throw if your app uses the API incorrectly or activation fails. You can retry a failed first
  activation while the window remains open.

<a id="45-windowplacementmode"></a>

<a id="45-windowplacementmode-and-windowplacementmode"></a>

### 4.13. Window.PlacementMode

Gets or sets the automatic placement work WinUI performs for this window.

```cs but actually midl3
WindowPlacementMode PlacementMode;
```

Set `PlacementMode` in code.

The default is `RestoreAndSave`. See [WindowPlacementMode](#414-windowplacementmode)
for the values.

- Set the mode before first activation. If you change it later, WinUI does not restore
  placement again, but follows the new mode for [automatic saving](#automatic-saving).
- You can explicitly query, load, apply and save placement in every mode.
- The mode does not change whether WinUI can
  [position new windows relative to this window](#411-windowplacementid).

WinUI still follows the [Activate presentation and launch-adjustment rules](#412-windowactivate)
in every mode.

<a id="46-windowplacementmode"></a>

### 4.14. WindowPlacementMode

Specifies the automatic placement work WinUI performs for a window.

```cs but actually midl3
enum WindowPlacementMode
{
    RestoreAndSave = 0,
    SaveOnly = 1,
    None = 2,
};
```

| Value | Meaning |
| --- | --- |
| `RestoreAndSave` | Default. Let WinUI [restore placement on first activation](#412-windowactivate) and [save automatically](#automatic-saving). |
| `SaveOnly` | Let WinUI [save automatically](#automatic-saving), without automatically restoring or cascading this window. |
| `None` | Do not automatically restore, cascade or save placement. |

Set [Window.PlacementMode](#413-windowplacementmode) to choose a value for a window.

<a id="48-windowtryloadplacementdetails"></a>

<a id="47-windowtryloadplacementdetails-and-trygetcascadedplacementdetails"></a>

### 4.15. Window.TryLoadPlacementDetails

Loads saved placement for an app-scoped placement ID.

```cs but actually midl3
static Microsoft.UI.Windowing.AppWindowPlacementDetails TryLoadPlacementDetails(String placementId);
```

Call on your app's WinUI UI thread after WinUI has started, for example in `OnLaunched`;
no live Window instance is required.

- IDs are case-sensitive and app-scoped, as described under
  [PlacementId](#411-windowplacementid).
- Returns null if you pass a null or empty ID.
- Returns a copy of the saved placement without adjusting it for current displays.
  The copy includes `State`, `IsFullScreen` and optional `VirtualDesktopId`, regardless of
  any window's `PlacementRestorationBehavior`.
- Returns null if the saved data is missing, evicted or invalid.

Throws if it encounters an unexpected platform failure. If your app is unpackaged,
first initialize the ApplicationData context described under [Window.PlacementId](#411-windowplacementid).

<a id="49-windowtrygetcascadedplacementdetails"></a>

### 4.16. Window.TryGetCascadedPlacementDetails

Tries to find an open window with the specified `PlacementId` and returns normal, windowed
placement data for positioning a new window offset from it.

```cs but actually midl3
static Microsoft.UI.Windowing.AppWindowPlacementDetails TryGetCascadedPlacementDetails(String placementId);
```

Follow the [WinUI initialization, UI-thread and ID requirements](#415-windowtryloadplacementdetails)
documented for `TryLoadPlacementDetails`.

WinUI looks for a window that meets all of these conditions:

- Its underlying AppWindow uses `OverlappedPresenter`.
- It is visible, non-minimized, and not cloaked (hidden by Windows without changing its visibility state).
- It belongs to the same placement group, including windows in another process using the same store.
- It is on the current virtual desktop.

Returns null if WinUI does not find a window that meets these conditions.

If the selected window is maximized or snapped, WinUI calculates the offset from the
position and size the window would return to when restored to its normal state.
Invalid arguments and unexpected platform failures cause exceptions.

Explicit callers can combine it with `TryLoadPlacementDetails`, as
[automatic placement](#412-windowactivate) does.

Call this method before first showing the new window.

<a id="416-windowsaveplacementdetails"></a>

<a id="413-windowsaveplacementdetails"></a>

### 4.17. Window.SavePlacementDetails

Saves the current window placement under PlacementId immediately.

```cs but actually midl3
void SavePlacementDetails();
```

Use this method to choose when WinUI saves placement:

- You can call this method with any `PlacementMode` value (`RestoreAndSave`, `SaveOnly`, or
  `None`), independently of [automatic saving](#automatic-saving).
- WinUI saves the current placement, including `IsFullScreen` and optional `VirtualDesktopId`.
- Call this method on the window's UI thread.
- You can call it directly from the window's `Closed` event handler.

To save placement, your window must meet all of these conditions:

- `PlacementId` is nonempty.
- The window has been presented through `Window.Activate` or `AppWindow.Show`.
- For a full-screen window, usable underlying windowed bounds are available, as described
  under [automatic saving](#automatic-saving).

**Errors**

- Throws if your window does not meet the conditions above, the underlying window has been
  destroyed, or your app has not completed the required unpackaged storage initialization.
- Throws if it cannot capture or store placement.
- If a save fails, WinUI leaves the previous saved placement data unchanged.

If the method returns without throwing, the placement was saved.

## 5. API details

```cs but actually midl3
namespace Microsoft.UI.Windowing
{
    [contract(Microsoft.Foundation.WindowsAppSDKContract, 2.8)]
    enum PlacementReason
    {
        WindowOpen = 0,
        WindowOpenForAppLaunch = 1,
        WindowOpenForAppRestart = 2,
        NoReasonAdjustment = 3,
    };

    [contract(Microsoft.Foundation.WindowsAppSDKContract, 2.8)]
    enum AppWindowPlacementState
    {
        Normal = 0,
        Maximized = 1,
        Minimized = 2,
        Snapped = 3,
        MinimizedFromMaximized = 4,
        MinimizedFromSnapped = 5,
    };

    [contract(Microsoft.Foundation.WindowsAppSDKContract, 2.8)]
    [flags]
    enum PlacementRestorationBehavior
    {
        None = 0,
        AllowShowMaximized = 1,
        AllowShowFullScreen = 2,
        AllowShowSnapped = 4,
    };

    [contract(Microsoft.Foundation.WindowsAppSDKContract, 2.8)]
    [threading(both)]
    [marshaling_behavior(agile)]
    runtimeclass AppWindowPlacementDetails
    {
        AppWindowPlacementDetails(
            Windows.Graphics.RectInt32 normalRect,
            Windows.Graphics.RectInt32 workArea,
            Int32 dpi);
        static AppWindowPlacementDetails TryCreateCascadedFrom(Microsoft.UI.WindowId sourceWindow);

        DisplayArea TryGetDisplayArea();
        void MoveToDisplayArea(DisplayArea displayArea);

        Windows.Graphics.RectInt32 NormalRect;
        Windows.Graphics.RectInt32 WorkArea;
        Int32 Dpi;
        AppWindowPlacementState State;
        Boolean IsFullScreen;
        Windows.Graphics.RectInt32 SnappedRect;
        String DeviceName;
        Windows.Foundation.IReference<Guid> VirtualDesktopId;
    };

    runtimeclass AppWindow
    {
        [contract(Microsoft.Foundation.WindowsAppSDKContract, 2.8)]
        {
            // Default permissions: AllowShowMaximized | AllowShowSnapped.
            // AllowShowFullScreen is off by default.
            PlacementRestorationBehavior PlacementRestorationBehavior;
            AppWindowPlacementDetails GetCurrentPlacement();
            void ApplyPlacement(AppWindowPlacementDetails placementDetails, PlacementReason reason);
        }
    };
}

namespace Microsoft.UI.Xaml
{
    [contract(Microsoft.UI.Xaml.WinUIContract, 12)]
    [webhosthidden]
    enum WindowPlacementMode
    {
        RestoreAndSave = 0,
        SaveOnly = 1,
        None = 2,
    };

    [webhosthidden]
    unsealed runtimeclass Window
    {
        void Activate(); // EXISTING-STABLE

        [contract(Microsoft.UI.Xaml.WinUIContract, 12)]
        {
            String PlacementId;
            WindowPlacementMode PlacementMode;
            static Microsoft.UI.Windowing.AppWindowPlacementDetails TryLoadPlacementDetails(String placementId);
            static Microsoft.UI.Windowing.AppWindowPlacementDetails TryGetCascadedPlacementDetails(String placementId);
            void SavePlacementDetails();

            [method_name("ActivateWithReason")]
            void Activate(Microsoft.UI.Windowing.PlacementReason reason);
        }
    };
}
```

## 6. MVP cut
<!--
This section will not be moved to public docs. It defines the first subset of this design
to ship. Sections 1 through 5 remain the long-term design.
-->

The MVP cut is the first subset of this design to ship. It lets your app opt a window in to
automatic placement persistence with `Window.PlacementId`. It adds no app-callable way to
apply placement.

Every API in the MVP cut is a subset of the API in section 5, with the same name, member
names, and enum values. All MVP cut APIs are experimental. They move to
`WindowsAppSDKContract 2.8` and `WinUIContract 12` when they are approved as stable.

### 6.1. MVP cut API surface

| API | Namespace | Purpose |
| --- | --- | --- |
| `Window.PlacementId` | `Microsoft.UI.Xaml` | Your app opts the window in. WinUI restores on first `Activate()` and saves when the window closes. |
| `AppWindow.GetCurrentPlacement` | `Microsoft.UI.Windowing` | Returns the window's placement, including the windowed placement under FullScreen or CompactOverlay. |
| `AppWindowPlacementDetails` | `Microsoft.UI.Windowing` | Read-only result of `GetCurrentPlacement`. |
| `AppWindowPlacementState` | `Microsoft.UI.Windowing` | Windowed state, as defined in [4.8](#48-appwindowplacementstate). All six values ship. |

```cs but actually midl3
namespace Microsoft.UI.Windowing
{
    [experimental]
    enum AppWindowPlacementState
    {
        Normal = 0,
        Maximized = 1,
        Minimized = 2,
        Snapped = 3,
        MinimizedFromMaximized = 4,
        MinimizedFromSnapped = 5,
    };

    [experimental]
    [threading(both)]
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
    unsealed runtimeclass Window
    {
        [experimental]
        {
            String PlacementId;
        }
    };
}
```

**`AppWindowPlacementDetails` in the MVP cut**

- Your app cannot create an instance. Only `AppWindow.GetCurrentPlacement` returns one.
- All properties are get-only. They have the meanings given in [4.4](#44-appwindowplacementdetails).
- `SnappedRect` is set when `State` is `Snapped` or `MinimizedFromSnapped`. Otherwise all its
  fields are zero.
- The object is a detached snapshot. You can read it on any thread.

**`AppWindow.GetCurrentPlacement` in the MVP cut**

`GetCurrentPlacement` behaves as described in [4.1](#41-appwindowgetcurrentplacement), with
these differences:

| Presenter | Returned placement |
| --- | --- |
| Overlapped | The current state and normal restore bounds. |
| FullScreen | The windowed state and bounds the window used before it entered full screen. |
| CompactOverlay | The overlapped placement the window used before it entered CompactOverlay, not the overlay position or size. |

- The result does not say whether the window is full screen or in CompactOverlay.
  To find out, read `AppWindow.Presenter.Kind`.
- If the window moves from CompactOverlay to FullScreen, or from FullScreen to
  CompactOverlay, `GetCurrentPlacement` still returns the overlapped placement from before
  the window first left `OverlappedPresenter`.
- If the window has never used `OverlappedPresenter`, `GetCurrentPlacement` returns the
  window's placement from when AppWindow first set the FullScreen or CompactOverlay presenter.
- If AppWindow cannot obtain usable placement data, `GetCurrentPlacement` throws an exception.

### 6.2. MVP cut behavior

**Restore**

WinUI restores the window's placement during the first call to `Window.Activate()`, before
the window is shown, if all of these conditions are met:

- `PlacementId` is not empty.
- WinUI has a valid saved placement for that `PlacementId`.
- The window's AppWindow uses `OverlappedPresenter`.

When WinUI restores placement:

| Saved `State` | Restored state |
| --- | --- |
| `Normal` | Normal, at `NormalRect`. |
| `Maximized` | Maximized. `NormalRect` is the restore bounds. |
| `Minimized` | Normal, at `NormalRect`. |
| `Snapped` | Snapped, at `SnappedRect`. |
| `MinimizedFromMaximized` | Maximized. |
| `MinimizedFromSnapped` | Snapped, at `SnappedRect`. |

- WinUI does not restore a window as minimized.
- WinUI does not restore full screen. A window saved in FullScreen or CompactOverlay
  restores to the windowed placement underneath.
- WinUI does not cascade windows that share a `PlacementId`.
- If your app sets FullScreen or CompactOverlay before the first `Activate()`, WinUI does
  not restore placement over it.
- If you change `PlacementId` after the first `Activate()`, WinUI saves to the new ID
  later but does not restore again.

**Save**

WinUI saves the window's placement for its `PlacementId`:

- Once, after the window's close is accepted. If your app cancels the close through
  `Window.Closed`, WinUI does not save.
- When Windows ends the user session. A canceled session end does not trigger a save.

Saving requires all of these conditions:

- `PlacementId` is not empty.
- WinUI presented the window through `Window.Activate()`.
- If the window is in FullScreen or CompactOverlay, WinUI has usable windowed bounds for it.
  WinUI has them if it restored the window's placement, or if the window used
  `OverlappedPresenter` after it was presented.

For a window in FullScreen or CompactOverlay, WinUI saves the placement that
`GetCurrentPlacement` returns. Saving is best effort. If a save fails, WinUI keeps the
previous saved placement. If two windows share a `PlacementId`, the last successful save wins.

### 6.3. Differences from the full design

| Behavior | MVP cut | Full design |
| --- | --- | --- |
| Restore after `AppWindow.Show()` | WinUI restores on the first `Window.Activate()` even if your app already called `AppWindow.Show()`. | WinUI skips automatic placement ([4.12](#412-windowactivate)). |
| Save after `AppWindow.Show()` only | WinUI does not save. Saving requires `Window.Activate()`. | WinUI saves ([4.11](#411-windowplacementid)). |
| Full screen | Never restored. | Restored when `PlacementRestorationBehavior` allows it. |
| Cascading | None. | Default in `RestoreAndSave`. |
| Startup hints | WinUI ignores STARTUPINFO hints, such as a launch request to start maximized or minimized. | Applied with `PlacementReason.WindowOpenForAppLaunch`. |
| Virtual desktop | Not captured or restored. | `VirtualDesktopId`. |
| `AppInstance.Restart` | Does not save first. Call `Window.Close()` before `Restart`. | Same; see [3.5](#35-recreate-windows-after-an-app-or-system-restart). |

Known limitation: when a window is minimized from a snapped state, Windows does not always
report the snapped bounds. If WinUI cannot read usable snapped bounds, it keeps the previous
saved placement.

### 6.4. Adding the rest of the design later

Each later addition is additive to the ABI. None changes behavior for apps that use only
the MVP cut, except automatic cascading.

| Later addition | Effect on MVP cut apps |
| --- | --- |
| `AppWindowPlacementDetails` constructor and property setters | None. A new interface adds the constructor and `{ set; }`. |
| `IsFullScreen`, `VirtualDesktopId` | None. WinUI needs a new saved-data version to store `IsFullScreen`. |
| `TryGetDisplayArea`, `MoveToDisplayArea`, `TryCreateCascadedFrom` | None. |
| `ApplyPlacement`, `PlacementReason`, `PlacementRestorationBehavior` | None, if WinUI's automatic restore keeps the MVP cut rules. The default `PlacementRestorationBehavior` (`AllowShowMaximized`, `AllowShowSnapped`) matches the MVP cut. |
| `Window.Activate(PlacementReason)` | None. Parameterless `Activate()` means `WindowOpen`. |
| `Window.PlacementMode`, `WindowPlacementMode` | None, if the default is `RestoreAndSave`. |
| `TryLoadPlacementDetails`, `SavePlacementDetails`, `TryGetCascadedPlacementDetails` | None. They read the saved data that the MVP cut writes. |
| Automatic cascading in `RestoreAndSave` | Changes behavior. Windows that share a `PlacementId` start to cascade. |

## Appendix

### Implementation and compatibility notes

- For packaged apps, WinUI uses `ApplicationData.GetDefault().LocalSettings`.
- For unpackaged apps, WinUI uses parameterless
  `Microsoft.Windows.Storage.ApplicationData.GetForUnpackaged().LocalSettings` for
  per-user registry storage scoped to the process-wide publisher/product context.
- When WinUI loads older saved data without full-screen intent, it sets `IsFullScreen = false`;
  when virtual desktop identity is absent, it sets `VirtualDesktopId = null`.
- Support for setting `PlacementMode` in XAML markup is not required by this proposal.

### Unpackaged storage dependency

Unpackaged placement persistence depends on the proposed parameterless
`ApplicationData.GetForUnpackaged()` and `ApplicationData.SetContextForUnpackaged` APIs in
the [unpackaged storage API spec PR](https://github.com/microsoft/WindowsAppSDK/pull/6946).
These APIs must be available when unpackaged placement persistence ships.
The existing overload that takes publisher/product arguments does not initialize the
process-wide context WinUI needs.
