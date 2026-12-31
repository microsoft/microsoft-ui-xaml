# Xaml Window

## Table of Contents

- [Overview](#overview)
- [How Window works](#how-window-works)
- [What is AppWindow and how does it relate to Xaml Window?](#what-is-appwindow-and-how-does-it-relate-to-xaml-window)
- [Window.RestoreBounds](#windowrestorebounds)

## Overview

This is about the **Microsoft.UI.Xaml.Window** class.  [API page](https://learn.microsoft.com/en-us/windows/windows-app-sdk/api/winrt/microsoft.ui.xaml.window?view=windows-app-sdk-1.6)

This class lets you easily show your own Xaml content in a top-level window:

``` cs
    // (assume Xaml is already initialized on this thread)
    // Create some basic Xaml content and show it on a new Window.
    var button = new Button() { Content = "Hello world!" };
    var root = new Grid();
    root.Children.Add(button);

    Window window = new Window();
    window.Content = root;

    // Now, show the window!
    window.Activate();
```

When you create a new WinUI3 desktop app in Visual Studio, it'll make an app for you that uses Window to show your Xaml content.

## How Window works

When the app creates and shows a Xaml Window, internally Xaml creates a new top-level window and places a DesktopWindowXamlSource
to cover the entire client area.

![alt text](./images/hwnds-and-objects.png)

Notes:
* The **DirectUI::Window** object (Window_partial.h/cpp, plus some generated code) implements the API surface for Window.
* The **DesktopWindowImpl** object does much of the implementation.
* In UWP (only supported for tests), **DirectUI::Window** will use a **UWPWindowImpl** instead for its implementation.
* **DesktopWindowImpl** also uses a **WindowChrome** object for some of its work (not pictured).

DXamlCore keeps a map of top-level HWNDs to the DirectUI::Window implementation:
``` cpp
// DXamlCore.h
containers::vector_map<HWND, DirectUI::Window*> m_handleToDesktopWindowMap;
```

Here's some breakpoints:
```
// The DesktopWindowImpl ctor is where we'll actually create the top-level hwnd:
Microsoft_UI_Xaml!DirectUI::DesktopWindowImpl::DesktopWindowImpl
// As the top-level window is created, the DesktopWindowImpl::OnCreate function gets called:
Microsoft_UI_Xaml!DirectUI::DesktopWindowImpl::OnCreate
// Here's the wndproc for Xaml's top-level window:
Microsoft_UI_Xaml!BaseWindow<DirectUI::DesktopWindowImpl>::WndProc
// That BaseWindow forwards the messages here:
Microsoft_UI_Xaml!directui::DesktopWindowImpl::OnMessage
```

## What is AppWindow and how does it relate to Xaml Window?

Microsoft.UI.Windowing.AppWindow is an interesting type.  You can create one to create a standalone top-level window
(similar to Xaml Window).  OR, you can use it to wrap an _existing_ HWND.

Xaml Window wraps its HWND with an AppWindow and exposes that AppWindow object to the app.

This allows the app to use AppWindow APIs on a Xaml Window:
``` cs
// App code: you can use the AppWindow object, which wraps the Xaml Window's HWND, to do more HWND things:
window.AppWindow.Resize(new Windows.Graphics.SizeInt32(300, 300));
```

AppWindow actually works by subclassing the HWND [more info](https://learn.microsoft.com/en-us/windows/win32/winmsg/using-window-procedures#subclassing-a-window).

To make sure we consistently subclass at the right time, we create an AppWindow wrapper right as the Window
is first created:

``` cpp
// DesktopWindowImpl.cpp (microsoft.ui.xaml.dll)
void DesktopWindowImpl::OnCreate() noexcept
{
    //...
    // calling this api first time creates an appwindow object in ixp layer
    // we call it here so that the newly created appwindow object can subclass desktopwindow during init itself
    // instead of whenever user code calls appwindow api, providing subclassing consistency
    ctl::ComPtr<ixp::IAppWindow> appWindow;
    IFCFAILFAST(get_AppWindowImpl(&appWindow));
}
```

## Window.RestoreBounds

`Window.RestoreBounds` (gated behind `Feature_ExperimentalApi`) returns a read-only `Windows.Foundation.Rect` representing the window's normal (restored) outer bounds in screen coordinates, scaled to device-independent pixels (DIPs) using `GetDpiForWindow`.

### Implementation details
- Queries `::GetWindowPlacement(m_hwnd, &placement)` and reads `placement.rcNormalPosition`.
- For standard top-level windows (where `WS_EX_TOOLWINDOW` is not set), Win32 returns `rcNormalPosition` in workspace coordinates; `DesktopWindowImpl::get_RestoreBoundsImpl` converts it to screen coordinates by adding `(rcWork.left - rcMonitor.left, rcWork.top - rcMonitor.top)` from `::MonitorFromWindow(m_hwnd, MONITOR_DEFAULTTONEAREST)`. When `WS_EX_TOOLWINDOW` is set, `rcNormalPosition` is already in screen coordinates and no offset is applied.
- Scales the physical pixel rect to DIPs by dividing by `GetDpiForWindow(m_hwnd) / 96.0`.
- When the window is maximized, minimized (from normal or maximized), or snapped, `RestoreBounds` returns the normal pre-maximized/pre-minimized/pre-snapped bounds rather than the maximized, minimized (`-32000, -32000`), or snapped rect.
- When the window switches to a non-sizing presenter (`FullScreen` or `CompactOverlay`), Windows overwrites `rcNormalPosition` with the live full-screen or picture-in-picture rect. `DesktopWindowImpl` tracks the last restored outer bounds (including origin) while the window is on an `Overlapped` presenter and returns that tracked rect while in `FullScreen` or `CompactOverlay`, matching `Width`/`Height`'s fallback behavior.
- On `UWPWindowImpl`, returns `E_NOTIMPL` (`ERROR_API_NOT_IMPLEMENTED_UWP`), matching `Width`, `Height`, and `PlacementId`.

### Persisting and restoring across non-100% and mixed-DPI displays
Because `RestoreBounds` divides both the physical screen origin `(X, Y)` and size `(Width, Height)` by the window's current DPI scale (`GetDpiForWindow(hwnd) / 96.0`), saving `RestoreBounds` alone is not enough to reconstruct physical virtual-screen coordinates for `AppWindow.MoveAndResize(RectInt32)` on non-100% or mixed-DPI displays. For example, if a window closed on a 150% secondary monitor and a new window starts on a 100% primary monitor, multiplying `RestoreBounds` by the new window's scale (`1.0`) shifts the origin onto the wrong coordinates/display.

In addition, calling `AppWindow.MoveAndResize(savedPhysicalRect)` in a single step across monitors with different DPIs moves the window with its already-scaled physical size, which triggers `WM_DPICHANGED`; `DesktopWindowImpl::OnDpiChanged` then applies the OS-suggested rect and scales the window size a second time.

- **Packaged apps (recommended):** Use `Window.PlacementId` for automatic multi-monitor and DPI-aware placement persistence across launches.
- **Custom persistence with `RestoreBounds`:** Save the window's rasterization scale (e.g., `window.Content.XamlRoot.RasterizationScale` or `GetDpiForWindow(hwnd) / 96.0`) alongside `RestoreBounds`. When restoring across displays:
  1. Compute the target physical rect by multiplying `RestoreBounds.X`, `Y`, `Width`, and `Height` by the **saved** rasterization scale, and validate/clamp against current `DisplayArea` work areas if the display topology changed.
  2. Move the window to the target display first (e.g., `AppWindow.Move(new PointInt32(targetX, targetY))`) so any cross-DPI `WM_DPICHANGED` transition settles on the target monitor.
  3. Call `AppWindow.MoveAndResize(targetRect)` with the saved physical rect (or re-scale `(RestoreBounds.Width, RestoreBounds.Height)` by the target monitor's current scale if the monitor's DPI changed since save).

### Intentional differences from WPF `Window.RestoreBounds`
- **Before `Activate()`**: Unlike WPF (which creates its HWND lazily in `Show()` and returns `Rect.Empty` beforehand), WinUI creates the top-level HWND in `DesktopWindowImpl`'s constructor. `RestoreBounds` therefore returns the window's valid normal bounds immediately after construction, including any pre-`Activate()` `AppWindow.MoveAndResize` / `Move` / `Resize` changes.
- **During `Closed` and after `Close()`**: Reading `RestoreBounds` inside a `Window.Closed` handler returns the live restore bounds before teardown so apps can persist them. After `Close()` completes, `RestoreBounds` fails with `E_INVALID_OPERATION` (`ERROR_WINDOW_DESKTOP_ALREADY_CLOSED`) via `CheckIsWindowClosed()`, matching `Window.Bounds`, `Window.Visible`, `Window.Title`, and `Window.AppWindow` (whereas WPF returns `Rect.Empty`).