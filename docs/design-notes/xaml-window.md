# Xaml Window

## Table of Contents

- [Overview](#overview)
- [How Window works](#how-window-works)
- [What is AppWindow and how does it relate to Xaml Window?](#what-is-appwindow-and-how-does-it-relate-to-xaml-window)
- [Window positioning and startup location (experimental)](#window-positioning-and-startup-location-experimental)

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

## Window positioning and startup location (experimental)

Under `Feature_ExperimentalApi` (gated by `WindowImpl::AreNewWindowingApisEnabled()`), `Microsoft.UI.Xaml.Window` exposes:

- **`Left`** and **`Top`** (`Double`, in DIPs): Outer window top-left screen coordinates. Both support XAML markup (via private backing DPs routed through `CWindow::SetValue`) and code-behind before or after `Activate()`. Default to `NaN` before first activation; setting `NaN` clears any pending explicit position for that axis, while `+/-Infinity` throws `E_INVALIDARG`. Negative finite coordinates are allowed for multi-monitor setups. Setting `Left`/`Top` while minimized, maximized, or in a non-positioning presenter (`FullScreen`/`CompactOverlay`) updates the Win32 restore rect or defers until returning to an `OverlappedPresenter`, and post-close getters/setters round-trip cleanly.
- **`WindowStartupLocation`** (`Manual` = 0, `CenterScreen` = 1, `CenterOwner` = 2): Applied on first `Activate()` after pending `Width`/`Height` are realized, when `PlacementId` did not restore a saved placement and explicit `Left`/`Top` were not both set. `CenterOwner` centers on the Win32 `GW_OWNER` window rect (falling back to `CenterScreen` when unowned, hidden, or minimized) and clamps the resulting rect to the target monitor's work area so the title bar stays on-screen.