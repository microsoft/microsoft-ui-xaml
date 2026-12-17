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

## API versioning and ABI compatibility

The public instance method is introduced through `IFrameworkElement2` in `WinUIContract`
version 12 (`WinUIContract.Experimental` in XamlOM). The existing public, protected,
override, factory, and feature-specific interfaces are retained. The current implementation
uses a separate class version rather than the `Feature_ExperimentalApi` feature gate.

| Interface | ABI member | Projected member |
|---|---|---|
| `IFrameworkElement` | Existing members unchanged | Existing public members |
| `IFrameworkElementProtected` | `InvalidateViewport()` | `InvalidateViewportProtected()` |
| `IFrameworkElement2` | `InvalidateViewportPublic()` | `InvalidateViewport()` |

The existing `DXamlName` and `DXamlOverloadName` annotations distinguish ABI names from
projected names. No changes to the XamlOM generator or T4 templates are required.

Both ABI entry points share the existing implementation:

```text
IFrameworkElementProtected::InvalidateViewport()
    -> FrameworkElement::InvalidateViewportImpl()

IFrameworkElement2::InvalidateViewportPublic()
    -> FrameworkElement::InvalidateViewportPublicImpl()
    -> FrameworkElement::InvalidateViewportImpl()
```

The new implementation is only a forwarding call. Existing scroll-port validation,
shutdown handling, and viewport invalidation behavior are reused.

The protected projection alias resolves the same-signature collision while retaining the
original protected ABI name and slot. Code that explicitly consumes the old protected
projected member may need to use `InvalidateViewportProtected()` when recompiling.
An ordinary derived-class call to `InvalidateViewport()` binds to the new public member
when built against the updated projection. Consequently, the projected source surface is
not entirely unchanged even though the design preserves the old binary entry point.

## Alternative designs

Directly promoting the original protected member to public, as in the initial implementation
of [#12056](https://github.com/microsoft/microsoft-ui-xaml/pull/12056), removes the shipped
protected interface and changes the existing public interface. Introducing a separate
versioned interface addresses that ABI problem without changing the public API shape.

An earlier version of the separate-interface design kept both projected methods named
`InvalidateViewport()`. MIDL emitted MIDL4066 and qualified the new runtimeclass member
with its interface name. C++/WinRT and C++/CX public calls compiled, but C#/WinRT 2.1.1
generated an explicit interface implementation that failed with CS0540.
The [earlier CI run](https://github.com/hoshiizumiya/microsoft-ui-xaml/actions/runs/38526140079)
records this failure. Renaming only the protected projection resolves that conflict.

A static `UIElement.InvalidateViewport(UIElement element)`, proposed in
[#12250](https://github.com/microsoft/microsoft-ui-xaml/pull/12250) and
[#13188](https://github.com/microsoft/microsoft-ui-xaml/pull/13188), avoids the protected
projection rename and pairs with `RegisterAsScrollPort`. The instance method instead
retains the API shape proposed in #12052 and follows the instance-based invalidation
pattern of `UIElement.InvalidateMeasure()` and `UIElement.InvalidateArrange()`.

## Validation

The final protected-alias implementation **passed CI** on October 14, 2026:
[run 38526509159](https://github.com/hoshiizumiya/microsoft-ui-xaml/actions/runs/38526509159).
The generated output from that run is included in the implementation branch.

| Check | Result |
|---|---|
| Core and phone XamlOM/T4 generation | Passed |
| Shipped version-1 IDL comparison, normalizing only the protected projection alias | Passed |
| Existing interface declarations and `QueryInterface` branches retained; `IFrameworkElement2` added | Passed |
| Generated stubs route to the original and forwarding implementations | Passed |
| Before/after MIDL probe: original public, protected, and factory IIDs and ABI vtables unchanged | Passed |
| C++/WinRT public instance-call compilation | Passed |
| C++/CX public instance-call compilation | Passed |
| C#/WinRT 2.1.1 projection and public instance-call compilation | Passed (0 errors) |

The MIDL probe compiles the exact public and protected method declarations from the
generated IDL in an isolated runtimeclass, then compares the original interface GUID
definitions and ABI vtables. It verifies the naming and interface-versioning mechanism.
The CI job log records the successful T4, shipped IDL, QI, MIDL, projection, and
IID/vtable checks; the C# build also completed successfully.

The existing native layout integration test now exercises both entry points on registered
and unregistered scroll ports.

These are completed generation, ABI-probe, and language-compilation checks, not results
from a full Microsoft.UI.Xaml product build or an unrecompiled-app runtime-swap test.

See the [implementation discussion](https://github.com/microsoft/microsoft-ui-xaml/pull/12250#issuecomment-6163229527)
for the original validation report and the
[implementation branch](https://github.com/hoshiizumiya/microsoft-ui-xaml/tree/feat/pub-InvalidateViewport)
for the current code.
