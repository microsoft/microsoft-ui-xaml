# Xaml Window

## Table of Contents

- [Overview](#overview)
- [How Window works](#how-window-works)
- [What is AppWindow and how does it relate to Xaml Window?](#what-is-appwindow-and-how-does-it-relate-to-xaml-window)
- [Transparent windows](#transparent-windows)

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

## Transparent windows

`Window.HasTransparentBackground` (experimental) lets whatever is behind the window show through wherever the app's content
is transparent, with per-pixel alpha. It can be set in markup, before `Activate`, or changed while the window is showing. Like
the sizing and placement properties, it keeps its value after the window closes.

``` cs
// App code: only the content is visible. There is no title bar, border or shadow.
window.HasTransparentBackground = true;
((OverlappedPresenter)window.AppWindow.Presenter).SetBorderAndTitleBar(false, false);
```

What to expect:
* The property doesn't change the window's styles, size, presenter or `ExtendsContentIntoTitleBar`.
* A window that keeps its border and title bar still draws them. Only the client area becomes transparent.
* A window without a border draws no frame at all while it is transparent. The sizing frame is invisible, but it's still
  there: the window can be resized from its edges if `OverlappedPresenter.IsResizable` is true. The rounded corners that
  Windows 11 gives windows are part of the frame, so they go too. Use rounded content instead.
* A borderless transparent window has no system border and nothing that shows it's the active window, including in high
  contrast, so the app has to draw its own.
* High contrast doesn't make the window opaque. See [High contrast](#high-contrast).
* An app that puts the title bar back with `SetBorderAndTitleBar(true, true)` must also set
  `AppWindow.TitleBar.ExtendsContentIntoTitleBar` to false. The presenter sets it to true when it removes the title bar, and
  doesn't set it back. This happens with or without transparency.
* With a border, the caption buttons can keep an opaque background. The app controls it through `AppWindow.TitleBar`.
* `SystemBackdrop` still draws when it's set, so it covers the desktop. A borderless window then draws its frame and shadow as
  usual, and hides them again when the backdrop is removed. Neither property changes the value of the other, and it doesn't
  matter which one is set first.
* Transparent pixels still receive pointer input. Clicks don't go through to the window behind.

### High contrast

The window stays transparent in high contrast, and the app decides what to do. Text without a solid background can end up on
top of anything, so put a solid theme brush such as `SolidBackgroundFillColorBaseBrush` behind it, in every theme. An app can
also make the whole window opaque while high contrast is on:

``` cs
public MainWindow()
{
    InitializeComponent();
    _themeSettings = ThemeSettings.CreateForWindowId(AppWindow.Id); // Microsoft.UI.System
    _themeSettings.Changed += OnThemeSettingsChanged;
    Closed += OnClosed;
    UpdateTransparency();
}

private void OnThemeSettingsChanged(ThemeSettings sender, object args) => UpdateTransparency();

// Without this, the handler can keep the closed window in memory.
private void OnClosed(object sender, WindowEventArgs args) => _themeSettings.Changed -= OnThemeSettingsChanged;

private void UpdateTransparency() => HasTransparentBackground = !_themeSettings.HighContrast;
```

WPF's `AllowsTransparency` has no fallback either. WPF's Fluent window style does set a solid `Background` in high contrast,
which an app can override.

### How it works

Three layers have to be transparent for this to work (see DesktopWindowImpl.cpp):

| Layer | What we do |
| --- | --- |
| The Xaml island's solid background | `CXamlIslandRoot::SetHasTransparentBackground` |
| The top-level HWND's GDI surface, which holds the `WM_ERASEBKGND` fill | Fill it with black. GDI writes black with an alpha of 0. |
| DWM, which ignores the GDI surface's alpha by default | `DwmEnableBlurBehindWindow`, with a region outside the window so that nothing is blurred |

Without a border, the frame also has to go. We turn off DWM's frame rendering with `DWMWA_NCRENDERING_POLICY` and fill the
non-client area with an alpha of 0 in `WM_NCPAINT`. On Windows 11 23H2, DWM doesn't reposition child windows when that policy
changes on a visible window, so the content would be off by the size of the frame. We send each child window a frame change
(`SWP_FRAMECHANGED`) to correct that.

WinUI owns the window's `DwmEnableBlurBehindWindow` setting once the property has been turned on. Turning it off disables
blur-behind, and DWM can't report what was set before. An app that needs its own setting has to set it again at that point.

WinUI owns `DWMWA_NCRENDERING_POLICY` while a borderless window is transparent and has no backdrop:
* If the app turned DWM's frame rendering off beforehand, WinUI leaves the policy alone, and it's still off afterwards.
* Otherwise WinUI turns it off, and sets it back to `DWMNCRP_USEWINDOWSTYLE` when the window becomes opaque, or gets a border or
  a backdrop. DWM can't report which policy was set before. An app that needs a specific one should set it again at that point.
* An app shouldn't change the policy while the window is transparent. If it turns rendering off, WinUI can't tell, and still
  goes back to `DWMNCRP_USEWINDOWSTYLE` later.

Known limitation: on Windows 10, a transparent window with a border and `Window.ExtendsContentIntoTitleBar` has no line along
its top edge while it's inactive. CWindowChrome extends the DWM frame there to restore the missing top border, normally by the
height of the caption, because DWM only colors the line correctly for an inactive window if the margin is more than one pixel.
DWM fills the rest of that margin with an opaque color, which a transparent window doesn't cover, so it uses one pixel instead
(see `CWindowChrome::UpdateDwmFrameMargins`).

The GDI surface keeps its last fill, so changing the property has to repaint the whole window. `WS_EX_NOREDIRECTIONBITMAP`
would remove the GDI surface instead, but it only works at `CreateWindowEx`. The HWND already exists by the time an app can set
a property on the Window.
