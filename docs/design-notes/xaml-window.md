# Xaml Window

## Table of Contents

- [Overview](#overview)
- [How Window works](#how-window-works)
- [What is AppWindow and how does it relate to Xaml Window?](#what-is-appwindow-and-how-does-it-relate-to-xaml-window)
- [Top-level Window parity properties (Experimental)](#top-level-window-parity-properties-experimental)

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

## Top-level Window parity properties (Experimental)

`Microsoft.UI.Xaml.Window` exposes four experimental desktop-only properties under `Feature_ExperimentalApi` (`WinUIContract`, version 12) for WPF `System.Windows.Window` parity (tool windows, borderless windows, always-on-top windows, and non-activating flyout-style windows). All four can be set from code or XAML `<Window ...>` markup via `CWindow::SetValue`, return `E_NOTIMPL` on UWP (`UWPWindowImpl`) or when `WindowImpl::AreNewWindowingApisEnabled()` is disabled, and return `E_INVALID_OPERATION` after `Close()` completes. When left at their defaults, no additional `AppWindow`, `OverlappedPresenter`, or Win32 style calls are made.

| Property | Type | Default | Implementation & WPF parity notes |
|---|---|---|---|
| `ShowInTaskbar` | `Boolean` | `true` | Delegates to `AppWindow.IsShownInSwitchers`. Controls visibility in the Windows taskbar and Alt-Tab switcher. |
| `Topmost` | `Boolean` | `false` | Delegates to `OverlappedPresenter.IsAlwaysOnTop` and re-applies on `AppWindow.Changed` when returning to an overlapped presenter. |
| `ShowActivated` | `Boolean` | `true` | When `false` and the window is not yet visible, `Window.Activate()` shows the HWND without activation (`SW_SHOWNA` when maximized to preserve maximized state, otherwise `SW_SHOWNOACTIVATE`) and skips `SetActiveWindow`, avoiding foreground focus theft. Once visible, subsequent `Activate()` calls activate the window as usual. |
| `WindowStyle` | `WindowStyle` | `SingleBorderWindow` | Supports `None`, `SingleBorderWindow`, `ThreeDBorderWindow`, and `ToolWindow`. Invalid enum values return `E_INVALIDARG`. |

### `WindowStyle` details and differences from WPF

* **`None`**: Configures `OverlappedPresenter.SetBorderAndTitleBar(false, false)` rather than mutating `GWL_STYLE` directly so `OverlappedPresenter` remains the owner of border/caption chrome. The presenter's prior `HasBorder` and `HasTitleBar` settings are saved per presenter and restored when leaving `None` (or when swapping presenters while in `None`); `AppWindowTitleBar.ExtendsContentIntoTitleBar` is reset back to `false` only if it was `false` before entering `None` and the app has not enabled `Window.ExtendsContentIntoTitleBar`.
* **`SingleBorderWindow` / `ThreeDBorderWindow`**: Standard overlapped window chrome. Consistent with WPF on modern Windows DWM, `ThreeDBorderWindow` renders with standard overlapped chrome while preserving its exact enum value on round-trip.
* **`ToolWindow`**: Applies `WS_EX_TOOLWINDOW` on `GWL_EXSTYLE` with `SWP_FRAMECHANGED` and sets `OverlappedPresenter.IsMinimizable = false` and `IsMaximizable = false`, saving and restoring the prior presenter and `WS_EX_TOOLWINDOW` state when switching back to another style. Because Windows hides `WS_EX_TOOLWINDOW` HWNDs from the taskbar/Alt-Tab switcher at the OS level, `ShowInTaskbar` is re-asserted on `AppWindow` when leaving `ToolWindow`.