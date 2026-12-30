# Xaml Window

## Table of Contents

- [Overview](#overview)
- [How Window works](#how-window-works)
- [What is AppWindow and how does it relate to Xaml Window?](#what-is-appwindow-and-how-does-it-relate-to-xaml-window)
- [Window.TaskbarItemInfo](#windowtaskbariteminfo)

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

## Window.TaskbarItemInfo

`Window.TaskbarItemInfo` (gated behind `Feature_ExperimentalApi`) provides WPF parity for Windows taskbar integration via `ITaskbarList3`: progress state/value, overlay icon, thumbnail tooltip, thumbnail clip margin, and up to 7 thumbnail toolbar buttons (`ThumbButtonInfo`).

### Architecture & lifecycle
- **Zero-overhead fast path**: `DesktopWindowImpl` allocates taskbar state (`TaskbarItemState`) lazily on the first non-null `TaskbarItemInfo`. Windows that never set `TaskbarItemInfo` do not instantiate `CLSID_TaskbarList`, call `ChangeWindowMessageFilterEx`, or register `TaskbarButtonCreated`.
- **Reference tracking**: `Window` holds the owning reference to `TaskbarItemInfo` via `TrackerPtr<TaskbarItemInfo>` so GC cycles through `Command` or `Click` handlers capturing a never-activated `Window` are broken.
- **XAML markup**: `Window.TaskbarItemInfo` has a private backing DP routed in `CWindow::SetValue`, supporting `<Window.TaskbarItemInfo><TaskbarItemInfo ...><TaskbarItemInfo.ThumbButtonInfos><ThumbButtonInfo .../></TaskbarItemInfo.ThumbButtonInfos></TaskbarItemInfo></Window.TaskbarItemInfo>`.
- **Message handling**: When active, `DesktopWindowImpl` allows `WM_TASKBARBUTTONCREATED` and `WM_COMMAND` via `ChangeWindowMessageFilterEx` (for elevated processes), re-registers thumb buttons and re-applies all taskbar state on `WM_TASKBARBUTTONCREATED` (Explorer restart resilience), updates thumbnail clip margins on `WM_SIZE`, re-scales icons and clip margins on `WM_DPICHANGED`, and dispatches `WM_COMMAND` (`HIWORD(wParam) == THBN_CLICKED`) to `ThumbButtonInfo.Click` and `Command.Execute(CommandParameter)`, forwarding app callback failures to `ErrorHelper::ReportUnhandledError`. `ThumbButtonInfo.Description` is preserved intact on the DP (so OneWay `{Binding}` is not broken) and truncated to 259 characters + NUL when marshaling into `THUMBBUTTON::szTip`; `ThumbButtonInfo.IsEnabled` reflects `Command.CanExecute` non-destructively without writing a local value (preserving `{Binding}` and explicit `IsEnabled = false`).
- **Icon conversion & caching**: `Overlay` and `ThumbButtonInfo.ImageSource` convert `WriteableBitmap` (in-memory `PixelBuffer`) and `BitmapImage` (`file://` including UNC and Unicode+percent-encoded paths, `ms-appx://` via MRT `IPALResourceManager`, and `ms-appdata://` with host or leading-segment folder) via WIC (`WicService`) into DPI-sized `HICON` handles and deterministically call `DestroyIcon` immediately after the `ITaskbarList3` call. Per-slot thumb button icon caching skips reconversion when only tooltip or flags change.
- **Cleanup & UWP**: Swapping or clearing `Window.TaskbarItemInfo` detaches listeners and resets taskbar state. `DesktopWindowImpl::Shutdown` detaches listeners and releases `ITaskbarList3`. Post-`Close()` access fails with `E_INVALID_OPERATION` via `CheckIsWindowClosed()`. `UWPWindowImpl` returns `E_NOTIMPL` (`ERROR_API_NOT_IMPLEMENTED_UWP`).

### Intentional differences from WPF
- **`ThumbButtonInfos` collection type**: Exposed as `IObservableVector<ThumbButtonInfo>` (WinRT idiomatic, lazily initialized to an `ObservableTrackerCollection`) rather than a separate `FreezableCollection<ThumbButtonInfo>` subclass.
- **`ThumbButtonInfo.Click` delegate**: Uses `TypedEventHandler<ThumbButtonInfo, Object>` rather than untyped `EventHandler`.
- **No `Freezable` / `CommandTarget`**: WinUI 3 has no `Freezable` or `RoutedCommand`/`IInputElement.CommandTarget`, so `TaskbarItemInfo` and `ThumbButtonInfo` inherit directly from `DependencyObject` and support `ICommand` + `CommandParameter` with weak `CanExecuteChanged` subscriptions.
- **`Visibility`**: WinUI 3's `Visibility` enum has `Visible` and `Collapsed` (no `Hidden`), mapping `Collapsed` to `THBF_HIDDEN`.