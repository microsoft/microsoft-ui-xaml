ScrollView and ScrollPresenter CanContentRenderOutsideBounds
===

# Background

`ScrollView` and its inner `ScrollPresenter` clip their content to the scrolling viewport. Content
that is translated, scaled, shadowed, or animated beyond the viewport is cut off at its edge.
[`ScrollViewer`](https://learn.microsoft.com/windows/windows-app-sdk/api/winrt/microsoft.ui.xaml.controls.scrollviewer.cancontentrenderoutsidebounds)
and
[`ScrollContentPresenter`](https://learn.microsoft.com/windows/windows-app-sdk/api/winrt/microsoft.ui.xaml.controls.scrollcontentpresenter.cancontentrenderoutsidebounds)
let apps turn this clip off with `CanContentRenderOutsideBounds`. This spec adds the same property
to `ScrollView` and `ScrollPresenter`. It addresses
[#12233](https://github.com/microsoft/microsoft-ui-xaml/issues/12233).

The comparison below shows default clipping on the left and
`CanContentRenderOutsideBounds="True"` on the right.

![Translated content clipped at the viewport on the left and rendering above it on the right](images/scrollview-cancontentrenderoutsidebounds.png)

_Spec note: [ScrollView.md](ScrollView.md) lists this property under "Clipping suppression" as a
future feature. After review, this spec will be merged into [ScrollView.md](ScrollView.md) and
[ScrollPresenter.md](ScrollPresenter.md)._

# Examples

## Let content render outside a ScrollView

```xml
<mux:ScrollView
    xmlns:mux="using:Microsoft.UI.Xaml.Controls"
    Width="240"
    Height="160"
    CanContentRenderOutsideBounds="True">
    <Canvas Width="240" Height="160">
        <Rectangle
            Canvas.Left="-24"
            Canvas.Top="40"
            Width="96"
            Height="80"
            Fill="CornflowerBlue" />
    </Canvas>
</mux:ScrollView>
```

## Set the property on an ItemsView

```xml
<mux:ItemsView
    xmlns:mux="using:Microsoft.UI.Xaml.Controls"
    mux:ScrollView.CanContentRenderOutsideBounds="True" />
```

# API Pages

## ScrollView.CanContentRenderOutsideBounds property

Gets or sets a value that indicates whether the content can render outside the bounds of the
`ScrollView` viewport. The default is `false`.

With the default template, `ScrollView` forwards the property to its inner `ScrollPresenter`,
which then removes its own viewport clip. Content outside the viewport—including content that has
been scrolled out of view—is no longer hidden by that clip and can draw over neighboring elements.
The removed clip also no longer excludes that content from hit testing.

The property removes the framework-owned viewport clip; it cannot select which overflowing visuals
remain visible. Use it only when the surrounding layout can tolerate all content that renders
outside the viewport.

Changing the property causes the inner `ScrollPresenter` to arrange again so it can update its
clip. It does not change the resulting layout size, extent, or viewport dimensions.

The property cannot override a clip on the content, an ancestor element, or another part of a
custom control template.

The property is also an attached property, with `GetCanContentRenderOutsideBounds` and
`SetCanContentRenderOutsideBounds` accessors. On a `ScrollView`, the instance and attached forms
get or set the same value. An `ItemsView` forwards its attached value to its internal
`ScrollView`, so it can be configured without re-templating.

_Spec note: `ScrollViewer` already exposes this property, in both instance and attached forms,
with the same name and default._

## ScrollPresenter.CanContentRenderOutsideBounds property

Gets or sets a value that indicates whether the content can render outside the bounds of the
`ScrollPresenter` viewport. The default is `false`.

By default, `ScrollPresenter` clips its content to a rectangle that matches the viewport, which is
the arranged area reported by `ViewportWidth` and `ViewportHeight`. When the value is `true`,
`ScrollPresenter` removes only that managed viewport clip. It does not disable clips supplied by
the app or by another element in the visual tree.

| `CanContentRenderOutsideBounds` | App-assigned `Clip` | Result |
| --- | --- | --- |
| `false` | None | `ScrollPresenter` applies a rectangular viewport clip. |
| `true` | None | `ScrollPresenter` does not apply its managed viewport clip. |
| Either value | A `RectangleGeometry` | The app-assigned rectangle remains in effect. |

A non-null `RectangleGeometry` assigned by the app to `UIElement.Clip` takes precedence for both
values of this property. `ScrollPresenter` does not replace, resize, or remove that rectangle.
Consequently, setting this property to `false` does not guarantee viewport clipping when the app
has assigned a different clip.

The viewport clip is exposed through the inherited `UIElement.Clip` property. After
`ScrollPresenter` is arranged and viewport clipping is in effect, `Clip` returns a viewport-sized
`RectangleGeometry` managed by `ScrollPresenter`.

Changing `CanContentRenderOutsideBounds` causes `ScrollPresenter` to arrange. The clip is added,
removed, or resized during that arrange pass.

When the clip is removed, content outside the viewport is no longer hidden by that clip and can
draw over neighboring elements. The removed clip also no longer excludes that content from hit
testing.

_Spec note: `ScrollContentPresenter` already exposes this property with the same name and
default._

# API Details

```cs (but really MIDL3)
unsealed runtimeclass Microsoft.UI.Xaml.Controls.ScrollView :
    Microsoft.UI.Xaml.Controls.Control
{
    // ...existing members...

    [contract(Microsoft.UI.Xaml.XamlContract, 12)]
    {
        // Default value: false.
        Boolean CanContentRenderOutsideBounds { get; set; };

        static Microsoft.UI.Xaml.DependencyProperty CanContentRenderOutsideBoundsProperty { get; };
        static Boolean GetCanContentRenderOutsideBounds(Microsoft.UI.Xaml.DependencyObject element);
        static void SetCanContentRenderOutsideBounds(Microsoft.UI.Xaml.DependencyObject element, Boolean canContentRenderOutsideBounds);
    }
}

[contentproperty("Content")]
unsealed runtimeclass Microsoft.UI.Xaml.Controls.Primitives.ScrollPresenter
    : Microsoft.UI.Xaml.FrameworkElement,
      Microsoft.UI.Xaml.Controls.IScrollAnchorProvider
{
    // ...existing members...

    [contract(Microsoft.UI.Xaml.XamlContract, 12)]
    {
        // Default value: false.
        Boolean CanContentRenderOutsideBounds { get; set; };

        static Microsoft.UI.Xaml.DependencyProperty CanContentRenderOutsideBoundsProperty { get; };
    }
}
```
