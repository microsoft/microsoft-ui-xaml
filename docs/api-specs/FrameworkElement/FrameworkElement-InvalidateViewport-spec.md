# FrameworkElement.InvalidateViewport

# Background

XAML calculates the effective viewport of elements during layout and reports changes through
[`FrameworkElement.EffectiveViewportChanged`](https://learn.microsoft.com/windows/windows-app-sdk/api/winrt/microsoft.ui.xaml.frameworkelement.effectiveviewportchanged).
Controls such as `ItemsRepeater` use this information to determine which items to realize.

Custom scrolling surfaces can register an element as a scroll port by calling
[`UIElement.RegisterAsScrollPort`](https://learn.microsoft.com/windows/windows-app-sdk/api/winrt/microsoft.ui.xaml.uielement.registerasscrollport).
When content moves without a layout pass, for example through an `InteractionTracker` driving
a composition animation, the effective viewport may remain out of date.

Today [`FrameworkElement.InvalidateViewport()`](https://learn.microsoft.com/windows/windows-app-sdk/api/winrt/microsoft.ui.xaml.frameworkelement.invalidateviewport)
is a protected method. A custom control can call it from a derived class, but application
code and reusable behaviors cannot call it directly on an existing scroll port.

This spec exposes `InvalidateViewport()` as a public instance method on `FrameworkElement`,
reusing the existing viewport invalidation mechanism. It follows the precedent of
`InvalidateMeasure()` and `InvalidateArrange()`, which operate on the element whose layout
state needs to be invalidated.

# API Pages

## FrameworkElement.InvalidateViewport method

Invalidates the viewport of this element so that the effective viewports of affected
descendants are recalculated.

```cs
public void InvalidateViewport()
```

### Exceptions

| Exception | Condition |
|---|---|
| `COMException` (`E_FAIL`) | The element is connected to the XAML core but has not been registered as a scroll port. |
| `COMException` (`RPC_E_WRONG_THREAD`) | The calling thread does not own the element. |

### Remarks

Call this method on an element that has been registered as a scroll port with
`UIElement.RegisterAsScrollPort`, after moving content in a way that does not otherwise
trigger effective viewport recalculation. Call it on the element's owning UI thread.

The method marks the viewport as dirty for subsequent viewport processing. It does not
perform layout synchronously or change the scroll position. Multiple calls while the
viewport is dirty are coalesced. `EffectiveViewportChanged` is raised only for elements
whose effective viewport values have changed.

You do not need to call this method for scrolling performed by `ScrollViewer`, `ScrollView`,
or `ScrollPresenter`, which already handle viewport invalidation.

# Examples

## Example: Invalidating a custom scroll port

Register a `Grid` as a scroll port when setting up a custom scrolling surface. After
moving its content using a render transform, request effective viewport recalculation:

```cs
UIElement.RegisterAsScrollPort(scrollPort);

var transform = new TranslateTransform();
content.RenderTransform = transform;

// ...later, when the custom scroll offset changes:
transform.Y = -verticalOffset;
scrollPort.InvalidateViewport();
```

Here `scrollPort` is the `Grid` containing the scrolling content, and `verticalOffset`
is the offset managed by the custom scrolling surface.

## Example: Invalidating the viewport when an InteractionTracker changes

When an expression animation moves content in response to an `InteractionTracker`,
invalidate the registered scroll port from the tracker's `ValuesChanged` callback:

```cs
// IInteractionTrackerOwner.ValuesChanged
public void ValuesChanged(InteractionTracker sender, InteractionTrackerValuesChangedArgs args)
{
    scrollPort.InvalidateViewport();
}
```

# API Details

```cs (but really MIDL3)
namespace Microsoft.UI.Xaml
{
    [webhosthidden]
    unsealed runtimeclass FrameworkElement : Microsoft.UI.Xaml.UIElement
    {
        // ...existing members...

        [method_name("InvalidateViewport")]
        protected void InvalidateViewportProtected();

        [contract(Microsoft.UI.Xaml.WinUIContract, 12)]
        {
            /// Invalidates the viewport of this registered scroll port.
            [method_name("InvalidateViewportPublic")]
            void InvalidateViewport();
        }
    }
}
```

# Appendix

## Relationship to the existing protected method

The public method reuses `FrameworkElement::InvalidateViewportImpl()`, including its
scroll-port validation and shutdown handling.

The new public method is introduced on `IFrameworkElement2` to preserve the existing
`IFrameworkElement` and `IFrameworkElementProtected` ABI interfaces. The protected member
retains its original ABI method name and signature but is projected as
`InvalidateViewportProtected()` to avoid a naming conflict with the new public method.
This is expressed using the existing `DXamlName` and `DXamlOverloadName` annotations.

Existing binary callers retain their original protected entry point. Derived controls
that are recompiled against the new projection can call the public `InvalidateViewport()`
method or explicitly use the protected alias.

## Behavior summary

| Aspect | Behavior |
|---|---|
| Target element | A `FrameworkElement` registered as a scroll port. |
| Timing | Deferred until subsequent viewport processing. |
| Repeated calls | Coalesced while the viewport is dirty. |
| Notifications | `EffectiveViewportChanged` is raised when an element's effective viewport changes. |
| Threading | Must be called on the target element's owning UI thread. |
| Unregistered scroll port | Throws `E_FAIL` when the element is connected to the XAML core. |
| Shutdown | No operation if the element has already been disconnected from the XAML core. |
