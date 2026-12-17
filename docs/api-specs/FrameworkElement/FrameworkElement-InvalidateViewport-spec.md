# FrameworkElement.InvalidateViewport

# Background

A custom scrolling surface can register an element as a scroll port by calling
[`UIElement.RegisterAsScrollPort`](https://learn.microsoft.com/windows/windows-app-sdk/api/winrt/microsoft.ui.xaml.uielement.registerasscrollport).
Elements inside the scroll port can listen for
[`FrameworkElement.EffectiveViewportChanged`](https://learn.microsoft.com/windows/windows-app-sdk/api/winrt/microsoft.ui.xaml.frameworkelement.effectiveviewportchanged)
to respond to changes in the portion of the content that is visible. For example,
`ItemsRepeater` uses effective viewport information to determine which items to realize.

When you move content without triggering a layout pass, such as by updating a composition
visual's offset, the effective viewport may not be re-evaluated automatically.
`FrameworkElement.InvalidateViewport()` already supports requesting this update, but its
protected accessibility requires you to derive from a framework element to call it.

This spec exposes `InvalidateViewport()` as a public instance method on `FrameworkElement`.
You can invalidate the viewport of an existing scroll port without subclassing it.
The new method has the same behavior as the existing protected method.

Related proposal: [#12052](https://github.com/microsoft/microsoft-ui-xaml/issues/12052).

# API Pages

## FrameworkElement.InvalidateViewport method

Invalidates the effective viewport of this element so that the viewport of its content can
be re-evaluated.

```cs
public void InvalidateViewport();
```

### Exceptions

| Condition | HRESULT |
|---|---|
| The element is connected to the XAML core but has not been registered as a scroll port. | `E_FAIL` |
| The method is called from a thread other than the element's owning UI thread. | `RPC_E_WRONG_THREAD` |

### Remarks

Call this method on a `FrameworkElement` that has been registered as a scroll port with
`UIElement.RegisterAsScrollPort`. Call it on the element's owning UI thread after moving
content in a way that does not otherwise cause the effective viewport to be updated.

The method marks the viewport for re-evaluation during a subsequent viewport pass. It does
not synchronously raise `EffectiveViewportChanged`, force a measure or arrange pass, or
change the scroll position. Listeners receive `EffectiveViewportChanged` when their
effective viewport changes. Repeated invalidations before a viewport pass can be coalesced.

# Examples

## Example: Invalidate a custom scroll port from code

Given a custom scroll port and its content, register the scroll port when setting up the
scrolling surface. After moving the content's composition visual, invalidate the viewport
so viewport-dependent content can be updated.

```cs
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Hosting;
using System.Numerics;

void InitializeScrollPort(FrameworkElement scrollPort)
{
    UIElement.RegisterAsScrollPort(scrollPort);
}

void UpdateScrollOffset(FrameworkElement scrollPort, UIElement content, float offset)
{
    var visual = ElementCompositionPreview.GetElementVisual(content);
    var position = visual.Offset;
    visual.Offset = new Vector3(position.X, -offset, position.Z);

    scrollPort.InvalidateViewport();
}
```

Here `content` is part of the custom scroll port's visual tree. The application is
responsible for managing its scroll offset and the scroll port's layout.

# API Details

```cs (but really MIDL3)
namespace Microsoft.UI.Xaml
{
    [contract(Microsoft.UI.Xaml.WinUIContract, 1)]
    [webhosthidden]
    unsealed runtimeclass FrameworkElement : Microsoft.UI.Xaml.UIElement
    {
        // ...existing members...

        [method_name("InvalidateViewport")]
        protected void InvalidateViewportProtected();

        [contract(Microsoft.UI.Xaml.WinUIContract, 12)]
        {
            /// Invalidates the effective viewport of this registered scroll port.
            [method_name("InvalidateViewportPublic")]
            void InvalidateViewport();
        }

        // ...other existing versioned members...
    }
}
```

# Appendix

## API versioning and compatibility

The public method is introduced on `IFrameworkElement2` in `WinUIContract` version 12
(`WinUIContract.Experimental` in the current XamlOM model). The existing public, protected,
override, factory, and feature-specific interfaces are retained. The new versioned interface
is not guarded by `Feature_ExperimentalApi` in the current implementation; final API
approval and release assignment are pending.

The existing protected ABI entry point remains `IFrameworkElementProtected::InvalidateViewport`.
The public ABI entry point is `IFrameworkElement2::InvalidateViewportPublic`. Both use the
existing viewport invalidation implementation, including scroll-port validation and shutdown
handling.

To avoid a same-signature conflict in C#/WinRT, the protected member's projected name changes
to `InvalidateViewportProtected`. Its ABI name, signature, and slot are intended to remain
unchanged. Existing binary callers can continue using the protected ABI if the product
retains its original IID and interface layout. Source callers that explicitly consume the
protected projected member may need to use the new alias when recompiling. A derived class
calling `InvalidateViewport()` against the new projection instead uses the new public API.
Thus this design does not preserve the old protected source surface in its entirety.

## Alternative designs

* Changing the existing protected method directly to public removes the shipped protected
  interface and adds a member to the existing public interface, risking ABI compatibility.
* Keeping both projected names identical on separate interfaces produced a C#/WinRT projection
  compilation failure in the focused experiment.
* A static `UIElement.InvalidateViewport(UIElement element)` method, as proposed in
  [#12250](https://github.com/microsoft/microsoft-ui-xaml/pull/12250), would preserve the original
  protected projection name. This spec evaluates the public instance-method alternative.

## Validation

A [focused generation and projection check](https://github.com/hoshiizumiya/microsoft-ui-xaml/actions/runs/38526509159)
passed for the protected-alias design, including MIDL interface GUID and vtable comparisons
for the probe and public-call compilation in C++/WinRT, C++/CX, and C#/WinRT 2.1.1.
The native integration test covers both the original protected and new public entry points
for registered and unregistered scroll ports.

Full product compilation, native integration test execution, and testing an unrecompiled
caller against the updated product remain outstanding. The focused probe does not establish
full product ABI or source compatibility.
