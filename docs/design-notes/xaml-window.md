# Xaml Window

## Table of Contents

- [Overview](#overview)
- [How Window works](#how-window-works)
- [What is AppWindow and how does it relate to Xaml Window?](#what-is-appwindow-and-how-does-it-relate-to-xaml-window)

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

## Experimental modal dialog support (`Owner`, `DialogResult`, `ShowDialog`)

`Microsoft.UI.Xaml.Window` exposes experimental (`Feature_ExperimentalApi`, gated behind `WindowImpl::AreNewWindowingApisEnabled()`) WPF-parity modal dialog APIs on desktop:

- **`Window.Owner`**: Gets or sets the owning `Window` (stored as a weak reference to avoid cycles) and updates the native Win32 owner relationship via `GWLP_HWNDPARENT`. Rejects self-ownership or circular ownership chains (`E_INVALIDARG`), closed/uncreated owners (`E_INVALID_OPERATION`), and changing `Owner` while the window is shown modally (`E_INVALID_OPERATION`).
- **`Window.DialogResult`**: Nullable `Boolean` (`IReference<Boolean>`), defaulting to `null`. Setting `DialogResult` while shown modally initiates closing the dialog (`CloseImpl()`). Setting it when not shown modally returns `E_INVALID_OPERATION`. Reading `DialogResult` remains valid after `ShowDialog()` closes the dialog. If close is canceled (e.g. `Window.Closed` handler sets `args.Handled = true`), `DialogResult` resets to `null` and the modal loop continues. Closing without setting `DialogResult` coerces it to `false` (matching WPF).
- **`Window.ShowDialog()`**: Shows the window modally and runs a nested Win32 message loop (`GetMessageW` / `ContentPreTranslateMessage` / `TranslateMessage` / `DispatchMessageW`, re-posting `WM_QUIT` if encountered). Before showing, it enumerates and disables enabled top-level windows on the current thread (plus an explicit hidden owner if set) and tracks only the handles it disabled so nested modal dialogs (`MainWindow -> DialogA -> DialogB`) do not prematurely re-enable outer owners. Disabled windows are re-enabled via RAII before `DestroyWindow` so Windows cleanly restores activation to the owner window. Calling `ShowDialog()` on an already-visible, already-modal, closing, or closed window returns `E_INVALID_OPERATION`.
