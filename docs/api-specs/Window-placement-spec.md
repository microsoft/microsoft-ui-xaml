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
- [Appendix](#appendix)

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
| `AppWindow` | Captures and applies placement, adapts it to display changes, and calculates cascaded placement from a selected source window. |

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
[AppWindowPlacementDetails](#44-appwindowplacementdetails) from your own records, then call
[ApplyPlacement](#42-appwindowapplyplacement). Your app chooses the record format and when
to load and save. In a WinUI app, set [PlacementMode](#413-windowplacementmode) to `None` to
disable automatic restoration and saving; explicit operations remain available.
`Window.SavePlacementDetails` writes to WinUI's store, not to your custom store.

<a id="25-special-considerations-for-app-launch-and-restart"></a>

### 2.4. Special considerations for app launch and restart

Opening a new window, responding to app launch, and recreating windows after a restart
can require different placement behavior. Your app supplies a `PlacementReason` when that
context matters; WinUI does not infer the launch window or recreate an app session.

`AppLaunch` incorporates OS startup preferences. `AppRestart` preserves saved state and
lets WinUI present recreated windows without requesting activation.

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

Pass `PlacementReason.AppLaunch` to tell AppWindow to use extra startup information from the OS when
determining how to place the window (this is in the Win32 `STARTUPINFO` struct).

Windows can specify which display your window should open on. It may also request that
the window open maximized or minimized. Your app chooses which window receives this context; WinUI does not
infer the launch window or change the default project template.

```csharp
private Window? _window;

protected override void OnLaunched(LaunchActivatedEventArgs args)
{
    _window = new MainWindow { PlacementId = "Contoso.Editor" };
    _window.Activate(Microsoft.UI.Windowing.PlacementReason.AppLaunch);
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

window.AppWindow.ApplyPlacement(placement, PlacementReason.Normal);
window.Activate(); // SaveOnly prevents automatic load or cascade.
```

### 3.5. Recreate windows after an app or system restart

Your app can recreate its windows after a restart and ask WinUI to apply their saved
position, size, and state. Unlike an ordinary launch, a restart should:

- Keep minimized windows minimized.
- Return windows to their saved virtual desktops when possible, without switching the
  user's active desktop.
- Avoid requesting activation as your app recreates its windows.
- Use each window's saved placement rather than cascading from another open, visible window or
  preferring the display associated with the original launch.

Set each window's `PlacementId`, then call `Activate(PlacementReason.AppRestart)`.
In the default `RestoreAndSave` mode, WinUI loads its saved placement without querying
for a cascade source.
Your app must detect the restart and load its own list of open windows and their contents. This example
registers for Windows restart and recognizes the relaunched process through an app-defined argument.

The example assumes WinUI has already saved placement records; see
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
            window.Activate(PlacementReason.AppRestart);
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

The flag permits full screen; it does not force it when the selected details have
`IsFullScreen = false`. A successful
live-source cascade remains windowed and takes precedence over saved placement.
When your app selects `OverlappedPresenter` (windowed mode) again, the window returns to its prepared
windowed placement. Windows presentation policy may still change the prepared result.

## 4. API reference

The signatures in this section use MIDL3, an API-definition language, not C# application
code. See section 3 for C# usage and section 5 for the combined API definitions.

**AppWindow APIs (`Microsoft.UI.Windowing`)**

<a id="44-appwindowgetcurrentplacement"></a>

### 4.1. AppWindow.GetCurrentPlacement

Call this method to capture an AppWindow's placement in an `AppWindowPlacementDetails` object.
Your app can pass the placement data to `ApplyPlacement` when placing a new or existing window.

```cs but actually midl3
AppWindowPlacementDetails GetCurrentPlacement();
```

AppWindow returns independent placement data containing the window's position,
size, state, and display information. Your app can edit the placement data before applying it.
See [Customize window placement](#23-customize-window-placement).

The captured placement depends on the window's presenter:

- **Overlapped:** AppWindow captures the current state and normal restore bounds (the outer
  position and size when the window is not maximized, minimized, or snapped).
- **FullScreen:** AppWindow returns `IsFullScreen = true`, with the windowed state and
  rectangles to return to when leaving full screen.
- **CompactOverlay:** AppWindow returns the underlying overlapped placement with
  `IsFullScreen = false`, not the overlay rectangle or mode.

If you minimize a snapped window, AppWindow may omit its snapped restore intent from
the placement data. Use known placement data when you need to retain that information.

AppWindow does not record visibility, activation, Z-order, or general presenter configuration.
It attempts to capture `VirtualDesktopId`. If that query fails, AppWindow returns otherwise
valid data with a null ID rather than stale metadata. AppWindow captures placement
independently of restoration permissions.

You can call this method while the window is hidden, including before showing it for the
first time or after hiding it.

**Errors**

- Call on the AppWindow's owning UI thread before destruction. If AppWindow cannot obtain
  usable underlying placement data, this method throws an exception.

### 4.2. AppWindow.ApplyPlacement

Call this method to set the window's position, size, and state before or after showing it.

```cs but actually midl3
void ApplyPlacement(AppWindowPlacementDetails placementDetails, PlacementReason reason);
```

Pass null for `placementDetails` when you have no saved placement. AppWindow applies the reason's adjustments
to the window's current placement, for example AppLaunch startup hints. The same
validation, display adaptation and restoration permissions still apply.

When you call this method, AppWindow:
- Copies and validates the input before changing the window, then adapts it to current displays.
  It does not modify the supplied placement data.
- Preserves visibility and does not request activation. A hidden window stays hidden.
- Applies `PlacementReason`, then filters maximized, snapped and full-screen intent through
  `PlacementRestorationBehavior`. These flags do not prevent AppWindow from applying
  a minimized state.
- Enters full screen only when `IsFullScreen` is true and `AllowShowFullScreen` is enabled.
  Otherwise, it applies the underlying windowed placement. See
  [PlacementReason](#49-placementreason) for startup overrides.
- Does not discover cascade sources, load or save placement, show, or activate.

You can call the method multiple times before or after showing the window. Set WinUI's
`PlacementMode` to `SaveOnly` or `None` before first activation to avoid a second automatic
placement operation. Later Windows startup or Shell presentation policy may override a
prepared state, even one restricted during `ApplyPlacement`.

If you pass null for `placementDetails` while the window is full-screen or in
CompactOverlay mode, AppWindow uses the position, size, and state the window would
return to when leaving that mode.
The method throws an exception if that placement is unavailable.
See [GetCurrentPlacement](#41-appwindowgetcurrentplacement) for capture limitations.

**Display adaptation**

Rectangles use physical screen pixels. AppWindow adapts bounds using the saved work area
and DPI:

| Display configuration when your app applies the placement | How AppWindow adjusts saved bounds |
| --- | --- |
| The display configuration is unchanged | Keep the saved normal bounds; apply state according to the reason and restoration permissions. |
| The saved position would be off-screen | Move the window and reduce its normal size to fit the selected display's work area. |
| Display scaling changes | Adjust normal size to preserve approximately the same size in device-independent pixels (DIPs), and adapt position to the selected display's work area. |
| The taskbar or another reserved area changes | Adjust bounds to the current work area. |
| Displays are rearranged | Try to find the saved display by name, then adapt bounds to its current position, work area, and scale. |
| The saved display is disconnected | Choose the connected display with the largest intersection with saved normal bounds, or the nearest display if none intersects. |

You can use `AppWindow.Resize` to choose a fallback size before showing the window.
Applying saved, custom or cascaded placement replaces that fallback size.

**Errors**

Call on the AppWindow's owning UI thread.

- **Invalid input:** Invalid arguments, including undefined reasons (`E_INVALIDARG`), or
  invalid edited placement data throw before live changes.
- **Reentrant call:** If an event handler calls `ApplyPlacement` on the same AppWindow
  before an earlier call returns, the nested call throws before making changes.
- **Placement failure:** AppWindow attempts the documented adjustments and supported
  fallback mechanisms, including monitor fallback. If it cannot complete placement,
  the method throws an exception. The window may have partially changed; the method
  does not roll back those changes.

Normal return means placement completed under the documented adaptation and restoration
permission rules, not that it exactly matches the supplied data. Display adaptation,
monitor fallback, and restoration restrictions are not errors. Failure of optional
virtual-desktop movement does not by itself cause an exception.

The supplied placement data remains unchanged.

<a id="414-appwindowplacementrestorationbehavior"></a>

<a id="412-appwindowplacementrestorationbehavior"></a>

### 4.3. AppWindow.PlacementRestorationBehavior

Gets or sets the final state restrictions enforced by ApplyPlacement.

```cs but actually midl3
PlacementRestorationBehavior PlacementRestorationBehavior;
```

For the available flags, see [PlacementRestorationBehavior](#410-placementrestorationbehavior).
The default is exactly `AllowShowMaximized | AllowShowSnapped` (`0x5`). Full-screen restoration
is off by default.

| Prepared intent | When the corresponding permission is off |
| --- | --- |
| Maximized | Use `Normal` state with the adapted `NormalRect` bounds. |
| Snapped | Use `Normal` state with the adapted `NormalRect` bounds. |
| Full screen | Use the underlying windowed placement. |
| Minimized with underlying Maximized or Snapped intent | Remain minimized, but restore to Normal. |

The window can still be minimized when this property is `None`; minimization follows
[PlacementReason](#49-placementreason). `None` does not disable desktop restoration,
the maximize button, other presenter APIs, or later Windows presentation policy.
WinUI saves and loads IsFullScreen independently of this property. AppWindow does not edit
the supplied placement data or storage when full-screen permission is off; WinUI captures the
current window when it next saves.

Setting undefined bits (outside `0x7`) throws.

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
| `IsFullScreen` | `false` | Full-screen intent over the windowed state and rectangles. Does not represent CompactOverlay. |
| `SnappedRect` | All fields zero | Snapped visible-frame bounds, excluding invisible resize borders. Required when State uses snapping. |
| `DeviceName` | Empty | GDI display name, not a permanent physical-device ID. |
| `VirtualDesktopId` | `null` | Optional ID of a Windows virtual desktop, a separate workspace accessible through Task View. |

You can edit all properties. Specify rectangles in physical pixels using screen coordinates spanning
all displays. Negative screen coordinates are valid. An empty GUID normalizes to null.
Editing this detached object does not move a live window or update storage.

The saved `WorkArea` and `Dpi` describe the coordinate context of the saved rectangles.
AppWindow uses them to adapt offsets and size to the selected display's current work area
and scale. Replacing them with current values before applying placement would lose that context.

The constructor stores its three arguments unchanged and uses the initial property values
listed above. The arguments must meet all of these conditions:

- `NormalRect` and `WorkArea` have positive dimensions.
- Their right and bottom endpoints fit in signed 32-bit integers.
- `NormalRect` and `WorkArea` have a nonempty intersection.
- `Dpi` is at least 96.

Invalid arguments throw.

Construction validates saved data without querying windows, displays or desktops.
A disconnected saved display is valid; an empty `DeviceName` permits display selection
from geometry. When reconstructing saved placement, preserve all eight properties,
including the saved work area and DPI.

Setters reject individually invalid values but allow temporary cross-field inconsistency,
such as setting `State` to `Snapped` before setting `SnappedRect`.
`ApplyPlacement` and `MoveToDisplayArea` validate complete data before use, including
required snapped bounds.

You can read and edit the detached object on any thread, but must synchronize concurrent
access. This does not change the calling-thread requirements of live-window, cascade
or display operations.

<a id="410-appwindowplacementdetailstrygetdisplayarea"></a>

<a id="48-appwindowplacementdetailstrygetdisplayarea"></a>

### 4.5. AppWindowPlacementDetails.TryGetDisplayArea

Resolve the saved `DeviceName` against the displays connected in the current display topology.

```cs but actually midl3
Microsoft.UI.Windowing.DisplayArea TryGetDisplayArea();
```

This method returns the connected `DisplayArea` whose device name matches
`DeviceName`. It returns null when the saved display name is empty or no connected
display matches.

Names such as `\\.\DISPLAY1` are not persistent physical monitor identities. A matching name
can identify a different monitor after docking or rearrangement. This method does not
identify the fallback display `ApplyPlacement` would choose when the saved name is unavailable.

<a id="411-appwindowplacementdetailsmovetodisplayarea"></a>

<a id="49-appwindowplacementdetailsmovetodisplayarea"></a>

### 4.6. AppWindowPlacementDetails.MoveToDisplayArea

Re-target this placement data to a display in the current display topology.

```cs but actually midl3
void MoveToDisplayArea(Microsoft.UI.Windowing.DisplayArea displayArea);
```

AppWindow adjusts normal and active snapped bounds for the target display's work area
and DPI, preserving snapped edges.

This method changes only the placement data. It does not move a live window or save data.
To apply the updated placement data to a new or existing window, pass it to
`AppWindow.ApplyPlacement` with a reason. The method preserves State, IsFullScreen and
VirtualDesktopId, but may clear inactive snapped geometry.

The target must be non-null and connected. Invalid or unrepresentable required geometry is
rejected before changing the object.

<a id="417-appwindowplacementdetailstrycreatecascadedfrom"></a>

<a id="414-appwindowplacementdetailstrycreatecascadedfrom"></a>

### 4.7. AppWindowPlacementDetails.TryCreateCascadedFrom

Creates detached normal placement offset from a specified live source window.

```cs but actually midl3
static AppWindowPlacementDetails TryCreateCascadedFrom(Microsoft.UI.WindowId sourceWindow);
```

This AppWindow factory performs geometry, not WinUI group discovery. It inherits the
source's normal size, display metadata and optional desktop ID, offsets down/right using
the title-bar and window-border sizes at the source DPI. If the proposed position crosses
the work area's right edge, it restarts at the left edge; crossing the bottom edge restarts
at the top edge.
The result is Normal, IsFullScreen false and SnappedRect empty. It moves no window.

Returns null for a nonzero stale ID or an unavailable/ineligible source, including a child,
hidden, cloaked, minimized, full-screen or CompactOverlay window. Maximized/snapped
overlapped sources supply normal bounds. A zero ID is invalid usage (`E_INVALIDARG`);
unexpected platform failures remain errors rather than ordinary null results.
The factory does not enforce WinUI placement-group or current-desktop policy.

The factory follows the activation and calling-thread conventions of existing AppWindow
window-ID queries.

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

| Value | Number | Minimized | Restore or visible state |
| --- | --- | --- | --- |
| `Normal` | 0 | No | Normal |
| `Maximized` | 1 | No | Maximized |
| `Minimized` | 2 | Yes | Normal |
| `Snapped` | 3 | No | Snapped |
| `MinimizedFromMaximized` | 4 | Yes | Maximized |
| `MinimizedFromSnapped` | 5 | Yes | Snapped |

<a id="413-placementreason"></a>

<a id="411-placementreason"></a>

### 4.9. PlacementReason

Use a reason to tell AppWindow why you are placing a window. WinUI forwards the reason
when it [applies automatic placement or launch adjustments](#412-windowactivate).

```cs but actually midl3
enum PlacementReason
{
    Normal = 0,
    AppLaunch = 1,
    AppRestart = 2,
    PreserveState = 3,
};
```

Pass a reason to `AppWindow.ApplyPlacement` or `Window.Activate`:

| Value | Behavior |
| --- | --- |
| `Normal` | Un-minimize the input to its underlying normal, maximized or snapped state. Ignore startup hints and the desktop ID. Default context for parameterless Window.Activate. |
| `AppLaunch` | Do Normal's preparation, then incorporate process startup show-state and valid monitor hints. Ignore the desktop ID. Startup minimization has no separate permission check. |
| `AppRestart` | Preserve the supplied state, ignore startup hints, and attempt best-effort movement to the optional desktop ID. WinUI's automatic restoration loads saved placement without cascading. Every WinUI Activate(AppRestart) presents without requesting activation. |
| `PreserveState` | Same ApplyPlacement rules as AppRestart, without declaring restart context. Unlike AppRestart, WinUI requests activation normally and still tries cascading first during automatic restoration. Not the default. |

For every reason, AppWindow follows the validation, display adaptation and restoration
permissions described under [ApplyPlacement](#42-appwindowapplyplacement).
AppWindow does not switch the user's active virtual desktop. If Windows cannot find or
access the saved desktop, AppWindow still applies the remaining placement.
See [GetCurrentPlacement](#41-appwindowgetcurrentplacement) for capturing desktop identity.

`AppLaunch` reads the process's startup hints on every explicit `ApplyPlacement` call.

- A startup minimize/maximize request overrides the prepared state, including full-screen
  intent; an ordinary show/default request keeps it.
- A valid startup monitor hint can override the saved display choice.
- AppWindow does not use startup position or size hints.

Restoration permissions filter the prepared result. Later Windows presentation policy
can still change the result.

<a id="415-placementrestorationbehavior"></a>

### 4.10. PlacementRestorationBehavior

Use these flags to permit restoration of maximized, full-screen or snapped placement.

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

In default `RestoreAndSave` mode, setting this property opts the window into automatic
load/cascade on its [first eligible activation](#412-windowactivate) and save on close.
After activation, WinUI can use an eligible overlapped window as a cascade source in any
placement mode.

If you change the ID after first activation, WinUI uses the new ID for later saves and
cascade-group membership, but does not restore again. If two windows share an ID,
WinUI keeps the last successfully saved record.

If you show the window through `AppWindow.Show()` instead, WinUI does not apply automatic
placement. Use `AppWindow.ApplyPlacement` explicitly when your app controls placement.
Showing through `AppWindow.Show`, including `Show(false)`, still makes the window eligible
for saving; WinUI does not require a call to `Window.Activate` or input activation.

**Storage**

An app has **package identity** when Windows associates its process with a registered
package. This spec calls an app without that identity **unpackaged**; see
[Package identity](https://learn.microsoft.com/windows/apps/desktop/modernize/package-identity-overview).

For packaged apps, WinUI uses `ApplicationData.GetDefault().LocalSettings`. Windows removes
these settings when you uninstall the app.

For unpackaged apps, first set the process-wide publisher/product context using
`ApplicationData.SetContextForUnpackaged`. WinUI uses parameterless
`Microsoft.Windows.Storage.ApplicationData.GetForUnpackaged().LocalSettings` to access
per-user registry storage scoped to that context. Initialize the context before any
placement-storage access, including explicit helpers; it is not a per-window setting.
Use the same context across processes and app versions that should share placement data.
Your app's uninstaller is responsible for removing the unpackaged settings.

WinUI may evict older placement entries. Treat saved placement as a preference, not as the
only copy of application state.

<a id="automatic-saving"></a>

**Automatic saving**

In `RestoreAndSave` and `SaveOnly`, WinUI attempts to save placement on normal close and
when it receives `WM_ENDSESSION` with `wParam = TRUE`, before teardown. WinUI captures
placement while the AppWindow is still available.
Saving requires all of the following:

- The window has been presented through `Window.Activate` or `AppWindow.Show`.
- `PlacementId` is nonempty.
- For a full-screen window, usable underlying windowed bounds are available because WinUI
  applied placement, the window used an overlapped presenter, or it restored from a saved
  placement.

WinUI can save the underlying placement of a CompactOverlay window.
WinUI does not save for a cancelled session end (`wParam = FALSE`).
Automatic saving is best effort. If a save fails, WinUI leaves the previous saved record
unchanged. It does not recreate windows or guarantee persistence
after a crash, forced termination or power loss.

<a id="43-windowactivate"></a>

### 4.12. Window.Activate

Call this method to present a window. Ordinary calls request activation; every
`Activate(AppRestart)` call presents without requesting activation.

```cs but actually midl3
void Activate(); // existing
void Activate(Microsoft.UI.Windowing.PlacementReason reason);
```

**Automatic placement eligibility**

On the first call to `Activate`, WinUI automatically places the window if all of these
conditions are met:

- `PlacementMode` is `RestoreAndSave`.
- `PlacementId` is nonempty.
- The window uses `OverlappedPresenter`, rather than FullScreen or CompactOverlay.
- Your app has not already shown the window through another API.

Explicit `Activate(AppLaunch)` preparation is described separately below.

For that automatic placement, WinUI:

1. Unless the reason is `AppRestart`, queries `TryGetCascadedPlacementDetails(PlacementId)`.
2. For `AppRestart`, or if no live source succeeds within the discovery budget, calls
   `TryLoadPlacementDetails(PlacementId)`.
3. Calls `AppWindow.ApplyPlacement(details, reason)` before presentation. If no details
   are available, passes null to apply the reason's adjustments to the current placement.

Parameterless `Activate()` always supplies `Normal` for automatic placement. Without an ID,
WinUI performs no placement operation for parameterless activation.

`SaveOnly` and `None` do not automatically load or cascade. Their ordinary activation
does not reapply placement. The first explicit `Activate(AppLaunch)` still applies launch
adjustments to the current placement when no automatic restore runs, including with no ID or saved record.
It can change a current full-screen or CompactOverlay window to windowed placement under
the same `ApplyPlacement` rules.

**First-activation behavior**

- Once the first activation completes, later calls do not repeat placement or startup
  adjustments.
- A failed initial activation can be retried while the window remains open.
- If automatic `ApplyPlacement` encounters an operational placement error, WinUI handles
  the exception and continues activation best effort using the window's current placement,
  which may include partial changes. It does not claim a successful restore or promise
  default bounds. Invalid API usage and activation failures can still throw.
- Calling explicit `ApplyPlacement(..., AppLaunch)` followed by first `Activate(AppLaunch)`
  can prepare startup placement twice. After explicit application, normally call `Activate()`.

The nonactivating behavior of `Activate(AppRestart)` applies in every mode and on later
calls, whether or not saved placement is available. It does not deactivate an already-active
window. `PreserveState` retains ordinary activation and cascade-first discovery.

An initially minimized window can remain minimized on the taskbar without being brought
to the foreground. `ApplyPlacement` prepares placement; subsequent Windows presentation policy may
still change its state. This API does not guarantee foreground activation.

**Errors**

- Call this method on the window's UI thread with a valid reason and an open window.
  If you pass an undefined `PlacementReason` value, the method throws an exception
  before changing the window.

<a id="45-windowplacementmode"></a>

<a id="45-windowplacementmode-and-windowplacementmode"></a>

### 4.13. Window.PlacementMode

Gets or sets the automatic placement work WinUI performs for this window.

```cs but actually midl3
WindowPlacementMode PlacementMode;
```

Apps can set `PlacementMode` in code. Support for setting it in XAML markup is not required
by this proposal.

The default is `RestoreAndSave`. See [WindowPlacementMode](#414-windowplacementmode)
for the values.

Set the mode before first activation. If you change it later, WinUI does not replay restoration,
but follows the new mode for [automatic saving](#automatic-saving). You can explicitly query,
load, apply and save placement in every mode. The mode does not change the window's
[cascade-group membership](#411-windowplacementid).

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
| `None` | Do not let WinUI automatically restore, cascade or save this window. You do not have to manage its placement yourself. |

This is not a flags enum. Set
[Window.PlacementMode](#413-windowplacementmode) to choose a value for a window.

<a id="48-windowtryloadplacementdetails"></a>

<a id="47-windowtryloadplacementdetails-and-trygetcascadedplacementdetails"></a>

### 4.15. Window.TryLoadPlacementDetails

Loads saved placement for an app-scoped placement ID.

```cs but actually midl3
static Microsoft.UI.Windowing.AppWindowPlacementDetails TryLoadPlacementDetails(String placementId);
```

This method belongs to `Microsoft.UI.Xaml.Window`. Call on your app's WinUI UI thread
after WinUI has started, for example in `OnLaunched`; no live Window instance is required.
It uses PlacementId's case-sensitive scope and 260-character
limit; null or empty IDs return null, and overlength IDs are invalid usage.

`TryLoadPlacementDetails` returns a detached copy without adapting it to today's displays.
It preserves saved State, IsFullScreen and optional VirtualDesktopId, independently of any
window's `PlacementRestorationBehavior`. Missing, evicted or invalid data returns null. Older records without
full-screen intent load false; absent desktop identity loads null.

Unexpected platform failures are not ordinary null results. Unpackaged callers must first
initialize the ApplicationData context described under [Window.PlacementId](#411-windowplacementid).

<a id="49-windowtrygetcascadedplacementdetails"></a>

### 4.16. Window.TryGetCascadedPlacementDetails

Tries to find an open window with the specified `PlacementId` and returns placement data
for positioning a new window offset from it.

```cs but actually midl3
static Microsoft.UI.Windowing.AppWindowPlacementDetails TryGetCascadedPlacementDetails(String placementId);
```

Follow the [WinUI initialization, UI-thread and ID requirements](#415-windowtryloadplacementdetails)
documented for `TryLoadPlacementDetails`.

`TryGetCascadedPlacementDetails` and automatic placement share bounded, best-effort source
discovery. Automatic `AppRestart` placement does not call this query; it loads saved placement
directly. The explicit query remains available regardless of the reason an app later applies.
WinUI prefers the topmost eligible source found within an implementation-defined
search budget. Sources must meet all of these conditions:

- Use `OverlappedPresenter`.
- Be visible, non-cloaked, and non-minimized.
- Belong to the same placement group, including windows in another process using the same store.
- Be on the current virtual desktop.

Windows can **cloak** a window: prevent it from appearing on screen without changing
its visibility state.
If the source window is maximized or snapped, WinUI calculates the offset from the
position and size the window would return to when restored to its normal state. WinUI uses
`AppWindowPlacementDetails.TryCreateCascadedFrom` to calculate the placement.
WinUI may stop searching before checking every window, so this method can return null
even when an eligible source window exists.
Invalid arguments and unexpected platform failures remain errors.

> **Spec note - Cascading performance:** Confirm WinUI's search budget and startup cost.
> WinUI returns null when it exhausts the budget without finding a source; it does not
> guarantee that it checks every window or that the search has no startup cost.

This query does not load saved placement as a fallback. Explicit callers can combine it
with `TryLoadPlacementDetails`, as [automatic placement](#412-windowactivate) does.

WinUI returns Normal placement, not full screen, with an empty SnappedRect and the source's
display metadata and optional desktop identity. It does not move a window or reserve a
position; concurrent queries can return overlapping placements. Query before constructing
or first activating your destination, since the query does not exclude it as a source.
WinUI's automatic placement queries before making the destination available as a source.

```csharp
using Microsoft.UI.Windowing;
using Microsoft.UI.Xaml;

const string placementId = "Contoso.Editor";
AppWindowPlacementDetails? details = Window.TryGetCascadedPlacementDetails(placementId)
    ?? Window.TryLoadPlacementDetails(placementId);
Window window = new MainWindow
{
    PlacementId = placementId,
    PlacementMode = WindowPlacementMode.SaveOnly,
};
window.AppWindow.ApplyPlacement(details, PlacementReason.Normal);
window.Activate();
```

<a id="416-windowsaveplacementdetails"></a>

<a id="413-windowsaveplacementdetails"></a>

### 4.17. Window.SavePlacementDetails

Saves the current window placement under PlacementId immediately.

```cs but actually midl3
void SavePlacementDetails();
```

You can call this method with any `PlacementMode` value (`RestoreAndSave`, `SaveOnly`, or
`None`), independently of [automatic saving](#automatic-saving).
WinUI captures placement data through AppWindow and saves all eight fields, including IsFullScreen and
optional VirtualDesktopId.

Call on the window's UI thread, including from its `Closed` event handler. If you save
from `Closed`, call `SavePlacementDetails` before the handler returns rather than scheduling
it to run later. WinUI keeps the placement data and AppWindow available during the handler,
but cannot capture placement after the underlying window has been destroyed.
To save placement, your window must meet all of these conditions:

- `PlacementId` is nonempty.
- The window has been presented through `Window.Activate` or `AppWindow.Show`.
- For a full-screen window, usable underlying windowed bounds are available, as described
  under [automatic saving](#automatic-saving).

PlacementMode does not block explicit save.

An ineligible call throws. Capture or storage failure also throws. If a save fails,
WinUI leaves the previous saved record unchanged; normal return means the placement was saved.
Unlike automatic saving, explicit
save is not best effort. Calls after the underlying window has been destroyed or without required unpackaged
storage initialization are errors.

## 5. API details

```cs but actually midl3
namespace Microsoft.UI.Windowing
{
    [contract(Microsoft.Foundation.WindowsAppSDKContract, 2.8)]
    enum PlacementReason
    {
        Normal = 0,
        AppLaunch = 1,
        AppRestart = 2,
        PreserveState = 3,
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

## Appendix

### Unpackaged storage dependency

Unpackaged placement persistence depends on the proposed parameterless
`ApplicationData.GetForUnpackaged()` and `ApplicationData.SetContextForUnpackaged` APIs in
the [unpackaged storage API spec PR](https://github.com/microsoft/WindowsAppSDK/pull/6946).
These APIs must be available when unpackaged placement persistence ships.
The existing overload that takes publisher/product arguments does not initialize the
process-wide context WinUI needs.
