Inking (InkCanvas, InkPresenter, InkToolbar)
===

# Background

This API spec introduces `InkCanvas` to WinUI 3, closing a known feature gap with UWP. Ink
support has been a commonly requested capability, and today developers must either build substantial
functionality on top of the DirectInk APIs or adopt alternative solutions to provide handwriting,
annotation, markup, and signature capture experiences. Bringing `InkCanvas` to WinUI 3 enables these
scenarios with a first-party, XAML-native solution.

This change introduces `InkCanvas`, `InkToolbar`, and the supporting inking infrastructure to WinUI 3,
enabling developers to create rich inking experiences such as note-taking, annotation, and signature
capture. The API design closely mirrors the existing UWP surface area to ease migration and developer
adoption, with any required deviations clearly documented in this specification.

The types this spec covers, all in `Microsoft.UI.Xaml.Controls` (automation peers in
`Microsoft.UI.Xaml.Automation.Peers`):

- **`InkCanvas`** - a `FrameworkElement` that hosts an ink surface and renders wet and dry strokes.
- **`InkPresenter`** - the object (reached through `InkCanvas.InkPresenter`) that owns all ink
  configuration: input device types, drawing attributes, processing mode, the stroke container, and
  the stroke and erase input events.
- **`InkToolbar`** - a `Control` that auto-populates pen / pencil / highlighter / eraser / stencil
  buttons and drives an attached `InkCanvas`.

<img src="./inking-overview.png" alt="Annotated diagram of an InkCanvas with an InkToolbar; the pen flyout is expanded to show the color palette and stroke size, with the InkCanvas drawing surface and an ink stroke labelled." width="560"/>

# Conceptual pages (How To)

## How to add an inking surface

`InkCanvas` hosts the inking surface and handles the rendering of ink strokes. It can optionally be
used with `InkToolbar`, which provides a ready-to-use UI for selecting pens, highlighters, erasers,
and other inking tools.

### Standard usage

Put the **InkToolbar** above the **InkCanvas** and point it at the canvas with `TargetInkCanvas`.

```xaml
<Grid RowDefinitions="Auto,*"
      xmlns:controls="using:Microsoft.UI.Xaml.Controls">
    <controls:InkToolbar Grid.Row="0" TargetInkCanvas="{x:Bind InkSurface}" />
    <controls:InkCanvas x:Name="InkSurface" Grid.Row="1" />
</Grid>
```

### Configuring the InkPresenter

All ink configuration flows through `InkCanvas.InkPresenter`, exactly as in UWP:

As in UWP, an `InkCanvas` accepts pen input only by default. Mouse and touch are opt-in through `InkPresenter.InputDeviceTypes`, which is a flags mask and can be updated incrementally.

```csharp
var presenter = InkSurface.InkPresenter;

// Add mouse and touch to the default pen-only mask.
presenter.InputDeviceTypes |=
    Windows.UI.Core.CoreInputDeviceTypes.Mouse |
    Windows.UI.Core.CoreInputDeviceTypes.Touch;

// Set the default stroke color and size.
var attributes = presenter.CopyDefaultDrawingAttributes();
attributes.Color = Microsoft.UI.Colors.MediumPurple;
attributes.Size = new Windows.Foundation.Size(6, 6);
presenter.UpdateDefaultDrawingAttributes(attributes);
```

`InputDeviceTypes` is a flags mask that supports incremental updates, so add or remove a device type
without restating the others:

```csharp
// Add mouse input, keeping pen.
InkSurface.InkPresenter.InputDeviceTypes |= Windows.UI.Core.CoreInputDeviceTypes.Mouse;

// Remove touch input, keeping everything else.
InkSurface.InkPresenter.InputDeviceTypes &= ~Windows.UI.Core.CoreInputDeviceTypes.Touch;
```

### Handling stroke input events

`InkPresenter` raises `StrokesCollected` when wet ink is committed to dry strokes, and `StrokesErased`
when strokes are removed. For lower-level input, `InkPresenter.StrokeInput` exposes the raw
start / continue / end / cancel of a stroke, and `InkPresenter.UnprocessedInput` exposes pointer
events the presenter did **not** turn into ink (for example when `InputProcessingConfiguration.Mode`
is `None`, used for lasso selection).

```csharp
presenter.StrokesCollected += (s, e) =>
{
    // e.Strokes is the set of strokes just committed.
    Log($"Collected {e.Strokes.Count} stroke(s).");
};

presenter.StrokesErased += (s, e) =>
{
    Log($"Erased {e.Strokes.Count} stroke(s).");
};

// Raw stroke lifecycle.
presenter.StrokeInput.StrokeStarted += (s, args) => { /* ... */ };
presenter.StrokeInput.StrokeEnded   += (s, args) => { /* ... */ };
```

### Using InkCanvas and InkToolbar in XAML, C#, and C++/WinRT

The same `InkCanvas` + `InkToolbar` pairing can be created in XAML or in code. All three snippets below
produce the identical result: a toolbar above a canvas, with the pencil selected as the active tool.

```xaml
<Grid RowDefinitions="Auto,*"
      xmlns:controls="using:Microsoft.UI.Xaml.Controls">
    <controls:InkToolbar x:Name="Toolbar" Grid.Row="0" TargetInkCanvas="{x:Bind InkSurface}" />
    <controls:InkCanvas x:Name="InkSurface" Grid.Row="1" />
</Grid>
```

```csharp
var canvas = new InkCanvas();
var toolbar = new InkToolbar { TargetInkCanvas = canvas };
toolbar.ActiveTool = toolbar.GetToolButton(InkToolbarTool.Pencil);

var grid = new Grid();
grid.RowDefinitions.Add(new RowDefinition { Height = GridLength.Auto });
grid.RowDefinitions.Add(new RowDefinition());
Grid.SetRow(toolbar, 0);
Grid.SetRow(canvas, 1);
grid.Children.Add(toolbar);
grid.Children.Add(canvas);
```

```cpp
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::UI::Xaml::Controls;

InkCanvas canvas{};
InkToolbar toolbar{};
toolbar.TargetInkCanvas(canvas);
toolbar.ActiveTool(toolbar.GetToolButton(InkToolbarTool::Pencil));

Grid grid{};
RowDefinition autoRow{};
autoRow.Height(GridLengthHelper::Auto());
grid.RowDefinitions().Append(autoRow);
grid.RowDefinitions().Append(RowDefinition{});
Grid::SetRow(toolbar, 0);
Grid::SetRow(canvas, 1);
grid.Children().Append(toolbar);
grid.Children().Append(canvas);
```

<img src="./inking-csharp.png" alt="An InkToolbar above an InkCanvas with the pencil tool selected" width="360"/>

### Remarks

- **Compositor choice**: using `InkCanvas` with the **system compositor** (via the
  [Compositor Switcher](https://learn.microsoft.com/en-us/windows/windows-app-sdk/api/winrt/microsoft.ui.composition.compositionengine?view=windows-app-sdk-2.0))
  is the recommended configuration. If an app does not opt in to the system compositor, `InkCanvas`
  renders ink as lifted external content. In that case, rendering is subject to the Visual Layer
  [external content](https://learn.microsoft.com/windows/apps/develop/composition/visual-layer#external-content)
  limitations. If the app opts in to the system compositor but `InkCanvas` cannot attach to it,
  `InkCanvas` falls back to lifted rendering instead of rendering no ink.

## Custom drying (app-rendered dry ink)

By default, `InkPresenter` renders dry ink strokes. To take control of rendering committed strokes, an
app can enable custom drying by calling `InkPresenter.ActivateCustomDrying()`. Custom drying allows the
app to receive committed strokes and render them using its own visual representation, enabling
scenarios such as custom brushes, document-model integration, or composition with other application
content.

`ActivateCustomDrying()` must be called before ink collection begins. The method returns an
`InkSynchronizer`, which coordinates the transfer of committed strokes from `InkPresenter` to the
application. After custom drying is activated, the app should handle the `StrokesCollected` event and
use `InkSynchronizer.BeginDry()` and `InkSynchronizer.EndDry()` to bracket rendering of committed
strokes.

```csharp
// Once, at setup - before any stroke is drawn.
var presenter = InkSurface.InkPresenter;
InkSynchronizer synchronizer = presenter.ActivateCustomDrying();

presenter.StrokesCollected += (s, e) =>
{
    // BeginDry hands back the just-committed strokes and holds the wet layer up so there is no gap.
    var strokes = synchronizer.BeginDry();

    // Render the strokes into your own canvas / visual however you like (custom brush, effects, ...).
    foreach (var stroke in strokes)
    {
        RenderDryStroke(stroke);   // app-owned rendering
    }

    // Release the wet layer now that your dry ink is on screen.
    synchronizer.EndDry();
};
```

> [!NOTE]
> `ActivateCustomDrying` must be called before the `InkPresenter` begins collecting ink. Once the
> `InkPresenter` has been initialized for either custom drying or default drying, the drying mode
> cannot be changed for the lifetime of the associated `InkCanvas`.
>
> When custom drying is enabled, `BeginDry` may only be called from within the `StrokesCollected`
> event handler. Each call to `BeginDry` must be paired with a corresponding call to `EndDry`.
>
> If `ActivateCustomDrying()` is not called, the `InkPresenter` uses the default drying behavior and
> renders committed (dry) strokes automatically.
>
> When the app runs on the system compositor, `EndDry` removes the wet ink in the same frame that shows
> the app's dry ink, as in UWP. On the lifted compositor the wet ink is removed one frame earlier.

# API Pages

## Differences from UWP

This section is the complete list of differences between this API and the UWP inking surface.
**Anything not called out here is exactly the same** - same type name, same member names, same
signatures, and same behavior.

### Why there is a difference at all

In UWP, applications can access `Windows.UI.Input.Inking` objects, including `InkPresenter` and related
inking APIs, directly from the UI thread.

In WinUI 3, `InkPresenter` and its associated OS inking objects are hosted on a dedicated **InkHost
thread** and are not directly accessible from the XAML UI thread. To enable use of inking functionality
from UI-thread code, WinUI 3 provides proxy objects for selected APIs.

These proxies are exposed only where necessary to surface `Windows.UI.Input.Inking` types or
functionality through the WinUI 3 API surface. The member shapes are unchanged; only the declaring type
and namespace differ.

Leaf data types that are already thread-agnostic are **reused from `Windows.UI.Input.Inking`
unchanged**: `InkStroke`, `InkDrawingAttributes`, `InkStrokeBuilder`, `InkPresenterRuler`,
`InkPresenterProtractor`, `InkPersistenceFormat`, `InkPresenterPredefinedConfiguration`,
`CoreInputDeviceTypes`, and `Windows.UI.Core.PointerEventArgs`. Because the stroke type itself is
reused, serialization (ISF / GIF) and `InkStrokeBuilder` interop behave identically to UWP.

### Type mapping

| WinUI 3 type | UWP type | Difference |
|---|---|---|
| `Microsoft.UI.Xaml.Controls.InkCanvas` | `Windows.UI.Xaml.Controls.InkCanvas` | Namespace only |
| `Microsoft.UI.Xaml.Controls.InkToolbar` and all toolbar button types | `Windows.UI.Xaml.Controls.*` | Namespace only |
| `Microsoft.UI.Xaml.Automation.Peers.*` peers | `Windows.UI.Xaml.Automation.Peers.*` | Namespace only |
| `Microsoft.UI.Xaml.Controls.InkPresenter` | `Windows.UI.Input.Inking.InkPresenter` | Re-declared as a UI-thread mirror; see member gaps below |
| `Microsoft.UI.Xaml.Controls.InkStrokeContainer` | `Windows.UI.Input.Inking.InkStrokeContainer` | Re-declared as a UI-thread mirror; see member gaps below |
| `Microsoft.UI.Xaml.Controls.InkStrokeInput` | `Windows.UI.Input.Inking.InkStrokeInput` | Re-declared as a UI-thread mirror; events re-raised on the UI thread |
| `Microsoft.UI.Xaml.Controls.InkUnprocessedInput` | `Windows.UI.Input.Inking.InkUnprocessedInput` | Re-declared as a UI-thread mirror; events re-raised on the UI thread |
| `Microsoft.UI.Xaml.Controls.InkSynchronizer` | `Windows.UI.Input.Inking.InkSynchronizer` | Re-declared as a UI-thread mirror |
| `Microsoft.UI.Xaml.Controls.InkInputProcessingConfiguration` | `Windows.UI.Input.Inking.InkInputProcessingConfiguration` | Re-declared as a UI-thread mirror |
| `Microsoft.UI.Xaml.Controls.InkInputConfiguration` | `Windows.UI.Input.Inking.InkInputConfiguration` | Re-declared as a UI-thread mirror; see member gaps below |
| `InkInputProcessingMode`, `InkInputRightDragAction`, `InkHighContrastAdjustment` | `Windows.UI.Input.Inking.*` | Re-declared enums, identical names and values |
| `Microsoft.UI.Xaml.Controls.CoreWetStrokeUpdateSource` | `Windows.UI.Input.Inking.Core.CoreWetStrokeUpdateSource` | Re-declared as a mirror; events raised on the ink thread with the OS args, as in UWP |

### Functionality gaps

| Area | UWP | WinUI 3 | Why |
|---|---|---|---|
| `InkPresenter.StrokeContainer` | get / set | get only | The presenter owns its container; strokes are added and removed through the container's own methods. |
| `InkInputConfiguration.IsPenHapticFeedbackEnabled` | Available | Not available | No haptic feedback support. |
| `InkStrokeContainer.UpdateRecognitionResults()` / `GetRecognitionResults()` | Available | Not available | Handwriting recognition is out of scope for this surface. |
| `InkToolbar.IsRulerButtonCheckedChanged` | Available (deprecated) | Not available | Deprecated in UWP; superseded by `IsStencilButtonCheckedChanged`. |
| Surface Dial / `RadialController` ink integration | Available | Not available | Separate system feature, not part of this surface. |
| Pen-flyout live wet-stroke preview | Available | Not available | Toolbar visual not carried over. |
| `InkHighContrastAdjustment.UseSystemColorsWhenNecessary` default-palette filtering | Available | Not available | The other high-contrast modes behave as in UWP. |
| Rendering | Composed in-process with the rest of the app's content | Composed as external content unless the app opts in to the system compositor | See [Remarks](#remarks); the system compositor is the recommended configuration. |
| Threading of synchronous members | Ran on the app's view thread | Mirror members block the caller while marshaling to the ink thread | Most members are synchronous, so a call made while `SaveAsync` / `LoadAsync` is in flight waits for that I/O. `SaveAsync` / `LoadAsync` remain async; events are raised on the UI thread. |

## InkCanvas class

An unsealed `FrameworkElement` that hosts an ink surface. It exposes a single member, `InkPresenter`,
through which all ink configuration and events flow - mirroring UWP `InkCanvas`.

```csharp
public unsealed class InkCanvas : Microsoft.UI.Xaml.FrameworkElement
{
    public InkCanvas();
    public InkPresenter InkPresenter { get; }
}
```

### Example usage

```xaml
<controls:InkCanvas x:Name="InkSurface" />
```

```csharp
InkSurface.InkPresenter.InputDeviceTypes |=
    CoreInputDeviceTypes.Mouse | CoreInputDeviceTypes.Touch;
```

## InkCanvas.InkPresenter property

Gets the `InkPresenter` that owns this canvas's ink configuration, stroke container, and input events.
Read-only; the presenter is created with the canvas.

## InkPresenter class

The configuration and event hub for an `InkCanvas`, mirroring `Windows.UI.Input.Inking.InkPresenter`.

| Member | Kind | Description |
|---|---|---|
| `InputDeviceTypes` | property | Which pointer device types produce ink (`Pen`, `Mouse`, `Touch`, ...). Defaults to `Pen`, as in UWP. |
| `IsInputEnabled` | property | Enables / disables ink input. |
| `UpdateDefaultDrawingAttributes(InkDrawingAttributes)` | method | Sets the default drawing attributes (color, size, pen tip, ...). |
| `CopyDefaultDrawingAttributes()` | method | Returns an independent copy of the default drawing attributes; the caller mutates it and applies it back with `UpdateDefaultDrawingAttributes`. |
| `SetPredefinedConfiguration(InkPresenterPredefinedConfiguration)` | method | Applies a predefined input-processing configuration - `SimpleSinglePointer` or `SimpleMultiplePointer` (single- vs multi-pointer processing), not a tool. |
| `HighContrastAdjustment` | property | High-contrast rendering mode (`InkHighContrastAdjustment`). |
| `StrokeContainer` | property | The `InkStrokeContainer` holding this presenter's strokes. |
| `InputProcessingConfiguration` | property | `InkInputProcessingConfiguration` (`Mode`, `RightDragAction`). |
| `InputConfiguration` | property | `InkInputConfiguration` (barrel-button, eraser input toggles). |
| `StrokeInput` | property | `InkStrokeInput` - raw stroke lifecycle events. |
| `UnprocessedInput` | property | `InkUnprocessedInput` - pointer events not turned into ink. |
| `ActivateCustomDrying()` | method | Switches the presenter into custom drying and returns an `InkSynchronizer` so the app renders dry ink itself. Call before the first stroke is collected. See [Custom drying](#custom-drying-app-rendered-dry-ink). |
| `StrokesCollected` | event | Raised when wet ink is committed to dry strokes. Args: `InkStrokesCollectedEventArgs`. |
| `StrokesErased` | event | Raised when strokes are erased. Args: `InkStrokesErasedEventArgs`. |

## InkPresenter.ActivateCustomDrying method

Switches the presenter into **custom drying** and returns the `InkSynchronizer` the app uses to render
dry ink itself. In the default (system) drying mode the presenter renders committed strokes as dry
ink for you. With custom drying the app takes that over: it receives the strokes the presenter just
committed and draws them into its own visual, which is what lets an app apply custom brushes, effects,
or its own document model to dry ink.

Call `ActivateCustomDrying()` once, before the first stroke is collected. It returns an
`InkSynchronizer`; from then on `StrokesCollected` is your cue to run a `BeginDry` / render / `EndDry`
cycle (see [Custom drying](#custom-drying-app-rendered-dry-ink)).

## CoreWetStrokeUpdateSource class

Lets an app watch or change the wet stroke while it is being drawn (for example, snap it to a shape or
cancel it). Mirrors `Windows.UI.Input.Inking.Core.CoreWetStrokeUpdateSource`: get it with
`CoreWetStrokeUpdateSource.Create(inkCanvas.InkPresenter)`, as in UWP; only the namespace differs.

| Member | Kind | Description |
|---|---|---|
| `Create(InkPresenter)` | static method | Returns the presenter's wet-stroke update source. Repeated calls return the same instance. Throws `E_ILLEGAL_METHOD_CALL` if the presenter is not ready yet; call it from or after `InkCanvas.Loaded`. |
| `InkPresenter` | property | The presenter this source belongs to. |
| `WetStrokeStarting`, `WetStrokeContinuing`, `WetStrokeStopping`, `WetStrokeCompleted`, `WetStrokeCanceled` | events | Raised on the ink thread, as in UWP. Args: `Windows.UI.Input.Inking.Core.CoreWetStrokeUpdateEventArgs`; handlers change the stroke synchronously through `NewInkPoints` and `Disposition`. Handlers must be agile (C#, C++/WinRT and C++/CX delegates are by default), because they are called on the ink thread. |

Why a mirror: the OS source only accepts handlers on the thread that owns the OS presenter, which WinUI 3
hosts on the ink thread. The mirror subscribes there and re-raises each event synchronously on that
thread, so handlers can be attached from any thread and still change the live stroke.

```csharp
CoreWetStrokeUpdateSource wetStrokes = CoreWetStrokeUpdateSource.Create(inkCanvas.InkPresenter);
wetStrokes.WetStrokeContinuing += (s, e) =>
{
    // Runs on the ink thread. Keep it short and marshal any UI work to the UI thread.
    if (ShouldDiscardStroke(e.NewInkPoints))
    {
        e.Disposition = CoreWetStrokeDisposition.Canceled;
    }
};
```
## InkSynchronizer class

Returned by `InkPresenter.ActivateCustomDrying()`. Brackets the app's own rendering of dry ink so the
presenter does not also draw the same strokes.

| Member | Kind | Description |
|---|---|---|
| `BeginDry()` | method | Returns the strokes the presenter just committed and holds the wet layer up so there is no gap between the wet stroke disappearing and the app's dry ink appearing. |
| `EndDry()` | method | Releases the wet layer after the app has rendered the strokes as dry ink. |

The underlying OS synchronizer is thread-affine to the ink thread, so both calls marshal there through
the owning `InkPresenter`. `BeginDry` runs in context inside the presenter's commit, so call it from
the `StrokesCollected` handler and pair every `BeginDry` with an `EndDry`.

## InkStrokeContainer class

Holds and serializes the presenter's strokes and provides selection and clipboard operations.

Key members: `GetStrokes()`, `AddStroke` / `AddStrokes`, `Clear()`, `GetStrokeById(UInt32)`,
`SaveAsync` (with an `InkPersistenceFormat` overload) / `LoadAsync`, `BoundingRect`,
`SelectWithLine` / `SelectWithPolyLine`, `MoveSelected`, `DeleteSelected`,
`CopySelectedToClipboard` / `PasteFromClipboard` / `CanPasteFromClipboard`.

> [!NOTE]
> Geometry is in **DIPs**, the same as UWP and the same as the rest of the XAML tree. The canvas sizes
> the ink presenter from `ActualWidth` / `ActualHeight` directly, so `BoundingRect` returns, and
> `SelectWithLine` / `SelectWithPolyLine` expect, XAML layout coordinates - no rasterization-scale
> conversion is needed when feeding a lasso path back into the XAML tree.

## InkStrokeInput class

Raw stroke lifecycle, re-raised on the UI thread. Events: `StrokeStarted`, `StrokeContinued`,
`StrokeEnded`, `StrokeCanceled` (all
`TypedEventHandler<InkStrokeInput, Windows.UI.Core.PointerEventArgs>`). `InkPresenter` returns the
owning presenter.

> [!NOTE]
> These events carry `Windows.UI.Core.PointerEventArgs`, the same type UWP used, rather than
> `Microsoft.UI.Input.PointerEventArgs`. The argument is produced by the OS `InkPresenter` on the ink
> thread and passed straight through by the mirror; keeping the `Windows.UI.Core` type matches the UWP
> signature exactly and avoids a per-event marshaling conversion on the raw input path.

## InkUnprocessedInput class

Pointer events the presenter did not convert to ink (used with `InputProcessingMode.None`, for example
lasso selection). Events: `PointerEntered`, `PointerHovered`, `PointerExited`, `PointerPressed`,
`PointerMoved`, `PointerReleased`, `PointerLost`. `InkPresenter` returns the owning presenter.

## InkStrokesCollectedEventArgs / InkStrokesErasedEventArgs

Each exposes `Strokes` - an `IVectorView<Windows.UI.Input.Inking.InkStroke>` of the strokes that were
collected or erased.

## InkToolbar class

An unsealed `Control` that auto-populates and manages inking tool buttons and drives an attached
`InkCanvas`.

| Member | Kind | Description |
|---|---|---|
| `TargetInkCanvas` | property | The `InkCanvas` this toolbar drives. |
| `TargetInkPresenter` | property | Alternative target when driving an `InkPresenter` directly instead of an `InkCanvas`. |
| `InitialControls` | property | Which default buttons to auto-populate (`All`, `None`, `PensOnly`, `AllExceptPens`). |
| `ActiveTool` | property | The currently selected `InkToolbarToolButton`. |
| `InkDrawingAttributes` | property (get) | The active tool's drawing attributes. |
| `IsRulerButtonChecked` / `IsStencilButtonChecked` | properties | Stencil (ruler / protractor) toggles. |
| `ButtonFlyoutPlacement` | property | Placement of tool flyouts. |
| `Orientation` | property | `Horizontal` (default) or `Vertical`. |
| `Children` | property (get) | The toolbar's child buttons (content property). |
| `GetToolButton` / `GetToggleButton` / `GetMenuButton` | methods | Look up a button by `InkToolbarTool` / `InkToolbarToggle` / `InkToolbarMenuKind`. |
| `ActiveToolChanged`, `InkDrawingAttributesChanged`, `EraseAllClicked`, `IsStencilButtonCheckedChanged` | events | Toolbar interaction events. |

### InkToolbar button types

The toolbar's buttons form a small hierarchy:

- `InkToolbarToolButton` (`RadioButton`) -> `InkToolbarPenButton`, `InkToolbarEraserButton`,
  `InkToolbarCustomToolButton`
  - `InkToolbarPenButton` -> `InkToolbarBallpointPenButton`, `InkToolbarPencilButton`,
    `InkToolbarHighlighterButton`, `InkToolbarCustomPenButton`
- `InkToolbarToggleButton` (`CheckBox`) -> `InkToolbarRulerButton`, `InkToolbarCustomToggleButton`
- `InkToolbarMenuButton` (`ToggleButton`) -> `InkToolbarStencilButton`
- `InkToolbarCustomPen` (`DependencyObject`) - factory for custom drawing attributes.
- `InkToolbarPenConfigurationControl`, `InkToolbarFlyoutItem` - flyout / config building blocks.

`InkToolbarPenButton` exposes the color `Palette`, `MinStrokeWidth` / `MaxStrokeWidth`,
`SelectedBrush` / `SelectedBrushIndex`, and `SelectedStrokeWidth`. `InkToolbarEraserButton` exposes
`IsClearAllVisible` (default `true`). `InkToolbarStencilButton` exposes `Ruler`, `Protractor`,
`SelectedStencil`, `IsRulerItemVisible` / `IsProtractorItemVisible` (default `true`).

## InkCanvasAutomationPeer / InkToolbarAutomationPeer classes

`InkCanvasAutomationPeer` (from `FrameworkElementAutomationPeer`) provides the automation peer for
`InkCanvas`. `InkToolbarAutomationPeer` (from `FrameworkElementAutomationPeer`) is the peer for the
toolbar. The toolbar's buttons have dedicated peers: `InkToolbarToolButtonAutomationPeer` and
`InkToolbarMenuButtonAutomationPeer` implement `IExpandCollapseProvider` (expand / collapse the tool
flyout), and `InkToolbarFlyoutItemAutomationPeer` implements `IInvokeProvider`. Keyboard and
automation behavior match the UWP toolbar.

# API Details

```c# (but really MIDL3)
namespace Microsoft.UI.Xaml.Controls
{
    // ---- InkCanvas / InkPresenter surface ----

    runtimeclass InkStrokesCollectedEventArgs
    {
        Windows.Foundation.Collections.IVectorView<Windows.UI.Input.Inking.InkStroke> Strokes{ get; };
    }

    runtimeclass InkStrokesErasedEventArgs
    {
        Windows.Foundation.Collections.IVectorView<Windows.UI.Input.Inking.InkStroke> Strokes{ get; };
    }

    runtimeclass InkStrokeContainer
    {
        void Clear();
        Windows.Foundation.Collections.IVectorView<Windows.UI.Input.Inking.InkStroke> GetStrokes();
        void AddStroke(Windows.UI.Input.Inking.InkStroke stroke);
        void AddStrokes(Windows.Foundation.Collections.IIterable<Windows.UI.Input.Inking.InkStroke> strokes);
        [default_overload][overload("SaveAsync")]
        Windows.Foundation.IAsyncAction SaveAsync(Windows.Storage.Streams.IOutputStream outputStream);
        [overload("SaveAsync")]
        Windows.Foundation.IAsyncAction SaveWithFormatAsync(Windows.Storage.Streams.IOutputStream outputStream, Windows.UI.Input.Inking.InkPersistenceFormat inkPersistenceFormat);
        Windows.Foundation.IAsyncAction LoadAsync(Windows.Storage.Streams.IInputStream inputStream);
        Windows.UI.Input.Inking.InkStroke GetStrokeById(UInt32 id);
        Windows.Foundation.Rect DeleteSelected();
        Windows.Foundation.Rect MoveSelected(Windows.Foundation.Point translation);
        Windows.Foundation.Rect SelectWithLine(Windows.Foundation.Point from, Windows.Foundation.Point to);
        Windows.Foundation.Rect SelectWithPolyLine(Windows.Foundation.Collections.IIterable<Windows.Foundation.Point> points);
        Windows.Foundation.Rect BoundingRect{ get; };
        void CopySelectedToClipboard();
        Windows.Foundation.Rect PasteFromClipboard(Windows.Foundation.Point position);
        Boolean CanPasteFromClipboard();
    }

    enum InkInputProcessingMode { None = 0, Inking = 1, Erasing = 2 };

    enum InkInputRightDragAction { LeaveUnprocessed = 0, AllowProcessing = 1 };

    runtimeclass InkInputProcessingConfiguration
    {
        InkInputProcessingMode Mode;
        InkInputRightDragAction RightDragAction;
    }

    runtimeclass InkInputConfiguration
    {
        Boolean IsPrimaryBarrelButtonInputEnabled;
        Boolean IsEraserInputEnabled;
    }

    enum InkHighContrastAdjustment
    {
        UseSystemColorsWhenNecessary = 0,
        UseSystemColors = 1,
        UseOriginalColors = 2,
    };

    runtimeclass InkStrokeInput
    {
        event Windows.Foundation.TypedEventHandler<InkStrokeInput, Windows.UI.Core.PointerEventArgs> StrokeStarted;
        event Windows.Foundation.TypedEventHandler<InkStrokeInput, Windows.UI.Core.PointerEventArgs> StrokeContinued;
        event Windows.Foundation.TypedEventHandler<InkStrokeInput, Windows.UI.Core.PointerEventArgs> StrokeEnded;
        event Windows.Foundation.TypedEventHandler<InkStrokeInput, Windows.UI.Core.PointerEventArgs> StrokeCanceled;
        InkPresenter InkPresenter{ get; };
    }

    runtimeclass InkUnprocessedInput
    {
        event Windows.Foundation.TypedEventHandler<InkUnprocessedInput, Windows.UI.Core.PointerEventArgs> PointerEntered;
        event Windows.Foundation.TypedEventHandler<InkUnprocessedInput, Windows.UI.Core.PointerEventArgs> PointerHovered;
        event Windows.Foundation.TypedEventHandler<InkUnprocessedInput, Windows.UI.Core.PointerEventArgs> PointerExited;
        event Windows.Foundation.TypedEventHandler<InkUnprocessedInput, Windows.UI.Core.PointerEventArgs> PointerPressed;
        event Windows.Foundation.TypedEventHandler<InkUnprocessedInput, Windows.UI.Core.PointerEventArgs> PointerMoved;
        event Windows.Foundation.TypedEventHandler<InkUnprocessedInput, Windows.UI.Core.PointerEventArgs> PointerReleased;
        event Windows.Foundation.TypedEventHandler<InkUnprocessedInput, Windows.UI.Core.PointerEventArgs> PointerLost;
        InkPresenter InkPresenter{ get; };
    }

    runtimeclass InkSynchronizer
    {
        // Take over rendering of dry (committed) ink. BeginDry hands back the strokes the presenter
        // just committed and holds the wet layer; the app renders them as dry ink and calls EndDry to
        // release the wet layer. Both calls marshal to the ink thread through the owning InkPresenter.
        Windows.Foundation.Collections.IVectorView<Windows.UI.Input.Inking.InkStroke> BeginDry();
        void EndDry();
    }

    runtimeclass InkPresenter
    {
        Windows.UI.Core.CoreInputDeviceTypes InputDeviceTypes;
        Boolean IsInputEnabled;
        void UpdateDefaultDrawingAttributes(Windows.UI.Input.Inking.InkDrawingAttributes drawingAttributes);
        Windows.UI.Input.Inking.InkDrawingAttributes CopyDefaultDrawingAttributes();
        void SetPredefinedConfiguration(Windows.UI.Input.Inking.InkPresenterPredefinedConfiguration configuration);
        InkHighContrastAdjustment HighContrastAdjustment;
        InkStrokeContainer StrokeContainer{ get; };
        InkInputProcessingConfiguration InputProcessingConfiguration{ get; };
        InkInputConfiguration InputConfiguration{ get; };
        InkStrokeInput StrokeInput{ get; };
        InkUnprocessedInput UnprocessedInput{ get; };
        // Switch into custom-drying mode and return the synchronizer the app uses to render dry ink.
        // Must be called before the first stroke is collected.
        InkSynchronizer ActivateCustomDrying();
        event Windows.Foundation.TypedEventHandler<InkPresenter, InkStrokesCollectedEventArgs> StrokesCollected;
        event Windows.Foundation.TypedEventHandler<InkPresenter, InkStrokesErasedEventArgs> StrokesErased;
    }

    runtimeclass CoreWetStrokeUpdateSource
    {
        // Return the presenter's wet-stroke update source (UWP: Windows.UI.Input.Inking.Core.CoreWetStrokeUpdateSource.Create).
        static CoreWetStrokeUpdateSource Create(InkPresenter inkPresenter);
        InkPresenter InkPresenter{ get; };
        // Raised on the ink thread; handlers change the wet stroke through the OS args, as in UWP.
        event Windows.Foundation.TypedEventHandler<CoreWetStrokeUpdateSource, Windows.UI.Input.Inking.Core.CoreWetStrokeUpdateEventArgs> WetStrokeStarting;
        event Windows.Foundation.TypedEventHandler<CoreWetStrokeUpdateSource, Windows.UI.Input.Inking.Core.CoreWetStrokeUpdateEventArgs> WetStrokeContinuing;
        event Windows.Foundation.TypedEventHandler<CoreWetStrokeUpdateSource, Windows.UI.Input.Inking.Core.CoreWetStrokeUpdateEventArgs> WetStrokeStopping;
        event Windows.Foundation.TypedEventHandler<CoreWetStrokeUpdateSource, Windows.UI.Input.Inking.Core.CoreWetStrokeUpdateEventArgs> WetStrokeCompleted;
        event Windows.Foundation.TypedEventHandler<CoreWetStrokeUpdateSource, Windows.UI.Input.Inking.Core.CoreWetStrokeUpdateEventArgs> WetStrokeCanceled;
    }

    unsealed runtimeclass InkCanvas : Microsoft.UI.Xaml.FrameworkElement
    {
        InkCanvas();
        InkPresenter InkPresenter{ get; };
    };

    // ---- InkToolbar surface (enums) ----

    enum InkToolbarButtonFlyoutPlacement { Auto, Top, Bottom, Left, Right };
    enum InkToolbarFlyoutItemKind { Simple, Radio, Check, RadioCheck };
    enum InkToolbarInitialControls { All, None, PensOnly, AllExceptPens };
    enum InkToolbarMenuKind { Stencil };
    enum InkToolbarStencilKind { Ruler, Protractor };
    enum InkToolbarToggle { Ruler, Custom };
    enum InkToolbarTool { BallpointPen, Pencil, Highlighter, Eraser, CustomPen, CustomTool };

    // ---- InkToolbar surface (classes) ----

    runtimeclass InkToolbarIsStencilButtonCheckedChangedEventArgs
    {
        InkToolbarStencilButton StencilButton{ get; };
        InkToolbarStencilKind StencilKind{ get; };
    };

    [contentproperty("Children")]
    unsealed runtimeclass InkToolbar : Microsoft.UI.Xaml.Controls.Control
    {
        InkToolbar();
        InkToolbarInitialControls InitialControls;
        Microsoft.UI.Xaml.DependencyObjectCollection Children{ get; };
        InkToolbarToolButton ActiveTool;
        Windows.UI.Input.Inking.InkDrawingAttributes InkDrawingAttributes{ get; };
        Boolean IsRulerButtonChecked;
        InkCanvas TargetInkCanvas;
        Boolean IsStencilButtonChecked;
        InkToolbarButtonFlyoutPlacement ButtonFlyoutPlacement;
        [MUX_DEFAULT_VALUE("winrt::Orientation::Horizontal")]
        Microsoft.UI.Xaml.Controls.Orientation Orientation;
        InkPresenter TargetInkPresenter;
        event Windows.Foundation.TypedEventHandler<InkToolbar, Object> ActiveToolChanged;
        event Windows.Foundation.TypedEventHandler<InkToolbar, Object> InkDrawingAttributesChanged;
        event Windows.Foundation.TypedEventHandler<InkToolbar, Object> EraseAllClicked;
        event Windows.Foundation.TypedEventHandler<InkToolbar, InkToolbarIsStencilButtonCheckedChangedEventArgs> IsStencilButtonCheckedChanged;
        InkToolbarToolButton GetToolButton(InkToolbarTool tool);
        InkToolbarToggleButton GetToggleButton(InkToolbarToggle tool);
        InkToolbarMenuButton GetMenuButton(InkToolbarMenuKind menu);
        // + generated DependencyProperty statics for each property above.
    };

    [constructor_name("Microsoft.UI.Xaml.Controls.IInkToolbarCustomPenFactory")]
    unsealed runtimeclass InkToolbarCustomPen : Microsoft.UI.Xaml.DependencyObject
    {
        [method_name("CreateInstance")] protected InkToolbarCustomPen();
        Windows.UI.Input.Inking.InkDrawingAttributes CreateInkDrawingAttributes(Microsoft.UI.Xaml.Media.Brush brush, Double strokeWidth);
        overridable Windows.UI.Input.Inking.InkDrawingAttributes CreateInkDrawingAttributesCore(Microsoft.UI.Xaml.Media.Brush brush, Double strokeWidth);
    };

    unsealed runtimeclass InkToolbarPenConfigurationControl : Microsoft.UI.Xaml.Controls.Control
    {
        [method_name("CreateInstance")] InkToolbarPenConfigurationControl();
        InkToolbarPenButton PenButton{ get; };
    };

    unsealed runtimeclass InkToolbarFlyoutItem : Microsoft.UI.Xaml.Controls.Primitives.ButtonBase
    {
        [method_name("CreateInstance")] InkToolbarFlyoutItem();
        InkToolbarFlyoutItemKind Kind;
        Boolean IsChecked;
        event Windows.Foundation.TypedEventHandler<InkToolbarFlyoutItem, Object> Checked;
        event Windows.Foundation.TypedEventHandler<InkToolbarFlyoutItem, Object> Unchecked;
    };

    [constructor_name("Microsoft.UI.Xaml.Controls.IInkToolbarMenuButtonFactory")]
    unsealed runtimeclass InkToolbarMenuButton : Microsoft.UI.Xaml.Controls.Primitives.ToggleButton
    {
        InkToolbarMenuKind MenuKind{ get; };
        Boolean IsExtensionGlyphShown;
    };

    unsealed runtimeclass InkToolbarStencilButton : InkToolbarMenuButton
    {
        [method_name("CreateInstance")] InkToolbarStencilButton();
        Windows.UI.Input.Inking.InkPresenterRuler Ruler{ get; };
        Windows.UI.Input.Inking.InkPresenterProtractor Protractor{ get; };
        InkToolbarStencilKind SelectedStencil;
        [MUX_DEFAULT_VALUE("true")] Boolean IsRulerItemVisible;
        [MUX_DEFAULT_VALUE("true")] Boolean IsProtractorItemVisible;
    };

    [constructor_name("Microsoft.UI.Xaml.Controls.IInkToolbarToggleButtonFactory")]
    unsealed runtimeclass InkToolbarToggleButton : Microsoft.UI.Xaml.Controls.CheckBox
    {
        InkToolbarToggle ToggleKind{ get; };
    };

    [constructor_name("Microsoft.UI.Xaml.Controls.IInkToolbarToolButtonFactory")]
    unsealed runtimeclass InkToolbarToolButton : Microsoft.UI.Xaml.Controls.RadioButton
    {
        InkToolbarTool ToolKind{ get; };
        Boolean IsExtensionGlyphShown;
    };

    unsealed runtimeclass InkToolbarCustomToggleButton : InkToolbarToggleButton { [method_name("CreateInstance")] InkToolbarCustomToggleButton(); };
    unsealed runtimeclass InkToolbarRulerButton : InkToolbarToggleButton { [method_name("CreateInstance")] InkToolbarRulerButton(); };

    unsealed runtimeclass InkToolbarCustomToolButton : InkToolbarToolButton
    {
        [method_name("CreateInstance")] InkToolbarCustomToolButton();
        Microsoft.UI.Xaml.UIElement ConfigurationContent;
    };

    unsealed runtimeclass InkToolbarEraserButton : InkToolbarToolButton
    {
        [method_name("CreateInstance")] InkToolbarEraserButton();
        [MUX_DEFAULT_VALUE("true")] Boolean IsClearAllVisible;
    };

    [constructor_name("Microsoft.UI.Xaml.Controls.IInkToolbarPenButtonFactory")]
    unsealed runtimeclass InkToolbarPenButton : InkToolbarToolButton
    {
        Windows.Foundation.Collections.IVector<Microsoft.UI.Xaml.Media.Brush> Palette;
        Double MinStrokeWidth;
        Double MaxStrokeWidth;
        Microsoft.UI.Xaml.Media.Brush SelectedBrush{ get; };
        Int32 SelectedBrushIndex;
        Double SelectedStrokeWidth;
    };

    unsealed runtimeclass InkToolbarBallpointPenButton : InkToolbarPenButton { [method_name("CreateInstance")] InkToolbarBallpointPenButton(); };

    unsealed runtimeclass InkToolbarCustomPenButton : InkToolbarPenButton
    {
        [method_name("CreateInstance")] InkToolbarCustomPenButton();
        InkToolbarCustomPen CustomPen;
        Microsoft.UI.Xaml.UIElement ConfigurationContent;
    };

    unsealed runtimeclass InkToolbarHighlighterButton : InkToolbarPenButton { [method_name("CreateInstance")] InkToolbarHighlighterButton(); };
    unsealed runtimeclass InkToolbarPencilButton : InkToolbarPenButton { [method_name("CreateInstance")] InkToolbarPencilButton(); };
}

namespace Microsoft.UI.Xaml.Automation.Peers
{
    unsealed runtimeclass InkCanvasAutomationPeer : Microsoft.UI.Xaml.Automation.Peers.FrameworkElementAutomationPeer
    {
        InkCanvasAutomationPeer(Microsoft.UI.Xaml.Controls.InkCanvas owner);
    }

    unsealed runtimeclass InkToolbarAutomationPeer : Microsoft.UI.Xaml.Automation.Peers.FrameworkElementAutomationPeer
    {
        InkToolbarAutomationPeer(Microsoft.UI.Xaml.Controls.InkToolbar owner);
    }

    // Tool and menu buttons expose ExpandCollapse (open / close the tool flyout); flyout items expose Invoke.
    unsealed runtimeclass InkToolbarToolButtonAutomationPeer : Microsoft.UI.Xaml.Automation.Peers.RadioButtonAutomationPeer,
        Microsoft.UI.Xaml.Automation.Provider.IExpandCollapseProvider
    {
        InkToolbarToolButtonAutomationPeer(Microsoft.UI.Xaml.Controls.InkToolbarToolButton owner);
    }

    unsealed runtimeclass InkToolbarMenuButtonAutomationPeer : Microsoft.UI.Xaml.Automation.Peers.ToggleButtonAutomationPeer,
        Microsoft.UI.Xaml.Automation.Provider.IExpandCollapseProvider
    {
        InkToolbarMenuButtonAutomationPeer(Microsoft.UI.Xaml.Controls.InkToolbarMenuButton owner);
    }

    unsealed runtimeclass InkToolbarFlyoutItemAutomationPeer : Microsoft.UI.Xaml.Automation.Peers.ButtonBaseAutomationPeer,
        Microsoft.UI.Xaml.Automation.Provider.IInvokeProvider
    {
        InkToolbarFlyoutItemAutomationPeer(Microsoft.UI.Xaml.Controls.InkToolbarFlyoutItem owner);
    }
}
```


