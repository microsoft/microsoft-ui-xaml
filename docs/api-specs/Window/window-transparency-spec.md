Window.HasTransparentBackground
===

- [1. Background](#1-background)
- [2. Conceptual page](#2-conceptual-page)
  - [2.1. High contrast and readability](#21-high-contrast-and-readability)
- [3. Examples](#3-examples)
- [4. API page](#4-api-page)
- [5. API details](#5-api-details)
- [Appendix](#appendix)
  - [Why a window property and not a SystemBackdrop](#why-a-window-property-and-not-a-systembackdrop)
  - [Name](#name)
  - [Comparison with WPF](#comparison-with-wpf)
  - [Known limitations](#known-limitations)

# 1. Background

_(This section will not be part of public docs)_

WPF apps can make a window transparent with `AllowsTransparency`, for example to show only a card or an irregular shape on the
desktop. A WinUI `Window` always paints an opaque background, and apps ask for the same ability
([#1247](https://github.com/microsoft/microsoft-ui-xaml/issues/1247)).

This spec adds one experimental property, `Window.HasTransparentBackground`. These points are open to API review:

| Point | Position |
| --- | --- |
| A property on `Window`, not a `SystemBackdrop` type | [This is the position of the change](#why-a-window-property-and-not-a-systembackdrop) |
| The name `HasTransparentBackground` | [Proposed](#name) |
| No automatic opaque fallback in high contrast | [Proposed](#21-high-contrast-and-readability) |

The [design note](../../design-notes/xaml-window.md#transparent-windows) describes the implementation.

# 2. Conceptual page

Set `Window.HasTransparentBackground` to let whatever is behind the window show through wherever your content is transparent.
Partly transparent content is blended with what's behind it. You can set the property in markup or in code, and change it at
any time.

- **Frame:** the property doesn't remove the title bar or border. Use `OverlappedPresenter.SetBorderAndTitleBar` for that. A
  transparent window without a border draws no frame, shadow or rounded corners, so only your content is visible.
- **SystemBackdrop:** if both properties are set, the backdrop is drawn and covers the desktop. A window without a border then
  draws its frame and shadow as usual. It doesn't matter which property is set first. Removing the backdrop makes the window
  transparent again.
- **Input:** transparent areas still belong to your window. Clicks don't go through to what's behind it.

## 2.1. High contrast and readability

Text without a solid background can end up on top of anything. Put a solid theme brush, such as
`SolidBackgroundFillColorBaseBrush`, behind text that people have to read.

The window stays transparent in high contrast, and your app decides whether it should. The
[second example](#3-examples) switches to an opaque window.

# 3. Examples

Show only the app's content:

```xml
<Window ... HasTransparentBackground="True">
    <Border Width="300" Height="200" CornerRadius="8"
            Background="{ThemeResource SolidBackgroundFillColorBaseBrush}">
        <TextBlock Text="Hello" HorizontalAlignment="Center" VerticalAlignment="Center"/>
    </Border>
</Window>
```

```cs
((OverlappedPresenter)AppWindow.Presenter).SetBorderAndTitleBar(false, false);
```

Use an opaque window while high contrast is on:

```cs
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

# 4. API page

## Window.HasTransparentBackground property

Gets or sets whether what's behind the window shows through where the window's content is transparent.

`Boolean`. The default is `false`.

After the window has closed, the property keeps its value. You can still read and set it, like `Width` and `Height`. Using it
on a thread other than the window's fails.

# 5. API details

```c#
namespace Microsoft.UI.Xaml
{
    unsealed runtimeclass Window
    {
        [feature(Feature_ExperimentalApi)]
        {
            Boolean HasTransparentBackground;
        }
    }
}
```

# Appendix

## Why a window property and not a SystemBackdrop

The alternative is a new `SystemBackdrop` type, such as `TransparentBackdrop`, set through `Window.SystemBackdrop`.

For a property:
- It matches WPF, where `AllowsTransparency` is a property of the window.
- It changes the window itself: alpha blending for the whole window, and the frame when there is no border. A backdrop is a
  material drawn behind the content.
- `FlyoutBase`, `Popup` and `DesktopWindowXamlSource` have a `SystemBackdrop` too. A transparent backdrop would need a defined
  meaning for each of them.

For a backdrop type:
- It's feasible. WinUI would have to recognize the type and change the window in the same way.
- It adds no property to `Window`.
- A window has one backdrop, so it couldn't be combined with Mica by mistake. With a property, this spec has to define what
  happens when both are set.

## Name

`HasTransparentBackground` is already the name of the internal setting for the same concept, on `CXamlIslandRoot`.

[#11137](https://github.com/microsoft/microsoft-ui-xaml/pull/11137), an open community proposal, uses `IsBackgroundTransparent`
for a property on `DesktopWindowXamlSource`, with a default of `true`. It covers a XAML island inside another window, not the
window itself. API review should align the two names if both are added.

## Comparison with WPF

| | WPF `AllowsTransparency` | `HasTransparentBackground` |
| --- | --- | --- |
| Frame | Requires `WindowStyle.None` | Works with or without a border and title bar |
| Changing it | Not while the window's HWND exists | At any time |
| After the window closes | Can be read and set | Can be read and set |
| Clicks on fully transparent areas | Go to what's behind | Stay with the window |
| With a system backdrop | The backdrop isn't applied | The backdrop is drawn |
| High contrast | No fallback. The Fluent window style sets a solid `Background`, which an app can override. | No fallback. The app decides. |

## Known limitations

- On Windows 11 23H2, content can jump by a few pixels for a moment when the property changes on a visible window without a
  border.
- On Windows 10, a window with a border and `ExtendsContentIntoTitleBar` has no line along its top edge while it's inactive.
- `WebView2` doesn't show what's behind the window. It uses its `DefaultBackgroundColor`, but where that color and the page are
  transparent, the control's own theme background shows.
- Not tested: real blur on a machine with a GPU, mixed display scaling, and more than one monitor.
