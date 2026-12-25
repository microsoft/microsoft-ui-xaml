UIElement.InvalidateViewport
===

# Background

The framework recalculates effective viewports during layout and reports changes through
[`FrameworkElement.EffectiveViewportChanged`](https://learn.microsoft.com/windows/windows-app-sdk/api/winrt/microsoft.ui.xaml.frameworkelement.effectiveviewportchanged).
A custom scrolling element that moves its
content without a layout pass, for example through an `InteractionTracker` driving `Translation`
or through a `RenderTransform`, leaves the elements inside it with a stale effective viewport. A
virtualizing `ItemsRepeater` inside such an element can show blank space.

`ScrollPresenter` avoids this by calling the protected
[`FrameworkElement.InvalidateViewport()`](https://learn.microsoft.com/windows/windows-app-sdk/api/winrt/microsoft.ui.xaml.frameworkelement.invalidateviewport)
method. Unrelated classes cannot call this protected method directly.
Code that registers an existing element, such as a `Grid`, with
[`UIElement.RegisterAsScrollPort`](https://learn.microsoft.com/windows/windows-app-sdk/api/winrt/microsoft.ui.xaml.uielement.registerasscrollport)
can't call it.

This spec adds a static `UIElement.InvalidateViewport(UIElement)` method, alongside
`UIElement.RegisterAsScrollPort(UIElement)`. It addresses
[#12052](https://github.com/microsoft/microsoft-ui-xaml/issues/12052).

# API Pages

## UIElement.InvalidateViewport method

Invalidates the viewport of an element registered as a scroll port, so that the effective
viewports of the elements inside it are recalculated.

```cs
public static void InvalidateViewport(UIElement element)
```

### Parameters

`element` — The element to invalidate. It must have been registered with `RegisterAsScrollPort`.

### Exceptions

| Exception | Condition |
|---|---|
| `ArgumentException` | `element` is `null`. |
| `COMException` (`E_FAIL`) | `element` hasn't been registered with `RegisterAsScrollPort`. |
| `COMException` (`RPC_E_WRONG_THREAD`) | The calling thread does not own `element`. |

### Remarks

Call this method on the UI thread that owns `element`.

Call this method after content inside a scroll port moves without a layout pass. You don't need
to call it for `ScrollViewer`, `ScrollView`, or `ScrollPresenter`.

The recalculation happens during the next layout pass. Multiple calls before that pass result in
one recalculation. `EffectiveViewportChanged` is raised only for elements whose values changed.

_Spec note: The existing
[FrameworkElement.InvalidateViewport()](https://learn.microsoft.com/en-us/windows/windows-app-sdk/api/winrt/microsoft.ui.xaml.frameworkelement.invalidateviewport?view=windows-app-sdk-2.0)
method is protected and cannot be called directly from unrelated classes. The new static method
makes the same operation available to those callers._

# Example

A `Grid` hosts content that an `InteractionTracker` moves through an expression animation on
`Translation`. The app invalidates the scroll port whenever the tracker's position changes.

```cs
UIElement.RegisterAsScrollPort(scrollPort);

// IInteractionTrackerOwner
public void ValuesChanged(InteractionTracker sender, InteractionTrackerValuesChangedArgs args)
{
    UIElement.InvalidateViewport(scrollPort);
}
```

# API Details

```cs (but really MIDL3)
namespace Microsoft.UI.Xaml
{
    [webhosthidden]
    unsealed runtimeclass UIElement : Microsoft.UI.Xaml.DependencyObject
    {
        // ...existing members...

        [contract(Microsoft.UI.Xaml.WinUIContract, 12)]
        static void InvalidateViewport(Microsoft.UI.Xaml.UIElement element);
    }
}
```

# Appendix

## Why not make the protected method public

Protected members are on a separate interface, `IFrameworkElementProtected`. Making the method
public removes that interface and gives `IFrameworkElement` a new IID. An already-built app that
was run against a runtime with that change failed to call `InvalidateViewport()` and other
`FrameworkElement` members such as `Width`.

Adding a public `InvalidateViewport()` next to the protected one would put two members with the
same name and signature on `FrameworkElement`. A static method on `UIElement` is additive and
matches `RegisterAsScrollPort`.
