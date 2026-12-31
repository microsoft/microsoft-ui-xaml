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

## Experimental modal dialog support (`Owner`, `DialogResult`, `ShowDialogAsync`)

`Microsoft.UI.Xaml.Window` exposes experimental (`Feature_ExperimentalApi`, gated behind `WindowImpl::AreNewWindowingApisEnabled()`) modal dialog APIs on desktop:

- **`Window.Owner`**: Gets or sets the owning `Window` (stored as a weak reference to avoid cycles) and updates the native Win32 owner relationship via `GWLP_HWNDPARENT` (verifying `SetLastError(0)` + `SetWindowLongPtrW` success before committing). Rejects self-ownership or circular ownership chains (`E_INVALIDARG`), cross-thread owners (`E_INVALIDARG`), closed/uncreated owners (`E_INVALID_OPERATION`), and changing `Owner` while the window is shown modally (`E_INVALID_OPERATION`). Closing an owner window raises the owner's `Closed` event first; if the owner vetoes close (`Handled = true`), all owned windows remain untouched. Once the owner commits to closing, it closes windows owned through experimental ownership (`Window.Owner` or transient modal owner; interop `GW_OWNER` windows are unaffected), skipping already-closing owned windows; if an owned window vetoes its own close, it is detached from the closing owner (`GWLP_HWNDPARENT = 0`, `Owner = null`, and modal state ended if modal) so the owner shuts down cleanly while the vetoing window stays alive and properly registered. Unexpected native `WM_DESTROY` detaches `GWLP_USERDATA`, releases `m_hwnd` without re-entrant `DestroyWindow`, and finishes unregistering from `DXamlCore` so no stale window-map entry blocks `OnLastWindowClose`.
- **`Window.DialogResult`**: Nullable `Boolean` (`IReference<Boolean>`), defaulting to `null`. Setting `DialogResult` while shown modally initiates closing the dialog (`CloseImpl()`). Setting it when not shown modally returns `E_INVALID_OPERATION`. Reading `DialogResult` remains valid after `ShowDialogAsync()` completes. If close is canceled or fails to complete, the `wil::scope_exit` guard in `CloseImpl()` resets `DialogResult` to `null` and keeps the modal dialog open. Closing or hiding without setting `DialogResult` coerces it to `false`.
- **`Window.ShowDialogAsync()`**: Returns `Windows.Foundation.IAsyncOperation<Windows.Foundation.IReference<Boolean>>` without running a nested Win32 message loop (matching `ContentDialog.ShowAsync()` and avoiding re-entrancy / `Loaded` / `Rendering` guard issues). It pegs and retains a strong reference to the `Window`, sets `OverlappedPresenter.IsModal = true` when owned, tracks per-HWND modal disable counts so shared owners and nested modal dialogs (`MainWindow -> DialogA -> DialogB`) remain disabled until their last modal dialog exits, releases both XAML pointer captures (`PointerInputProcessor::ReleaseAllPointerCaptures`) and Win32 mouse capture before showing so the first click inside the dialog works, restores `IsModal` (while the HWND is still valid) and re-enables the owner (when its disable count reaches 0) before `DestroyWindow`, and completes the `IAsyncOperation` after `Shutdown()` has removed the dialog from `DXamlCore`. Calling `Cancel()` on the returned `IAsyncOperation` (from any thread) marshals onto the window's `DispatcherQueue`; if `CloseImpl()` is already active, `Cancel()` returns early so the active `CloseImpl()` owns post-`Shutdown()` completion (or modal cleanup if vetoed); otherwise it attempts `Close()`, and if `Close()` is vetoed, still ends modal state and unblocks the owner so the dialog is never stuck modal. Hiding an open dialog (e.g., `AppWindow.Hide()`) ends modal state and completes `ShowDialogAsync()` cleanly. Calling `ShowDialogAsync()` on an already-visible, already-modal, closing, or closed window returns `E_INVALID_OPERATION`.
